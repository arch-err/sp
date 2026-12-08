# Session Picker

[![License: MIT](https://img.shields.io/badge/license-MIT-neutral)](LICENSE)

**sp** launches Hyprland, an interactive shell, or a configured command from a small terminal menu. Exiting a session returns to the picker. [Forgejo](https://git.3rr.dev/arch-err/sp) is the source; [GitHub](https://github.com/arch-err/sp) is its push mirror.

```sh
go build -o sp .
./sp --config config.example.yaml
./sp --config config.example.yaml --preview  # select without launching
```

Run the binary inside Ghostty for development. This does not install a TTY login hook. Hyprland itself can only launch from a local Linux virtual console other than tty1, with no graphical session already active for the user. It starts through UWSM.

Configuration lives at `$XDG_CONFIG_HOME/session-picker/config.yaml` (normally `~/.config/session-picker/config.yaml`). Existing files are preserved. `--config FILE` chooses a separate file.

```yaml
show_search: false
shells:
  - name: Hyprland
    kind: hyprland
    image: ~/Pictures/desktop.png
  - name: Shell
    kind: shell
    default: true
  - name: Server
    command: ssh user@server
```

Use `kind: shell`, `kind: hyprland`, or a shell `command`. One entry may be the default. Arrow keys navigate; typing filters; Escape clears the filter; Enter launches; Ctrl+C exits. `sp config` edits the config and `sp config -v` validates it.

An optional `image` shows above the menu for the selected session in Ghostty and Kitty, using the Kitty graphics protocol and Unicode placeholders. PNG, JPEG, and the first GIF frame are supported. Relative paths resolve beside the config. The menu needs at least 40 columns and 14 rows. Images hide when space is limited, and are skipped in unsupported terminals and multiplexers. Image files must be under 16 MiB and 16 million pixels. The binary does not link libghostty; Ghostty handles rendering.

Requires Go 1.25.5+ to build. Existing [Taskfile](Taskfile.yaml) commands build, run, format, test, and install the binary. Session selection provides no authentication or screen locking.
