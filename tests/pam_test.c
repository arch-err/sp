#define _GNU_SOURCE
#include <security/pam_modules.h>
#include <security/pam_appl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>

// This module is compiled only into build/test; the shipped helper has no test
// configuration switch and uses the system-owned PAM service.
PAM_EXTERN int pam_sm_authenticate(pam_handle_t *handle, int flags, int argc, const char **argv) {
    (void)flags;
    const void *value = NULL;
    if (pam_get_item(handle, PAM_CONV, &value) != PAM_SUCCESS) return PAM_SYSTEM_ERR;
    const struct pam_conv *conv = value;
    struct pam_message prompt = { PAM_PROMPT_ECHO_OFF, "Password:" };
    const struct pam_message *message = &prompt;
    struct pam_response *response = NULL;
    if (conv->conv(1, &message, &response, conv->appdata_ptr) != PAM_SUCCESS) return PAM_CONV_ERR;
    int accepted = response && response->resp && strcmp(response->resp, "sp-synthetic-pass-9") == 0;
    if (response) {
        if (response->resp) { explicit_bzero(response->resp, strlen(response->resp)); free(response->resp); }
        free(response);
    }
    if (argc && !strcmp(argv[0], "crash")) raise(SIGSEGV);
    if (argc && !strcmp(argv[0], "maxtries")) return PAM_MAXTRIES;
    if (argc && !strcmp(argv[0], "wrong-user")) {
        if (pam_set_item(handle, PAM_USER, "not-the-current-user") != PAM_SUCCESS) return PAM_SYSTEM_ERR;
    }
    return accepted ? PAM_SUCCESS : PAM_AUTH_ERR;
}
PAM_EXTERN int pam_sm_setcred(pam_handle_t *handle, int flags, int argc, const char **argv) {
    (void)handle; (void)flags; (void)argc; (void)argv; return PAM_SUCCESS;
}
PAM_EXTERN int pam_sm_acct_mgmt(pam_handle_t *handle, int flags, int argc, const char **argv) {
    (void)handle; (void)flags;
    return argc && !strcmp(argv[0], "deny-account") ? PAM_ACCT_EXPIRED : PAM_SUCCESS;
}
