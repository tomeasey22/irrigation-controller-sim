# Design decisions

Short records of the main choices, why they were made and what they cost.

## 1. No heap allocation

**Decision:** every array is sized at compile time in `config.h`.
**Why:** a controller runs for months. Heap fragmentation can make an
allocation fail long after deployment, and fixed sizes make memory use visible
at build time.
**Cost:** limits such as 16 valves and 6 programs need a rebuild to change.

## 2. A hardware abstraction layer

**Decision:** the controller talks only to the `Hal` interface.
**Why:** the same logic runs on the board, in the PC simulator and in unit
tests, so most bugs can be found without hardware.
**Cost:** one virtual call per hardware access, which is negligible at a
once-a-second tick.

## 3. Settings kept apart from run state

**Decision:** `Settings` (what the grower configured) and `ValveState` /
`ProgramRun` (what is happening now) are separate structs.
**Why:** only settings need saving. Writing fast-changing run state to flash
would wear it out, and restarting a half-finished program after a power cut is
a safety decision that should be made deliberately, not by accident.
**Cost:** after a power cut, programs that were running do not resume; they
start again at their next start time.

## 4. CRC-checked settings with factory fallback

**Decision:** the settings block carries a magic number, a layout version and
a CRC-16. If any check fails at power-up, factory defaults are loaded and saved.
**Why:** a write interrupted by a power cut, or a worn memory cell, must never
leave a controller with garbage programs that open the wrong valves.
**Cost:** a corrupt block loses the grower's settings. A production version
would keep two copies (A/B) and fall back to the older good one first.

## 5. A once-a-second tick driven by elapsed time

**Decision:** `update()` runs one `tickSecond()` for each whole second since the
last tick, using unsigned subtraction.
**Why:** a slow main loop never loses time, a fast one never double-counts, and
the 32-bit millisecond counter can wrap (every 49.7 days) without errors.
**Cost:** one-second resolution, which is ample for irrigation.

## 6. Holds keep the remaining run time

**Decision:** when rain or wind holds a program, its valves close but keep
their remaining seconds, and reopen with that time when the hold clears.
**Why:** a short shower should delay watering, not cut it short.
**Alternative:** some controllers cancel the run instead; that would be a
per-program option in a fuller version.

## 7. Flow protection that stops everything

**Decision:** flow above 150 % of expected for 20 s stops all valves and raises
an alarm; flow above 5 L/min with every valve shut for 60 s raises a leak alarm.
**Why:** a burst pipe wastes water and can wash out beds quickly. The delays
stop pressure surges at valve changes from causing false alarms.
**Cost:** thresholds are fixed here; a fuller version would make them settings.

## 8. One text protocol for every remote client

**Decision:** one command per line, one JSON line back, in `comms.cpp`.
**Why:** easy to test by hand over a serial terminal, easy to parse in a web
app, and each action has one implementation in `Controller`.
**Cost:** text is larger than a binary protocol; fine at these message rates.

## 9. Tests without a framework

**Decision:** a 60-line test harness instead of a library such as GoogleTest.
**Why:** it builds with any C++11 compiler, including cross-compilers, and
needs nothing downloaded.
**Cost:** fewer features (no fixtures beyond plain structs, no mocking library).
