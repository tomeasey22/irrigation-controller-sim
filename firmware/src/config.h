/**
 * @file config.h
 * @brief Build-time limits for the MW-16 multi-wire irrigation controller model.
 *
 * Everything is sized at compile time and nothing is allocated on the heap.
 * On a small microcontroller the heap fragments over months of uptime, so
 * fixed arrays make memory use predictable and visible in the map file.
 */
#pragma once
#include <stdint.h>

// ---- capacity ------------------------------------------------------------------
#define NUM_ZONES       16 ///< zone (valve) outputs Z1..Z16, 24 VAC solenoids
#define NUM_PROGRAMS    28 ///< programs available; option 6 sets how many are in use
#define MAX_ROWS        16 ///< program rows, run one after another
#define MAX_COLS        4  ///< program columns, run side by side
#define MAX_AUTO_STARTS 6  ///< automatic start times per program
#define MAX_OPEN_ZONES  6  ///< output current limit: zones energised at once
#define NUM_PUMPS       2  ///< pump outputs P1 and P2
#define NUM_GROUPS      8  ///< zone groups for group percent
#define NAME_LEN        11 ///< 10 characters plus the terminating zero

// ---- logs ----------------------------------------------------------------------
#define LOG_SIZE       64 ///< event log entries
#define ZONE_LOG_SIZE  30 ///< zone log: last 30 zones run
#define FAULT_LOG_SIZE 16 ///< fault log entries

// ---- limits and timing ------------------------------------------------------------
#define NO_START     0xFFFF ///< marks an unused start-time slot
#define MAX_PERCENT  250    ///< ceiling for manual, program and group percent
#define FLOW_WINDOW  10     ///< seconds of meter pulses averaged into the flow reading
#define FLOW_CONFIRM 5      ///< seconds a reading must stay out of range to count as a fault
#define LEAK_SECONDS 60     ///< flow with every zone shut must last this long to be a leak

// ---- non-volatile storage ---------------------------------------------------------
#define NV_SIZE          16384  ///< bytes of EEPROM or flash reserved for settings
#define SETTINGS_ADDR    0      ///< where the settings block starts
#define SETTINGS_MAGIC   0x4D57 ///< "MW": marks a block this firmware wrote
#define SETTINGS_VERSION 2      ///< bump when the Settings layout changes
