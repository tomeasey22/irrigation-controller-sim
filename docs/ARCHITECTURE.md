# Architecture

The firmware is split into layers so the scheduling logic never touches hardware
directly. The same `Controller` runs on the microcontroller, on a PC in the
simulator and inside the unit tests; only the `Hal` implementation changes.

## Layers

```mermaid
flowchart TB
    subgraph users[Users]
        keypad[Keypad and display]
        web[Web app / PC]
    end
    subgraph fw[Firmware]
        comms["Comms<br/>text protocol, JSON replies"]
        ctl["Controller<br/>scheduler, state machines, flow protection"]
        set["settings.cpp<br/>CRC-checked storage"]
        def["site_defaults.cpp<br/>factory configuration"]
        hal["Hal interface"]
    end
    subgraph hw[Hardware or stand-in]
        board["Board: GPIO, pulse counters, EEPROM, watchdog"]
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
| Configuration limits | `config.h` | Array sizes, thresholds, storage layout constants |
| Data model | `model.h` | Settings (persisted), run state (RAM), clock, event log |
| Hardware abstraction | `hal.h` | Time, outputs, inputs, sensors, non-volatile memory, watchdog |
| Logic | `controller.h/.cpp` | Scheduling, program state machine, valve timing, holds, flow protection |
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
    CONTROLLER ||--|{ VALVE_STATE : "tracks 16"
    CONTROLLER ||--|{ PROGRAM_RUN : "tracks 6"
    CONTROLLER ||--|| CLOCK : keeps
    CONTROLLER ||--|| EVENT_LOG : writes
    CONTROLLER }o--|| HAL : "drives hardware through"
    SETTINGS ||--|{ VALVE_CONFIG : "holds 16"
    SETTINGS ||--|{ PROGRAM_CONFIG : "holds 6"
    PROGRAM_CONFIG ||--o{ STEP : "runs up to 16"
    STEP }o--|| VALVE_CONFIG : opens
    PROGRAM_RUN ||--|| PROGRAM_CONFIG : "is the live state of"
    VALVE_STATE |o--o| PROGRAM_RUN : "owned by"
    VALVE_STATE ||--|| VALVE_CONFIG : "is the live state of"
    EVENT_LOG ||--|{ EVENT : "holds up to 32"

    SETTINGS {
        uint16 magic "0x4D57"
        uint16 version
        uint16 budgetPct "0 to 250"
        uint16 crc "CRC-16 of all bytes before it"
    }
    VALVE_CONFIG {
        char name
        uint16 expectedLpm "nominal flow"
    }
    PROGRAM_CONFIG {
        char name
        bool enabled
        uint8 dayMask "bit 0 = Monday"
        uint16 starts "4 slots, minutes after midnight"
        uint8 numSteps
        uint8 parallel "valves at once"
        bool rainInhibit
        uint16 windLimitKph "0 = ignore"
    }
    STEP {
        uint8 valve
        uint16 seconds "before budget"
    }
    VALVE_STATE {
        bool on
        uint16 remaining "seconds, kept while held"
        int8 owner "program, manual or none"
    }
    PROGRAM_RUN {
        enum state "idle, queued, running, paused"
        uint8 nextStep
        uint8 active
    }
    CLOCK {
        uint8 day "0 = Monday"
        uint16 minute
        uint8 second
    }
    EVENT {
        uint8 day
        uint16 minute
        uint8 second
        uint8 code
        int16 arg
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
        +flowLpm() uint16
        +nvRead(addr, buf, len) bool
        +nvWrite(addr, buf, len) bool
        +kickWatchdog()
    }
    class SimHal {
        +ms
        +out[]
        +in[]
        +leak
        +nv[]
    }
    class Controller {
        +settings : Settings
        +valves[16] : ValveState
        +runs[6] : ProgramRun
        +clock : Clock
        +log : EventLog
        +alarm : Alarm
        +begin()
        +update()
        +startProgram(p) bool
        +stopProgram(p)
        +stopAll()
        +manualValve(v, s) bool
        +setBudget(pct)
        +setProgramEnabled(p, on) bool
        +factoryReset()
        +clearAlarm()
        -tickSecond()
        -checkStarts()
        -serviceValves()
        -runPrograms()
        -checkFlow()
        -driveOutputs()
    }
    class Comms {
        +handleLine(line, out, len) bool
        -status()
        -program(p)
        -eventLog(n)
    }
    class EventLog {
        +add(clock, code, arg)
        +recent(i) Event
    }
    Hal <|.. SimHal
    Controller --> Hal : uses
    Controller *-- EventLog
    Comms --> Controller : calls
```

## Program state machine

Each program has its own state. A program only waits in `QUEUED` while it is
held by the weather or while the system-wide limit of six open valves is reached.

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Queued : start time reached or START command
    Queued --> Running : first valve opens
    Queued --> Idle : every step skipped (budget 0 %)
    Running --> Paused : rain or wind hold (valves close, time kept)
    Paused --> Running : hold clears (valves reopen with time left)
    Running --> Idle : last valve finishes
    Running --> Idle : STOP, remote stop or high-flow alarm
    Paused --> Idle : STOP
    Queued --> Idle : STOP
```

## The once-a-second tick

`update()` is called from the main loop as often as possible. It kicks the
watchdog, then runs `tickSecond()` once for every whole second that has passed
since the last tick. Unsigned subtraction (`now - lastMs_`) stays correct when
the 32-bit millisecond counter wraps after about 49.7 days.

```mermaid
flowchart LR
    a[advance clock] --> b[read sensors]
    b --> c{new minute?}
    c -->|yes| d[check start times]
    c -->|no| e
    d --> e[count down open valves]
    e --> f[run program state machines]
    f --> g[check flow: leak and burst]
    g --> h[drive outputs]
```

## One command, end to end

```mermaid
sequenceDiagram
    participant W as Web app
    participant C as Comms
    participant K as Controller
    participant H as Hal (board)
    W->>C: "START 2"
    C->>K: startProgram(1)
    K-->>C: true (program queued)
    C-->>W: {"ok":true,"prog":2}
    Note over K: next tick of update()
    K->>H: readInput(IN_RAIN), windSpeedKph(), flowLpm()
    K->>K: runPrograms(): Beds queued, not held, open 3 valves
    K->>H: setOutput(V7..V9, on), setOutput(PUMP, on)
    W->>C: "STATUS"
    C-->>W: {"valves":"0000001110000000","progs":"IRIIII",...}
```

## Memory

Everything is statically allocated. Measured on an x86-64 GCC build (a 32-bit
microcontroller build would be the same or slightly smaller):

| Object | Size |
| --- | --- |
| `Settings` (also the stored block) | 784 bytes, checked against `NV_SIZE` (1,024) at compile time |
| `EventLog` | 258 bytes (32 entries of 8 bytes, plus head and count) |
| Run state (`valves` and `runs`) | 114 bytes |

A `static_assert` in `settings.cpp` stops the build if the settings block ever
outgrows the space reserved for it.
