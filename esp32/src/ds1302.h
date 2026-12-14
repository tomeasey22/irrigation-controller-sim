/**
 * @file ds1302.h
 * @brief DS1302 real-time clock, so the controller keeps time while unplugged.
 *
 * The controller's clock is a day of the week, a time and a 14-day count (for odd and
 * even days), not a calendar date. The DS1302 keeps the time and weekday running on
 * its coin cell; when the clock is set, its date is set to 1 Jan 2000 and the 14-day
 * count and day number go in the chip's battery-backed RAM. At power-up the date then
 * says how many days have passed, which moves those counts on.
 *
 * The chip uses its own three-wire serial link (Maxim datasheet, "Data transfer"):
 * bits go least significant first, written on a rising clock edge and read after a
 * falling one, while CE is high.
 */
#pragma once
#include <stdint.h>
#include "model.h"

class Ds1302 {
  public:
    Ds1302(uint8_t ce, uint8_t dat, uint8_t clk) : ce_(ce), dat_(dat), clk_(clk) {}

    void begin();

    /// Reads the time into c. False if no chip answers, the clock was never set, or
    /// the readings make no sense (for example a missing chip reading all zeros).
    bool read(Clock& c);

    /// Writes c to the chip and starts it running.
    void write(const Clock& c);

  private:
    void startXfer();
    void endXfer();
    void writeByte(uint8_t b);
    uint8_t readByte();
    void writeReg(uint8_t cmd, uint8_t value);

    uint8_t ce_, dat_, clk_;
};
