# Session Picker

A small terminal picker for Hyprland or an interactive shell, with an optional PAM password gate.

```sh
nix develop -c just build
./build/sp          # picker
./build/sp --lock   # authenticate before the picker is drawn or enabled
nix develop -c just test
```

Keep `sp` and `sp-auth` together. `nix build` produces both in `result/bin`. Without Nix, the build needs a C17 compiler, Just, Python 3, pkg-config, Linux-PAM, libpng, FreeType, and Fontconfig.

Arrows or j/k select; Enter launches; q or Ctrl+C exits the unlocked picker. Exiting a session returns to it. Compact CPU and RAM sparklines update once a second in the picker; CPU is system-wide utilisation, and RAM usage excludes memory the kernel considers available. Hyprland uses UWSM, requires tty2–tty63, and refuses an existing graphical session.

Ghostty/Kitty render the circular profile image and large clock. `--no-images` provides a text fallback; `--dec-clock` uses DEC double-height rows on supporting terminals. The UI needs 40 columns and 24 rows. The bottom-right corner shows a network icon, then the battery icon and percentage, refreshed every three seconds. A broken-link icon indicates disconnection. Network status describes local connectivity, without Internet probes.

`--lock` authenticates the current UID using `/etc/pam.d/sp` when present, otherwise the system `login` PAM service. The displayed profile name is `arch-err`. No PAM configuration, autologin, or TTY settings are installed.

This is a **terminal authentication gate**, not a desktop or VT session locker. Closing the terminal, switching away, SIGKILL, and SIGSTOP remain possible. Passwords must briefly exist in plaintext RAM; [SECURITY.md](SECURITY.md) describes the protections and limits.
