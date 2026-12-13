/**
 * @file settings.h
 * @brief Loading and saving the Settings block in non-volatile memory.
 */
#pragma once
#include <stddef.h>
#include "hal.h"
#include "model.h"

/// CRC-16/CCITT-FALSE (polynomial 0x1021, initial value 0xFFFF).
uint16_t crc16(const uint8_t* data, size_t len);

/// Sets magic, version and crc so the block can be stored.
void settingsSeal(Settings& s);

/// True if magic, version and crc all match.
bool settingsValid(const Settings& s);

/// Reads and checks the block. Returns false if it is missing, from another version or corrupt.
bool loadSettings(Hal& hal, Settings& s);

/// Seals and writes the block. Returns false on a hardware write error.
bool saveSettings(Hal& hal, Settings& s);
