#include "esp32_hal.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <Wire.h>
#include <string.h>
#include "board_pins.h"

// PCA9685 registers (NXP datasheet, section 7.3).
static const uint8_t PCA_MODE1 = 0x00;
static const uint8_t PCA_MODE2 = 0x01;
static const uint8_t PCA_LED0 = 0x06; ///< LED0_ON_L; each channel takes 4 registers
static const uint8_t PCA_ALL_OFF_H = 0xFD;
static const uint8_t MODE1_AI = 0x20; ///< register auto-increment
static const uint8_t MODE1_ALLCALL = 0x01;
static const uint8_t MODE2_OUTDRV = 0x04; ///< totem-pole outputs, to drive LEDs and relay inputs
static const uint8_t FULL = 0x10;         ///< bit 4 of ON_H or OFF_H: output fully on or off

static const char* NV_FILE = "/settings.bin";

// Written by the interrupt, read by the main loop. A 32-bit aligned read is a single
// instruction on the ESP32, so the main loop never sees a half-updated count.
static volatile uint32_t g_flowPulses = 0;
static void IRAM_ATTR onFlowPulse() { g_flowPulses++; }

void EspHal::begin() {
    // Keep the PCA9685 outputs off until every channel has been written.
    pinMode(PIN_PCA_OE, OUTPUT);
    digitalWrite(PIN_PCA_OE, HIGH);

    const int outs[] = { PIN_PUMP1, PIN_PUMP2, PIN_ALARM_LED };
    for (int p : outs) {
        pinMode(p, OUTPUT);
        digitalWrite(p, LOW);
    }
    pinMode(PIN_RAIN, INPUT); // input-only pin; the module drives it
    pinMode(PIN_SUSPEND, INPUT_PULLUP);
    pinMode(PIN_START, INPUT); // input-only pin; external pull-up
    pinMode(PIN_FLOW, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(PIN_FLOW), onFlowPulse, FALLING);

    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.setClock(400000);
    uint8_t mode1 = MODE1_AI | MODE1_ALLCALL; // clears SLEEP, so the oscillator runs
    uint8_t mode2 = MODE2_OUTDRV;
    uint8_t allOff = FULL;
    pcaOk_ = pcaWrite(PCA_MODE1, &mode1, 1) && pcaWrite(PCA_MODE2, &mode2, 1) &&
             pcaWrite(PCA_ALL_OFF_H, &allOff, 1);
    delayMicroseconds(500); // oscillator start-up time after leaving sleep
    for (uint8_t ch = 0; ch < NUM_ZONES; ch++) pcaChannel(ch, false);
    if (pcaOk_) digitalWrite(PIN_PCA_OE, LOW);

    // Settings: a fixed-size file mirrored in RAM. A blank or missing file reads as
    // 0xFF, like erased flash, so the controller sees no valid block and loads defaults.
    memset(nv_, 0xFF, sizeof nv_);
    fsOk_ = LittleFS.begin(true); // format on first use
    if (fsOk_) {
        File f = LittleFS.open(NV_FILE, "r");
        if (f && f.size() == NV_SIZE) {
            f.read(nv_, NV_SIZE);
        } else {
            if (f) f.close();
            f = LittleFS.open(NV_FILE, "w");
            fsOk_ = f && f.write(nv_, NV_SIZE) == NV_SIZE;
        }
        if (f) f.close();
    }

    enableLoopWDT(); // resets the board if loop() stops calling kickWatchdog()
}

uint32_t EspHal::millis() { return ::millis(); }

void EspHal::setOutput(uint8_t id, bool on) {
    if (id >= OUT_COUNT) return;
    out_[id] = on;
    if (sent_[id] == on) return; // begin() set every output off; only touch hardware on a change
    sent_[id] = on;
    if (id < OUT_ZONE_FIRST + NUM_ZONES) {
        pcaChannel((uint8_t)(id - OUT_ZONE_FIRST), on);
    } else if (id == OUT_PUMP1) {
        digitalWrite(PIN_PUMP1, on ? HIGH : LOW);
    } else if (id == OUT_PUMP2) {
        digitalWrite(PIN_PUMP2, on ? HIGH : LOW);
    } else if (id == OUT_ALARM_LED) {
        digitalWrite(PIN_ALARM_LED, on ? HIGH : LOW);
    }
}

bool EspHal::readInput(uint8_t id) {
    switch (id) {
    case IN_RAIN:
        return (digitalRead(PIN_RAIN) == LOW) == (RAIN_ACTIVE_LOW != 0);
    case IN_SUSPEND:
        return digitalRead(PIN_SUSPEND) == LOW;
    case IN_START:
        return digitalRead(PIN_START) == LOW;
    default:
        return false;
    }
}

uint16_t EspHal::windSpeedKph() {
#if PIN_WIND_POT >= 0
    return (uint16_t)((uint32_t)analogRead(PIN_WIND_POT) * WIND_MAX_KPH / 4095u);
#else
    return 0; // no wind sensor fitted: a floating input would read as random gusts
#endif
}

uint32_t EspHal::flowPulses() { return g_flowPulses; }

bool EspHal::nvRead(uint16_t addr, void* buf, uint16_t len) {
    if ((uint32_t)addr + len > NV_SIZE) return false;
    memcpy(buf, nv_ + addr, len);
    return true;
}

bool EspHal::nvWrite(uint16_t addr, const void* buf, uint16_t len) {
    if ((uint32_t)addr + len > NV_SIZE) return false;
    memcpy(nv_ + addr, buf, len);
    if (!fsOk_) return false;
    File f = LittleFS.open(NV_FILE, "r+");
    if (!f) return false;
    bool ok = f.seek(addr) && f.write(static_cast<const uint8_t*>(buf), len) == len;
    f.close();
    return ok;
}

void EspHal::kickWatchdog() { feedLoopWDT(); }

bool EspHal::pcaWrite(uint8_t reg, const uint8_t* data, uint8_t len) {
    Wire.beginTransmission(PCA9685_ADDR);
    Wire.write(reg);
    Wire.write(data, len);
    return Wire.endTransmission() == 0;
}

void EspHal::pcaChannel(uint8_t ch, bool on) {
    // ON_L, ON_H, OFF_L, OFF_H. Full-off wins over full-on, so set only one of them.
    const uint8_t regs[4] = { 0, (uint8_t)(on ? FULL : 0), 0, (uint8_t)(on ? 0 : FULL) };
    if (!pcaWrite((uint8_t)(PCA_LED0 + 4 * ch), regs, 4)) pcaOk_ = false;
}
