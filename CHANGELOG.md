# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.0.0] - 2025-01-23

### Added

- Initial release
- Centered TUI session picker with fuzzy search
- YAML-based configuration
- Default session support (appears first in list)
- XDG Base Directory compliant config location (`$XDG_CONFIG_HOME/session-picker/config.yaml`)
- CLI commands: `help`, `version`, `config`, `config -v`
- Config validation
- Keyboard navigation (Up/Down, Enter, Esc, type to search)
- Error feedback when trying to exit without selecting

[1.0.0]: https://github.com/arch-err/sp/releases/tag/v1.0.0
