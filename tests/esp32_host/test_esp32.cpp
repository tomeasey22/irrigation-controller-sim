/**
 * @file test_esp32.cpp
 * @brief Runs the ESP32 sources on a PC against stand-in Arduino libraries
 * (stubs/) and a bit-level DS1302 model, so the board code is tested before any
 * hardware exists. The real ESP32 compile happens in CI.
 */
#include <string>
#include "../test_framework.h"
#include "Adafruit_SSD1306.h"
#include "Arduino.h"
#include "LittleFS.h"
#include "Wire.h"
#include "board_pins.h"
#include "controller.h"
#include "ds1302.h"
#include "esp32_hal.h"
#include "fake_ds1302.h"
#include "settings.h"
#include "site_defaults.h"

void setup();
void loop();

static FakeDs1302* g_rtc = nullptr;
static void rtcWrite(uint8_t p, uint8_t v) {
    if (g_rtc) g_rtc->pinWritten(p, v);
}
static int rtcRead(uint8_t p) { return g_rtc ? g_rtc->read(p) : -1; }

static void freshBoard(bool withPca = true) {
    fake::reset();
    Wire.log.clear();
    Wire.present.clear();
    if (withPca) Wire.present.push_back(PCA9685_ADDR);
    Wire.present.push_back(OLED_ADDR);
    LittleFS.files.clear();
    LittleFS.mounted = true;
    g_rtc = nullptr;
}

static std::vector<uint8_t> bytes(std::initializer_list<int> l) {
    std::vector<uint8_t> v;
    for (int b : l) v.push_back((uint8_t)b);
    return v;
}

/// True if the PCA9685 was last told to switch channel ch fully on (or off).
static bool lastChannelWrite(uint8_t ch, bool on) {
    for (size_t i = Wire.log.size(); i-- > 0;) {
        const I2cWrite& w = Wire.log[i];
        if (w.addr == PCA9685_ADDR && !w.bytes.empty() && w.bytes[0] == 0x06 + 4 * ch)
            return w.bytes ==
                   (on ? bytes({ 0x06 + 4 * ch, 0, 0x10, 0, 0 }) : bytes({ 0x06 + 4 * ch, 0, 0, 0, 0x10 }));
    }
    return false;
}

static EspHal hal; // static: it holds a 16 KB settings mirror

TEST(pca9685_is_set_up_with_outputs_off_before_enable) {
    freshBoard();
    hal.begin();
    CHECK(hal.pcaFound());
    CHECK(Wire.log.size() >= 3 + 16);
    CHECK(Wire.log[0].bytes == bytes({ 0x00, 0x21 })); // MODE1: auto-increment, awake
    CHECK(Wire.log[1].bytes == bytes({ 0x01, 0x04 })); // MODE2: totem-pole outputs
    CHECK(Wire.log[2].bytes == bytes({ 0xFD, 0x10 })); // all channels fully off
    for (uint8_t ch = 0; ch < 16; ch++) CHECK(lastChannelWrite(ch, false));
    CHECK_EQ(fake::written[PIN_PCA_OE], LOW); // outputs enabled only after all that
}

TEST(missing_pca9685_keeps_outputs_disabled) {
    freshBoard(false);
    hal.begin();
    CHECK(!hal.pcaFound());
    CHECK_EQ(fake::written[PIN_PCA_OE], HIGH);
}

TEST(zone_outputs_write_only_on_change) {
    freshBoard();
    hal.begin();
    size_t before = Wire.log.size();
    hal.setOutput(OUT_ZONE_FIRST + 2, true);
    CHECK(lastChannelWrite(2, true));
    CHECK_EQ(Wire.log.size(), before + 1);
    hal.setOutput(OUT_ZONE_FIRST + 2, true);
    CHECK_EQ(Wire.log.size(), before + 1);
    hal.setOutput(OUT_ZONE_FIRST + 2, false);
    CHECK(lastChannelWrite(2, false));
}

TEST(pumps_and_alarm_use_esp32_pins) {
    freshBoard();
    hal.begin();
    hal.setOutput(OUT_PUMP1, true);
    hal.setOutput(OUT_ALARM_LED, true);
    CHECK_EQ(fake::written[PIN_PUMP1], HIGH);
    CHECK_EQ(fake::written[PIN_PUMP2], LOW);
    CHECK_EQ(fake::written[PIN_ALARM_LED], HIGH);
}

TEST(inputs_are_active_when_pulled_low) {
    freshBoard();
    hal.begin();
    CHECK(!hal.readInput(IN_RAIN));
    CHECK(!hal.readInput(IN_SUSPEND));
    CHECK(!hal.readInput(IN_START));
    fake::external[PIN_RAIN] = LOW;
    fake::external[PIN_SUSPEND] = LOW;
    fake::external[PIN_START] = LOW;
    CHECK(hal.readInput(IN_RAIN));
    CHECK(hal.readInput(IN_SUSPEND));
    CHECK(hal.readInput(IN_START));
    CHECK_EQ(hal.windSpeedKph(), 0); // no wind sensor on this kit
}

TEST(flow_interrupt_counts_pulses) {
    freshBoard();
    hal.begin();
    CHECK(fake::isr[PIN_FLOW] != nullptr);
    uint32_t start = hal.flowPulses();
    for (int i = 0; i < 450; i++) fake::isr[PIN_FLOW]();
    CHECK_EQ(hal.flowPulses() - start, 450);
}

TEST(settings_survive_a_restart) {
    freshBoard();
    hal.begin();
    CHECK(hal.storageOk());
    CHECK_EQ(LittleFS.files["/settings.bin"].size(), NV_SIZE);
    CHECK_EQ(LittleFS.files["/settings.bin"][0], 0xFF); // blank, like erased flash
    CHECK(hal.nvWrite(100, "abc", 3));
    hal.begin(); // restart: the file is still there
    char back[4] = {};
    CHECK(hal.nvRead(100, back, 3));
    CHECK(!strcmp(back, "abc"));
    CHECK(!hal.nvWrite(NV_SIZE - 1, "ab", 2)); // past the end
}

TEST(ds1302_round_trip) {
    freshBoard();
    FakeDs1302 chip(PIN_RTC_CE, PIN_RTC_DAT, PIN_RTC_CLK);
    g_rtc = &chip;
    fake::writeHook = rtcWrite;
    fake::readHook = rtcRead;
    Ds1302 rtc(PIN_RTC_CE, PIN_RTC_DAT, PIN_RTC_CLK);
    rtc.begin();
    Clock c;
    CHECK(!rtc.read(c)); // new chip: clock halted
    Clock set = { 2, 6 * 60 + 30, 15, 5, 100 };
    rtc.write(set);
    CHECK_EQ(chip.reg[0], 0x15); // BCD seconds, clock running
    CHECK_EQ(chip.reg[2], 0x06);
    CHECK(rtc.read(c));
    CHECK_EQ(c.day, 2);
    CHECK_EQ(c.minute, 6 * 60 + 30);
    CHECK_EQ(c.second, 15);
    CHECK_EQ(c.count14, 5);
    CHECK_EQ(c.dayNumber, 100);
    chip.reg[0] |= 0x80; // clock halted, as when the battery runs flat
    CHECK(!rtc.read(c));
}

TEST(ds1302_days_passed_while_unplugged) {
    freshBoard();
    FakeDs1302 chip(PIN_RTC_CE, PIN_RTC_DAT, PIN_RTC_CLK);
    g_rtc = &chip;
    fake::writeHook = rtcWrite;
    fake::readHook = rtcRead;
    Ds1302 rtc(PIN_RTC_CE, PIN_RTC_DAT, PIN_RTC_CLK);
    rtc.begin();
    Clock set = { 2, 600, 0, 12, 100 };
    rtc.write(set);
    chip.reg[3] = 0x05; // the chip ran on to 5 January: 4 days later
    chip.reg[5] = 7;    // Sunday
    Clock c;
    CHECK(rtc.read(c));
    CHECK_EQ(c.day, 6);
    CHECK_EQ(c.count14, 2); // 12 + 4 wraps past 14
    CHECK_EQ(c.dayNumber, 104);
    chip.reg[3] = 0x01; // 1 March 2000: 31 + 29 days on (2000 was a leap year)
    chip.reg[4] = 0x03;
    CHECK(rtc.read(c));
    CHECK_EQ(c.dayNumber, 160);
}

TEST(ds1302_missing_chip_is_not_trusted) {
    freshBoard();
    FakeDs1302 chip(PIN_RTC_CE, PIN_RTC_DAT, PIN_RTC_CLK);
    chip.present = false;
    g_rtc = &chip;
    fake::writeHook = rtcWrite;
    fake::readHook = rtcRead;
    Ds1302 rtc(PIN_RTC_CE, PIN_RTC_DAT, PIN_RTC_CLK);
    rtc.begin();
    Clock c;
    CHECK(!rtc.read(c)); // all zeros: weekday 0 and month 0 are impossible
}

TEST(kit_defaults_suit_the_yf_s201) {
    static Settings s;
    loadFactoryDefaults(s);
    CHECK_EQ(s.meter.kFactor, 450);
    CHECK_EQ(s.opt.flowTest, 0);
    CHECK_EQ(s.zones[0].lowMls, 100);
    CHECK_EQ(s.zones[15].highMls, 500);
}

TEST(flow_reading_is_exact_at_450_pulses_per_litre) {
    freshBoard();
    hal.begin();
    static Controller ctl(hal);
    ctl.begin();
    // 45 pulses a second at 450 per litre is 0.1 L/s. Through a whole-mL-per-pulse
    // conversion it would read 0.09 L/s.
    for (int s = 0; s < 12; s++) {
        for (int i = 0; i < 45; i++) fake::isr[PIN_FLOW]();
        fake::ms += 1000;
        ctl.update();
    }
    CHECK_EQ(ctl.flow.mls, 100);
}

TEST(whole_board_boots_runs_and_answers) {
    freshBoard();
    FakeDs1302 chip(PIN_RTC_CE, PIN_RTC_DAT, PIN_RTC_CLK);
    g_rtc = &chip;
    fake::writeHook = rtcWrite;
    fake::readHook = rtcRead;

    setup();
    CHECK(fake::serialOut.find("\"boot\":true,\"pca9685\":true,\"storage\":true,\"rtc\":false") !=
          std::string::npos);
    Adafruit_SSD1306* oled = Adafruit_SSD1306::last;
    CHECK(oled != nullptr);

    // Press and release START: program 1 is selected by default.
    fake::external[PIN_BTN_START] = LOW;
    for (int i = 0; i < 5; i++) {
        fake::ms += 20;
        loop();
    }
    fake::external[PIN_BTN_START] = HIGH;
    for (int i = 0; i < 70; i++) { // 7 seconds: pump 1 primes for 5, then zones 1 and 2 open
        fake::ms += 100;
        loop();
    }
    CHECK_EQ(fake::written[PIN_PUMP1], HIGH);
    CHECK(lastChannelWrite(0, true));
    CHECK(lastChannelWrite(1, true));
    CHECK(!lastChannelWrite(2, true));
    CHECK(fake::wdtFeeds > 0);
    CHECK(oled && oled->shown.size() > 2 && oled->shown[2].find("##..............") != std::string::npos);

    // Serial console: the same protocol as the simulator.
    fake::serialOut.clear();
    fake::serialIn = "STATUS\n";
    loop();
    CHECK(fake::serialOut.size() > 0 && fake::serialOut[0] == '{');
    CHECK(fake::serialOut.find("\"ok\"") != std::string::npos ||
          fake::serialOut.find("\"time\"") != std::string::npos);

    // Setting the time also sets the battery-backed clock.
    fake::serialIn = "TIME 3 07:15\n";
    loop();
    CHECK_EQ(chip.reg[2], 0x07);
    CHECK_EQ(chip.reg[1], 0x15);
    CHECK_EQ(chip.reg[5], 3); // Wednesday

    // STOP button.
    fake::external[PIN_BTN_STOP] = LOW;
    for (int i = 0; i < 5; i++) {
        fake::ms += 20;
        loop();
    }
    fake::external[PIN_BTN_STOP] = HIGH;
    fake::ms += 1000;
    loop();
    CHECK(lastChannelWrite(0, false));
    CHECK_EQ(fake::written[PIN_PUMP1], LOW);

    // An over-long line is refused, not run in pieces.
    fake::serialOut.clear();
    fake::serialIn = std::string(100, 'X') + "\n";
    loop();
    CHECK(fake::serialOut.find("line too long") != std::string::npos);
}
