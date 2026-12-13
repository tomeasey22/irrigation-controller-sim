/**
 * @file test_settings.cpp
 * @brief Non-volatile settings: checksum, power cycles, corruption and write failures.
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
    Settings stored;
    CHECK(loadSettings(r.hal, stored));
    CHECK_EQ(stored.budgetPct, 100);
}

TEST(settings_survive_a_power_cycle) {
    Rig a;
    a.ctl.setBudget(70);
    a.ctl.setProgramEnabled(P_MIST, false);

    Rig b; // a second "power-up" on the same memory
    memcpy(b.hal.nv, a.hal.nv, NV_SIZE);
    b.ctl.begin();
    CHECK_EQ(b.ctl.settings.budgetPct, 70);
    CHECK(!b.ctl.settings.programs[P_MIST].enabled);
    CHECK(!b.logged(EV_DEFAULTS_LOADED, 0));
}

TEST(corrupt_settings_fall_back_to_defaults) {
    Rig a;
    a.ctl.setBudget(70);
    Rig b;
    memcpy(b.hal.nv, a.hal.nv, NV_SIZE);
    b.hal.nv[10] ^= 0xFF; // one damaged byte
    b.ctl.begin();
    CHECK_EQ(b.ctl.settings.budgetPct, 100);
    CHECK(b.logged(EV_DEFAULTS_LOADED, 0));
}

TEST(settings_from_another_version_are_rejected) {
    Rig r;
    Settings s = r.ctl.settings;
    s.version = SETTINGS_VERSION + 1; // valid checksum, wrong layout version
    s.crc = crc16(reinterpret_cast<const uint8_t*>(&s), offsetof(Settings, crc));
    CHECK(!settingsValid(s));
}

TEST(a_failed_write_is_logged_and_ram_settings_kept) {
    Rig r;
    r.hal.nvFail = true;
    r.ctl.setBudget(80);
    CHECK(r.logged(EV_NV_ERROR, 0));
    CHECK_EQ(r.ctl.settings.budgetPct, 80); // keeps working from RAM
}

TEST(factory_reset_restores_defaults_and_stops_valves) {
    Rig r;
    r.ctl.setBudget(10);
    r.ctl.startProgram(P_TUNNELS);
    r.advance(1);
    r.ctl.factoryReset();
    CHECK_EQ(r.ctl.settings.budgetPct, 100);
    CHECK_EQ(r.ctl.openCount(), 0);
}
