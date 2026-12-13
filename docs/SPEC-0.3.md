# Version 0.3 specification

**Status: implemented in 0.3.0.** Interpretations of unclear points are in
[DECISIONS.md](DECISIONS.md#13-interpretations-where-the-public-manual-is-unclear).

Goal: bring the model closer to how a commercial multi-wire controller of the
HM16 Pro class works, as described in that product's public manual (Jan 2023),
while keeping the code independent and testable.

## Settings (persisted)

| Item | Now | 0.3 |
| --- | --- | --- |
| Zones | 16, name, expected flow | 16, name (10 chars), expected flow low and high limits, group (0 = none, 1 to 8), pump assignment (pump 1, pump 2) |
| Programs | 6 | 28 |
| Program layout | list of valves, "parallel N" | grid: up to 16 rows run in sequence, up to 4 columns run in parallel; each cell is a zone and a run time |
| Delay between zones | none | per program, 0 to 255 s |
| Program percent | none | per program, 0 to 250 % |
| Group percent | none | 8 groups, 0 to 250 % |
| Manual percent | "water budget" | renamed manual percent, 0 to 250 %, applies to everything |
| Start times | 4 per program, day mask | up to 6 auto starts per program, plus a day rule: every day, chosen weekdays, odd days, even days (14-day count), or run then skip N days (1 to 32) |
| Cycling starts | none | per program: repeat between a start and end time with N minutes between cycles |
| Parallel programs | unlimited up to 6 valves | 0 to 6 programs at once (option) |
| Overlapping starts | always queued | back-up queue of 0 to 4 programs; when full, the start is skipped and logged |
| Pumps | one pump, one master | two pumps, each with a prime time (zones open after priming) and per-zone assignment |
| Suspend input | remote stop only | mode: ignore, suspend (resume where it left off) or stop; optional "Low Tank" message |
| Start input | none | a closure starts a chosen program, once per closure or continuously while closed |
| Flow meter | L/min, fixed limits | pulse meter with K-factor; test delay after a zone opens; per-zone low and high limits; option to advance to the next zone on a fault; stop after N faults (0 to 99); leak threshold |
| Auto disable | none | suspends all automatic starts until switched back |

## Run state (RAM)

Per program: state, current row, time left in the inter-zone delay, cycle
timer. Per zone: on, time left, owner. Per pump: on, priming time left. Flow:
daily volume (cleared at midnight) and total volume. Fault count.

## Logs

Event log (64), zone log (last 30 zones run: zone, program, start time,
duration, litres), fault log (16).

## Behaviour rules

1. A row finishes when every cell in it has finished; the next row starts
   after the program's inter-zone delay.
2. Run time = cell time × manual % × program % × group % of that zone.
   If the result is 0 the cell is skipped; if every cell is 0 the program does not run.
3. A pump starts with its first assigned zone; that zone opens only after the
   pump's prime time. Pumps stop when no assigned zone is open.
4. Rain and wind holds and the suspend input keep remaining time, as now.
   Manual zone starts ignore rain.
5. Right arrow during a program skips to the next row (manual advance).

## Front panel (part B)

Keys: arrows, OK, MENU, START, STOP, 0 to 9, AUTO DISABLE. A Time screen with
running zones. Menus: CLOCK, AUTO START, EDIT PROGRAMS, ZONE INFO, PUMP CONFIG,
LOG (event, zone, fault), OPTIONS (numbered options with their ranges), FLOW
VOLUME, START menu (program, zone, pump, stop).

## Protocol additions

`PROG n` returns the grid; `ZONE z`; `OPT n [value]`; `NEXT n` (manual advance);
`ADISABLE 0|1`; `ZLOG`, `FLOG`; `PUMP p secs`.

## Tests

Each rule above gets unit tests. The recorded session is re-recorded because
behaviour changes on purpose; the diff is reviewed before it is accepted.

## Out of scope

Rain gauge (needs a gauge model), weather station and moisture inputs, GSM text
alerts, two-wire decoders, expansion beyond 16 zones.
