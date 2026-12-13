# Architecture

The firmware is split into layers so the scheduling logic never touches hardware
directly. The same `Controller` runs on the microcontroller, on a PC in the
simulator, inside the unit tests and (as a line-for-line JavaScript port) in the
browser; only the `Hal` implementation changes.

## Layers

```mermaid
flowchart TB
    subgraph users[Users]
        keypad[Keypad and display]
        web[Web app / PC]
    end
    subgraph fw[Firmware]
        comms["Comms<br/>text protocol, JSON replies"]
        ctl["Controller<br/>scheduler, program grid, pumps, inputs, flow monitoring"]
        set["settings.cpp<br/>CRC-checked storage"]
        def["site_defaults.cpp<br/>factory configuration"]
        hal["Hal interface"]
    end
    subgraph hw[Hardware or stand-in]
        board["Board: zone and pump outputs, inputs, pulse counter, EEPROM, watchdog"]
        sim["SimHal: PC simulator and tests"]
    end
    web -->|"serial / Ethernet lines"| comms
    keypad --> ctl
    comms --> ctl
    ctl --> set
    ctl --> def
    ctl --> hal
    set --> hal
    hal -.implemented by.-> board
    hal -.implemented by.-> sim
```

| Layer | Files | Responsibility |
| --- | --- | --- |
| Limits | `config.h` | Array sizes, timings, storage layout constants |
| Data model | `model.h` | Settings (persisted), run state (RAM), clock, logs |
| Hardware abstraction | `hal.h` | Time, outputs, inputs, wind, flow pulses, non-volatile memory, watchdog |
| Logic | `controller.h/.cpp` | Start types, program grid, queue, holds, pumps, inputs, flow faults, options |
| Persistence | `settings.h/.cpp` | CRC-16, magic and version checks, load and save |
| Configuration data | `site_defaults.h/.cpp` | Factory settings for an example nursery |
| Communications | `comms.h/.cpp` | Parse commands, format JSON replies |
| Simulator | `firmware/sim/` | `SimHal` and a stdin/stdout main loop |

## Entities

Settings are what the grower configures and survive a power cut. Run state is
what is happening now and is rebuilt at power-up.

```mermaid
erDiagram
    CONTROLLER ||--|| SETTINGS : "loads and saves"
    CONTROLLER ||--|{ ZONE_STATE : "tracks 16"
    CONTROLLER ||--|{ PROGRAM_RUN : "tracks 28"
    CONTROLLER ||--|{ PUMP_STATE : "tracks 2"
    CONTROLLER ||--|| FLOW_STATE : measures
    CONTROLLER ||--|| CLOCK : keeps
    CONTROLLER ||--|{ LOG : "writes event, zone and fault logs"
    CONTROLLER }o--|| HAL : "drives hardware through"
    SETTINGS ||--|| OPTIONS : holds
    SETTINGS ||--|{ ZONE_CONFIG : "holds 16"
    SETTINGS ||--|{ PROGRAM_CONFIG : "holds 28"
    SETTINGS ||--|{ PUMP_CONFIG : "holds 2"
    SETTINGS ||--|| METER_CONFIG : holds
    PROGRAM_CONFIG ||--|{ CELL : "grid of up to 16 rows x 4 columns"
    CELL }o--o| ZONE_CONFIG : runs
    ZONE_CONFIG }o--o{ PUMP_CONFIG : "needs (yes/no per pump)"
    PROGRAM_RUN ||--|| PROGRAM_CONFIG : "is the live state of"
    ZONE_STATE ||--|| ZONE_CONFIG : "is the live state of"
    ZONE_STATE |o--o| PROGRAM_RUN : "owned by"
    PUMP_STATE ||--|| PUMP_CONFIG : "is the live state of"

    SETTINGS {
        uint16 magic "0x4D57"
        uint16 version "2"
        uint8 autoDisabled
        uint16 groupPercent "8 groups, 0-250"
        uint16 crc "CRC-16 of all bytes before it"
    }
    OPTIONS {
        uint8 programsInUse "opt 6"
        uint16 manualPercent "opt 8"
        uint8 suspendMode "opt 9: ignore, suspend, stop"
        uint8 parallelPrograms "opt 20"
        uint8 maxFaults "opt 32"
        uint8 startInputProg "opt 40"
        uint8 backupPrograms "opt 48"
    }
    ZONE_CONFIG {
        char name
        uint32 lowMls "flow lower limit"
        uint32 highMls "flow upper limit"
        uint8 group
        uint8 pumps "bit per pump"
    }
    PROGRAM_CONFIG {
        char name
        bool enabled
        uint8 rows
        uint8 zoneDelay "s between rows"
        uint16 percent
        uint16 starts "6 auto starts"
        uint8 dayMode "every, weekdays, odd, even, skip"
        uint16 cycleGap "cycling starts"
        bool rainInhibit
        uint16 windLimitKph
    }
    CELL {
        uint8 zone "0 = empty"
        uint16 seconds
    }
    PUMP_CONFIG {
        uint16 primeSeconds
    }
    METER_CONFIG {
        uint8 type "VOL 1/10/100/1000 L or rotor"
        uint16 kFactor "pulses per litre"
        uint8 testDelay
        uint32 leakMls
    }
    ZONE_STATE {
        bool on
        bool pending "waiting for pump or output"
        uint16 remaining "kept while held"
        int8 owner "program, manual or none"
    }
    PROGRAM_RUN {
        enum state "idle, queued, running, paused"
        uint8 row
        uint8 delayLeft
        uint16 queuedAt
    }
    PUMP_STATE {
        bool on
        uint16 primeLeft
        uint16 manualLeft
    }
    FLOW_STATE {
        uint32 mls "10 s average"
        uint32 dailyL
        uint32 totalL
        uint16 holdOff
        uint8 faults
    }
    CLOCK {
        uint8 day
        uint16 minute
        uint8 count14 "odd and even days"
        uint32 dayNumber "skip-day starts"
    }
```

## Classes

```mermaid
classDiagram
    direction LR
    class Hal {
        <<interface>>
        +millis() uint32
        +setOutput(id, on)
        +readInput(id) bool
        +windSpeedKph() uint16
        +flowPulses() uint32
        +nvRead(addr, buf, len) bool
        +nvWrite(addr, buf, len) bool
        +kickWatchdog()
    }
    class SimHal {
        +ms
        +in[]
        +extraMls
        +flowScalePct
        +nv[]
    }
    class Controller {
        +settings : Settings
        +zones[16] : ZoneState
        +runs[28] : ProgramRun
        +pumps[2] : PumpState
        +flow : FlowState
        +log, zoneLog, faultLog
        +begin()
        +update()
        +startProgram(p) bool
        +advanceProgram(p) bool
        +stopAll()
        +manualZone(z, s) bool
        +startPump(p, s) bool
        +setOption(n, v) bool
        +setAutoDisabled(on) bool
        -checkStarts()
        -runPrograms()
        -stepProgram(p)
        -updatePumps()
        -checkFlow()
    }
    class Comms {
        +handleLine(line, out, len) bool
    }
    class Ring~T,N~ {
        +push(item)
        +recent(i) T
    }
    Hal <|.. SimHal
    Controller --> Hal : uses
    Controller *-- Ring : logs
    Comms --> Controller : calls
```

## Program state machine

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Queued : start time, cycle, start input or START
    Idle --> Idle : start refused (busy, 0 %, back-up queue full) - logged as skipped
    Queued --> Running : a parallel-program slot is free (oldest first)
    Running --> Paused : rain, wind or suspend input (zones close, time kept)
    Paused --> Running : hold clears (zones reopen with time left)
    Running --> Running : row finished, delay, next row / manual advance
    Running --> Idle : last row finished
    Running --> Idle : STOP, suspend in stop mode, or flow fault limit
    Paused --> Idle : STOP
    Queued --> Idle : STOP
```

## Rows, pumps and zones

A program's grid runs one row at a time. All zones in a row are requested
together; each opens once every pump it needs is running and primed and an
output is free. The row finishes when its last zone finishes.

```mermaid
sequenceDiagram
    participant P as Program
    participant Z as Zones 1 and 2
    participant U as Pump 1
    P->>Z: request row 1 (pending)
    Z->>U: pump needed
    U->>U: start, prime 5 s
    U-->>Z: primed
    Z->>Z: open, count down 600 s
    Z-->>P: both finished
    P->>P: wait zone delay
    P->>Z: request row 2 (pump still running, no second prime)
```

## The once-a-second tick

`update()` kicks the watchdog, then runs `tickSecond()` once for every whole
second since the last tick. Unsigned subtraction keeps this correct when the
32-bit millisecond counter wraps after about 49.7 days.

```mermaid
flowchart LR
    a[advance clock<br/>midnight: day counts, clear daily volume] --> b[read sensors and inputs<br/>flow pulses, suspend, start input]
    b --> c{new minute and<br/>auto starts on?}
    c -->|yes| d[check start times<br/>and cycles]
    c -->|no| e
    d --> e[prime pumps<br/>count down zones]
    e --> f[programs: queue,<br/>holds, rows]
    f --> g[pumps on or off<br/>open primed zones]
    g --> h[flow: leak, low, high faults]
    h --> i[drive outputs]
```

## Flow monitoring

Pulses from the meter are summed over a 10-second window, so even a meter that
gives one pulse every few seconds produces a steady reading. After any zone
opens or closes the controller waits for the test delay (15 s by default). After
that, a reading outside the open zones' combined band (sum of lower limits to
sum of upper limits) for 5 s is a fault. Depending on options 30 and 31 the
program moves to its next row; option 32 stops everything after a number of
faults. With every zone shut, flow above the leak threshold for 60 s is a leak.

## Memory

Everything is statically allocated. Measured on an x86-64 GCC build:

| Object | Size |
| --- | --- |
| `Settings` (also the stored block) | 8,844 bytes, checked against `NV_SIZE` (16,384) at compile time |
| One `ProgramConfig` | 300 bytes, mostly its 16 x 4 grid |
| Event, zone and fault logs | 514 + 364 + 130 bytes |
| Whole `Controller` | about 10.4 KB |

That fits comfortably in a small 32-bit microcontroller (for example an ARM
Cortex-M with 64 KB of RAM). An 8-bit part with 2 KB of RAM would need the
settings kept in external EEPROM and read a program at a time.
