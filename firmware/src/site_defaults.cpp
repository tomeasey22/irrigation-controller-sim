/**
 * @file site_defaults.cpp
 * @brief Factory settings: an example nursery with tunnels, outdoor beds, a mist
 * bench and container stock. Kept apart from the scheduler so a different site
 * (or a test) can supply its own configuration without touching the logic.
 */
#include "site_defaults.h"
#include <stdio.h>

static void setName(char* dst, const char* src) { snprintf(dst, NAME_LEN, "%s", src); }

void loadFactoryDefaults(Settings& s) {
    memset(&s, 0, sizeof s); // zero padding too, so the CRC is repeatable
    s.budgetPct = 100;

    static const uint16_t lpm[NUM_VALVES] = {
        40, 40, 40, 40, 40, 40, 55, 55, 55, 55, 55, 55, 12, 12, 30, 30
    };
    for (uint8_t v = 0; v < NUM_VALVES; v++) {
        char n[NAME_LEN];
        snprintf(n, sizeof n, "Zone %02u", (unsigned)(v + 1));
        setName(s.valves[v].name, n);
        s.valves[v].expectedLpm = lpm[v];
    }

    struct Def {
        const char* name;
        uint8_t days; // bit 0 = Monday
        uint16_t starts[MAX_STARTS];
        uint8_t firstValve, count;
        uint16_t secs;
        uint8_t parallel;
        bool rain;
        uint16_t wind;
    };
    static const Def defs[NUM_PROGRAMS] = {
        { "Tunnels", 0x7F, { 6 * 60, 18 * 60, NO_START, NO_START }, 0, 6, 600, 2, false, 0 },
        { "Beds", 0x15, { 5 * 60 + 30, NO_START, NO_START, NO_START }, 6, 6, 900, 3, true, 30 },
        { "Mist bench", 0x7F, { 10 * 60, 12 * 60, 14 * 60, 16 * 60 }, 12, 2, 120, 2, false, 0 },
        { "Containers", 0x2A, { 7 * 60, NO_START, NO_START, NO_START }, 14, 2, 1200, 1, true, 0 },
        { "Program 5", 0x00, { NO_START, NO_START, NO_START, NO_START }, 0, 0, 0, 1, false, 0 },
        { "Program 6", 0x00, { NO_START, NO_START, NO_START, NO_START }, 0, 0, 0, 1, false, 0 },
    };
    for (uint8_t p = 0; p < NUM_PROGRAMS; p++) {
        ProgramConfig& pc = s.programs[p];
        const Def& d = defs[p];
        setName(pc.name, d.name);
        pc.enabled = d.count > 0;
        pc.dayMask = d.days;
        for (uint8_t i = 0; i < MAX_STARTS; i++) pc.starts[i] = d.starts[i];
        pc.numSteps = d.count;
        for (uint8_t i = 0; i < d.count; i++) {
            pc.steps[i].valve = (uint8_t)(d.firstValve + i);
            pc.steps[i].seconds = d.secs;
        }
        pc.parallel = d.parallel;
        pc.rainInhibit = d.rain;
        pc.windLimitKph = d.wind;
    }
}
