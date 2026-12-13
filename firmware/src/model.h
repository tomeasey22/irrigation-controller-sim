/**
 * @file model.h
 * @brief The controller's data: stored settings, live run state, clock and logs.
 *
 * Settings (what the grower configured) are kept apart from run state (what is
 * happening now). Settings are saved to non-volatile memory and survive a power
 * cut; run state is rebuilt from scratch at power-up. Mixing the two would mean
 * either saving fast-changing data to flash (which wears it out) or losing the
 * grower's programs when the power drops.
 *
 * Flow is held internally in millilitres per second (mL/s) so integer maths
 * keeps enough resolution; the display and protocol show litres per second.
 */
#pragma once
#include <stdint.h>
#include <string.h>
#include "config.h"

// ================================================================== settings (persisted)

/** Fixed properties of one zone output. */
struct ZoneConfig {
    char name[NAME_LEN];
    uint32_t lowMls;  ///< expected flow, lower limit (mL/s)
    uint32_t highMls; ///< expected flow, upper limit (mL/s)
    uint8_t group;    ///< 0 = none, 1..NUM_GROUPS
    uint8_t pumps;    ///< bit 0 = needs pump 1, bit 1 = needs pump 2
};

/** One cell of a program grid. */
struct Cell {
    uint8_t zone;     ///< 0 = empty, 1..NUM_ZONES
    uint16_t seconds; ///< base run time before percentages
};

/** How a program's automatic starts choose their days. */
enum DayMode : uint8_t {
    DAYS_EVERY,    ///< every day
    DAYS_WEEKDAYS, ///< days chosen in dayMask (bit 0 = Monday)
    DAYS_ODD,      ///< odd days of the 14-day count
    DAYS_EVEN,     ///< even days of the 14-day count
    DAYS_SKIP      ///< run, then skip skipDays days
};

/**
 * A program: a grid whose rows run one after another and whose columns run
 * side by side. A row finishes when every cell in it has finished.
 */
struct ProgramConfig {
    char name[NAME_LEN];
    bool enabled; ///< automatic starts on or off
    uint8_t rows; ///< rows in use, 0..MAX_ROWS
    Cell grid[MAX_ROWS][MAX_COLS];
    uint8_t zoneDelay;                ///< seconds between one row finishing and the next starting
    uint16_t percent;                 ///< program percent, 0..MAX_PERCENT
    uint16_t starts[MAX_AUTO_STARTS]; ///< minutes after midnight, NO_START if unused
    uint8_t dayMode;                  ///< DayMode
    uint8_t dayMask;                  ///< for DAYS_WEEKDAYS
    uint8_t skipDays;                 ///< for DAYS_SKIP, 1..32
    uint16_t cycleStart;              ///< cycling starts: first start (minutes after midnight)
    uint16_t cycleEnd;                ///< no cycle starts at or after this minute
    uint16_t cycleGap;                ///< minutes between cycle starts, 0 = cycling off
    bool rainInhibit;                 ///< hold while the rain switch is closed
    uint16_t windLimitKph;            ///< hold while wind is above this, 0 = ignore
};

struct PumpConfig {
    uint16_t primeSeconds; ///< pump runs this long before its zones open
};

enum MeterType : uint8_t { METER_VOL1, METER_VOL10, METER_VOL100, METER_VOL1000, METER_ROTOR };

struct MeterConfig {
    uint8_t type;      ///< MeterType
    uint16_t kFactor;  ///< rotor (paddle) meters: pulses per litre
    uint8_t testDelay; ///< seconds after a zone change before flow is tested
    uint32_t leakMls;  ///< flow with every zone shut that counts as a leak (mL/s)
};

/**
 * General options. The numbers in brackets are the option numbers used on the
 * OPTIONS menu and by the OPT command.
 */
struct Options {
    uint8_t programsInUse;    ///< (6)  1..NUM_PROGRAMS
    uint8_t rainSwitch;       ///< (7)  0 = rain input ignored, 1 = used
    uint16_t manualPercent;   ///< (8)  0..MAX_PERCENT, applies to every program
    uint8_t suspendMode;      ///< (9)  0 = ignore, 1 = suspend, 2 = stop
    uint8_t lowTankMsg;       ///< (10) show LOW TANK rather than SUSPENDED
    uint8_t autoDisableKey;   ///< (11) the AUTO DISABLE key works
    uint8_t parallelPrograms; ///< (20) programs running at once, 0..6 (0 treated as 1)
    uint8_t parallelManual;   ///< (21) manual zones allowed while a program runs, 1..4
    uint8_t flowMeters;       ///< (28) 0 = no meter fitted, 1 = meter fitted
    uint8_t flowTest;         ///< (29) test each zone's flow against its limits
    uint8_t advanceOnLow;     ///< (30) move to the next row on a low-flow fault
    uint8_t advanceOnHigh;    ///< (31) move to the next row on a high-flow fault
    uint8_t maxFaults;        ///< (32) stop everything after this many faults, 0 = never
    uint8_t startInputProg;   ///< (40) program started by the start input, 0 = none
    uint8_t startInputMode;   ///< (41) 0 = once per closure, 1 = repeatedly while closed
    uint8_t backupPrograms;   ///< (48) starts that may wait for a free slot, 0..4
};

/**
 * The block saved to non-volatile memory. magic and version identify a block
 * this firmware can read; crc detects corruption (a write interrupted by a
 * power cut, or a worn flash cell). crc must stay the last member.
 */
struct Settings {
    uint16_t magic;
    uint16_t version;
    Options opt;
    uint8_t autoDisabled; ///< automatic starts suspended by the AUTO DISABLE key
    uint16_t groupPercent[NUM_GROUPS];
    ZoneConfig zones[NUM_ZONES];
    ProgramConfig programs[NUM_PROGRAMS];
    PumpConfig pumps[NUM_PUMPS];
    MeterConfig meter;
    uint16_t crc;
};

// ================================================================== run state (RAM only)

#define OWNER_NONE   -2
#define OWNER_MANUAL -1

/** Live state of one zone output. */
struct ZoneState {
    bool on;            ///< output energised
    bool pending;       ///< waiting to open (pump priming, or output limit reached)
    uint16_t remaining; ///< seconds left; kept while a hold closes the zone
    int8_t owner;       ///< program index, OWNER_MANUAL or OWNER_NONE
    uint16_t ran;       ///< seconds run so far, for the zone log
    uint32_t ml;        ///< millilitres measured while open, for the zone log
    uint8_t startDay;
    uint16_t startMinute;
};

/** Program state machine: IDLE -> QUEUED -> RUNNING <-> PAUSED -> IDLE. */
enum ProgState : uint8_t { P_IDLE, P_QUEUED, P_RUNNING, P_PAUSED };

struct ProgramRun {
    ProgState state;
    uint8_t row;       ///< current row
    bool rowStarted;   ///< current row's zones have been requested
    uint8_t delayLeft; ///< seconds left of the delay before the next row
    uint16_t queuedAt; ///< queue order: lower starts first
};

struct PumpState {
    bool on;
    uint16_t primeLeft;  ///< seconds of priming still to run
    uint16_t manualLeft; ///< seconds left of a manual pump run
};

struct FlowState {
    uint32_t lastPulses;
    uint32_t window[FLOW_WINDOW]; ///< pulses counted in each of the last 10 seconds
    uint8_t idx;
    uint32_t mls;       ///< current flow (mL/s)
    uint32_t mlAcc;     ///< millilitres not yet counted as a whole litre
    uint32_t dailyL;    ///< litres today (cleared at midnight)
    uint32_t totalL;    ///< litres since last cleared
    uint16_t holdOff;   ///< seconds before flow is tested again after a zone change
    uint8_t outOfRange; ///< consecutive seconds out of range
    uint8_t faults;     ///< flow faults since midnight or the last CLEAR
    uint16_t leakTimer; ///< consecutive seconds of flow with every zone shut
};

/** Software real-time clock, advanced once a second. */
struct Clock {
    uint8_t day;     ///< 0 = Monday
    uint16_t minute; ///< minutes after midnight
    uint8_t second;
    uint8_t count14;    ///< 1..14, used for odd and even days
    uint32_t dayNumber; ///< days since the clock was set, used for skip-day starts
};

// ================================================================== logs

/** Event codes. Append new codes at the end: stored logs and the web app rely on the numbers. */
enum EventCode : uint8_t {
    EV_POWER_UP,
    EV_PROG_START,
    EV_PROG_END,
    EV_PROG_STOPPED,
    EV_ZONE_ON,
    EV_ZONE_OFF,
    EV_RAIN_HOLD,
    EV_WIND_HOLD,
    EV_RESUME,
    EV_LEAK,
    EV_FLOW_STOP,
    EV_MANUAL,
    EV_ALARM_CLEARED,
    EV_QUEUED,
    EV_DEFAULTS_LOADED,
    EV_NV_ERROR,
    EV_START_SKIPPED,
    EV_LOW_FLOW,
    EV_HIGH_FLOW,
    EV_SUSPEND,
    EV_ADVANCE,
    EV_PUMP_ON,
    EV_PUMP_OFF,
    EV_AUTO_DISABLED,
    EV_AUTO_ENABLED,
    EV_START_INPUT,
    EV_COUNT
};

struct Event {
    uint8_t day;
    uint16_t minute;
    uint8_t second;
    uint8_t code;
    int16_t arg;
};

/** Fixed-size ring buffer: when full, the oldest entry is overwritten. */
template <typename T, uint8_t N> struct Ring {
    T items[N];
    uint8_t head;  ///< where the next entry goes
    uint8_t count; ///< entries held, up to N

    void clear() { memset(this, 0, sizeof(*this)); }
    void push(const T& item) {
        items[head] = item;
        head = (uint8_t)((head + 1) % N);
        if (count < N) count++;
    }
    /// i = 0 is the newest entry.
    const T& recent(uint8_t i) const { return items[(head + N - 1 - i) % N]; }
};

struct EventLog : Ring<Event, LOG_SIZE> {
    void add(const Clock& c, uint8_t code, int16_t arg) {
        Event e;
        e.day = c.day;
        e.minute = c.minute;
        e.second = c.second;
        e.code = code;
        e.arg = arg;
        push(e);
    }
};

/** One completed zone run. */
struct ZoneRun {
    uint8_t zone;    ///< 1..NUM_ZONES
    uint8_t program; ///< 1..NUM_PROGRAMS, 0 = manual
    uint8_t day;
    uint16_t minute;  ///< start time
    uint16_t seconds; ///< how long it ran
    uint32_t litres;
};

typedef Ring<ZoneRun, ZONE_LOG_SIZE> ZoneLog;
struct FaultLog : Ring<Event, FAULT_LOG_SIZE> {
    void add(const Clock& c, uint8_t code, int16_t arg) {
        Event e;
        e.day = c.day;
        e.minute = c.minute;
        e.second = c.second;
        e.code = code;
        e.arg = arg;
        push(e);
    }
};

const char* eventName(uint8_t code);
