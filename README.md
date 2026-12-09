# Session Picker

[![Nix flake](https://img.shields.io/badge/Nix-flake-5277c3?logo=nixos&logoColor=white)](flake.nix)
[![MIT](https://img.shields.io/badge/license-MIT-neutral)](LICENSE)

**sp** is a small Linux terminal picker for Hyprland or an interactive shell, with an optional PAM password gate.

![Session Picker running in Ghostty](docs/images/picker.png)

<details>
<summary>Password gate</summary>

![Session Picker password view in Ghostty](docs/images/lock.png)

</details>

## NixOS

Add the input to your flake:

```nix
inputs.sp = {
  url = "git+https://git.3rr.dev/arch-err/sp?ref=redesign";
  inputs.nixpkgs.follows = "nixpkgs";
};
```

Include `sp` in your outputs arguments and add these entries to `nixosSystem.modules`:

```nix
sp.nixosModules.default
{ programs.sp.enable = true; }
```

The module installs `sp` and its PAM policy. It does not change your terminal startup command, autologin, or TTY configuration. The rewrite currently lives on `redesign`.

For Home Manager without the module, add `inputs.sp.packages.${pkgs.stdenv.hostPlatform.system}.sp` to `home.packages`; authentication then uses the host's `sp` or `login` PAM policy. Packages are exposed for `x86_64-linux` and `aarch64-linux`.

## Use

```sh
sp          # choose a session
sp --lock   # authenticate before the picker appears
```

Arrow keys or j/k select; Enter launches; q or Ctrl+C exits the unlocked picker. Exiting a session returns to the menu. Hyprland requires tty2–tty63 and no existing graphical session for the user.

Ghostty or Kitty provide the circular profile image and large clock. A Nerd Font supplies the status icons. `--no-images` selects the text fallback; `--dec-clock` uses DEC double-height rows on supporting terminals. Minimum size: 40 columns × 24 rows.

`--lock` is a terminal authentication gate, **not a desktop lock screen**. Closing the terminal or switching away remains possible. Passwords briefly exist in RAM; see [security details](SECURITY.md).

## Develop

```sh
nix develop -c just run
nix develop -c just test
nix build                  # result/bin/sp and its authentication helper
```

[Forgejo source](https://git.3rr.dev/arch-err/sp) · [GitHub mirror](https://github.com/arch-err/sp)
