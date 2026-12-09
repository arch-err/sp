#define _GNU_SOURCE
#include "sp.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t locked_signal, child_running, exit_signal, redraw_signal;
static struct app *active_app;

static long long milliseconds(void) {
    struct timespec time;
    if (clock_gettime(CLOCK_MONOTONIC, &time)) return 0;
    return (long long)time.tv_sec * 1000 + time.tv_nsec / 1000000;
}

static void signal_handler(int number) {
    if (number == SIGWINCH || number == SIGCONT) redraw_signal = 1;
    else if (!locked_signal && !child_running) exit_signal = number;
}

static void install_signals(void) {
    const int signals[] = { SIGINT, SIGTERM, SIGQUIT, SIGHUP, SIGTSTP, SIGTTIN, SIGTTOU, SIGUSR1, SIGUSR2, SIGPIPE, SIGWINCH, SIGCONT };
    struct sigaction action = { .sa_handler = signal_handler };
    sigemptyset(&action.sa_mask);
    for (size_t i = 0; i < sizeof(signals) / sizeof(*signals); ++i) sigaction(signals[i], &action, NULL);
}

static int terminal_enter(struct app *app) {
    struct termios raw = app->original;
    cfmakeraw(&raw);
    if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw)) return -1;
    app->raw = true;
    fputs("\033[?1049h\033[?25l\033[?2004l\033[6 q\033]12;#e7e7e7\033\\", stdout);
    app->screen.image_uploaded = false;
    app->screen.clock_value[0] = 0;
    screen_size(&app->screen);
    return 0;
}

static void terminal_leave(struct app *app) {
    if (!app->raw) return;
    if (app->screen.graphics) graphics_delete();
    if (app->screen.dec_clock) {
        for (int row = 1; row <= app->screen.rows; ++row) { ui_position(row, 1); fputs("\033#5", stdout); }
    }
    fputs("\033[0m\033[?2026l\033[?25h\033[0 q\033]112\033\\\033[?1049l", stdout);
    fflush(stdout);
    (void)tcsetattr(STDIN_FILENO, TCSAFLUSH, &app->original);
    app->raw = false;
}

static void cleanup(void) {
    if (!active_app) return;
    if (active_app->worker > 0) {
        kill(active_app->worker, SIGKILL);
        while (waitpid(active_app->worker, NULL, 0) < 0 && errno == EINTR) {}
    }
    if (active_app->worker_fd >= 0) close(active_app->worker_fd);
    terminal_leave(active_app);
}

static int start_worker(struct app *app) {
    int channel[2];
    char parent_pid[32];
    snprintf(parent_pid, sizeof(parent_pid), "%ld", (long)getpid());
    if (pipe2(channel, O_CLOEXEC)) return -1;
    pid_t worker = fork();
    if (worker == 0) {
        // The helper alone reads passwords. The UI receives only fixed-size,
        // non-secret status records and never owns a password input buffer.
        if (channel[1] != 3 && dup2(channel[1], 3) < 0) _exit(3);
        if (fcntl(3, F_SETFD, 0) < 0) _exit(3);
        if (channel[0] != 3) close(channel[0]);
        if (channel[1] != 3) close(channel[1]);
        if (!freopen("/dev/null", "w", stdout) || !freopen("/dev/null", "w", stderr)) _exit(3);
        execl(app->helper, app->helper, parent_pid, (char *)NULL);
        _exit(3);
    }
    close(channel[1]);
    if (worker < 0) { close(channel[0]); return -1; }
    int flags = fcntl(channel[0], F_GETFL);
    if (flags < 0 || fcntl(channel[0], F_SETFL, flags | O_NONBLOCK) < 0) {
        kill(worker, SIGKILL); while (waitpid(worker, NULL, 0) < 0 && errno == EINTR) {}
        close(channel[0]); return -1;
    }
    app->worker = worker; app->worker_fd = channel[0]; app->worker_ready = false;
    app->busy = false; app->dots = 0;
    return 0;
}

static void auth_events(struct app *app) {
    struct auth_event event;
    while (read(app->worker_fd, &event, sizeof(event)) == sizeof(event)) {
        switch (event.type) {
        case AUTH_READY:
            app->worker_ready = true;
            if (app->failures == 0) app->message[0] = 0;
            break;
        case AUTH_COUNT:
            if (app->worker_ready && !app->busy) {
                app->dots = event.count <= SP_PASSWORD_MAX ? event.count : SP_PASSWORD_MAX;
                app->message[0] = 0;
            }
            break;
        case AUTH_BUSY:
            if (app->worker_ready) {
                app->busy = true; app->dots = 0; app->auth_started = milliseconds();
                snprintf(app->message, sizeof(app->message), "Authenticating…");
            }
            break;
        case AUTH_FAILURE:
            snprintf(app->message, sizeof(app->message), "Incorrect password. Try again.");
            break;
        case AUTH_UNAVAILABLE:
            app->blocked = true;
            snprintf(app->message, sizeof(app->message), "Authentication unavailable.");
            break;
        case AUTH_BLOCKED:
            app->blocked = true;
            snprintf(app->message, sizeof(app->message), "Authentication blocked by PAM.");
            break;
        default:
            app->blocked = true;
            snprintf(app->message, sizeof(app->message), "Authentication protocol error.");
        }
    }
}

static void finish_worker(struct app *app) {
    int status = 0;
    pid_t result = waitpid(app->worker, &status, WNOHANG);
    if (result != app->worker) return;
    // Drain the final status record before interpreting the exit status.
    auth_events(app);
    bool accepted = app->worker_ready && app->busy && !app->blocked && WIFEXITED(status) && WEXITSTATUS(status) == 0;
    close(app->worker_fd); app->worker_fd = -1; app->worker = 0;
    app->dots = 0; app->busy = false; app->worker_ready = false;
    // Discard password typeahead before a new attempt or the picker can read it.
    (void)tcflush(STDIN_FILENO, TCIFLUSH);
    if (accepted) {
        app->locked = false; locked_signal = 0; app->message[0] = 0;
        app->screen.clock_value[0] = 0;
    } else {
        if (!app->blocked && (!WIFEXITED(status) || WEXITSTATUS(status) != 1))
            snprintf(app->message, sizeof(app->message), "Authentication failed safely.");
        ++app->failures;
        unsigned int delay = app->failures < 5 ? 2 : app->failures < 10 ? 5 : 30;
        app->retry_at = milliseconds() + delay * 1000;
    }
}

static int command(char *const args[], bool quiet, int timeout) {
    pid_t pid = fork();
    if (pid == 0) {
        const int defaults[] = { SIGINT, SIGTERM, SIGQUIT, SIGHUP, SIGTSTP, SIGTTIN, SIGTTOU, SIGUSR1, SIGUSR2, SIGPIPE };
        for (size_t i = 0; i < sizeof(defaults) / sizeof(*defaults); ++i) signal(defaults[i], SIG_DFL);
        if (quiet) {
            if (!freopen("/dev/null", "w", stdout) || !freopen("/dev/null", "w", stderr)) _exit(126);
        } else if (setenv("SP_ACTIVE", "1", 1)) _exit(126);
        execvp(args[0], args); _exit(127);
    }
    if (pid < 0) return 126;
    int status = 0; long long deadline = milliseconds() + timeout;
    for (;;) {
        pid_t result = waitpid(pid, &status, timeout ? WNOHANG : 0);
        if (result == pid) break;
        if (result < 0 && errno == EINTR) continue;
        if (result < 0) return 126;
        if (timeout && milliseconds() >= deadline) {
            kill(pid, SIGKILL); while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
            return 124;
        }
        if (timeout) (void)poll(NULL, 0, 30);
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + (WIFSIGNALED(status) ? WTERMSIG(status) : 0);
}

static long vt_number(const char *value) {
    if (!value || *value < '0' || *value > '9') return 0;
    char *end = NULL;
    long vt = strtol(value, &end, 10);
    return *end == 0 && vt >= 2 && vt <= 63 ? vt : 0;
}

static bool request_desktop(const char *path) {
    int fd = open(path, O_WRONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return false;
    struct stat status;
    bool valid = fstat(fd, &status) == 0 && S_ISREG(status.st_mode) &&
        status.st_uid == getuid() && status.st_nlink == 1 && (status.st_mode & 0777) == 0600;
    const char request[] = "desktop\n";
    size_t sent = 0;
    if (valid && ftruncate(fd, 0) == 0) {
        while (sent < sizeof(request) - 1) {
            ssize_t count = write(fd, request + sent, sizeof(request) - 1 - sent);
            if (count < 0 && errno == EINTR) continue;
            if (count <= 0) break;
            sent += (size_t)count;
        }
        if (sent != sizeof(request) - 1 && ftruncate(fd, 0) < 0) {
            close(fd);
            return false;
        }
    }
    close(fd);
    return sent == sizeof(request) - 1;
}

static void launch(struct app *app) {
    if (app->locked) return;
    if (app->selected == 0) {
        const char *tty = ttyname(STDIN_FILENO);
        const char *console = getenv("GHOSTTY_KMS_CONSOLE");
        const char *handoff = getenv("GHOSTTY_KMS_HANDOFF_FILE");
        bool console_pty = tty && strncmp(tty, "/dev/pts/", 9) == 0 &&
            console && strcmp(console, "1") == 0 && handoff && *handoff;
        long vt = console_pty ? vt_number(getenv("XDG_VTNR")) :
            tty && strncmp(tty, "/dev/tty", 8) == 0 ? vt_number(tty + 8) : 0;
        if (!vt) {
            snprintf(app->message, sizeof(app->message), "Hyprland requires tty2 through tty63."); return;
        }
        char *check[] = { "uwsm", "check", "is-active", NULL };
        int active = command(check, true, 5000);
        if (active != 1) {
            snprintf(app->message, sizeof(app->message), "%s", active == 0 ? "Graphical session already running." : "Cannot check graphical session.");
            return;
        }
        if (console_pty) {
            // The console supervisor must release Ghostty's seat and DRM
            // ownership before the physical-VT login starts the compositor.
            if (request_desktop(handoff)) app->quit = true;
            else snprintf(app->message, sizeof(app->message), "Cannot hand off console to Hyprland.");
            return;
        }
    }
    terminal_leave(app); child_running = 1;
    char *shell[] = { app->shell, "-i", NULL };
    char *hyprland[] = { "uwsm", "start", "--", "hyprland.desktop", NULL };
    int status = command(app->selected == 0 ? hyprland : shell, false, 0);
    child_running = 0;
    if (terminal_enter(app)) { app->quit = true; return; }
    if (status) snprintf(app->message, sizeof(app->message), "Session exited with status %d.", status);
    else app->message[0] = 0;
}

static void picker_input(struct app *app) {
    static int escape = 0;
    unsigned char byte = 0;
    ssize_t count = read(STDIN_FILENO, &byte, 1);
    if (count != 1) { if (count == 0 || errno != EINTR) app->quit = true; return; }
    if (escape == 1) { escape = byte == '[' || byte == 'O' ? 2 : 0; return; }
    if (escape == 2) {
        if (byte == 'A' || byte == 'B') { app->selected = 1 - app->selected; app->message[0] = 0; }
        if (byte >= 0x40 && byte <= 0x7e) escape = 0;
    } else if (byte == 27) escape = 1;
    else if (byte == 'q' || byte == 'Q' || byte == 3 || byte == 4) app->quit = true;
    else if (byte == 'j' || byte == 'k' || byte == '\t') { app->selected = 1 - app->selected; app->message[0] = 0; }
    else if ((byte == '\r' || byte == '\n') && app->screen.cols >= 40 && app->screen.rows >= 24) launch(app);
}

int main(int argc, char **argv) {
    struct app app = { .worker_fd = -1 };
    const char *term = getenv("TERM"), *program = getenv("TERM_PROGRAM");
    app.screen.graphics = ((term && (!strcmp(term, "xterm-ghostty") || !strcmp(term, "xterm-kitty"))) ||
                           (program && !strcmp(program, "ghostty"))) && !getenv("TMUX") && !getenv("STY");
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--lock")) app.locked = true;
        else if (!strcmp(argv[i], "--dec-clock")) app.screen.dec_clock = true;
        else if (!strcmp(argv[i], "--no-images")) app.screen.graphics = false;
        else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
            puts("sp [--lock] [--dec-clock] [--no-images]\n\nChoose Hyprland or a shell. --lock requires PAM login before showing the picker.\nThis is a terminal authentication gate, not a desktop or VT session locker."); return 0;
        } else { fprintf(stderr, "sp: unknown option: %s\n", argv[i]); return 2; }
    }
    struct stat input, output;
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO) || fstat(STDIN_FILENO, &input) ||
        fstat(STDOUT_FILENO, &output) || input.st_rdev != output.st_rdev) {
        fputs("sp: input and output must use the same interactive terminal\n", stderr); return 1;
    }
    if (getuid() != geteuid() || getgid() != getegid()) { fputs("sp: do not run setuid or setgid\n", stderr); return 1; }
    struct passwd *user = getpwuid(getuid());
    if (!user || !user->pw_name || strlen(user->pw_name) >= sizeof(app.username) ||
        (user->pw_shell && strlen(user->pw_shell) >= sizeof(app.shell))) return 1;
    snprintf(app.username, sizeof(app.username), "%s", user->pw_name);
    snprintf(app.shell, sizeof(app.shell), "%s", user->pw_shell && *user->pw_shell ? user->pw_shell : "/bin/sh");
    ssize_t length = readlink("/proc/self/exe", app.helper, sizeof(app.helper) - 1);
    if (length <= 0 || length >= (ssize_t)sizeof(app.helper) - 1) return 1;
    app.helper[length] = 0;
    char *slash = strrchr(app.helper, '/');
    if (!slash || (size_t)(slash - app.helper) + sizeof("/sp-auth") > sizeof(app.helper)) return 1;
    strcpy(slash, "/sp-auth");
    if (app.locked && access(app.helper, X_OK)) { fputs("sp: missing adjacent sp-auth helper\n", stderr); return 1; }
    if (prctl(PR_SET_DUMPABLE, 0)) { fputs("sp: could not disable process dumping\n", stderr); return 1; }
    if (tcgetattr(STDIN_FILENO, &app.original)) return 1;
    locked_signal = app.locked; install_signals(); active_app = &app; atexit(cleanup);
    if (terminal_enter(&app)) return 1;
    long long next_render = 0;
    bool dirty = true;
    while (!app.quit && !exit_signal) {
        long long now = milliseconds();
        if (app.locked && !app.worker && !app.blocked && now >= app.retry_at) {
            (void)tcflush(STDIN_FILENO, TCIFLUSH);
            if (start_worker(&app)) {
                app.blocked = true; snprintf(app.message, sizeof(app.message), "Could not start authentication.");
            }
            dirty = true;
        }
        if (dirty || redraw_signal || now >= next_render) {
            if (redraw_signal) {
                app.screen.clock_value[0] = 0;
                app.screen.image_uploaded = false;
            }
            ui_render(&app); dirty = false; redraw_signal = 0; next_render = now + 1000;
        }
        if (ferror(stdout)) { app.quit = true; break; }
        struct pollfd channels[2] = {
            { STDIN_FILENO, app.locked ? 0 : POLLIN, 0 },
            { app.worker_fd, POLLIN, 0 }
        };
        int ready = poll(channels, 2, 100);
        if (ready < 0 && errno != EINTR) { app.quit = true; break; }
        if (channels[0].revents & (POLLHUP | POLLERR | POLLNVAL)) { app.quit = true; break; }
        if (!app.locked && (channels[0].revents & POLLIN)) { picker_input(&app); dirty = true; }
        if (app.locked && app.worker > 0) {
            if (channels[1].revents & (POLLIN | POLLHUP)) { auth_events(&app); dirty = true; }
            if (app.busy && milliseconds() - app.auth_started > 30000) kill(app.worker, SIGKILL);
            pid_t previous = app.worker;
            finish_worker(&app);
            if (previous != app.worker) dirty = true;
        }
    }
    int result = app.locked ? 1 : 0;
    cleanup(); active_app = NULL;
    return result;
}
