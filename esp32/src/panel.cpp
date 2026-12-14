#include "panel.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include "board_pins.h"
#include "comms.h"

static Adafruit_SSD1306 oled(128, 64, &Wire, -1);

enum Button : uint8_t { B_UP, B_DOWN, B_LEFT, B_RIGHT, B_OK, B_MENU, B_START, B_STOP, B_AUTO, B_COUNT };
static const uint8_t BUTTON_PINS[B_COUNT] = { PIN_BTN_UP,    PIN_BTN_DOWN, PIN_BTN_LEFT,
                                              PIN_BTN_RIGHT, PIN_BTN_OK,   PIN_BTN_MENU,
                                              PIN_BTN_START, PIN_BTN_STOP, PIN_BTN_AUTO };
static const uint32_t DEBOUNCE_MS = 30;
static const uint8_t PAGES = 3;

bool Panel::begin() {
    for (uint8_t i = 0; i < B_COUNT; i++) {
        // GPIO 34 to 39 have no internal pull-ups; those buttons use external 10k resistors.
        pinMode(BUTTON_PINS[i], BUTTON_PINS[i] >= 34 ? INPUT : INPUT_PULLUP);
    }
    oledOk_ = oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
    if (oledOk_) {
        oled.setTextColor(SSD1306_WHITE);
        oled.setTextSize(1);
        oled.cp437(true);
    }
    return oledOk_;
}

void Panel::poll() {
    // A press counts once its level has held for DEBOUNCE_MS, so contact bounce is ignored.
    uint32_t now = millis();
    for (uint8_t i = 0; i < B_COUNT; i++) {
        uint16_t bit = (uint16_t)(1u << i);
        bool down = digitalRead(BUTTON_PINS[i]) == LOW;
        if (down != ((last_ & bit) != 0)) {
            last_ = down ? (uint16_t)(last_ | bit) : (uint16_t)(last_ & ~bit);
            changedAt_[i] = now;
        } else if (down != ((stable_ & bit) != 0) && now - changedAt_[i] >= DEBOUNCE_MS) {
            stable_ = down ? (uint16_t)(stable_ | bit) : (uint16_t)(stable_ & ~bit);
            if (down) onPress(i);
        }
    }
}

void Panel::flash(const char* msg) {
    snprintf(msg_, sizeof msg_, "%s", msg);
    msgUntil_ = millis() + 2000;
}

void Panel::onPress(uint8_t b) {
    uint8_t inUse = ctl_.settings.opt.programsInUse;
    char m[22];
    switch (b) {
    case B_UP:
    case B_RIGHT:
        sel_ = (uint8_t)((sel_ + 1) % inUse);
        break;
    case B_DOWN:
    case B_LEFT:
        sel_ = (uint8_t)((sel_ + inUse - 1) % inUse);
        break;
    case B_MENU:
        page_ = (uint8_t)((page_ + 1) % PAGES);
        break;
    case B_START:
        snprintf(m, sizeof m, ctl_.startProgram(sel_) ? "P%02u STARTED" : "P%02u CANNOT START",
                 (unsigned)(sel_ + 1));
        flash(m);
        break;
    case B_STOP:
        ctl_.stopAll();
        flash("ALL STOPPED");
        break;
    case B_OK:
        ctl_.clearAlarm();
        flash("ALARM CLEARED");
        break;
    case B_AUTO: {
        bool off = !ctl_.settings.autoDisabled;
        flash(ctl_.setAutoDisabled(off) ? (off ? "AUTO STARTS OFF" : "AUTO STARTS ON") : "OPTION 11 IS OFF");
        break;
    }
    }
    if (sel_ >= inUse) sel_ = 0;
}

void Panel::draw(bool rtcOk) {
    if (!oledOk_) return;
    char line[40]; // the display shows 21 characters; the rest is cut off
    oled.clearDisplay();
    oled.setCursor(0, 0);

    char t[16];
    formatTime(ctl_.clock, t, sizeof t);
    snprintf(line, sizeof line, "%s %s", t, ctl_.settings.autoDisabled ? "AUTO-" : "AUTO");
    oled.println(line);

    if (page_ == 0) { // status
        // Zones as 16 characters: # open, + waiting (priming or held), . shut.
        char z[NUM_ZONES + 1];
        for (uint8_t i = 0; i < NUM_ZONES; i++)
            z[i] = ctl_.zones[i].on ? '#' : ctl_.zones[i].pending ? '+' : '.';
        z[NUM_ZONES] = 0;
        oled.println("Z 1234567890123456");
        snprintf(line, sizeof line, "  %s", z);
        oled.println(line);

        char runs[22] = "RUN";
        for (uint8_t p = 0; p < NUM_PROGRAMS && strlen(runs) < 17; p++) {
            ProgState s = ctl_.runs[p].state;
            if (s == P_IDLE) continue;
            char one[6];
            snprintf(one, sizeof one, " %s%u",
                     s == P_QUEUED   ? "q"
                     : s == P_PAUSED ? "h"
                                     : "",
                     (unsigned)(p + 1));
            strncat(runs, one, sizeof runs - strlen(runs) - 1);
        }
        oled.println(runs);

        snprintf(line, sizeof line, "PUMP1 %s  PUMP2 %s", ctl_.pumps[0].on ? "ON" : "--",
                 ctl_.pumps[1].on ? "ON" : "--");
        oled.println(line);
        char lps[12];
        formatLps(ctl_.flow.mls, lps, sizeof lps);
        snprintf(line, sizeof line, "FLOW %s L/s %luL", lps, (unsigned long)ctl_.flow.dailyL);
        oled.println(line);
        snprintf(line, sizeof line, "%s %s %s", ctl_.rainActive() ? "RAIN" : "dry ",
                 ctl_.suspendActive() ? "SUSP" : "tank",
                 ctl_.alarm == ALARM_NONE   ? ""
                 : ctl_.alarm == ALARM_LEAK ? "LEAK!"
                                            : "FLOW!");
        oled.println(line);
    } else if (page_ == 1) { // event log, newest first
        uint8_t n = ctl_.log.count < 7 ? ctl_.log.count : 7;
        for (uint8_t i = 0; i < n; i++) {
            const Event& e = ctl_.log.recent(i);
            snprintf(line, sizeof line, "%02u:%02u %.15s", (unsigned)(e.minute / 60),
                     (unsigned)(e.minute % 60), eventName(e.code));
            oled.println(line);
        }
        if (!n) oled.println("No events");
    } else { // board
        snprintf(line, sizeof line, "PCA9685  %s", hal_.pcaFound() ? "ok" : "MISSING");
        oled.println(line);
        snprintf(line, sizeof line, "Settings %s", hal_.storageOk() ? "ok" : "NOT SAVED");
        oled.println(line);
        snprintf(line, sizeof line, "Clock    %s", rtcOk ? "DS1302" : "not set");
        oled.println(line);
        snprintf(line, sizeof line, "Flow K   %u p/L", (unsigned)ctl_.settings.meter.kFactor);
        oled.println(line);
        snprintf(line, sizeof line, "Day 14   %u", (unsigned)ctl_.clock.count14);
        oled.println(line);
        oled.println("Serial 115200 baud");
    }

    oled.setCursor(0, 56);
    if (msg_[0] && (int32_t)(msgUntil_ - millis()) > 0) {
        oled.print(msg_);
    } else {
        msg_[0] = 0;
        snprintf(line, sizeof line, "P%02u %.10s", (unsigned)(sel_ + 1), ctl_.settings.programs[sel_].name);
        oled.print(line);
    }
    oled.display();
}
