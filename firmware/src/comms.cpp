/**
 * @file comms.cpp
 * @brief Parser and JSON replies for the command protocol.
 *
 * Replies are built with snprintf into a caller-supplied buffer: no heap, and a
 * reply that would overflow is truncated rather than corrupting memory.
 */
#include "comms.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char* const DAYS[7] = { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun" };
static const char STATE_CH[4] = { 'I', 'Q', 'R', 'P' }; // idle, queued, running, paused
static const char* const DAY_MODES[5] = { "every", "weekdays", "odd", "even", "skip" };

void formatTime(const Clock& c, char* out, size_t len) {
    snprintf(out, len, "%s %02u:%02u:%02u", DAYS[c.day % 7], (unsigned)(c.minute / 60),
             (unsigned)(c.minute % 60), (unsigned)c.second);
}

void formatLps(uint32_t mls, char* out, size_t len) {
    snprintf(out, len, "%lu.%02lu", (unsigned long)(mls / 1000), (unsigned long)((mls % 1000) / 10));
}

static const char* alarmName(Alarm a) {
    return a == ALARM_LEAK ? "leak" : a == ALARM_FLOW ? "flow_stop" : "none";
}

// Appends to a reply being built, tracking the used length and never overflowing.
// The format attribute lets GCC and Clang check each call's arguments against its format string.
static void append(char* out, size_t len, size_t& used, const char* fmt, ...)
    __attribute__((format(printf, 4, 5)));
static void append(char* out, size_t len, size_t& used, const char* fmt, ...) {
    if (used >= len) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(out + used, len - used, fmt, ap);
    va_end(ap);
    if (n > 0) used += (size_t)n;
}

// Reads an unsigned number from the i-th word (0 = the command). Returns false if absent.
static bool word(const char* buf, int i, unsigned& v) {
    const char* p = buf;
    for (int w = 0; w <= i; w++) {
        while (*p == ' ') p++;
        if (!*p) return false;
        if (w == i) {
            if (!isdigit((unsigned char)*p)) return false;
            char* end;
            unsigned long x = strtoul(p, &end, 10);
            if (*end && *end != ' ' && *end != ':') return false;
            v = (unsigned)x;
            return true;
        }
        while (*p && *p != ' ') p++;
    }
    return false;
}

static void ok(char* out, size_t len, bool good) {
    snprintf(out, len, "{\"ok\":%s}", good ? "true" : "false");
}

bool Comms::handleLine(const char* line, char* out, size_t len) {
    if (len == 0) return false;
    char buf[64];
    snprintf(buf, sizeof buf, "%s", line);
    for (char* p = buf; *p; p++) *p = (char)toupper((unsigned char)*p);

    char cmd[12] = { 0 }, arg[12] = { 0 };
    if (sscanf(buf, "%11s", cmd) != 1) {
        snprintf(out, len, "{\"err\":\"empty\"}");
        return false;
    }
    unsigned a = 0, b = 0, c = 0;
    bool has1 = word(buf, 1, a), has2 = word(buf, 2, b);
    Controller& k = ctl_;

    if (!strcmp(cmd, "STATUS")) {
        status(out, len);
        return true;
    }
    if (!strcmp(cmd, "PROG") && has1 && a >= 1 && a <= NUM_PROGRAMS) {
        program((uint8_t)(a - 1), out, len);
        return true;
    }
    if (!strcmp(cmd, "ZONE") && has1 && a >= 1 && a <= NUM_ZONES) {
        zone((uint8_t)(a - 1), out, len);
        return true;
    }
    if (!strcmp(cmd, "START") && has1 && a >= 1 && a <= NUM_PROGRAMS) {
        snprintf(out, len, "{\"ok\":%s,\"prog\":%u}", k.startProgram((uint8_t)(a - 1)) ? "true" : "false", a);
        return true;
    }
    if (!strcmp(cmd, "STOP") && sscanf(buf, "%*s %11s", arg) == 1) {
        if (!strcmp(arg, "ALL")) {
            k.stopAll();
            snprintf(out, len, "{\"ok\":true,\"stopped\":\"all\"}");
            return true;
        }
        if (has1 && a >= 1 && a <= NUM_PROGRAMS) {
            k.stopProgram((uint8_t)(a - 1));
            snprintf(out, len, "{\"ok\":true,\"stopped\":%u}", a);
            return true;
        }
    }
    if (!strcmp(cmd, "NEXT") && has1 && a >= 1 && a <= NUM_PROGRAMS) {
        ok(out, len, k.advanceProgram((uint8_t)(a - 1)));
        return true;
    }
    if (!strcmp(cmd, "MAN") && has1 && has2 && a >= 1 && a <= NUM_ZONES && b <= 0xFFFF) {
        bool good = k.manualZone((uint8_t)(a - 1), (uint16_t)b);
        snprintf(out, len, "{\"ok\":%s,\"zone\":%u,\"secs\":%u}", good ? "true" : "false", a, b);
        return true;
    }
    if (!strcmp(cmd, "PUMP") && has1 && has2 && a >= 1 && a <= NUM_PUMPS && b <= 0xFFFF) {
        ok(out, len, k.startPump((uint8_t)(a - 1), (uint16_t)b));
        return true;
    }
    if (!strcmp(cmd, "ENABLE") && has1 && has2 && a >= 1 && a <= NUM_PROGRAMS && b <= 1) {
        k.setProgramEnabled((uint8_t)(a - 1), b == 1);
        snprintf(out, len, "{\"ok\":true,\"prog\":%u,\"enabled\":%u}", a, b);
        return true;
    }
    if (!strcmp(cmd, "BUDGET") && has1) { // manual percent
        k.setManualPercent((uint16_t)(a > MAX_PERCENT ? MAX_PERCENT : a));
        snprintf(out, len, "{\"ok\":true,\"manual_pct\":%u}", k.settings.opt.manualPercent);
        return true;
    }
    if (!strcmp(cmd, "PPCT") && has1 && has2 && a >= 1 && a <= NUM_PROGRAMS) {
        k.setProgramPercent((uint8_t)(a - 1), (uint16_t)(b > MAX_PERCENT ? MAX_PERCENT : b));
        snprintf(out, len, "{\"ok\":true,\"prog\":%u,\"pct\":%u}", a, k.settings.programs[a - 1].percent);
        return true;
    }
    if (!strcmp(cmd, "GPCT") && has1 && has2 && a >= 1 && a <= NUM_GROUPS) {
        k.setGroupPercent((uint8_t)a, (uint16_t)(b > MAX_PERCENT ? MAX_PERCENT : b));
        snprintf(out, len, "{\"ok\":true,\"group\":%u,\"pct\":%u}", a, k.settings.groupPercent[a - 1]);
        return true;
    }
    if (!strcmp(cmd, "OPT")) {
        if (!has1) {
            options(out, len);
            return true;
        }
        if (has2) {
            if (!k.setOption((uint8_t)a, (uint16_t)b)) {
                snprintf(out, len, "{\"err\":\"bad option or value\"}");
                return false;
            }
        }
        uint16_t v, lo, hi;
        if (a <= 255 && k.getOption((uint8_t)a, v, lo, hi)) {
            option((uint8_t)a, out, len);
            return true;
        }
    }
    if (!strcmp(cmd, "ADISABLE") && has1 && a <= 1) {
        ok(out, len, k.setAutoDisabled(a == 1));
        return true;
    }
    if (!strcmp(cmd, "CLEAR")) {
        k.clearAlarm();
        ok(out, len, true);
        return true;
    }
    if (!strcmp(cmd, "VOLCLR") && sscanf(buf, "%*s %11s", arg) == 1) {
        bool d = !strcmp(arg, "DAILY") || !strcmp(arg, "ALL");
        bool t = !strcmp(arg, "TOTAL") || !strcmp(arg, "ALL");
        if (d || t) {
            k.clearVolume(d, t);
            ok(out, len, true);
            return true;
        }
    }
    if (!strcmp(cmd, "FACTORY")) {
        k.factoryReset();
        ok(out, len, true);
        return true;
    }
    if (!strcmp(cmd, "LOG")) {
        events(false, (uint8_t)(has1 ? (a > 10 ? 10 : a) : 5), out, len);
        return true;
    }
    if (!strcmp(cmd, "FLOG")) {
        events(true, (uint8_t)(has1 ? (a > 10 ? 10 : a) : 5), out, len);
        return true;
    }
    if (!strcmp(cmd, "ZLOG")) {
        zoneLog((uint8_t)(has1 ? (a > 10 ? 10 : a) : 5), out, len);
        return true;
    }
    if (!strcmp(cmd, "TIME") && sscanf(buf, "%*s %u %u:%u", &a, &b, &c) == 3 && a >= 1 && a <= 7 && b < 24 &&
        c < 60) {
        unsigned c14;
        k.setClock((uint8_t)(a - 1), (uint16_t)(b * 60 + c));
        if (word(buf, 3, c14)) k.setCount14((uint8_t)c14);
        ok(out, len, true);
        return true;
    }
    snprintf(out, len, "{\"err\":\"bad command\"}");
    return false;
}

void Comms::status(char* out, size_t len) {
    const Controller& k = ctl_;
    char t[16], fl[12], lo[12], hi[12];
    char zs[NUM_ZONES + 1], ps[NUM_PROGRAMS + 1], pu[NUM_PUMPS + 1];
    formatTime(k.clock, t, sizeof t);
    formatLps(k.flow.mls, fl, sizeof fl);
    formatLps(k.expectedLowMls(), lo, sizeof lo);
    formatLps(k.expectedHighMls(), hi, sizeof hi);
    for (uint8_t z = 0; z < NUM_ZONES; z++) {
        const ZoneState& s = k.zones[z];
        zs[z] = s.on ? '1' : s.pending ? 'p' : (s.owner != OWNER_NONE && s.remaining) ? 'h' : '0';
    }
    zs[NUM_ZONES] = 0;
    uint8_t n = k.settings.opt.programsInUse;
    for (uint8_t p = 0; p < n; p++) ps[p] = STATE_CH[k.runs[p].state];
    ps[n] = 0;
    for (uint8_t i = 0; i < NUM_PUMPS; i++) pu[i] = k.pumps[i].on ? '1' : '0';
    pu[NUM_PUMPS] = 0;
    snprintf(
        out, len,
        "{\"time\":\"%s\",\"c14\":%u,\"auto\":%u,\"manual_pct\":%u,\"rain\":%u,\"wind\":%u,\"suspend\":%u,"
        "\"flow\":%s,\"low\":%s,\"high\":%s,\"daily\":%lu,\"total\":%lu,\"pumps\":\"%s\",\"alarm\":\"%s\","
        "\"faults\":%u,\"zones\":\"%s\",\"progs\":\"%s\"}",
        t, k.clock.count14, k.settings.autoDisabled ? 0u : 1u, k.settings.opt.manualPercent, k.rainActive(),
        k.wind(), k.suspendActive(), fl, lo, hi, (unsigned long)k.flow.dailyL, (unsigned long)k.flow.totalL,
        pu, alarmName(k.alarm), k.flow.faults, zs, ps);
}

void Comms::program(uint8_t p, char* out, size_t len) {
    const ProgramConfig& pc = ctl_.settings.programs[p];
    size_t used = 0;
    append(out, len, used,
           "{\"prog\":%u,\"name\":\"%s\",\"enabled\":%u,\"percent\":%u,\"rows\":%u,\"grid\":[",
           (unsigned)(p + 1), pc.name, pc.enabled, pc.percent, pc.rows);
    for (uint8_t r = 0; r < pc.rows && r < MAX_ROWS; r++) {
        append(out, len, used, "%s[", r ? "," : "");
        bool first = true;
        for (uint8_t c = 0; c < MAX_COLS; c++) {
            if (!pc.grid[r][c].zone) continue;
            append(out, len, used, "%s[%u,%u]", first ? "" : ",", pc.grid[r][c].zone, pc.grid[r][c].seconds);
            first = false;
        }
        append(out, len, used, "]");
    }
    append(out, len, used, "],\"delay\":%u,\"starts\":[", pc.zoneDelay);
    bool first = true;
    for (uint8_t s = 0; s < MAX_AUTO_STARTS; s++) {
        if (pc.starts[s] == NO_START) continue;
        append(out, len, used, "%s\"%02u:%02u\"", first ? "" : ",", (unsigned)(pc.starts[s] / 60),
               (unsigned)(pc.starts[s] % 60));
        first = false;
    }
    append(out, len, used, "],\"days\":{\"mode\":\"%s\",\"mask\":%u,\"skip\":%u},",
           pc.dayMode < 5 ? DAY_MODES[pc.dayMode] : "?", pc.dayMask, pc.skipDays);
    if (pc.cycleGap)
        append(out, len, used, "\"cycle\":{\"from\":\"%02u:%02u\",\"to\":\"%02u:%02u\",\"every\":%u},",
               (unsigned)(pc.cycleStart / 60), (unsigned)(pc.cycleStart % 60), (unsigned)(pc.cycleEnd / 60),
               (unsigned)(pc.cycleEnd % 60), pc.cycleGap);
    else
        append(out, len, used, "\"cycle\":null,");
    append(out, len, used, "\"rain_inhibit\":%u,\"wind_limit\":%u,\"state\":\"%c\",\"row\":%u}",
           pc.rainInhibit, pc.windLimitKph, STATE_CH[ctl_.runs[p].state], ctl_.runs[p].row + 1u);
}

void Comms::zone(uint8_t z, char* out, size_t len) {
    const ZoneConfig& zc = ctl_.settings.zones[z];
    const ZoneState& s = ctl_.zones[z];
    char lo[12], hi[12];
    formatLps(zc.lowMls, lo, sizeof lo);
    formatLps(zc.highMls, hi, sizeof hi);
    const char* st = s.on                                     ? "on"
                     : s.pending                              ? "waiting"
                     : (s.owner != OWNER_NONE && s.remaining) ? "held"
                                                              : "off";
    snprintf(out, len,
             "{\"zone\":%u,\"name\":\"%s\",\"low\":%s,\"high\":%s,\"group\":%u,\"pumps\":\"%c%c\",\"state\":"
             "\"%s\","
             "\"remaining\":%u}",
             (unsigned)(z + 1), zc.name, lo, hi, zc.group, (zc.pumps & 1) ? '1' : '0',
             (zc.pumps & 2) ? '1' : '0', st, s.remaining);
}

void Comms::option(uint8_t n, char* out, size_t len) {
    uint16_t v = 0, lo = 0, hi = 0;
    ctl_.getOption(n, v, lo, hi);
    snprintf(out, len, "{\"opt\":%u,\"name\":\"%s\",\"value\":%u,\"min\":%u,\"max\":%u}", n, optionName(n), v,
             lo, hi);
}

void Comms::options(char* out, size_t len) {
    size_t used = 0;
    append(out, len, used, "{\"opts\":[");
    for (uint8_t i = 0; i < OPTION_COUNT; i++) {
        uint16_t v = 0, lo = 0, hi = 0;
        ctl_.getOption(OPTION_NUMBERS[i], v, lo, hi);
        append(out, len, used, "%s[%u,%u]", i ? "," : "", OPTION_NUMBERS[i], v);
    }
    append(out, len, used, "]}");
}

void Comms::events(bool faults, uint8_t count, char* out, size_t len) {
    size_t used = 0;
    append(out, len, used, "{\"%s\":[", faults ? "faults" : "log");
    uint8_t have = faults ? ctl_.faultLog.count : ctl_.log.count;
    if (count > have) count = have;
    for (uint8_t i = 0; i < count; i++) {
        const Event& e = faults ? ctl_.faultLog.recent(i) : ctl_.log.recent(i);
        Clock c;
        memset(&c, 0, sizeof c);
        c.day = e.day;
        c.minute = e.minute;
        c.second = e.second;
        char t[16];
        formatTime(c, t, sizeof t);
        append(out, len, used, "%s{\"t\":\"%s\",\"ev\":\"%s\",\"arg\":%d}", i ? "," : "", t,
               eventName(e.code), e.arg);
    }
    append(out, len, used, "]}");
}

void Comms::zoneLog(uint8_t count, char* out, size_t len) {
    size_t used = 0;
    append(out, len, used, "{\"zones\":[");
    if (count > ctl_.zoneLog.count) count = ctl_.zoneLog.count;
    for (uint8_t i = 0; i < count; i++) {
        const ZoneRun& r = ctl_.zoneLog.recent(i);
        append(out, len, used,
               "%s{\"zone\":%u,\"prog\":%u,\"start\":\"%s %02u:%02u\",\"secs\":%u,\"litres\":%lu}",
               i ? "," : "", r.zone, r.program, DAYS[r.day % 7], (unsigned)(r.minute / 60),
               (unsigned)(r.minute % 60), r.seconds, (unsigned long)r.litres);
    }
    append(out, len, used, "]}");
}
