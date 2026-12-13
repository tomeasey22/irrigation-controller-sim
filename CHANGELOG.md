# Changelog

All notable changes are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[semantic versioning](https://semver.org/).

## [0.3.0] - 2026-12-13

Brings the model in line with how a commercial multi-wire controller of the
HM16 Pro class works, as described in its public manual. See docs/SPEC-0.3.md.

### Added
- 28 programs, each a grid of up to 16 rows (run in sequence) by 4 columns
  (run together), with a delay between rows and a program percent
- Start types: up to 6 automatic starts per program; every day, chosen
  weekdays, odd or even days of a 14-day count, or run-then-skip days; cycling
  starts between two times
- Parallel-program limit and a back-up queue for starts that must wait;
  skipped starts are logged
- Group percent (8 groups) alongside manual and program percent
- Two pumps with prime times and per-zone assignment; manual pump runs
- Suspend input (ignore, suspend or stop, with a LOW TANK message) and a start
  input (once per closure or continuous)
- Pulse flow meter (volumetric or rotor with K-factor), 10-second averaging,
  per-zone flow limits in L/s, test delay, low and high flow faults with
  optional advance to the next row, stop after N faults, daily and total volume
- Zone log (last 30 runs with litres) and fault log beside the event log
- Auto disable, manual advance, numbered options (OPT), and the commands ZONE,
  NEXT, PUMP, PPCT, GPCT, ADISABLE, VOLCLR, ZLOG, FLOG
- Front panel with MENU, START, STOP, number keys and AUTO DIS/SET ALL, and
  menus CLOCK, AUTO START, EDIT PROGRAMS (grid editor), ZONE INFO, PUMP CONFIG,
  LOG, OPTIONS, FLOW VOLUME and the percent screens
- Second recorded session; CI check that the browser simulator matches the
  C++ output on both sessions; tools/build_web.py

### Changed
- Settings layout version 2 (8.8 KB); stored version 1 settings are replaced
  by factory defaults on first boot
- Valves are now called zones, as in the manual; flow shown in L/s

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
