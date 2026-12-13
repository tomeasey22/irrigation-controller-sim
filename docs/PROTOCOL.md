# Command protocol

The controller accepts one command per line over its serial or Ethernet port
and answers every line with exactly one line of JSON. Commands are not case
sensitive. Lines longer than 79 characters are rejected with
`{"err":"line too long"}`. Flow values are litres per second with two decimals.

The web app in `web/` uses nothing but these commands, so anything the web app
can do, a PC script can do too.

## Commands

| Command | Example | Effect | Reply |
| --- | --- | --- | --- |
| `STATUS` | `STATUS` | Clock, inputs, flow, pumps, zones and programs | see below |
| `PROG n` | `PROG 2` | One program: grid, start rules, state (n = 1 to 28) | see below |
| `ZONE z` | `ZONE 7` | One zone: flow limits, group, pumps, state | see below |
| `START n` | `START 2` | Start program n (it may wait in the back-up queue) | `{"ok":true,"prog":2}`; `ok` false if active, empty, 0 %, or no slot or queue room |
| `STOP n` / `STOP ALL` | `STOP ALL` | Stop one program, or everything including manual zones and pumps | `{"ok":true,"stopped":"all"}` |
| `NEXT n` | `NEXT 1` | Manual advance: finish the current row now and start the next | `{"ok":true}` |
| `MAN z s` | `MAN 16 120` | Run zone z for s seconds, or extend a manual run | `{"ok":true,"zone":16,"secs":120}` |
| `PUMP p s` | `PUMP 1 300` | Run pump p for s seconds (0 stops a manual run) | `{"ok":true}` |
| `ENABLE n 0/1` | `ENABLE 5 1` | Automatic starts for a program off or on (saved) | `{"ok":true,"prog":5,"enabled":1}` |
| `BUDGET pct` | `BUDGET 80` | Manual percent: scales every run time, 0 to 250 (saved) | `{"ok":true,"manual_pct":80}` |
| `PPCT n pct` | `PPCT 2 120` | Program percent (saved) | `{"ok":true,"prog":2,"pct":120}` |
| `GPCT g pct` | `GPCT 3 50` | Group percent, groups 1 to 8 (saved) | `{"ok":true,"group":3,"pct":50}` |
| `OPT` | `OPT` | Every option as `[number, value]` | `{"opts":[[6,6],[7,1],...]}` |
| `OPT n` / `OPT n v` | `OPT 20 3` | Read an option, or set it (saved) | `{"opt":20,"name":"Parallel progs","value":3,"min":0,"max":6}` |
| `ADISABLE 0/1` | `ADISABLE 1` | Auto disable: suspend all automatic starts | `{"ok":true}` (false if option 11 is off) |
| `CLEAR` | `CLEAR` | Acknowledge an alarm and reset the fault count | `{"ok":true}` |
| `VOLCLR x` | `VOLCLR DAILY` | Clear the DAILY or TOTAL volume, or ALL | `{"ok":true}` |
| `LOG n` / `FLOG n` | `LOG 5` | Newest n entries (up to 10) of the event or fault log | `{"log":[{"t":"Mon 06:00:05","ev":"Zone on","arg":1},...]}` |
| `ZLOG n` | `ZLOG 3` | Newest n zone runs (up to 10) | `{"zones":[{"zone":2,"prog":1,"start":"Mon 06:00","secs":600,"litres":402},...]}` |
| `TIME d hh:mm [c]` | `TIME 1 06:30 2` | Set the clock; d = 1 (Monday) to 7; optional 14-day count c | `{"ok":true}` |
| `FACTORY` | `FACTORY` | Stop everything and restore factory settings (saved) | `{"ok":true}` |

Anything else returns `{"err":"bad command"}`; an out-of-range option value
returns `{"err":"bad option or value"}`.

## STATUS reply

```json
{"time":"Mon 06:00:46","c14":2,"auto":1,"manual_pct":100,"rain":0,"wind":0,"suspend":0,
 "flow":3.28,"low":2.46,"high":5.74,"daily":85,"total":85,"pumps":"10","alarm":"none",
 "faults":0,"zones":"1100001110000000","progs":"RRIIII"}
```

| Field | Meaning |
| --- | --- |
| `time`, `c14` | Controller clock and 14-day count |
| `auto` | 0 while automatic starts are disabled |
| `manual_pct` | Manual percent |
| `rain`, `wind`, `suspend` | Rain switch closed, wind in km/h, suspend input active |
| `flow` | Measured flow, L/s (10-second average) |
| `low`, `high` | Expected band for the zones open now, L/s |
| `daily`, `total` | Litres today and since last cleared |
| `pumps` | One character per pump, `1` = running |
| `alarm` | `none`, `leak` or `flow_stop` |
| `faults` | Flow faults since midnight or the last CLEAR |
| `zones` | One character per zone: `1` open, `p` waiting (pump priming or output limit), `h` held, `0` off |
| `progs` | One character per program in use: `I` idle, `Q` queued, `R` running, `P` held |

## PROG reply

```json
{"prog":2,"name":"Beds","enabled":1,"percent":100,"rows":2,
 "grid":[[[7,900],[8,900],[9,900]],[[10,900],[11,900],[12,900]]],"delay":5,
 "starts":["05:30"],"days":{"mode":"weekdays","mask":21,"skip":1},"cycle":null,
 "rain_inhibit":1,"wind_limit":30,"state":"I","row":1}
```

Each grid row lists its cells as `[zone, seconds]`; cells in a row run
together. `days.mode` is `every`, `weekdays` (with `mask`: 1 = Monday ...
64 = Sunday), `odd`, `even` or `skip` (with `skip` days between runs).
`cycle` is `{"from":"10:00","to":"16:01","every":120}` when cycling starts are on.

## Options

| No. | Name | Range | Factory |
| --- | --- | --- | --- |
| 6 | Programs in use | 1 to 28 | 6 |
| 7 | Rain switch used | 0, 1 | 1 |
| 8 | Manual percent | 0 to 250 | 100 |
| 9 | Suspend input: ignore, suspend, stop | 0 to 2 | 1 |
| 10 | Show LOW TANK while suspended | 0, 1 | 1 |
| 11 | AUTO DISABLE key works | 0, 1 | 1 |
| 20 | Programs running at once (0 is treated as 1) | 0 to 6 | 2 |
| 21 | Manual zones allowed while a program runs | 1 to 4 | 2 |
| 28 | Flow meter fitted | 0, 1 | 1 |
| 29 | Test zone flow against limits | 0, 1 | 1 |
| 30 | Advance to the next row on low flow | 0, 1 | 0 |
| 31 | Advance to the next row on high flow | 0, 1 | 0 |
| 32 | Stop everything after this many faults (0 = never) | 0 to 99 | 3 |
| 40 | Program started by the start input (0 = none) | 0 to 28 | 0 |
| 41 | Start input: once per closure, or repeatedly while closed | 0, 1 | 0 |
| 48 | Starts that may wait for a free slot | 0 to 4 | 2 |

Option numbers follow those in the public manual of a commercial controller of
this class, so they will be familiar to its users; the meaning of each is as
implemented here.

## Simulator-only commands

The desktop simulator (`mwc_sim`) also accepts these, to stand in for the
physical world. They are not part of the controller protocol.

| Command | Effect |
| --- | --- |
| `ADV s` | Advance simulated time by s seconds |
| `RAIN 0/1` | Rain switch open or closed |
| `WIND kph` | Wind speed |
| `EXTRA mls` | Extra flow in mL/s (burst pipe, stuck valve, leak) |
| `FSCALE pct` | Scale zone flow, e.g. 30 for a blocked filter |
| `SUSP 0/1` | Suspend input |
| `STIN 0/1` | Start input |
