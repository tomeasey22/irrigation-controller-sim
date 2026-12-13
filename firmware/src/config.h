/**
 * @file config.h
 * @brief Build-time limits for the MW-16 multi-wire irrigation controller.
 *
 * Everything is sized at compile time and nothing is allocated on the heap.
 * On a small microcontroller the heap fragments over months of uptime, so
 * fixed arrays make memory use predictable and visible in the map file.
 */
#pragma once
#include <stdint.h>

#define NUM_VALVES   16 ///< valve outputs V1..V16 (24 VAC solenoids)
#define NUM_PROGRAMS 6  ///< independent irrigation programs
#define MAX_STEPS    16 ///< valves per program, run in any order
#define MAX_STARTS   4  ///< automatic start times per program
#define MAX_PARALLEL 6  ///< hydraulic limit: valves open at once, across all programs
#define LOG_SIZE     32 ///< event log ring buffer entries
#define NAME_LEN     12 ///< names include the terminating zero

#define NO_START          0xFFFF ///< marks an unused start-time slot
#define LEAK_LPM_LIMIT    5      ///< flow with every valve shut that counts as a leak (L/min)
#define LEAK_SECONDS      60     ///< a leak must persist this long before the alarm
#define HIGH_FLOW_PCT     150    ///< flow above this % of expected trips a high-flow alarm
#define HIGH_FLOW_SECONDS 20     ///< ...if it persists this long
#define MAX_BUDGET_PCT    250    ///< water budget ceiling

#define NV_SIZE          1024   ///< bytes of non-volatile memory reserved for settings
#define SETTINGS_ADDR    0      ///< where the settings block starts in non-volatile memory
#define SETTINGS_MAGIC   0x4D57 ///< "MW": marks a block this firmware wrote
#define SETTINGS_VERSION 1      ///< bump when the Settings layout changes
