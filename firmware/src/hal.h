/**
 * @file hal.h
 * @brief Hardware abstraction layer (HAL).
 *
 * The controller logic talks only to this interface. On the real board it is
 * backed by GPIO, a pulse counter, an EEPROM or flash page and a watchdog
 * timer; on a PC it is backed by a simulated board (see firmware/sim) or by
 * the test double in tests/. Keeping hardware behind one interface is what
 * lets the same scheduler code run on the bench, in unit tests and on the
 * product.
 */
#pragma once
#include <stdint.h>

/** Output channels. Valve outputs come first so a valve index maps straight to a channel. */
enum OutputId : uint8_t {
    OUT_VALVE_FIRST = 0, ///< 0..15 = valve outputs
    OUT_PUMP = 16,       ///< pump start relay
    OUT_MASTER = 17,     ///< master valve
    OUT_ALARM_LED = 18,
    OUT_COUNT
};

/** Digital inputs (dry contacts). */
enum InputId : uint8_t {
    IN_RAIN = 0,    ///< rain sensor
    IN_REMOTE_STOP, ///< remote stop / interlock
    IN_COUNT
};

class Hal {
  public:
    virtual ~Hal() {}

    /// Milliseconds since power-up. Allowed to wrap at 2^32 (about 49.7 days).
    virtual uint32_t millis() = 0;

    virtual void setOutput(uint8_t id, bool on) = 0;
    virtual bool readInput(uint8_t id) = 0;
    virtual uint16_t windSpeedKph() = 0; ///< anemometer, scaled from pulse frequency
    virtual uint16_t flowLpm() = 0;      ///< flow meter, scaled from pulse count

    /// Non-volatile memory (EEPROM or a flash page). Return false on a hardware error.
    virtual bool nvRead(uint16_t addr, void* buf, uint16_t len) = 0;
    virtual bool nvWrite(uint16_t addr, const void* buf, uint16_t len) = 0;

    /// Must be called regularly, or the watchdog timer resets the microcontroller.
    virtual void kickWatchdog() = 0;
};
