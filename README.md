<p align="center">
  <img src="docs/images/banner.svg" alt="sp — Session Picker" width="900">
</p>
<p align="center">
  A quiet terminal home for your next session.
</p>
<p align="center">
  <a href="flake.nix"><img src="https://img.shields.io/badge/Nix-flake-333333?style=flat-square&amp;logo=nixos&amp;logoColor=white" alt="Nix flake"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-333333?style=flat-square" alt="MIT license"></a>
  <a href="https://git.3rr.dev/arch-err/sp"><img src="https://img.shields.io/badge/source-Forgejo-333333?style=flat-square&amp;logo=forgejo&amp;logoColor=white" alt="Forgejo source"></a>
</p>

**sp** launches Hyprland or an interactive shell. Add `--lock` to require PAM authentication before the picker appears.

| Pick a session | Authenticate first |
| :---: | :---: |
| [![Session picker in Ghostty](docs/images/picker.png)](docs/images/picker.png) | [![Password gate in Ghostty](docs/images/lock.png)](docs/images/lock.png) |

A large clock, circular avatar, and a small network/battery footer. Real screenshots from Ghostty.

## Run

```sh
sp          # choose a session
sp --lock   # authenticate, then choose
```

`↑` / `↓` or `j` / `k` select · `Enter` launches · `q` / `Ctrl+C` exits the unlocked picker. Exiting a session returns to the menu. Hyprland requires tty2–tty63 and no existing graphical session for the user. Ghostty KMS consoles hand off to their physical VT through the console supervisor.

Ghostty or Kitty render the images; a Nerd Font supplies the status icons. Use `--no-images` for the text fallback or `--dec-clock` for DEC double-height rows on supporting terminals. Minimum size: 40 × 24 cells.

**`--lock` gates this terminal, not the desktop.** Closing the terminal or switching away remains possible. Passwords briefly exist in RAM; see [security details](SECURITY.md).

## Install with NixOS

Add the input:

```nix
inputs.sp = {
  url = "git+https://git.3rr.dev/arch-err/sp?ref=main";
  inputs.nixpkgs.follows = "nixpkgs";
};
```

Include `sp` in your outputs arguments and add these entries to `nixosSystem.modules`:

```nix
sp.nixosModules.default
{ programs.sp.enable = true; }
```

This installs the package and its PAM policy. Terminal startup, autologin, and TTY configuration stay under your control. Packages and apps are available for `x86_64-linux` and `aarch64-linux`.

<details>
<summary>Home Manager without the NixOS module</summary>

Add `inputs.sp.packages.${pkgs.stdenv.hostPlatform.system}.sp` to `home.packages`. Authentication uses the host's existing `sp` or `login` PAM policy.

</details>

## Develop

```sh
nix develop -c just run
nix develop -c just test   # isolated PAM integration tests
nix flake check           # build + run the same suite in the Nix sandbox
nix build                 # result/bin/sp and sp-auth
```

Tests use synthetic credentials and a separate PAM helper; they never use your password or change your PAM configuration.

[Forgejo](https://git.3rr.dev/arch-err/sp) is the source of truth · [GitHub](https://github.com/arch-err/sp) is a public mirror.
