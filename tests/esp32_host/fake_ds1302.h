/**
 * @file fake_ds1302.h
 * @brief A bit-level model of the DS1302, wired to the stub pins, so the driver's
 * serial protocol is exercised edge by edge rather than assumed.
 *
 * Behaviour follows the Maxim datasheet: command and data bits arrive LSB first and
 * are sampled on rising clock edges; for a read, the chip drives each data bit after
 * the falling edge that follows the command byte; a clock burst moves 8 registers.
 */
#pragma once
#include <stdint.h>
#include <string.h>

struct FakeDs1302 {
    FakeDs1302(uint8_t ce_, uint8_t dat_, uint8_t clk_) : ce(ce_), dat(dat_), clk(clk_) {}
    uint8_t ce, dat, clk;
    bool present = true;
    uint8_t reg[8] = { 0x80, 0, 0, 1, 1, 1, 0, 0x80 }; // power-on: clock halted, write-protected
    uint8_t ram[31] = {};

    bool ceHigh = false, clkHigh = false, mcuDat = false;
    uint8_t shift = 0, bits = 0, cmd = 0, index = 0;
    bool haveCmd = false, reading = false;
    int outLevel = 0;

    void pinWritten(uint8_t pin, uint8_t v) {
        if (!present) return;
        if (pin == ce) {
            ceHigh = v;
            shift = bits = index = 0;
            haveCmd = reading = false;
        } else if (pin == dat) {
            mcuDat = v;
        } else if (pin == clk) {
            bool rising = v && !clkHigh, falling = !v && clkHigh;
            clkHigh = v;
            if (!ceHigh) return;
            if (rising && !reading) {
                shift = (uint8_t)(shift | (mcuDat ? 1u << bits : 0u));
                if (++bits == 8) {
                    byteIn(shift);
                    shift = bits = 0;
                }
            } else if (falling && reading) {
                outLevel = (current() >> bits) & 1;
                if (++bits == 8) {
                    bits = 0;
                    index++;
                }
            }
        }
    }

    // A read command's first data bit appears on the falling edge right after the
    // command's last rising edge.
    void byteIn(uint8_t b) {
        if (!haveCmd) {
            cmd = b;
            haveCmd = true;
            if (cmd & 1) {
                reading = true;
                bits = 0;
                index = 0;
            }
            return;
        }
        bool wp = reg[7] & 0x80;
        if (cmd == 0x8E)
            reg[7] = b;
        else if (cmd == 0xBE && !wp && index < 8)
            reg[index++] = b;
        else if (cmd == 0xFE && !wp && index < 31)
            ram[index++] = b;
    }
    uint8_t current() const {
        if (cmd == 0xBF) return index < 8 ? reg[index] : 0;
        if (cmd == 0xFF) return index < 31 ? ram[index] : 0;
        return 0;
    }
    int read(uint8_t pin) const {
        if (pin != dat) return -1;
        return present && ceHigh && reading ? outLevel : 0; // a missing chip leaves the line low
    }
};
