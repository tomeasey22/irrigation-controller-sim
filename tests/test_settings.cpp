/**
 * @file test_settings.cpp
 * @brief Non-volatile settings and options.
 */
#include <stddef.h>
#include "fixture.h"
#include "settings.h"
#include "test_framework.h"

TEST(crc16_matches_the_standard_check_value) {
    const char* s = "123456789"; // CRC-16/CCITT-FALSE check value is 0x29B1
    CHECK_EQ(crc16(reinterpret_cast<const uint8_t*>(s), 9), 0x29B1);
}

TEST(first_boot_loads_and_saves_factory_defaults) {
    Rig r;
    CHECK(r.logged(EV_DEFAULTS_LOADED, 0));
    CHECK(settingsValid(r.ctl.settings));
    static Settings stored;
    CHECK(loadSettings(r.hal, stored));
    CHECK_EQ(stored.opt.manualPercent, 100);
    CHECK_EQ(stored.programs[0].rows, 3);
}

TEST(settings_survive_a_power_cycle) {
    Rig a;
    a.ctl.setManualPercent(70);
    a.ctl.setOption(20, 4);
    a.ctl.setProgramEnabled(P_MIST, false);
    a.ctl.setAutoDisabled(true);

    Rig b; // a second "power-up" on the same memory
    memcpy(b.hal.nv, a.hal.nv, NV_SIZE);
    b.ctl.begin();
    CHECK_EQ(b.ctl.settings.opt.manualPercent, 70);
    CHECK_EQ(b.ctl.settings.opt.parallelPrograms, 4);
    CHECK(!b.ctl.settings.programs[P_MIST].enabled);
    CHECK(b.ctl.settings.autoDisabled);
    CHECK(!b.logged(EV_DEFAULTS_LOADED, 0));
}

TEST(corrupt_settings_fall_back_to_defaults) {
    Rig a;
    a.ctl.setManualPercent(70);
    Rig b;
    memcpy(b.hal.nv, a.hal.nv, NV_SIZE);
    b.hal.nv[100] ^= 0xFF;
    b.ctl.begin();
    CHECK_EQ(b.ctl.settings.opt.manualPercent, 100);
    CHECK(b.logged(EV_DEFAULTS_LOADED, 0));
}

TEST(settings_from_another_version_are_rejected) {
    Rig r;
    static Settings s;
    s = r.ctl.settings;
    s.version = SETTINGS_VERSION + 1; // valid checksum, wrong layout version
    s.crc = crc16(reinterpret_cast<const uint8_t*>(&s), offsetof(Settings, crc));
    CHECK(!settingsValid(s));
}

TEST(a_failed_write_is_logged_as_a_fault) {
    Rig r;
    r.hal.nvFail = true;
    r.ctl.setManualPercent(80);
    CHECK(r.faultLogged(EV_NV_ERROR));
    CHECK_EQ(r.ctl.settings.opt.manualPercent, 80); // keeps working from RAM
}

TEST(factory_reset_restores_defaults_and_stops_zones) {
    Rig r;
    r.ctl.setManualPercent(10);
    r.ctl.startProgram(P_TUNNELS);
    r.advance(6);
    r.ctl.factoryReset();
    CHECK_EQ(r.ctl.settings.opt.manualPercent, 100);
    CHECK_EQ(r.ctl.openCount(), 0);
}

TEST(options_check_their_ranges) {
    Rig r;
    uint16_t v, lo, hi;
    CHECK(r.ctl.getOption(20, v, lo, hi));
    CHECK_EQ(lo, 0);
    CHECK_EQ(hi, 6);
    CHECK(!r.ctl.setOption(20, 7));
    CHECK(!r.ctl.setOption(21, 0)); // parallel manual is 1..4
    CHECK(!r.ctl.setOption(99, 1)); // no such option
    CHECK(r.ctl.setOption(32, 99));
    CHECK(r.ctl.getOption(8, v, lo, hi));
    CHECK_EQ(v, 100);
    for (uint8_t i = 0; i < OPTION_COUNT; i++) CHECK(optionName(OPTION_NUMBERS[i]) != nullptr);
}
