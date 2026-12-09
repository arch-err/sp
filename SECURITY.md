# Authentication boundary

`sp --lock` withholds the session picker until PAM authentication and account checks succeed for the calling UID. It does not lock a compositor, inhibit VT switching, or prevent closing Ghostty. It is an unprivileged convenience gate, not a boundary against code already running as the same user or root. Do not install either executable setuid/setgid.

No application can promise that a typed password never exists unencrypted in memory. The terminal emulator, kernel input queue, PAM, and its modules must handle plaintext, and hibernation or a compromised OS can defeat process memory protections. Encrypting an application buffer would not remove these exposures.

## Password handling

A separate native `sp-auth` process reads password bytes directly from the terminal. The UI never reads them. Its pipe carries only dot counts and status records; credentials are never sent through IPC, environment variables, command arguments, configuration files, or application logs.

Before reading input, the worker requires `mlockall(MCL_CURRENT | MCL_FUTURE)`, disables core dumps and process dumping, reserves stack pages, and allocates a guarded, non-dumpable input page. Failure to establish these protections denies access. Password input is bounded to 512 bytes and cleared on deletion, Ctrl+U, and before cleanup with `explicit_bzero`.

PAM owns copies made by its conversation interface. They remain in the short-lived worker, whose whole address space is locked; the worker exits after every attempt. External PAM helpers and the terminal/OS have their own memory lifecycles, which this application cannot guarantee. No custom password hash, encryption scheme, or credential store is used.

The parent requires a ready worker, a submitted attempt, a successful exit, and no error status before enabling the picker. Worker crashes, missing helpers, PAM errors, expired accounts, changed identities, and memory-lock failure do not unlock it. Queued input is discarded between attempts and before displaying the picker. Retries have a delay, PAM_MAXTRIES stops retries, and authentication has a 30-second limit.

Ordinary termination and suspend signals are ignored while gated. SIGKILL and SIGSTOP cannot be caught. A disappearing terminal exits with an error without displaying the picker. The worker receives a parent-death signal so it cannot retain password memory after the UI dies.

## PAM configuration and testing

The system-owned `sp` policy takes precedence over `login`. The NixOS module (`programs.sp.enable`) installs the host's default PAM policy for `sp`; package-only installation does not create one. Choose a policy appropriate to the host. The implementation supports one hidden password prompt and refuses unexpected additional prompts; it does not implement multi-step OTP conversations or password changes. Authentication uses PAM_DISALLOW_NULL_AUTHTOK and also checks the PAM account and resulting identity.

The helper requires enough locked-memory allowance for its PAM stack. A low RLIMIT_MEMLOCK or a large PAM module stack can deny authentication. Configure the launching service's LimitMEMLOCK or the user's limits declaratively if necessary; the application does not weaken protections or raise limits itself.

Tests build a separate helper and isolated PAM module under `build/test`, using synthetic credentials. The shipped helper has no test-policy environment variable or command-line bypass. Tests do not use or change the real user's password or PAM policy. This is not a security audit or a guarantee of vulnerability-free code.
