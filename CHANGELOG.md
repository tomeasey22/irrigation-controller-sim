# Changelog

All notable changes are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[semantic versioning](https://semver.org/).

## [0.2.0] - 2026-12-13

### Added
- Settings stored in non-volatile memory with magic number, layout version and
  CRC-16, falling back to factory defaults when missing or corrupt
- Factory settings moved to `site_defaults.cpp`, separate from the scheduler
- Watchdog kick on every main-loop pass
- `ENABLE` and `FACTORY` commands
- Simulator option to keep its EEPROM in a file between runs; `RSTOP` input
- Over-long input lines are rejected instead of being split into two commands
- 45 unit tests, an end-to-end session test, CMake build, GitHub Actions CI
  (GCC, Clang, sanitizers, cppcheck, clang-format)
- Architecture, protocol and design-decision documents with diagrams

### Changed
- Settings and live run state are now separate structs (`Settings`,
  `ValveState`, `ProgramRun`). Behaviour is unchanged: the recorded session
  output is identical before and after.

## [0.1.0] - 2026-12-13

### Added
- First version: scheduler, program state machine, weather holds, flow
  protection, text protocol, desktop simulator and browser simulator
