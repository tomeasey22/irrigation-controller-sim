/**
 * @file main.cpp
 * @brief ESP32 entry point: the same Controller and Comms as the PC simulator,
 * running on real pins through EspHal.
 *
 * The serial port (115200 baud) speaks the text protocol in docs/PROTOCOL.md, so the
 * Serial Monitor, a script or the web app can drive the board.
 */
#include <Arduino.h>
#include "board_pins.h"
#include "comms.h"
#include "controller.h"
#include "ds1302.h"
#include "esp32_hal.h"
#include "panel.h"

// Headroom for the loop task, which runs setup() and loop(). The default is 8 KB; the
// large structures live in static storage, and this is a margin on top of that.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

static EspHal hal;
static Controller ctl(hal);
static Comms comms(ctl);
static Panel panel(ctl, hal);
static Ds1302 rtc(PIN_RTC_CE, PIN_RTC_DAT, PIN_RTC_CLK);
static bool rtcOk = false;

static char line[80];
static uint8_t lineLen = 0;
static bool lineTooLong = false;
static char reply[COMMS_REPLY_SIZE];

static void handleLine() {
    line[lineLen] = 0;
    if (lineTooLong) {
        Serial.println("{\"err\":\"line too long\"}");
    } else if (lineLen) {
        comms.handleLine(line, reply, sizeof reply);
        Serial.println(reply);
        // Setting the time from the console also sets the battery-backed clock.
        if (!strncmp(line, "TIME", 4) && strstr(reply, "\"ok\":true")) {
            rtc.write(ctl.clock);
            rtcOk = true;
        }
    }
    lineLen = 0;
    lineTooLong = false;
}

void setup() {
    Serial.begin(115200);
    hal.begin();
    rtc.begin();
    ctl.begin();

    Clock c;
    rtcOk = rtc.read(c);
    if (rtcOk) { ctl.clock = c; }

    panel.begin();
    Serial.printf("{\"boot\":true,\"pca9685\":%s,\"storage\":%s,\"rtc\":%s}\n",
                  hal.pcaFound() ? "true" : "false", hal.storageOk() ? "true" : "false",
                  rtcOk ? "true" : "false");
}

void loop() {
    while (Serial.available()) {
        char ch = (char)Serial.read();
        if (ch == '\n' || ch == '\r') {
            if (lineLen || lineTooLong) handleLine();
        } else if (lineLen < sizeof line - 1) {
            line[lineLen++] = ch;
        } else {
            lineTooLong = true; // keep discarding until the end of the line
        }
    }

    ctl.update(); // runs a tick for each whole second that has passed, and kicks the watchdog
    panel.poll();

    static uint32_t lastDraw = 0;
    if (millis() - lastDraw >= 200) {
        lastDraw = millis();
        panel.draw(rtcOk);
    }
}
