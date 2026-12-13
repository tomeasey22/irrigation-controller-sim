# Irrigation controller simulator

[![CI](https://github.com/tomeasey22/irrigation-controller-sim/actions/workflows/ci.yml/badge.svg)](https://github.com/tomeasey22/irrigation-controller-sim/actions/workflows/ci.yml)

Firmware for a 16-valve multi-wire irrigation controller, written in C++ the
way it would be written for a microcontroller, with a PC simulator, unit tests
and a browser front end.

**[Try the simulator in your browser](https://tomeasey22.github.io/irrigation-controller-sim/web/)**:
a hardware-style front panel with a graphical display and keypad, field wiring
with rain, wind and burst-pipe inputs, a remote web dashboard and a serial
console.

> This is independent study code, written from publicly available information
> about commercial irrigation controllers. It is not affiliated with, and does
> not contain code from, any manufacturer.

## What it does

- Runs up to **6 programs**, each with up to 4 start times, a day-of-week
  pattern and up to 16 valves in any order
- Limits how many valves run at once, **per program and system-wide** (6), and
  queues programs that have to wait
- Scales every run time with a **water budget** (0 to 250 %)
- **Holds** programs when it rains or the wind is too strong, then resumes them
  with the time they had left
- Watches the **flow meter**: stops everything on a burst pipe and raises an
  alarm on a leak
- Drives the **pump** and **master valve** outputs automatically
- Stores settings in **non-volatile memory** with a version and CRC check, and
  falls back to factory defaults if they are corrupt
- Kicks a **watchdog** every loop
- Accepts **text commands** with **JSON replies** over a serial or network port

## Quick start

Needs CMake 3.16+ and a C++11 compiler.

```sh
make test     # build, then run the unit tests and the end-to-end session test
make run      # play the scripted demo session
make asan     # build and test with AddressSanitizer and UBSan
```

Or drive the simulator by hand:

```sh
build/mwc_sim my-settings.nv
TIME 1 05:59
ADV 61
STATUS
{"time":"Mon 06:00:01","budget":100,...,"valves":"1100000000000000","progs":"RIIIII"}
RAIN 1
START 2
ADV 5
STATUS
```

Passing a file name keeps the simulated EEPROM between runs, so settings such
as `BUDGET 80` survive a "power cycle". See [docs/PROTOCOL.md](docs/PROTOCOL.md)
for every command.

## How it is built

```mermaid
flowchart LR
    web[Web app / PC] -->|text lines| comms[Comms]
    keypad[Keypad] --> ctl
    comms --> ctl[Controller]
    ctl --> hal[Hal interface]
    hal -.-> board[Real board]
    hal -.-> sim[SimHal: simulator and tests]
```

The scheduler never touches hardware directly. It talks to a hardware
abstraction layer (`Hal`), so the same code runs on the board, in the PC
simulator and in the tests. Diagrams of the entities, classes, program state
machine and message flow are in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md),
and the reasoning behind the main choices is in [docs/DECISIONS.md](docs/DECISIONS.md).

```
firmware/src/   controller logic (the part that runs on the microcontroller)
firmware/sim/   simulated board and desktop main loop
tests/          unit tests and a recorded end-to-end session
web/            browser simulator (JavaScript port of the controller)
docs/           architecture, protocol and design decisions
```

## Quality checks

Every push runs on GitHub Actions:

- Build with **GCC** and **Clang**, warnings treated as errors
- **45 unit tests** covering scheduling, day masks, parallel limits, the water
  budget, weather holds, flow alarms, the remote stop, settings storage and
  corruption, the protocol and buffer safety
- An **end-to-end session test** comparing simulator output with a recording
- **AddressSanitizer and UBSan** to catch memory and undefined-behaviour errors
- **cppcheck** static analysis and a **clang-format** check

## Moving it onto real hardware

Implement `Hal` for the target board (GPIO or shift registers for the valve
outputs, a timer for `millis()`, pulse counters for the flow meter and
anemometer, EEPROM or a flash page, and the watchdog), then call
`Controller::update()` from the main loop and feed received lines to
`Comms::handleLine()`. Nothing in `firmware/src` needs to change.

## Licence

[MIT](LICENSE)
