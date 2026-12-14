/**
 * @file controller.cpp
 * @brief Scheduler, program state machine, pumps, inputs, flow monitoring and outputs.
 */
#include "controller.h"
#include "settings.h"
#include "site_defaults.h"

const char* eventName(uint8_t code) {
    static const char* const names[EV_COUNT] = {
        "Power up",   "Program start", "Program end",   "Program stopped", "Zone on",
        "Zone off",   "Rain hold",     "Wind hold",     "Resumed",         "LEAK",
        "FLOW STOP",  "Manual run",    "Alarm cleared", "Queued",          "Defaults loaded",
        "NV error",   "Start skipped", "Low flow",      "High flow",       "Suspend",
        "Advance",    "Pump on",       "Pump off",      "Auto disabled",   "Auto enabled",
        "Start input"
    };
    return code < EV_COUNT ? names[code] : "?";
}

// ---------------------------------------------------------------- options table
const uint8_t OPTION_NUMBERS[] = { 6, 7, 8, 9, 10, 11, 20, 21, 28, 29, 30, 31, 32, 40, 41, 48 };
const uint8_t OPTION_COUNT = sizeof(OPTION_NUMBERS) / sizeof(OPTION_NUMBERS[0]);

const char* optionName(uint8_t n) {
    switch (n) {
    case 6:
        return "Programs";
    case 7:
        return "Rain switch";
    case 8:
        return "Manual percent";
    case 9:
        return "Suspend input";
    case 10:
        return "Low tank msg";
    case 11:
        return "Auto disable";
    case 20:
        return "Parallel progs";
    case 21:
        return "Parallel manual";
    case 28:
        return "Flow meters";
    case 29:
        return "Flow test";
    case 30:
        return "Advance low";
    case 31:
        return "Advance high";
    case 32:
        return "Max faults";
    case 40:
        return "Start input prog";
    case 41:
        return "Start input mode";
    case 48:
        return "Back-up progs";
    default:
        return nullptr;
    }
}

// Maps an option number to its field and range. Returns nullptr if it does not exist.
static uint8_t* option8(Options& o, uint8_t n, uint16_t& lo, uint16_t& hi) {
    lo = 0;
    hi = 1;
    switch (n) {
    case 6:
        lo = 1;
        hi = NUM_PROGRAMS;
        return &o.programsInUse;
    case 7:
        return &o.rainSwitch;
    case 9:
        hi = 2;
        return &o.suspendMode;
    case 10:
        return &o.lowTankMsg;
    case 11:
        return &o.autoDisableKey;
    case 20:
        hi = 6;
        return &o.parallelPrograms;
    case 21:
        lo = 1;
        hi = 4;
        return &o.parallelManual;
    case 28:
        return &o.flowMeters;
    case 29:
        return &o.flowTest;
    case 30:
        return &o.advanceOnLow;
    case 31:
        return &o.advanceOnHigh;
    case 32:
        hi = 99;
        return &o.maxFaults;
    case 40:
        hi = NUM_PROGRAMS;
        return &o.startInputProg;
    case 41:
        return &o.startInputMode;
    case 48:
        hi = 4;
        return &o.backupPrograms;
    default:
        return nullptr;
    }
}

// ---------------------------------------------------------------- set-up
Controller::Controller(Hal& hal)
    : alarm(ALARM_NONE), hal_(hal), lastMs_(0), rain_(false), wind_(0), suspendIn_(false), startIn_(false),
      queueSeq_(0) {
    memset(&settings, 0, sizeof settings);
    memset(&clock, 0, sizeof clock);
    log.clear();
    zoneLog.clear();
    faultLog.clear();
    resetRunState();
}

void Controller::begin() {
    log.clear();
    zoneLog.clear();
    faultLog.clear();
    clock.day = 0;
    clock.minute = 6 * 60;
    clock.second = 0;
    clock.count14 = 1;
    clock.dayNumber = 0;
    resetRunState();
    alarm = ALARM_NONE;
    lastMs_ = hal_.millis();
    flow.lastPulses = hal_.flowPulses();
    log.add(clock, EV_POWER_UP, 0);

    // A blank or corrupt block (first boot, or a write cut short by a power
    // failure) must never leave the controller without programs.
    if (!loadSettings(hal_, settings)) {
        loadFactoryDefaults(settings);
        log.add(clock, EV_DEFAULTS_LOADED, 0);
        commit();
    }
    driveOutputs();
}

void Controller::resetRunState() {
    for (uint8_t z = 0; z < NUM_ZONES; z++) {
        memset(&zones[z], 0, sizeof zones[z]);
        zones[z].owner = OWNER_NONE;
    }
    for (uint8_t p = 0; p < NUM_PROGRAMS; p++) memset(&runs[p], 0, sizeof runs[p]);
    memset(pumps, 0, sizeof pumps);
    memset(&flow, 0, sizeof flow);
    suspendIn_ = startIn_ = false;
    queueSeq_ = 0;
}

void Controller::commit() {
    if (!saveSettings(hal_, settings)) fault(EV_NV_ERROR, 0);
}

void Controller::fault(uint8_t code, int16_t arg) {
    log.add(clock, code, arg);
    faultLog.add(clock, code, arg);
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
            clock.count14 = (uint8_t)(clock.count14 % 14 + 1);
            clock.dayNumber++;
            newDay();
        }
    }
    readSensors();
    if (newMinute && !settings.autoDisabled) checkStarts();
    servicePumps(); // priming and manual pump countdown
    serviceZones(); // count down open zones, close finished ones
    runPrograms();  // queue, holds, rows
    updatePumps();  // pumps on and off; open waiting zones once primed
    checkFlow();
    driveOutputs();
}

void Controller::newDay() {
    flow.dailyL = 0;
    flow.faults = 0;
}

void Controller::readSensors() {
    const Options& o = settings.opt;
    rain_ = o.rainSwitch && hal_.readInput(IN_RAIN);
    wind_ = hal_.windSpeedKph();

    // Flow: pulses this second go into a 10-second window, so a meter giving a
    // pulse every few seconds still produces a steady reading.
    uint32_t pulses = hal_.flowPulses();
    uint32_t delta = pulses - flow.lastPulses;
    flow.lastPulses = pulses;
    flow.window[flow.idx] = delta;
    flow.idx = (uint8_t)((flow.idx + 1) % FLOW_WINDOW);
    uint64_t sum = 0;
    for (uint8_t i = 0; i < FLOW_WINDOW; i++) sum += flow.window[i];
    flow.mls = pulsesToMl(sum) / FLOW_WINDOW;

    uint64_t ml = pulsesToMl(delta);
    flow.mlAcc += (uint32_t)ml;
    flow.dailyL += flow.mlAcc / 1000;
    flow.totalL += flow.mlAcc / 1000;
    flow.mlAcc %= 1000;

    // Share this second's volume between open zones in proportion to their nominal flow.
    uint64_t nominalSum = 0;
    for (uint8_t z = 0; z < NUM_ZONES; z++)
        if (zones[z].on) nominalSum += (settings.zones[z].lowMls + settings.zones[z].highMls) / 2;
    if (nominalSum > 0)
        for (uint8_t z = 0; z < NUM_ZONES; z++)
            if (zones[z].on)
                zones[z].ml += (uint32_t)(ml * ((settings.zones[z].lowMls + settings.zones[z].highMls) / 2) /
                                          nominalSum);

    // Suspend input: suspend (hold, keep time) or stop, depending on option 9.
    bool s = hal_.readInput(IN_SUSPEND) && o.suspendMode != 0;
    if (s && !suspendIn_) {
        log.add(clock, EV_SUSPEND, 0);
        if (o.suspendMode == 2) stopAll();
    }
    suspendIn_ = s;

    // Start input: once per closure, or repeatedly while closed (option 41).
    bool st = hal_.readInput(IN_START);
    if (o.startInputProg > 0) {
        uint8_t p = (uint8_t)(o.startInputProg - 1);
        bool edge = st && !startIn_;
        bool held = st && o.startInputMode == 1 && runs[p].state == P_IDLE;
        if ((edge || held) && startProgram(p)) log.add(clock, EV_START_INPUT, (int16_t)(p + 1));
    }
    startIn_ = st;
}

// ---------------------------------------------------------------- scheduling
bool Controller::dayMatches(const ProgramConfig& pc) const {
    switch (pc.dayMode) {
    case DAYS_EVERY:
        return true;
    case DAYS_WEEKDAYS:
        return (pc.dayMask & (1 << clock.day)) != 0;
    case DAYS_ODD:
        return (clock.count14 & 1) == 1;
    case DAYS_EVEN:
        return (clock.count14 & 1) == 0;
    case DAYS_SKIP:
        return clock.dayNumber % (uint32_t)(pc.skipDays + 1) == 0;
    default:
        return false;
    }
}

void Controller::checkStarts() {
    for (uint8_t p = 0; p < settings.opt.programsInUse && p < NUM_PROGRAMS; p++) {
        const ProgramConfig& pc = settings.programs[p];
        if (!pc.enabled || pc.rows == 0 || !dayMatches(pc)) continue;
        bool due = false;
        for (uint8_t s = 0; s < MAX_AUTO_STARTS; s++)
            if (pc.starts[s] == clock.minute) due = true;
        if (pc.cycleGap && clock.minute >= pc.cycleStart && clock.minute < pc.cycleEnd &&
            (clock.minute - pc.cycleStart) % pc.cycleGap == 0)
            due = true;
        if (due && !startProgram(p)) log.add(clock, EV_START_SKIPPED, (int16_t)(p + 1));
    }
}

uint32_t Controller::effectiveSeconds(uint8_t p, const Cell& c) const {
    if (c.zone == 0 || c.zone > NUM_ZONES) return 0;
    uint8_t g = settings.zones[c.zone - 1].group;
    uint64_t gp = (g >= 1 && g <= NUM_GROUPS) ? settings.groupPercent[g - 1] : 100;
    uint64_t s = (uint64_t)c.seconds * settings.opt.manualPercent * settings.programs[p].percent * gp;
    s /= 1000000u;
    return s > 0xFFFF ? 0xFFFF : (uint32_t)s;
}

bool Controller::hasWork(uint8_t p) const {
    const ProgramConfig& pc = settings.programs[p];
    for (uint8_t r = 0; r < pc.rows && r < MAX_ROWS; r++)
        for (uint8_t c = 0; c < MAX_COLS; c++)
            if (effectiveSeconds(p, pc.grid[r][c]) > 0) return true;
    return false;
}

uint8_t Controller::parallelLimit() const {
    return settings.opt.parallelPrograms == 0 ? 1 : settings.opt.parallelPrograms;
}

uint8_t Controller::runningCount() const {
    uint8_t n = 0;
    for (uint8_t p = 0; p < NUM_PROGRAMS; p++)
        if (runs[p].state == P_RUNNING || runs[p].state == P_PAUSED) n++;
    return n;
}

uint8_t Controller::queuedCount() const {
    uint8_t n = 0;
    for (uint8_t p = 0; p < NUM_PROGRAMS; p++)
        if (runs[p].state == P_QUEUED) n++;
    return n;
}

bool Controller::startProgram(uint8_t p) {
    if (p >= NUM_PROGRAMS || p >= settings.opt.programsInUse) return false;
    if (runs[p].state != P_IDLE) return false; // already active
    if (!hasWork(p)) return false;             // empty, or 0 % (manual: 0 % stops it running)
    if (suspendIn_ && settings.opt.suspendMode == 2) return false;
    // A start with no free slot may wait in the back-up queue (option 48), if there is room.
    if (runningCount() >= parallelLimit() && queuedCount() >= settings.opt.backupPrograms) return false;
    ProgramRun& run = runs[p];
    run.state = P_QUEUED;
    run.row = 0;
    run.rowStarted = false;
    run.delayLeft = 0;
    run.queuedAt = ++queueSeq_;
    log.add(clock, EV_QUEUED, (int16_t)(p + 1));
    return true;
}

bool Controller::isHeld(uint8_t p) const {
    const ProgramConfig& pc = settings.programs[p];
    if (pc.rainInhibit && rain_) return true;
    if (pc.windLimitKph && wind_ > pc.windLimitKph) return true;
    if (suspendIn_ && settings.opt.suspendMode == 1) return true;
    return false;
}

// Program state machine:  IDLE -> QUEUED -> RUNNING <-> PAUSED -> IDLE
void Controller::runPrograms() {
    // 1. promote waiting programs, oldest first, while a slot is free
    while (runningCount() < parallelLimit()) {
        int8_t next = -1;
        for (uint8_t p = 0; p < NUM_PROGRAMS; p++)
            if (runs[p].state == P_QUEUED && (next < 0 || runs[p].queuedAt < runs[next].queuedAt))
                next = (int8_t)p;
        if (next < 0) break;
        runs[next].state = P_RUNNING;
        log.add(clock, EV_PROG_START, (int16_t)(next + 1));
    }

    // 2. holds, resumes and row sequencing
    for (uint8_t p = 0; p < NUM_PROGRAMS; p++) {
        ProgramRun& run = runs[p];
        if (run.state != P_RUNNING && run.state != P_PAUSED) continue;
        const ProgramConfig& pc = settings.programs[p];

        if (isHeld(p)) {
            if (run.state == P_RUNNING) {
                for (uint8_t z = 0; z < NUM_ZONES; z++)
                    if (zones[z].owner == p && (zones[z].on || zones[z].pending)) holdZone(z);
                run.state = P_PAUSED;
                uint8_t why = (pc.rainInhibit && rain_)                      ? EV_RAIN_HOLD
                              : (pc.windLimitKph && wind_ > pc.windLimitKph) ? EV_WIND_HOLD
                                                                             : EV_SUSPEND;
                log.add(clock, why, (int16_t)(p + 1));
            }
            continue;
        }
        if (run.state == P_PAUSED) {
            run.state = P_RUNNING;
            log.add(clock, EV_RESUME, (int16_t)(p + 1));
            for (uint8_t z = 0; z < NUM_ZONES; z++)
                if (zones[z].owner == p && !zones[z].on && zones[z].remaining > 0) zones[z].pending = true;
        }
        stepProgram(p);
    }
}

// Moves a running program through its rows. A row ends when every zone in it
// has finished; the next row starts after the program's zone delay.
void Controller::stepProgram(uint8_t p) {
    ProgramRun& run = runs[p];
    const ProgramConfig& pc = settings.programs[p];
    for (uint8_t guard = 0; guard <= MAX_ROWS; guard++) {
        if (!run.rowStarted) {
            if (run.delayLeft > 0 && --run.delayLeft > 0) return;
            if (run.row >= pc.rows) {
                endProgram(p);
                return;
            }
            if (!startRow(p)) return; // a zone in the row is busy: try again next second
            if (run.rowStarted) return;
            continue; // whole row was 0 s and skipped
        }
        if (programBusy(p)) return;
        run.row++;
        run.rowStarted = false;
        run.delayLeft = pc.zoneDelay;
        if (run.delayLeft > 0) return;
    }
}

bool Controller::startRow(uint8_t p) {
    ProgramRun& run = runs[p];
    const ProgramConfig& pc = settings.programs[p];
    const Cell* row = pc.grid[run.row];
    bool any = false;
    for (uint8_t c = 0; c < MAX_COLS; c++) {
        if (effectiveSeconds(p, row[c]) == 0) continue;
        any = true;
        if (zones[row[c].zone - 1].owner != OWNER_NONE) return false;
    }
    if (!any) {
        run.row++;
        return true;
    }
    for (uint8_t c = 0; c < MAX_COLS; c++) {
        uint32_t secs = effectiveSeconds(p, row[c]);
        if (secs > 0) requestZone((uint8_t)(row[c].zone - 1), (uint16_t)secs, (int8_t)p);
    }
    run.rowStarted = true;
    return true;
}

bool Controller::programBusy(uint8_t p) const {
    for (uint8_t z = 0; z < NUM_ZONES; z++)
        if (zones[z].owner == p) return true;
    return false;
}

void Controller::endProgram(uint8_t p) {
    runs[p].state = P_IDLE;
    runs[p].rowStarted = false;
    log.add(clock, EV_PROG_END, (int16_t)(p + 1));
}

bool Controller::advanceProgram(uint8_t p) {
    if (p >= NUM_PROGRAMS || runs[p].state != P_RUNNING) return false;
    for (uint8_t z = 0; z < NUM_ZONES; z++)
        if (zones[z].owner == p) finishZone(z);
    ProgramRun& run = runs[p];
    run.row++;
    run.rowStarted = false;
    run.delayLeft = 0;
    log.add(clock, EV_ADVANCE, (int16_t)(p + 1));
    // Request the next row straight away, so a pump shared by both rows keeps
    // running instead of stopping and priming again.
    if (run.row >= settings.programs[p].rows)
        endProgram(p);
    else
        stepProgram(p);
    updatePumps();
    driveOutputs();
    return true;
}

void Controller::stopProgram(uint8_t p) {
    if (p >= NUM_PROGRAMS) return;
    for (uint8_t z = 0; z < NUM_ZONES; z++)
        if (zones[z].owner == p) finishZone(z);
    if (runs[p].state != P_IDLE) log.add(clock, EV_PROG_STOPPED, (int16_t)(p + 1));
    runs[p].state = P_IDLE;
    runs[p].rowStarted = false;
    updatePumps();
    driveOutputs();
}

void Controller::stopAll() {
    for (uint8_t p = 0; p < NUM_PROGRAMS; p++) stopProgram(p);
    for (uint8_t z = 0; z < NUM_ZONES; z++)
        if (zones[z].owner != OWNER_NONE) finishZone(z);
    for (uint8_t i = 0; i < NUM_PUMPS; i++) pumps[i].manualLeft = 0;
    updatePumps();
    driveOutputs();
}

// ---------------------------------------------------------------- zones
void Controller::requestZone(uint8_t z, uint16_t seconds, int8_t owner) {
    ZoneState& zs = zones[z];
    zs.owner = owner;
    zs.remaining = seconds;
    zs.pending = true;
    zs.on = false;
    zs.ran = 0;
    zs.ml = 0;
}

void Controller::openZone(uint8_t z) {
    ZoneState& zs = zones[z];
    if (zs.ran == 0) {
        zs.startDay = clock.day;
        zs.startMinute = clock.minute;
    }
    zs.on = true;
    zs.pending = false;
    flow.holdOff = settings.meter.testDelay;
    log.add(clock, EV_ZONE_ON, (int16_t)(z + 1));
}

void Controller::holdZone(uint8_t z) {
    ZoneState& zs = zones[z];
    if (zs.on) {
        log.add(clock, EV_ZONE_OFF, (int16_t)(z + 1));
        flow.holdOff = settings.meter.testDelay;
    }
    zs.on = false;
    zs.pending = false; // keeps owner and remaining time
}

void Controller::finishZone(uint8_t z) {
    ZoneState& zs = zones[z];
    if (zs.on) {
        log.add(clock, EV_ZONE_OFF, (int16_t)(z + 1));
        flow.holdOff = settings.meter.testDelay;
    }
    if (zs.ran > 0) {
        ZoneRun r;
        r.zone = (uint8_t)(z + 1);
        r.program = zs.owner >= 0 ? (uint8_t)(zs.owner + 1) : 0;
        r.day = zs.startDay;
        r.minute = zs.startMinute;
        r.seconds = zs.ran;
        r.litres = zs.ml / 1000;
        zoneLog.push(r);
    }
    zs.on = false;
    zs.pending = false;
    zs.remaining = 0;
    zs.ran = 0;
    zs.ml = 0;
    zs.owner = OWNER_NONE;
}

void Controller::serviceZones() {
    for (uint8_t z = 0; z < NUM_ZONES; z++) {
        ZoneState& zs = zones[z];
        if (!zs.on) continue;
        if (zs.remaining > 0) zs.remaining--;
        zs.ran++;
        if (zs.remaining == 0) finishZone(z);
    }
}

bool Controller::manualZone(uint8_t z, uint16_t seconds) {
    if (z >= NUM_ZONES || seconds == 0) return false;
    ZoneState& zs = zones[z];
    if (zs.owner == OWNER_MANUAL) { // extend a manual run
        zs.remaining = seconds;
        return true;
    }
    if (zs.owner != OWNER_NONE) return false;
    if (openCount() + pendingCount() >= MAX_OPEN_ZONES) return false;
    // Option 21: only a few manual zones may run alongside a program.
    if (runningCount() > 0) {
        uint8_t manual = 0;
        for (uint8_t i = 0; i < NUM_ZONES; i++)
            if (zones[i].owner == OWNER_MANUAL) manual++;
        uint8_t limit = settings.opt.parallelManual == 0 ? 1 : settings.opt.parallelManual;
        if (manual >= limit) return false;
    }
    requestZone(z, seconds, OWNER_MANUAL);
    log.add(clock, EV_MANUAL, (int16_t)(z + 1));
    updatePumps();
    driveOutputs();
    return true;
}

uint8_t Controller::openCount() const {
    uint8_t n = 0;
    for (uint8_t z = 0; z < NUM_ZONES; z++)
        if (zones[z].on) n++;
    return n;
}

uint8_t Controller::pendingCount() const {
    uint8_t n = 0;
    for (uint8_t z = 0; z < NUM_ZONES; z++)
        if (zones[z].pending) n++;
    return n;
}

// ---------------------------------------------------------------- pumps
bool Controller::startPump(uint8_t pump, uint16_t seconds) {
    if (pump >= NUM_PUMPS) return false;
    pumps[pump].manualLeft = seconds;
    updatePumps();
    driveOutputs();
    return true;
}

void Controller::servicePumps() {
    for (uint8_t i = 0; i < NUM_PUMPS; i++) {
        if (pumps[i].on && pumps[i].primeLeft > 0) pumps[i].primeLeft--;
        if (pumps[i].manualLeft > 0) pumps[i].manualLeft--;
    }
}

bool Controller::pumpsReady(uint8_t z) const {
    for (uint8_t i = 0; i < NUM_PUMPS; i++)
        if ((settings.zones[z].pumps & (1 << i)) && (!pumps[i].on || pumps[i].primeLeft > 0)) return false;
    return true;
}

// A pump runs while any zone assigned to it is open or waiting to open. Zones
// wait until every pump they need has finished priming.
void Controller::updatePumps() {
    for (uint8_t i = 0; i < NUM_PUMPS; i++) {
        bool need = pumps[i].manualLeft > 0;
        for (uint8_t z = 0; z < NUM_ZONES; z++)
            if ((zones[z].on || zones[z].pending) && (settings.zones[z].pumps & (1 << i))) need = true;
        if (need && !pumps[i].on) {
            pumps[i].on = true;
            pumps[i].primeLeft = settings.pumps[i].primeSeconds;
            log.add(clock, EV_PUMP_ON, (int16_t)(i + 1));
        } else if (!need && pumps[i].on) {
            pumps[i].on = false;
            pumps[i].primeLeft = 0;
            log.add(clock, EV_PUMP_OFF, (int16_t)(i + 1));
        }
    }
    for (uint8_t z = 0; z < NUM_ZONES; z++)
        if (zones[z].pending && openCount() < MAX_OPEN_ZONES && pumpsReady(z)) openZone(z);
}

// ---------------------------------------------------------------- flow monitoring
uint32_t Controller::pulsesToMl(uint64_t pulses) const {
    if (settings.meter.type == METER_ROTOR)
        return (uint32_t)(pulses * 1000u / (settings.meter.kFactor ? settings.meter.kFactor : 1));
    return (uint32_t)(pulses * mlPerPulse());
}

uint32_t Controller::mlPerPulse() const {
    switch (settings.meter.type) {
    case METER_VOL1:
        return 1000;
    case METER_VOL10:
        return 10000;
    case METER_VOL100:
        return 100000;
    case METER_VOL1000:
        return 1000000;
    default:
        return 1000u / (settings.meter.kFactor ? settings.meter.kFactor : 1);
    }
}

uint32_t Controller::expectedLowMls() const {
    uint32_t s = 0;
    for (uint8_t z = 0; z < NUM_ZONES; z++)
        if (zones[z].on) s += settings.zones[z].lowMls;
    return s;
}

uint32_t Controller::expectedHighMls() const {
    uint32_t s = 0;
    for (uint8_t z = 0; z < NUM_ZONES; z++)
        if (zones[z].on) s += settings.zones[z].highMls;
    return s;
}

void Controller::checkFlow() {
    const Options& o = settings.opt;
    if (!o.flowMeters) {
        flow.leakTimer = 0;
        flow.outOfRange = 0;
        return;
    }
    if (openCount() == 0) {
        flow.outOfRange = 0;
        flow.leakTimer = flow.mls > settings.meter.leakMls ? (uint16_t)(flow.leakTimer + 1) : 0;
        if (flow.leakTimer == LEAK_SECONDS) {
            if (alarm == ALARM_NONE) alarm = ALARM_LEAK;
            fault(EV_LEAK, (int16_t)(flow.mls / 10));
        }
        return;
    }
    flow.leakTimer = 0;
    if (flow.holdOff > 0) { // let the reading settle after a zone change
        flow.holdOff--;
        flow.outOfRange = 0;
        return;
    }
    if (!o.flowTest) return;
    bool low = flow.mls < expectedLowMls();
    bool high = flow.mls > expectedHighMls();
    if (!low && !high) {
        flow.outOfRange = 0;
        return;
    }
    if (++flow.outOfRange < FLOW_CONFIRM) return;
    flow.outOfRange = 0;
    flow.faults++;
    fault(low ? EV_LOW_FLOW : EV_HIGH_FLOW, (int16_t)(flow.mls / 10));
    flow.holdOff = settings.meter.testDelay;
    if (o.maxFaults && flow.faults >= o.maxFaults) { // persistent fault, e.g. a burst main
        alarm = ALARM_FLOW;
        fault(EV_FLOW_STOP, flow.faults);
        stopAll();
        return;
    }
    if ((low && o.advanceOnLow) || (high && o.advanceOnHigh))
        for (uint8_t p = 0; p < NUM_PROGRAMS; p++) {
            bool owns = false;
            for (uint8_t z = 0; z < NUM_ZONES; z++)
                if (zones[z].on && zones[z].owner == p) owns = true;
            if (owns) advanceProgram(p);
        }
}

void Controller::clearAlarm() {
    if (alarm != ALARM_NONE) log.add(clock, EV_ALARM_CLEARED, 0);
    alarm = ALARM_NONE;
    flow.faults = 0;
    flow.leakTimer = 0;
    flow.outOfRange = 0;
    driveOutputs();
}

void Controller::clearVolume(bool daily, bool total) {
    if (daily) flow.dailyL = 0;
    if (total) flow.totalL = 0;
}

// ---------------------------------------------------------------- settings
void Controller::setManualPercent(uint16_t pct) {
    settings.opt.manualPercent = pct > MAX_PERCENT ? MAX_PERCENT : pct;
    commit();
}

bool Controller::setProgramPercent(uint8_t p, uint16_t pct) {
    if (p >= NUM_PROGRAMS) return false;
    settings.programs[p].percent = pct > MAX_PERCENT ? MAX_PERCENT : pct;
    commit();
    return true;
}

bool Controller::setGroupPercent(uint8_t g, uint16_t pct) {
    if (g < 1 || g > NUM_GROUPS) return false;
    settings.groupPercent[g - 1] = pct > MAX_PERCENT ? MAX_PERCENT : pct;
    commit();
    return true;
}

bool Controller::setProgramEnabled(uint8_t p, bool on) {
    if (p >= NUM_PROGRAMS) return false;
    settings.programs[p].enabled = on;
    commit();
    return true;
}

bool Controller::setAutoDisabled(bool on) {
    if (!settings.opt.autoDisableKey) return false;
    if ((settings.autoDisabled != 0) == on) return true;
    settings.autoDisabled = on;
    log.add(clock, on ? EV_AUTO_DISABLED : EV_AUTO_ENABLED, 0);
    commit();
    return true;
}

bool Controller::getOption(uint8_t n, uint16_t& value, uint16_t& lo, uint16_t& hi) const {
    if (n == 8) {
        lo = 0;
        hi = MAX_PERCENT;
        value = settings.opt.manualPercent;
        return true;
    }
    Options copy = settings.opt; // option8 needs a non-const reference
    const uint8_t* f = option8(copy, n, lo, hi);
    if (!f) return false;
    value = *f;
    return true;
}

bool Controller::setOption(uint8_t n, uint16_t value) {
    if (n == 8) {
        if (value > MAX_PERCENT) return false;
        setManualPercent(value);
        return true;
    }
    uint16_t lo, hi;
    uint8_t* f = option8(settings.opt, n, lo, hi);
    if (!f || value < lo || value > hi) return false;
    *f = (uint8_t)value;
    commit();
    return true;
}

void Controller::factoryReset() {
    stopAll();
    loadFactoryDefaults(settings);
    log.add(clock, EV_DEFAULTS_LOADED, 0);
    commit();
}

void Controller::setClock(uint8_t day, uint16_t minute) {
    clock.day = (uint8_t)(day % 7);
    clock.minute = (uint16_t)(minute % (24 * 60));
    clock.second = 0;
}

void Controller::setCount14(uint8_t c) {
    if (c >= 1 && c <= 14) clock.count14 = c;
}

void Controller::driveOutputs() {
    for (uint8_t z = 0; z < NUM_ZONES; z++) hal_.setOutput((uint8_t)(OUT_ZONE_FIRST + z), zones[z].on);
    hal_.setOutput(OUT_PUMP1, pumps[0].on);
    hal_.setOutput(OUT_PUMP2, pumps[1].on);
    hal_.setOutput(OUT_ALARM_LED, alarm != ALARM_NONE);
}
