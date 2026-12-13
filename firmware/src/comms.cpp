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

void formatTime(const Clock& c, char* out, size_t len) {
    snprintf(out, len, "%s %02u:%02u:%02u", DAYS[c.day % 7], (unsigned)(c.minute / 60),
             (unsigned)(c.minute % 60), (unsigned)c.second);
}

static const char* alarmName(Alarm a) {
    return a == ALARM_LEAK ? "leak" : a == ALARM_HIGH_FLOW ? "high_flow" : "none";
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

bool Comms::handleLine(const char* line, char* out, size_t len) {
    if (len == 0) return false;
    char buf[64];
    snprintf(buf, sizeof buf, "%s", line);
    for (char* p = buf; *p; p++) *p = (char)toupper((unsigned char)*p);

    char cmd[12] = { 0 }, arg[12] = { 0 };
    unsigned a = 0, b = 0, c = 0;
    if (sscanf(buf, "%11s", cmd) != 1) {
        snprintf(out, len, "{\"err\":\"empty\"}");
        return false;
    }

    if (!strcmp(cmd, "STATUS")) {
        status(out, len);
        return true;
    }

    if (!strcmp(cmd, "PROG") && sscanf(buf, "%*s %u", &a) == 1 && a >= 1 && a <= NUM_PROGRAMS) {
        program((uint8_t)(a - 1), out, len);
        return true;
    }
    if (!strcmp(cmd, "START") && sscanf(buf, "%*s %u", &a) == 1 && a >= 1 && a <= NUM_PROGRAMS) {
        bool ok = ctl_.startProgram((uint8_t)(a - 1));
        snprintf(out, len, "{\"ok\":%s,\"prog\":%u}", ok ? "true" : "false", a);
        return true;
    }
    if (!strcmp(cmd, "STOP") && sscanf(buf, "%*s %11s", arg) == 1) {
        if (!strcmp(arg, "ALL")) {
            ctl_.stopAll();
            snprintf(out, len, "{\"ok\":true,\"stopped\":\"all\"}");
            return true;
        }
        a = (unsigned)atoi(arg);
        if (a >= 1 && a <= NUM_PROGRAMS) {
            ctl_.stopProgram((uint8_t)(a - 1));
            snprintf(out, len, "{\"ok\":true,\"stopped\":%u}", a);
            return true;
        }
    }
    if (!strcmp(cmd, "MAN") && sscanf(buf, "%*s %u %u", &a, &b) == 2 && a >= 1 && a <= NUM_VALVES &&
        b <= 0xFFFF) {
        bool ok = ctl_.manualValve((uint8_t)(a - 1), (uint16_t)b);
        snprintf(out, len, "{\"ok\":%s,\"valve\":%u,\"secs\":%u}", ok ? "true" : "false", a, b);
        return true;
    }
    if (!strcmp(cmd, "ENABLE") && sscanf(buf, "%*s %u %u", &a, &b) == 2 && a >= 1 && a <= NUM_PROGRAMS &&
        b <= 1) {
        ctl_.setProgramEnabled((uint8_t)(a - 1), b == 1);
        snprintf(out, len, "{\"ok\":true,\"prog\":%u,\"enabled\":%u}", a, b);
        return true;
    }
    if (!strcmp(cmd, "BUDGET") && sscanf(buf, "%*s %u", &a) == 1) {
        ctl_.setBudget((uint16_t)(a > MAX_BUDGET_PCT ? MAX_BUDGET_PCT : a));
        snprintf(out, len, "{\"ok\":true,\"budget\":%u}", ctl_.settings.budgetPct);
        return true;
    }
    if (!strcmp(cmd, "CLEAR")) {
        ctl_.clearAlarm();
        snprintf(out, len, "{\"ok\":true}");
        return true;
    }
    if (!strcmp(cmd, "FACTORY")) {
        ctl_.factoryReset();
        snprintf(out, len, "{\"ok\":true}");
        return true;
    }
    if (!strcmp(cmd, "LOG")) {
        if (sscanf(buf, "%*s %u", &a) != 1) a = 5;
        eventLog((uint8_t)(a > 10 ? 10 : a), out, len);
        return true;
    }
    if (!strcmp(cmd, "TIME") && sscanf(buf, "%*s %u %u:%u", &a, &b, &c) == 3 && a >= 1 && a <= 7 && b < 24 &&
        c < 60) {
        ctl_.setClock((uint8_t)(a - 1), (uint16_t)(b * 60 + c));
        snprintf(out, len, "{\"ok\":true}");
        return true;
    }
    snprintf(out, len, "{\"err\":\"bad command\"}");
    return false;
}

void Comms::status(char* out, size_t len) {
    char t[16], valves[NUM_VALVES + 1], progs[NUM_PROGRAMS + 1];
    formatTime(ctl_.clock, t, sizeof t);
    for (uint8_t v = 0; v < NUM_VALVES; v++) valves[v] = ctl_.valves[v].on ? '1' : '0';
    valves[NUM_VALVES] = 0;
    for (uint8_t p = 0; p < NUM_PROGRAMS; p++) progs[p] = STATE_CH[ctl_.runs[p].state];
    progs[NUM_PROGRAMS] = 0;
    snprintf(out, len,
             "{\"time\":\"%s\",\"budget\":%u,\"rain\":%u,\"wind\":%u,\"flow\":%u,\"expected\":%u,"
             "\"pump\":%u,\"alarm\":\"%s\",\"valves\":\"%s\",\"progs\":\"%s\"}",
             t, ctl_.settings.budgetPct, ctl_.rainWet(), ctl_.wind(), ctl_.flow(), ctl_.expectedFlow(),
             ctl_.pumpOn(), alarmName(ctl_.alarm), valves, progs);
}

void Comms::program(uint8_t p, char* out, size_t len) {
    const ProgramConfig& pc = ctl_.settings.programs[p];
    size_t used = 0;
    append(out, len, used, "{\"prog\":%u,\"name\":\"%s\",\"enabled\":%u,\"days\":%u,\"starts\":[",
           (unsigned)(p + 1), pc.name, pc.enabled, pc.dayMask);
    bool first = true;
    for (uint8_t s = 0; s < MAX_STARTS; s++) {
        if (pc.starts[s] == NO_START) continue;
        append(out, len, used, "%s\"%02u:%02u\"", first ? "" : ",", (unsigned)(pc.starts[s] / 60),
               (unsigned)(pc.starts[s] % 60));
        first = false;
    }
    append(out, len, used, "],\"steps\":[");
    for (uint8_t i = 0; i < pc.numSteps; i++)
        append(out, len, used, "%s[%u,%u]", i ? "," : "", (unsigned)(pc.steps[i].valve + 1),
               (unsigned)pc.steps[i].seconds);
    append(out, len, used, "],\"parallel\":%u,\"rain_inhibit\":%u,\"wind_limit\":%u,\"state\":\"%c\"}",
           pc.parallel, pc.rainInhibit, pc.windLimitKph, STATE_CH[ctl_.runs[p].state]);
}

void Comms::eventLog(uint8_t count, char* out, size_t len) {
    size_t used = 0;
    append(out, len, used, "{\"log\":[");
    if (count > ctl_.log.count) count = ctl_.log.count;
    for (uint8_t i = 0; i < count; i++) {
        const Event& e = ctl_.log.recent(i);
        Clock c;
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
