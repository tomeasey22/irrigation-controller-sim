/**
 * @file model.h
 * @brief The controller's data: stored settings, live run state, clock and event log.
 *
 * Settings (what the grower configured) are kept apart from run state (what is
 * happening now). Settings are saved to non-volatile memory and survive a power
 * cut; run state is rebuilt from scratch at power-up. Mixing the two would mean
 * either saving fast-changing data to flash (which wears it out) or losing the
 * grower's programs when the power drops.
 */
#pragma once
#include <stdint.h>
#include <string.h>
#include "config.h"

// ------------------------------------------------------------------ settings (persisted)

/** Fixed properties of one valve output. */
struct ValveConfig {
    char name[NAME_LEN];
    uint16_t expectedLpm; ///< nominal flow, learnt at commissioning
};

/** One valve in a program's run order. */
struct Step {
    uint8_t valve;    ///< 0-based valve index
    uint16_t seconds; ///< base run time before the water budget is applied
};

/** What a program should do. */
struct ProgramConfig {
    char name[NAME_LEN];
    bool enabled;
    uint8_t dayMask;             ///< bit 0 = Monday ... bit 6 = Sunday
    uint16_t starts[MAX_STARTS]; ///< minutes after midnight, NO_START if unused
    Step steps[MAX_STEPS];
    uint8_t numSteps;
    uint8_t parallel;      ///< how many of this program's valves may run together
    bool rainInhibit;      ///< hold while the rain sensor is wet
    uint16_t windLimitKph; ///< hold while wind is above this (0 = ignore)
};

/**
 * The block saved to non-volatile memory. magic and version identify a block
 * this firmware can read; crc detects corruption (a write interrupted by a
 * power cut, or a worn flash cell). crc must stay the last member.
 */
struct Settings {
    uint16_t magic;
    uint16_t version;
    uint16_t budgetPct; ///< water budget, 0..MAX_BUDGET_PCT
    ValveConfig valves[NUM_VALVES];
    ProgramConfig programs[NUM_PROGRAMS];
    uint16_t crc;
};

// ------------------------------------------------------------------ run state (RAM only)

#define OWNER_NONE   -2
#define OWNER_MANUAL -1

/** Live state of one valve output. */
struct ValveState {
    bool on;
    uint16_t remaining; ///< seconds left; may be > 0 while off if the run is on hold
    int8_t owner;       ///< program index, OWNER_MANUAL or OWNER_NONE
};

/** Program state machine: IDLE -> QUEUED -> RUNNING <-> PAUSED -> IDLE. */
enum ProgState : uint8_t { P_IDLE, P_QUEUED, P_RUNNING, P_PAUSED };

struct ProgramRun {
    ProgState state;
    uint8_t nextStep; ///< next step not yet started
    uint8_t active;   ///< steps started and not yet finished
};

/** Software real-time clock, advanced once a second. */
struct Clock {
    uint8_t day;     ///< 0 = Monday
    uint16_t minute; ///< minutes after midnight
    uint8_t second;
};

// ------------------------------------------------------------------ event log

/** Event codes. Append new codes at the end: stored logs and the web app rely on the numbers. */
enum EventCode : uint8_t {
    EV_POWER_UP,
    EV_PROG_START,
    EV_PROG_END,
    EV_PROG_STOPPED,
    EV_VALVE_ON,
    EV_VALVE_OFF,
    EV_RAIN_HOLD,
    EV_WIND_HOLD,
    EV_RESUME,
    EV_LEAK_ALARM,
    EV_HIGH_FLOW,
    EV_MANUAL,
    EV_ALARM_CLEARED,
    EV_QUEUED,
    EV_DEFAULTS_LOADED,
    EV_NV_ERROR,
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
struct EventLog {
    Event items[LOG_SIZE];
    uint8_t head;  ///< where the next entry goes
    uint8_t count; ///< entries held, up to LOG_SIZE

    void clear() { memset(this, 0, sizeof(*this)); }
    void add(const Clock& c, uint8_t code, int16_t arg) {
        items[head].day = c.day;
        items[head].minute = c.minute;
        items[head].second = c.second;
        items[head].code = code;
        items[head].arg = arg;
        head = (uint8_t)((head + 1) % LOG_SIZE);
        if (count < LOG_SIZE) count++;
    }
    /// i = 0 is the newest entry.
    const Event& recent(uint8_t i) const { return items[(head + LOG_SIZE - 1 - i) % LOG_SIZE]; }
};

const char* eventName(uint8_t code);
