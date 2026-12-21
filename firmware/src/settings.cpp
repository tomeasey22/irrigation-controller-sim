/**
 * @file settings.cpp
 * @brief CRC-protected settings storage.
 */
#include "settings.h"

// The whole block must fit the space reserved for it.
static_assert(sizeof(Settings) <= NV_SIZE, "Settings no longer fits in NV_SIZE");

uint16_t crc16(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)(data[i] << 8);
        for (uint8_t b = 0; b < 8; b++)
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
    return crc;
}

// The CRC covers every byte before the crc field, padding included. Settings
// are always built from a zeroed struct (see loadFactoryDefaults), so padding
// bytes are deterministic.
static uint16_t blockCrc(const Settings& s) {
    return crc16(reinterpret_cast<const uint8_t*>(&s), offsetof(Settings, crc));
}

void settingsSeal(Settings& s) {
    s.magic = SETTINGS_MAGIC;
    s.version = SETTINGS_VERSION;
    s.crc = blockCrc(s);
}

bool settingsValid(const Settings& s) {
    return s.magic == SETTINGS_MAGIC && s.version == SETTINGS_VERSION && s.crc == blockCrc(s);
}

bool loadSettings(Hal& hal, Settings& s) {
    // Read into a scratch copy so a bad block never reaches s. The copy is static, not
    // on the stack: Settings is several KB, larger than a small MCU task's whole stack
    // (the ESP32's loop task has 8 KB by default).
    static Settings tmp;
    if (!hal.nvRead(SETTINGS_ADDR, &tmp, sizeof tmp)) return false;
    if (!settingsValid(tmp)) return false;
    s = tmp;
    return true;
}

bool saveSettings(Hal& hal, Settings& s) {
    settingsSeal(s);
    return hal.nvWrite(SETTINGS_ADDR, &s, sizeof s);
}
