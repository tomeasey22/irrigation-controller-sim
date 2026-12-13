/**
 * @file main.cpp
 * @brief Desktop build: SimHal stands in for the board, stdin for the serial port.
 *
 * Usage:  mwc_sim [nv-file]  < commands.txt
 *
 * If an nv-file is given, the simulated EEPROM is loaded from it at start and
 * written back at exit, so saved settings survive between runs.
 *
 * Simulator-only commands (not part of the controller protocol):
 *   ADV secs     advance simulated time, running the main loop in 100 ms ticks
 *   RAIN 0|1     rain switch open / closed
 *   WIND kph     wind speed
 *   EXTRA mls    extra flow on the meter in mL/s (burst pipe, stuck valve, leak)
 *   FSCALE pct   scale zone flow, e.g. 50 for a blocked filter
 *   SUSP 0|1     suspend input (for example a tank float switch)
 *   STIN 0|1     start input
 *
 * On the real board main() would set up clocks, GPIO, the UART and the
 * watchdog, then run the same loop:
 *     for (;;) { ctl.update(); if (uart.lineReady()) uart.send(reply to comms.handleLine(...)); }
 */
#include <stdio.h>
#include <string.h>
#include "comms.h"
#include "controller.h"
#include "sim_hal.h"

int main(int argc, char** argv) {
    static SimHal hal; // static: the large NV array stays off the stack
    const char* nvFile = argc > 1 ? argv[1] : nullptr;
    if (nvFile) hal.loadNvFile(nvFile);

    static Controller ctl(hal);
    Comms comms(ctl);
    hal.ctl = &ctl;
    ctl.begin();

    static char reply[COMMS_REPLY_SIZE];
    char line[80];
    while (fgets(line, sizeof line, stdin)) {
        if (!strchr(line, '\n') && !feof(stdin)) {
            // Over-long line: discard the rest rather than treating it as a second command,
            // as a UART receive handler would when its line buffer fills.
            int ch;
            while ((ch = getchar()) != '\n' && ch != EOF) {}
            printf("{\"err\":\"line too long\"}\n");
            continue;
        }
        line[strcspn(line, "\r\n")] = 0;
        if (!line[0] || line[0] == '#') continue;
        printf("> %s\n", line);
        unsigned x;
        if (sscanf(line, "ADV %u", &x) == 1) {
            for (uint32_t i = 0; i < x * 10; i++) {
                hal.ms += 100;
                ctl.update();
            }
            continue;
        }
        if (sscanf(line, "RAIN %u", &x) == 1) {
            hal.in[IN_RAIN] = x != 0;
            continue;
        }
        if (sscanf(line, "WIND %u", &x) == 1) {
            hal.wind = (uint16_t)x;
            continue;
        }
        if (sscanf(line, "EXTRA %u", &x) == 1) {
            hal.extraMls = x;
            continue;
        }
        if (sscanf(line, "FSCALE %u", &x) == 1) {
            hal.flowScalePct = x;
            continue;
        }
        if (sscanf(line, "SUSP %u", &x) == 1) {
            hal.in[IN_SUSPEND] = x != 0;
            continue;
        }
        if (sscanf(line, "STIN %u", &x) == 1) {
            hal.in[IN_START] = x != 0;
            continue;
        }
        comms.handleLine(line, reply, sizeof reply);
        printf("%s\n", reply);
    }
    if (nvFile) hal.saveNvFile(nvFile);
    return 0;
}
