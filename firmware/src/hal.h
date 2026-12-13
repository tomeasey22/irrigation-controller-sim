/**
 * @file hal.h
 * @brief Hardware abstraction layer (HAL).
 *
 * The controller logic talks only to this interface. On the real board it is
 * backed by GPIO, a pulse counter, an EEPROM or flash page and a watchdog
 * timer; on a PC it is backed by a simulated board (see firmware/sim) or by
 * the tests. Keeping hardware behind one interface is what lets the same
 * scheduler code run on the bench, in unit tests and on the product.
 */
#pragma once
#include <stdint.h>

/** Output channels. Zone outputs come first so a zone index maps straight to a channel. */
enum OutputId : uint8_t {
    OUT_ZONE_FIRST = 0, ///< 0..15 = zone outputs Z1..Z16 (common C1)
    OUT_PUMP1 = 16,     ///< pump relay P1
    OUT_PUMP2 = 17,     ///< pump relay P2
    OUT_ALARM_LED = 18,
    OUT_COUNT
};

/** Digital inputs (dry contacts). */
enum InputId : uint8_t {
    IN_RAIN = 0, ///< rain switch
    IN_SUSPEND,  ///< suspend input I1 (for example a float switch on the supply tank)
    IN_START,    ///< start input I2 (a closure starts a chosen program)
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

    /// Running total of flow-meter pulses since power-up (wraps at 2^32).
    virtual uint32_t flowPulses() = 0;

    /// Non-volatile memory (EEPROM or a flash page). Return false on a hardware error.
    virtual bool nvRead(uint16_t addr, void* buf, uint16_t len) = 0;
    virtual bool nvWrite(uint16_t addr, const void* buf, uint16_t len) = 0;

    /// Must be called regularly, or the watchdog timer resets the microcontroller.
    virtual void kickWatchdog() = 0;
};
