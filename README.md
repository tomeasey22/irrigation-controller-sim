# Irrigation controller simulator

[![CI](https://github.com/tomeasey22/irrigation-controller-sim/actions/workflows/ci.yml/badge.svg)](https://github.com/tomeasey22/irrigation-controller-sim/actions/workflows/ci.yml)

Firmware for a 16-zone multi-wire irrigation controller, written in C++ the way
it would be written for a microcontroller, with a PC simulator, unit tests and a
browser front end that runs the same logic.

**[Try the simulator in your browser](https://tomeasey22.github.io/irrigation-controller-sim/web/)**:
a front panel with a graphical display, MENU, START, STOP, number and arrow
keys; field wiring with rain, suspend and start inputs, wind and flow; a remote
web dashboard; and a serial console.

It also runs on a real **ESP32** desk kit, about £52 of parts: see
[docs/HARDWARE.md](docs/HARDWARE.md), or try that board in the
[Wokwi simulation](wokwi/README.md) first.

> This is independent study code, written from publicly available information
> about commercial irrigation controllers. It is not affiliated with, and does
> not contain code from, any manufacturer.

## What it does

- **28 programs**, each a grid of up to 16 rows run one after another, with up
  to 4 zones per row running together and an optional delay between rows
- **Start types**: up to 6 start times a day; every day, chosen weekdays, odd or
  even days of a 14-day count, or run-then-skip days; cycling starts every N
  minutes between two times; a start input; and an **auto disable** key
- **Run-time adjustment**: manual, program and group percentages, 0 to 250 %
- **Two pumps** that prime before their zones open, assigned per zone
- **Holds** for rain, wind and the suspend input (for example a low tank),
  resuming with the time that was left
- **Parallel-program limit** with a back-up queue; skipped starts are logged
- **Flow meter** (pulse or rotor): per-zone limits in L/s, low and high flow
  faults, optional advance to the next row, stop after N faults, leak alarm,
  daily and total volume
- **Logs**: events, the last 30 zone runs with litres, and faults
- **Settings** in non-volatile memory with a version and CRC check, falling back
  to factory defaults if corrupt; **watchdog** kicked every loop
- **Text commands with JSON replies** over a serial or network port

## Quick start

Needs CMake 3.16+ and a C++11 compiler.

```sh
make test     # build, then run the unit tests and both recorded sessions
make run      # play the scripted demo session
make asan     # build and test with AddressSanitizer and UBSan
```

Or drive the simulator by hand:

```sh
build/mwc_sim my-settings.nv
TIME 1 05:59
ADV 61
STATUS
{"time":"Mon 06:00:01",...,"pumps":"10",...,"zones":"pp00000000000000","progs":"RIIIII"}
ADV 10
ZONE 1
PROG 2
```

Passing a file name keeps the simulated EEPROM between runs, so settings survive
a "power cycle". See [docs/PROTOCOL.md](docs/PROTOCOL.md) for every command and option.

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
machine, pump priming and the once-a-second tick are in
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md); the reasoning behind the main
choices, including how unclear points in the reference manual were interpreted,
is in [docs/DECISIONS.md](docs/DECISIONS.md).

```
firmware/src/   controller logic (the part that runs on the microcontroller)
firmware/sim/   simulated board and desktop main loop
esp32/          ESP32 board code (HAL, DS1302 clock, OLED panel) and PlatformIO build
wokwi/          the ESP32 desk kit as a Wokwi simulation, with PCA9685 and flow meter chips
tests/          unit tests, ESP32 host tests, recorded sessions, browser equivalence check
web/            browser simulator (src/page.html, built into index.html)
tools/          build_web.py and build_wokwi.py: generate web/index.html and wokwi/
docs/           architecture, hardware, protocol, design decisions, version 0.3 spec
```

## Quality checks

Every push runs on GitHub Actions:

- Build with **GCC** and **Clang**, warnings treated as errors
- **67 unit tests** covering every start type, the program grid and zone delay,
  manual advance, the parallel limit and back-up queue, all three percentages,
  pump priming, holds, the suspend and start inputs, flow faults and leaks,
  volumes, settings storage and corruption, options, the protocol and buffer
  safety
- **Two recorded serial sessions** that must reproduce byte for byte
- **13 ESP32 host tests**: the board code run against stand-in Arduino
  libraries and a bit-level DS1302 model (PCA9685 writes, inputs, flow
  counting, flash storage, the clock protocol, and boot to run to stop)
- The **ESP32 firmware compiles** with PlatformIO, and the **Wokwi project**
  matches the sources
- **AddressSanitizer and UBSan**, **cppcheck** and a **clang-format** check
- The **browser simulator** is replayed against both recordings in headless
  Chromium and must match the C++ output exactly

## Moving it onto real hardware

`esp32/` shows how: `EspHal` implements `Hal` for an ESP32 (a PCA9685 for the zone
outputs, GPIO for the pumps, an interrupt counting flow pulses, a settings file in
flash and the loop watchdog), and `main.cpp` calls `Controller::update()` from the
loop and feeds serial lines to `Comms::handleLine()`. The controller core in
`firmware/src` is compiled unchanged. On a product the zone outputs would drive
triacs or relays for 24 V AC valves; the controller uses about 10 KB of RAM.

## Licence

[MIT](LICENSE)
