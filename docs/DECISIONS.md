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

**Decision:** `Settings` (what the grower configured) and `ZoneState`,
`ProgramRun`, `PumpState` and `FlowState` (what is happening now) are separate structs.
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

## 7. Flow faults count up to a stop

**Decision:** each zone has a lower and upper flow limit. A reading outside the
open zones' combined band is a fault; after a set number of faults (option 32,
3 by default) everything stops and the alarm is raised. With every zone shut,
flow above the leak threshold for 60 s raises a leak alarm.
**Why:** one odd reading should not stop a nursery's watering, but a burst main
must not run for long. Counting faults is how commercial controllers handle it.
**Cost:** see decision 12 for how long detection takes.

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

## 10. Programs as a grid of rows and columns

**Decision:** a program is up to 16 rows run one after another, each of up to 4
cells run side by side, as on commercial multi-wire controllers.
**Why:** growers think in "these zones together, then those", and a grid shows
it directly. Earlier versions used a list with a "run N at once" setting, which
could not express uneven groupings.
**Cost:** a 16 x 4 grid per program makes a program 300 bytes, most of the 8.8 KB
settings block.

## 11. Pumps prime before their zones open

**Decision:** a zone waits (`pending`) until every pump assigned to it is running
and has finished its prime time. Pumps stop when no assigned zone is open or
waiting. Moving to the next row requests that row immediately, so a shared pump
keeps running instead of priming again.
**Why:** opening valves before the pump has pressure gives poor coverage at the
start of a run; stopping and restarting a pump between rows wears it.

## 12. Flow averaged over 10 seconds, tested after a settle time

**Decision:** flow is the pulse count over the last 10 s; it is tested only after
the meter test delay following any zone change, and must be out of range for
5 s to count as a fault.
**Why:** volumetric meters give a pulse every few seconds at low flow, and
pressure surges at valve changes would otherwise cause false faults.
**Cost:** a burst pipe takes about 20 s to register a fault and, with the factory
setting of three faults, about a minute to stop everything.

## 13. Interpretations where the public manual is unclear

The public manual for a controller of this class leaves some points open or
contradicts itself. These choices are documented so they can be checked:

- Option 20 = 0 is treated as one program at a time.
- A program held by rain, wind or the suspend input keeps its parallel-program
  slot, so a held program can delay a queued one.
- Manual zone starts ignore rain and the suspend input; the suspend input
  holds programs only.
- Setting the clock does not clear the daily volume; only passing midnight does.
- Option 32 = 0 means "never stop on flow faults" rather than "flow test off"
  (option 29 turns the test off).
- Rain gauge, weather station, moisture sensors and two-wire decoders are out of
  scope for this model.

## 14. The ESP32 kit gets its own factory defaults, behind a build flag

The desk kit has one small flow sensor that is usually dry. With the site
defaults, every program would log low-flow faults and stop after three. Rather
than change the defaults the tests and recordings rely on, `MWC_KIT_DEFAULTS`
(set only in the ESP32 and Wokwi builds) switches the flow test off, sets the
YF-S201's K-factor and gives every zone tap-sized limits. A factory reset on the
kit returns to these kit defaults, not the site ones.

## 15. Flow is converted from pulses exactly

`mlPerPulse()` returns whole millilitres, which was exact for the K-factor of 10
used so far but reads 10 % low at 450 pulses per litre. `pulsesToMl()` now does
the conversion in one step for rotor meters. Volumes still carry over whole
millilitres each second, which loses at most 1 mL per second.

## 16. One generated C++ file for Wokwi

Wokwi's web editor takes files one at a time, so the 19 firmware and board
files are joined into wokwi/irrigation.cpp by a script, with a near-empty
sketch.ino. Keeping it generated (and checked in CI) means there is still only
one copy of the code to maintain.

## 17. An interim front panel before the full menus

The full menu system exists only in the browser simulator's JavaScript. Porting
it is a larger job, so the first ESP32 build has a three-page display and simple
button actions (start the chosen program, stop all, clear alarm, auto disable),
with everything else done over the serial console.
