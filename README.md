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

<p align="center">
  <img src="https://img.shields.io/badge/Go-00ADD8?style=flat-square&logo=go&logoColor=white" alt="Go">
  <img src="https://img.shields.io/badge/Bubble%20Tea-FF69B4?style=flat-square" alt="Bubble Tea">
  <img src="https://img.shields.io/badge/Lip%20Gloss-FF6F91?style=flat-square" alt="Lip Gloss">
  <img src="https://img.shields.io/badge/Built%20with-Claude%20Code-cc785c?style=flat-square" alt="Built with Claude Code">
</p>

---

**sp** is a minimal TUI for quickly selecting and launching shell sessions. Perfect for developers who work across multiple remote hosts daily and want a fast, keyboard-driven way to pick their session when opening a new terminal.

> **Why not just bash + fzf?**
>
> Look, this whole thing could've been a 5-line bash script with fzf. But I spent 40 minutes digging through fzf flags trying to get the exact look I wanted (centered, minimal, right colors, no chrome). Then I said "screw it" and vibe-coded this entire project from an empty directory in about 10 minutes with Claude Code. Sometimes the "proper" tool isn't the fastest path.

## Features

- Centered, minimal TUI with fuzzy search
- Configure multiple shells/sessions via YAML
- Set a default session (always appears first)
- Keyboard-driven navigation
- Hidden search box by default (just start typing) - optionally visible via config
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
| `Type` | Fuzzy search (works even when search box is hidden) |
| `Ctrl+C` | Quit |

## Configuration

Config is stored at `$XDG_CONFIG_HOME/session-picker/config.yaml` (defaults to `~/.config/session-picker/config.yaml`).

Run `sp config` to create and edit your config file.

### Example Config

```yaml
# Show the search input box (fuzzy search works regardless)
show_search: false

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

#### Global Options

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `show_search` | bool | `false` | Show the search input box. Fuzzy search works regardless - just start typing. When hidden, the UI is cleaner and more minimal. |

#### Shell Options

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `name` | string | Yes | Display name for the session |
| `command` | string | Yes | Command to execute when selected |
| `default` | bool | No | If true, this session appears first (only one allowed) |

## Terminal Startup

To use `sp` as your terminal's startup command, set it as your shell's initial command or in your terminal emulator's config:

**Ghostty:**
```
command = /path/to/sp
```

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
