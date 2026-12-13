/**
 * @file controller.cpp
 * @brief Scheduler, program state machine, flow protection and output driving.
 */
#include "controller.h"
#include "settings.h"
#include "site_defaults.h"

const char* eventName(uint8_t code) {
    static const char* const names[EV_COUNT] = {
        "Power up",      "Program start", "Program end",     "Program stopped", "Valve on",  "Valve off",
        "Rain hold",     "Wind hold",     "Resumed",         "LEAK ALARM",      "HIGH FLOW", "Manual run",
        "Alarm cleared", "Queued",        "Defaults loaded", "NV error"
    };
    return code < EV_COUNT ? names[code] : "?";
}

Controller::Controller(Hal& hal)
    : alarm(ALARM_NONE), hal_(hal), lastMs_(0), rain_(false), wind_(0), flow_(0), leakTimer_(0),
      highFlowTimer_(0) {
    memset(&settings, 0, sizeof settings);
    memset(&clock, 0, sizeof clock);
    log.clear();
    resetRunState();
}

void Controller::begin() {
    log.clear();
    clock.day = 0;
    clock.minute = 6 * 60;
    clock.second = 0;
    resetRunState();
    alarm = ALARM_NONE;
    lastMs_ = hal_.millis();
    log.add(clock, EV_POWER_UP, 0);

    // A blank or corrupt block (first boot, or a write cut short by a power
    // failure) must never leave the controller without programs.
    if (!loadSettings(hal_, settings)) {
        loadFactoryDefaults(settings);
        log.add(clock, EV_DEFAULTS_LOADED, 0);
        persist();
    }
    driveOutputs();
}

void Controller::resetRunState() {
    for (uint8_t v = 0; v < NUM_VALVES; v++) {
        valves[v].on = false;
        valves[v].remaining = 0;
        valves[v].owner = OWNER_NONE;
    }
    for (uint8_t p = 0; p < NUM_PROGRAMS; p++) {
        runs[p].state = P_IDLE;
        runs[p].nextStep = 0;
        runs[p].active = 0;
    }
    leakTimer_ = highFlowTimer_ = 0;
}

void Controller::persist() {
    if (!saveSettings(hal_, settings)) log.add(clock, EV_NV_ERROR, 0);
}

// ---------------------------------------------------------------- main loop
void Controller::update() {
    hal_.kickWatchdog();
    uint32_t now = hal_.millis();
    while ((uint32_t)(now - lastMs_) >= 1000) { // unsigned maths survives millis() wrap
        lastMs_ += 1000;
        tickSecond();
    }
}

void Controller::tickSecond() {
    bool newMinute = false;
    if (++clock.second >= 60) {
        clock.second = 0;
        newMinute = true;
        if (++clock.minute >= 24 * 60) {
            clock.minute = 0;
            clock.day = (uint8_t)((clock.day + 1) % 7);
        }
    }
    readSensors();
    if (newMinute) checkStarts();
    serviceValves();
    runPrograms();
    checkFlow();
    driveOutputs();
}

void Controller::readSensors() {
    rain_ = hal_.readInput(IN_RAIN);
    wind_ = hal_.windSpeedKph();
    flow_ = hal_.flowLpm();
    if (hal_.readInput(IN_REMOTE_STOP) && openCount() > 0) stopAll();
}

// ---------------------------------------------------------------- scheduling
void Controller::checkStarts() {
    for (uint8_t p = 0; p < NUM_PROGRAMS; p++) {
        const ProgramConfig& pc = settings.programs[p];
        if (!pc.enabled || !(pc.dayMask & (1 << clock.day))) continue;
        for (uint8_t s = 0; s < MAX_STARTS; s++)
            if (pc.starts[s] == clock.minute) {
                startProgram(p);
                break;
            }
    }
}

bool Controller::startProgram(uint8_t p) {
    if (p >= NUM_PROGRAMS || settings.programs[p].numSteps == 0) return false;
    ProgramRun& run = runs[p];
    if (run.state != P_IDLE) return false; // already active: ignore the overlap
    run.state = P_QUEUED;
    run.nextStep = 0;
    run.active = 0;
    log.add(clock, EV_QUEUED, (int16_t)(p + 1));
    return true;
}

bool Controller::isHeld(uint8_t p) const {
    const ProgramConfig& pc = settings.programs[p];
    if (pc.rainInhibit && rain_) return true;
    if (pc.windLimitKph && wind_ > pc.windLimitKph) return true;
    return false;
}

// Program state machine:  IDLE -> QUEUED -> RUNNING <-> PAUSED -> IDLE
void Controller::runPrograms() {
    for (uint8_t p = 0; p < NUM_PROGRAMS; p++) {
        const ProgramConfig& pc = settings.programs[p];
        ProgramRun& run = runs[p];
        if (run.state == P_IDLE) continue;

        if (isHeld(p)) {
            if (run.state == P_RUNNING) {
                for (uint8_t v = 0; v < NUM_VALVES; v++)
                    if (valves[v].owner == p && valves[v].on) closeValve(v, true); // keep time left
                run.state = P_PAUSED;
                log.add(clock, (pc.rainInhibit && rain_) ? EV_RAIN_HOLD : EV_WIND_HOLD, (int16_t)(p + 1));
            }
            continue;
        }
        if (run.state == P_PAUSED) {
            run.state = P_RUNNING;
            log.add(clock, EV_RESUME, (int16_t)(p + 1));
        }

        // 1. reopen this program's valves that were held with time remaining
        for (uint8_t v = 0; v < NUM_VALVES && openCount() < MAX_PARALLEL; v++)
            if (valves[v].owner == p && !valves[v].on && valves[v].remaining > 0)
                openValve(v, valves[v].remaining, (int8_t)p);

        // 2. start further steps, within the program's and the system's parallel limits
        while (run.active < pc.parallel && run.nextStep < pc.numSteps && openCount() < MAX_PARALLEL) {
            const Step& st = pc.steps[run.nextStep];
            uint32_t secs = (uint32_t)st.seconds * settings.budgetPct / 100;
            if (secs == 0) { // budget 0 %: skip this step
                run.nextStep++;
                continue;
            }
            if (valves[st.valve].owner != OWNER_NONE) break; // valve busy: wait
            if (run.state == P_QUEUED) {
                run.state = P_RUNNING;
                log.add(clock, EV_PROG_START, (int16_t)(p + 1));
            }
            openValve(st.valve, (uint16_t)secs, (int8_t)p);
            run.active++;
            run.nextStep++;
        }

        if (run.active == 0 && run.nextStep >= pc.numSteps) { // every step done
            if (run.state == P_RUNNING) log.add(clock, EV_PROG_END, (int16_t)(p + 1));
            run.state = P_IDLE;
        }
    }
}

void Controller::serviceValves() {
    for (uint8_t v = 0; v < NUM_VALVES; v++) {
        ValveState& vs = valves[v];
        if (!vs.on) continue;
        if (vs.remaining > 0) vs.remaining--;
        if (vs.remaining == 0) {
            int8_t owner = vs.owner;
            closeValve(v, false);
            if (owner >= 0 && runs[owner].active > 0) runs[owner].active--;
        }
    }
}

// ---------------------------------------------------------------- valves
void Controller::openValve(uint8_t v, uint16_t seconds, int8_t owner) {
    valves[v].on = true;
    valves[v].remaining = seconds;
    valves[v].owner = owner;
    log.add(clock, EV_VALVE_ON, (int16_t)(v + 1));
}

void Controller::closeValve(uint8_t v, bool keepTime) {
    if (valves[v].on) log.add(clock, EV_VALVE_OFF, (int16_t)(v + 1));
    valves[v].on = false;
    if (!keepTime) {
        valves[v].remaining = 0;
        valves[v].owner = OWNER_NONE;
    }
}

bool Controller::manualValve(uint8_t v, uint16_t seconds) {
    if (v >= NUM_VALVES || seconds == 0) return false;
    if (valves[v].on) {
        valves[v].remaining = seconds;
        return true;
    } // extend a running valve
    if (valves[v].owner != OWNER_NONE || openCount() >= MAX_PARALLEL) return false;
    openValve(v, seconds, OWNER_MANUAL);
    log.add(clock, EV_MANUAL, (int16_t)(v + 1));
    driveOutputs();
    return true;
}

void Controller::stopProgram(uint8_t p) {
    if (p >= NUM_PROGRAMS) return;
    ProgramRun& run = runs[p];
    for (uint8_t v = 0; v < NUM_VALVES; v++)
        if (valves[v].owner == p) closeValve(v, false);
    if (run.state != P_IDLE) log.add(clock, EV_PROG_STOPPED, (int16_t)(p + 1));
    run.state = P_IDLE;
    run.active = 0;
    driveOutputs();
}

void Controller::stopAll() {
    for (uint8_t p = 0; p < NUM_PROGRAMS; p++) stopProgram(p);
    for (uint8_t v = 0; v < NUM_VALVES; v++) closeValve(v, false);
    driveOutputs();
}

uint8_t Controller::openCount() const {
    uint8_t n = 0;
    for (uint8_t v = 0; v < NUM_VALVES; v++) n = (uint8_t)(n + valves[v].on);
    return n;
}

uint16_t Controller::expectedFlow() const {
    uint16_t lpm = 0;
    for (uint8_t v = 0; v < NUM_VALVES; v++)
        if (valves[v].on) lpm = (uint16_t)(lpm + settings.valves[v].expectedLpm);
    return lpm;
}

// ---------------------------------------------------------------- flow protection
void Controller::checkFlow() {
    if (openCount() == 0) {
        highFlowTimer_ = 0;
        leakTimer_ = (flow_ > LEAK_LPM_LIMIT) ? (uint16_t)(leakTimer_ + 1) : 0;
        if (leakTimer_ == LEAK_SECONDS && alarm != ALARM_LEAK) {
            alarm = ALARM_LEAK;
            log.add(clock, EV_LEAK_ALARM, (int16_t)flow_);
        }
        return;
    }
    leakTimer_ = 0;
    uint16_t expected = expectedFlow();
    bool high = expected > 0 && (uint32_t)flow_ * 100 > (uint32_t)expected * HIGH_FLOW_PCT;
    highFlowTimer_ = high ? (uint16_t)(highFlowTimer_ + 1) : 0;
    if (highFlowTimer_ >= HIGH_FLOW_SECONDS) { // likely a burst pipe: shut everything
        alarm = ALARM_HIGH_FLOW;
        log.add(clock, EV_HIGH_FLOW, (int16_t)flow_);
        stopAll();
        highFlowTimer_ = 0;
    }
}

void Controller::clearAlarm() {
    if (alarm != ALARM_NONE) log.add(clock, EV_ALARM_CLEARED, 0);
    alarm = ALARM_NONE;
    leakTimer_ = highFlowTimer_ = 0;
    driveOutputs();
}

// ---------------------------------------------------------------- settings
void Controller::setBudget(uint16_t pct) {
    settings.budgetPct = pct > MAX_BUDGET_PCT ? MAX_BUDGET_PCT : pct;
    persist();
}

bool Controller::setProgramEnabled(uint8_t p, bool on) {
    if (p >= NUM_PROGRAMS) return false;
    settings.programs[p].enabled = on;
    persist();
    return true;
}

void Controller::factoryReset() {
    stopAll();
    loadFactoryDefaults(settings);
    log.add(clock, EV_DEFAULTS_LOADED, 0);
    persist();
}

void Controller::setClock(uint8_t day, uint16_t minute) {
    clock.day = (uint8_t)(day % 7);
    clock.minute = (uint16_t)(minute % (24 * 60));
    clock.second = 0;
}

void Controller::driveOutputs() {
    bool any = false;
    for (uint8_t v = 0; v < NUM_VALVES; v++) {
        hal_.setOutput((uint8_t)(OUT_VALVE_FIRST + v), valves[v].on);
        any = any || valves[v].on;
    }
    hal_.setOutput(OUT_PUMP, any);
    hal_.setOutput(OUT_MASTER, any);
    hal_.setOutput(OUT_ALARM_LED, alarm != ALARM_NONE);
}
