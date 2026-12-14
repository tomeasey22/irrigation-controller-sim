/**
 * @file site_defaults.cpp
 * @brief Factory settings: an example nursery with tunnels, outdoor beds, a mist
 * bench and container stock. Kept apart from the scheduler so a different site
 * (or a test) can supply its own configuration without touching the logic.
 */
#include "site_defaults.h"
#include <stdio.h>

static void setName(char* dst, const char* src) { snprintf(dst, NAME_LEN, "%s", src); }

// Fills a program grid: `rows` rows of `cols` consecutive zones starting at firstZone.
static void fillGrid(ProgramConfig& pc, uint8_t rows, uint8_t cols, uint8_t firstZone, uint16_t secs) {
    pc.rows = rows;
    uint8_t z = firstZone;
    for (uint8_t r = 0; r < rows; r++)
        for (uint8_t c = 0; c < cols; c++) {
            pc.grid[r][c].zone = z++;
            pc.grid[r][c].seconds = secs;
        }
}

static void noStarts(ProgramConfig& pc) {
    for (uint8_t i = 0; i < MAX_AUTO_STARTS; i++) pc.starts[i] = NO_START;
}

void loadFactoryDefaults(Settings& s) {
    memset(&s, 0, sizeof s); // zero padding too, so the CRC is repeatable

    Options& o = s.opt;
    o.programsInUse = 6;
    o.rainSwitch = 1;
    o.manualPercent = 100;
    o.suspendMode = 1;
    o.lowTankMsg = 1;
    o.autoDisableKey = 1;
    o.parallelPrograms = 2;
    o.parallelManual = 2;
    o.flowMeters = 1;
    o.flowTest = 1;
    o.advanceOnLow = 0;
    o.advanceOnHigh = 0;
    o.maxFaults = 3;
    o.startInputProg = 0;
    o.startInputMode = 0;
    o.backupPrograms = 2;

    for (uint8_t g = 0; g < NUM_GROUPS; g++) s.groupPercent[g] = 100;

    // Nominal zone flows (mL/s). Limits are set 40 % either side of nominal.
    static const uint16_t nominal[NUM_ZONES] = { 670, 670, 670, 670, 670, 670, 920, 920,
                                                 920, 920, 920, 920, 200, 200, 500, 500 };
    static const uint8_t group[NUM_ZONES] = { 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 3, 3, 4, 4 };
    for (uint8_t z = 0; z < NUM_ZONES; z++) {
        char n[NAME_LEN];
        snprintf(n, sizeof n, "Zone %02u", (unsigned)(z + 1));
        setName(s.zones[z].name, n);
        s.zones[z].lowMls = nominal[z] * 6u / 10u;
        s.zones[z].highMls = nominal[z] * 14u / 10u;
        s.zones[z].group = group[z];
        s.zones[z].pumps = z < 12 ? 1 : 2; // tunnels and beds on the main pump, the rest on pump 2
    }

    for (uint8_t p = 0; p < NUM_PROGRAMS; p++) {
        ProgramConfig& pc = s.programs[p];
        char n[NAME_LEN];
        snprintf(n, sizeof n, "Program %02u", (unsigned)(p + 1));
        setName(pc.name, n);
        pc.percent = 100;
        pc.skipDays = 1;
        noStarts(pc);
    }

    // P1 Tunnels: zones 1-6 in pairs, 10 min each, 06:00 and 18:00 every day.
    ProgramConfig* pc = &s.programs[0];
    setName(pc->name, "Tunnels");
    fillGrid(*pc, 3, 2, 1, 600);
    pc->enabled = true;
    pc->starts[0] = 6 * 60;
    pc->starts[1] = 18 * 60;
    pc->dayMode = DAYS_EVERY;

    // P2 Beds: zones 7-12 in threes, 15 min each, 05:30 Monday, Wednesday, Friday.
    // Outdoors, so it holds for rain and for wind above 30 km/h.
    pc = &s.programs[1];
    setName(pc->name, "Beds");
    fillGrid(*pc, 2, 3, 7, 900);
    pc->enabled = true;
    pc->starts[0] = 5 * 60 + 30;
    pc->dayMode = DAYS_WEEKDAYS;
    pc->dayMask = 0x15;
    pc->rainInhibit = true;
    pc->windLimitKph = 30;
    pc->zoneDelay = 5;

    // P3 Mist bench: zones 13 and 14 together for 2 min, cycling every 2 hours 10:00-16:00.
    pc = &s.programs[2];
    setName(pc->name, "Mist bench");
    fillGrid(*pc, 1, 2, 13, 120);
    pc->enabled = true;
    pc->dayMode = DAYS_EVERY;
    pc->cycleStart = 10 * 60;
    pc->cycleEnd = 16 * 60 + 1;
    pc->cycleGap = 120;

    // P4 Containers: zone 15 then zone 16, 20 min each, 07:00 on even days. Rain holds it.
    pc = &s.programs[3];
    setName(pc->name, "Containers");
    fillGrid(*pc, 2, 1, 15, 1200);
    pc->enabled = true;
    pc->starts[0] = 7 * 60;
    pc->dayMode = DAYS_EVEN;
    pc->rainInhibit = true;

    // P5 Feed tunnels: tunnels again for 3 min every third day, as a separate feed run.
    pc = &s.programs[4];
    setName(pc->name, "Feed run");
    fillGrid(*pc, 3, 2, 1, 180);
    pc->enabled = false;
    pc->starts[0] = 14 * 60;
    pc->dayMode = DAYS_SKIP;
    pc->skipDays = 2;

    s.pumps[0].primeSeconds = 5;
    s.pumps[1].primeSeconds = 0;

    s.meter.type = METER_ROTOR;
#ifdef MWC_KIT_DEFAULTS
    s.meter.kFactor = 450; // YF-S201: its makers quote about 450 pulses per litre
#else
    s.meter.kFactor = 10; // 10 pulses per litre = 100 mL per pulse
#endif
    s.meter.testDelay = 15;
    s.meter.leakMls = 100;

#ifdef MWC_KIT_DEFAULTS
    // Desk kit (docs/HARDWARE.md): one YF-S201 paddle sensor, usually dry on a desk or
    // fed from a garden tap; calibrate its K-factor with a jug. The flow test starts off
    // so a dry demo does not trip flow faults; turn it on with option 29 for a wet test.
    // Limits of 0.10 to 0.50 L/s (6 to 30 L/min) suit a garden tap.
    o.flowTest = 0;
    for (uint8_t z = 0; z < NUM_ZONES; z++) {
        s.zones[z].lowMls = 100;
        s.zones[z].highMls = 500;
    }
#endif
}
