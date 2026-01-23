<p align="center">
  <h1 align="center">Session Picker</h1>
  <p align="center">A simple, configurable terminal session picker TUI</p>
</p>

<p align="center">
  <a href="https://github.com/arch-err/sp/releases"><img src="https://img.shields.io/github/v/release/arch-err/sp?style=flat-square" alt="Release"></a>
  <a href="https://github.com/arch-err/sp/actions"><img src="https://img.shields.io/github/actions/workflow/status/arch-err/sp/release.yaml?style=flat-square" alt="Build"></a>
  <a href="https://goreportcard.com/report/github.com/arch-err/sp"><img src="https://goreportcard.com/badge/github.com/arch-err/sp?style=flat-square" alt="Go Report Card"></a>
  <a href="https://github.com/arch-err/sp/blob/main/LICENSE"><img src="https://img.shields.io/github/license/arch-err/sp?style=flat-square" alt="License"></a>
</p>

---

**sp** is a minimal TUI for quickly selecting and launching shell sessions. Perfect for developers who work across multiple remote hosts daily and want a fast, keyboard-driven way to pick their session when opening a new terminal.

## Features

- Centered, minimal TUI with fuzzy search
- Configure multiple shells/sessions via YAML
- Set a default session (always appears first)
- Keyboard-driven navigation
- XDG Base Directory compliant config

## Installation

### Using Go

```bash
go install github.com/arch-err/sp@latest
```

### Manual Installation

```bash
git clone https://github.com/arch-err/sp.git
cd sp
go build -o sp .
mv sp ~/.local/bin/  # or anywhere in your PATH
```

### From Releases

Download the latest binary from the [releases page](https://github.com/arch-err/sp/releases).

## Usage

```bash
sp              # Launch the session picker
sp help         # Show help
sp config       # Open config in $EDITOR
sp config -v    # Validate config
sp version      # Show version
```

### Controls

| Key | Action |
|-----|--------|
| `Up/Down` | Navigate |
| `Enter` | Select session |
| `Esc` | Clear search |
| `Type` | Fuzzy search |
| `Ctrl+C` | Quit |

## Configuration

Config is stored at `$XDG_CONFIG_HOME/session-picker/config.yaml` (defaults to `~/.config/session-picker/config.yaml`).

Run `sp config` to create and edit your config file.

### Example Config

```yaml
shells:
  - name: "Local"
    command: "exec $SHELL"
    default: true
  - name: "Desktop"
    command: "ssh user@desktop"
  - name: "Work"
    command: "ssh me@work.example.com"
  - name: "Production"
    command: "ssh admin@prod.example.com"
```

### Config Options

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `name` | string | Yes | Display name for the session |
| `command` | string | Yes | Command to execute when selected |
| `default` | bool | No | If true, this session appears first (only one allowed) |

## Terminal Startup

To use `sp` as your terminal's startup command, set it as your shell's initial command or in your terminal emulator's config:

**Alacritty:**
```yaml
shell:
  program: /path/to/sp
```

**Kitty:**
```conf
shell /path/to/sp
```

**WezTerm:**
```lua
config.default_prog = { '/path/to/sp' }
```

## License

MIT
