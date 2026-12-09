#define _GNU_SOURCE
#include "sp.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <security/pam_appl.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

struct secret { unsigned char *data; size_t length, mapping_size; void *mapping; };
struct conversation { struct secret *secret; const char *username; unsigned int prompts; };

static void emit(unsigned int type, unsigned int count) {
    struct auth_event event = { type, count };
    if (write(3, &event, sizeof(event)) != sizeof(event)) _exit(3);
}

static void destroy(struct secret *secret) {
    if (secret->data) explicit_bzero(secret->data, secret->mapping_size / 3);
    if (secret->mapping) munmap(secret->mapping, secret->mapping_size);
    memset(secret, 0, sizeof(*secret));
}

static int create(struct secret *secret) {
    long page = sysconf(_SC_PAGESIZE);
    if (page < SP_PASSWORD_MAX + 1) return -1;
    secret->mapping_size = (size_t)page * 3;
    secret->mapping = mmap(NULL, secret->mapping_size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (secret->mapping == MAP_FAILED) { secret->mapping = NULL; return -1; }
    secret->data = (unsigned char *)secret->mapping + page;
    if (mprotect(secret->data, (size_t)page, PROT_READ | PROT_WRITE) ||
        madvise(secret->data, (size_t)page, MADV_DONTDUMP)) {
        secret->data = NULL; destroy(secret); return -1;
    }
    return 0;
}

static int conversation(int count, const struct pam_message **messages,
                        struct pam_response **responses, void *data) {
    struct conversation *context = data;
    if (count < 1 || count > PAM_MAX_NUM_MSG) return PAM_CONV_ERR;
    struct pam_response *reply = calloc((size_t)count, sizeof(*reply));
    if (!reply) return PAM_BUF_ERR;
    for (int i = 0; i < count; ++i) {
        switch (messages[i]->msg_style) {
        case PAM_PROMPT_ECHO_OFF:
            // Never reuse a password for an unexpected second factor or prompt.
            if (context->prompts++) goto fail;
            reply[i].resp = malloc(context->secret->length + 1);
            if (reply[i].resp) memcpy(reply[i].resp, context->secret->data, context->secret->length + 1);
            break;
        case PAM_PROMPT_ECHO_ON:
            reply[i].resp = strdup(context->username);
            break;
        case PAM_TEXT_INFO:
        case PAM_ERROR_MSG:
            continue;
        default:
            goto fail;
        }
        if (!reply[i].resp) goto fail;
    }
    // PAM owns successful responses. Its allocations live only in this worker,
    // whose entire address space is locked and discarded after this attempt.
    *responses = reply;
    return PAM_SUCCESS;
fail:
    for (int i = 0; i < count; ++i) {
        if (reply[i].resp) { explicit_bzero(reply[i].resp, strlen(reply[i].resp)); free(reply[i].resp); }
    }
    free(reply);
    return PAM_CONV_ERR;
}

static unsigned int dot_count(const struct secret *secret) {
    unsigned int count = 0;
    for (size_t i = 0; i < secret->length; ++i)
        if ((secret->data[i] & 0xc0) != 0x80) ++count;
    return count;
}

static int authenticate(struct secret *secret, const char *username) {
    struct conversation context = { secret, username, 0 };
    const struct pam_conv conv = { conversation, &context };
    pam_handle_t *handle = NULL;
    const char *service = access("/etc/pam.d/sp", R_OK) == 0 ? "sp" : "login";
#ifdef SP_TEST_PAM_DIR
    int status = pam_start_confdir("sp-test", username, &conv, SP_TEST_PAM_DIR, &handle);
#else
    int status = pam_start(service, username, &conv, &handle);
#endif
    (void)service;
    if (status != PAM_SUCCESS) return PAM_SYSTEM_ERR;
    const char *tty = ttyname(STDIN_FILENO);
    if (!tty || pam_set_item(handle, PAM_TTY, tty) != PAM_SUCCESS) {
        (void)pam_end(handle, PAM_SYSTEM_ERR); return PAM_SYSTEM_ERR;
    }
    status = pam_authenticate(handle, PAM_DISALLOW_NULL_AUTHTOK | PAM_SILENT);
    if (status == PAM_SUCCESS) {
        const void *authenticated = NULL;
        if (pam_get_item(handle, PAM_USER, &authenticated) != PAM_SUCCESS || !authenticated ||
            strcmp(authenticated, username) != 0) status = PAM_AUTH_ERR;
    }
    if (status == PAM_SUCCESS) status = pam_acct_mgmt(handle, PAM_SILENT);
    // Clear the input before PAM cleanup. PAM's own copies die with the worker.
    explicit_bzero(secret->data, secret->mapping_size / 3);
    if (pam_end(handle, status) != PAM_SUCCESS) return PAM_SYSTEM_ERR;
    return status;
}

int main(int argc, char **argv) {
    if (argc != 2 || getuid() != geteuid() || getgid() != getegid()) return 3;
    char *end = NULL;
    long expected_parent = strtol(argv[1], &end, 10);
    if (!end || *end || expected_parent <= 1 || (long)getppid() != expected_parent) return 3;
    struct stat channel;
    if (!isatty(STDIN_FILENO) || fstat(3, &channel) || !S_ISFIFO(channel.st_mode)) return 3;
    struct rlimit core = { 0, 0 };
    if (setrlimit(RLIMIT_CORE, &core) || prctl(PR_SET_DUMPABLE, 0) ||
        prctl(PR_SET_PDEATHSIG, SIGKILL) || (long)getppid() != expected_parent) return 3;
    const int ignored[] = { SIGINT, SIGTERM, SIGQUIT, SIGHUP, SIGTSTP, SIGTTIN, SIGTTOU, SIGUSR1, SIGUSR2 };
    for (size_t i = 0; i < sizeof(ignored) / sizeof(*ignored); ++i) signal(ignored[i], SIG_IGN);
    struct passwd *account = getpwuid(getuid());
    if (!account || !account->pw_name) { emit(AUTH_UNAVAILABLE, 0); return 3; }
    char *username = strdup(account->pw_name);
    struct secret secret = { 0 };
    if (!username || create(&secret) || mlockall(MCL_CURRENT | MCL_FUTURE)) {
        destroy(&secret); free(username); emit(AUTH_UNAVAILABLE, 0); return 3;
    }
    // Reserve stack pages before reading secrets; future growth cannot swap.
    volatile unsigned char stack_reserve[64 * 1024];
    for (size_t i = 0; i < sizeof(stack_reserve); i += 4096) stack_reserve[i] = 0;
    emit(AUTH_READY, 0);
    unsigned char byte = 0;
    unsigned int escape = 0;
    for (;;) {
        ssize_t size = read(STDIN_FILENO, &byte, 1);
        if (size < 0 && errno == EINTR) continue;
        if (size != 1) { destroy(&secret); free(username); return 3; }
        if (escape) {
            if (escape == 1) escape = (byte == '[' || byte == 'O') ? 2 : 0;
            else if (byte >= 0x40 && byte <= 0x7e) escape = 0;
        } else if (byte == 27) escape = 1;
        else if (byte == '\r' || byte == '\n') {
            explicit_bzero(&byte, sizeof(byte));
            if (!secret.length) continue;
            emit(AUTH_BUSY, 0);
            int status = authenticate(&secret, username);
            destroy(&secret); free(username);
            if (status == PAM_SUCCESS) return 0;
            if (status == PAM_MAXTRIES) emit(AUTH_BLOCKED, 0);
            else if (status == PAM_SYSTEM_ERR || status == PAM_BUF_ERR || status == PAM_AUTHINFO_UNAVAIL || status == PAM_ABORT)
                emit(AUTH_UNAVAILABLE, 0);
            else emit(AUTH_FAILURE, 0);
            return 1;
        } else if (byte == 127 || byte == 8) {
            if (secret.length) {
                size_t start = secret.length - 1;
                while (start && (secret.data[start] & 0xc0) == 0x80) --start;
                explicit_bzero(secret.data + start, secret.length - start);
                secret.length = start;
            }
            emit(AUTH_COUNT, dot_count(&secret));
        } else if (byte == 21) {
            explicit_bzero(secret.data, secret.mapping_size / 3); secret.length = 0;
            emit(AUTH_COUNT, 0);
        } else if (byte >= 32 && secret.length < SP_PASSWORD_MAX) {
            secret.data[secret.length++] = byte;
            emit(AUTH_COUNT, dot_count(&secret));
        }
        explicit_bzero(&byte, sizeof(byte));
    }
}
