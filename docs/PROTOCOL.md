# Command protocol

The controller accepts one command per line over its serial or Ethernet port
and answers every line with exactly one line of JSON. Commands are not case
sensitive. Lines longer than 79 characters are rejected with
`{"err":"line too long"}`.

The web app in `web/` uses nothing but these commands, so anything the web app
can do, a PC script can do too.

## Commands

| Command | Example | Effect | Reply |
| --- | --- | --- | --- |
| `STATUS` | `STATUS` | Read clock, sensors, outputs and program states | see below |
| `PROG n` | `PROG 3` | Read one program's settings and state | see below |
| `START n` | `START 2` | Queue program n (1 to 6) | `{"ok":true,"prog":2}` (`ok` is false if already active or empty) |
| `STOP n` | `STOP 2` | Stop program n and close its valves | `{"ok":true,"stopped":2}` |
| `STOP ALL` | `STOP ALL` | Stop every program and valve | `{"ok":true,"stopped":"all"}` |
| `MAN v s` | `MAN 16 120` | Run valve v (1 to 16) for s seconds, or extend it if already on | `{"ok":true,"valve":16,"secs":120}` |
| `ENABLE n 0/1` | `ENABLE 3 0` | Turn a program's automatic starts off or on (saved) | `{"ok":true,"prog":3,"enabled":0}` |
| `BUDGET pct` | `BUDGET 80` | Scale all run times, 0 to 250 % (saved) | `{"ok":true,"budget":80}` |
| `CLEAR` | `CLEAR` | Acknowledge an alarm | `{"ok":true}` |
| `LOG n` | `LOG 5` | Newest n events, up to 10 | `{"log":[{"t":"Mon 06:10:41","ev":"Valve off","arg":16},...]}` |
| `TIME d hh:mm` | `TIME 1 06:30` | Set the clock; d = 1 (Monday) to 7 (Sunday) | `{"ok":true}` |
| `FACTORY` | `FACTORY` | Stop everything and restore factory settings (saved) | `{"ok":true}` |

Anything else returns `{"err":"bad command"}`.

## STATUS reply

```json
{"time":"Mon 06:10:21","budget":100,"rain":0,"wind":0,"flow":275,"expected":275,
 "pump":1,"alarm":"none","valves":"0011001110000001","progs":"RRIIII"}
```

| Field | Meaning |
| --- | --- |
| `time` | Controller clock |
| `budget` | Water budget, % |
| `rain` | 1 if the rain sensor is wet |
| `wind` | Wind speed, km/h |
| `flow`, `expected` | Measured and expected flow, L/min |
| `pump` | 1 if the pump and master valve outputs are on |
| `alarm` | `none`, `leak` or `high_flow` |
| `valves` | One character per valve, `1` = open |
| `progs` | One character per program: `I` idle, `Q` queued, `R` running, `P` paused |

## PROG reply

```json
{"prog":3,"name":"Mist bench","enabled":1,"days":127,"starts":["10:00","12:00","14:00","16:00"],
 "steps":[[13,120],[14,120]],"parallel":2,"rain_inhibit":0,"wind_limit":0,"state":"I"}
```

`days` is a bit mask: 1 = Monday, 2 = Tuesday, 4 = Wednesday ... 64 = Sunday.
Each step is `[valve, seconds before the water budget]`.

## Simulator-only commands

The desktop simulator (`mwc_sim`) also accepts these, to stand in for the
physical world. They are not part of the controller protocol.

| Command | Effect |
| --- | --- |
| `ADV s` | Advance simulated time by s seconds |
| `RAIN 0/1` | Rain sensor dry or wet |
| `WIND kph` | Wind speed |
| `LEAK lpm` | Extra flow on the meter (burst pipe or stuck valve) |
| `RSTOP 0/1` | Remote stop input |
