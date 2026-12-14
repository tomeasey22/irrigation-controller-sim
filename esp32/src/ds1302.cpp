#include "ds1302.h"
#include <Arduino.h>

// Command bytes (datasheet, Table 3). Bit 0 set means read.
static const uint8_t CMD_CLOCK_BURST_W = 0xBE;
static const uint8_t CMD_CLOCK_BURST_R = 0xBF;
static const uint8_t CMD_WP_W = 0x8E; ///< write-protect register
static const uint8_t CMD_RAM_BURST_W = 0xFE;
static const uint8_t CMD_RAM_BURST_R = 0xFF;
static const uint8_t RAM_MAGIC = 0xC5; ///< marks RAM this firmware wrote

static uint8_t toBcd(uint8_t v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }
static uint8_t fromBcd(uint8_t v) { return (uint8_t)((v >> 4) * 10 + (v & 0x0F)); }

/// Days from 1 Jan 2000 to the given date; years 2000 to 2099, where every 4th is a leap year.
static uint32_t daysSince2000(uint8_t yy, uint8_t month, uint8_t date) {
    static const uint16_t before[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    uint32_t d = (uint32_t)yy * 365u + (yy + 3u) / 4u; // leap days in the years before yy
    d += before[month - 1] + (date - 1);
    if (month > 2 && yy % 4 == 0) d++;
    return d;
}

void Ds1302::begin() {
    pinMode(ce_, OUTPUT);
    pinMode(clk_, OUTPUT);
    digitalWrite(ce_, LOW);
    digitalWrite(clk_, LOW);
    pinMode(dat_, INPUT);
}

void Ds1302::startXfer() {
    digitalWrite(clk_, LOW);
    digitalWrite(ce_, HIGH);
    delayMicroseconds(4); // CE to clock setup time
}

void Ds1302::endXfer() {
    digitalWrite(ce_, LOW);
    pinMode(dat_, INPUT);
    delayMicroseconds(4); // CE inactive time
}

void Ds1302::writeByte(uint8_t b) {
    pinMode(dat_, OUTPUT);
    for (uint8_t i = 0; i < 8; i++) {
        digitalWrite(dat_, (b & 1) ? HIGH : LOW);
        delayMicroseconds(1);
        digitalWrite(clk_, HIGH); // the chip samples the bit here
        delayMicroseconds(1);
        digitalWrite(clk_, LOW);
        b >>= 1;
    }
}

uint8_t Ds1302::readByte() {
    // After a read command's last rising edge, the chip puts each bit out on the
    // following falling edge, so read first, then clock.
    pinMode(dat_, INPUT);
    uint8_t b = 0;
    for (uint8_t i = 0; i < 8; i++) {
        if (digitalRead(dat_) == HIGH) b |= (uint8_t)(1u << i);
        digitalWrite(clk_, HIGH);
        delayMicroseconds(1);
        digitalWrite(clk_, LOW);
        delayMicroseconds(1);
    }
    return b;
}

void Ds1302::writeReg(uint8_t cmd, uint8_t value) {
    startXfer();
    writeByte(cmd);
    writeByte(value);
    endXfer();
}

bool Ds1302::read(Clock& c) {
    uint8_t r[8];
    startXfer();
    writeByte(CMD_CLOCK_BURST_R);
    for (uint8_t i = 0; i < 8; i++) r[i] = readByte();
    endXfer();

    uint8_t ram[6];
    startXfer();
    writeByte(CMD_RAM_BURST_R);
    for (uint8_t i = 0; i < sizeof ram; i++) ram[i] = readByte();
    endXfer();

    if (r[0] & 0x80) return false; // clock halted: never set, or the battery ran flat
    if (r[2] & 0x80) return false; // 12-hour mode: this firmware never sets it
    uint8_t sec = fromBcd(r[0] & 0x7F), min = fromBcd(r[1] & 0x7F), hour = fromBcd(r[2] & 0x3F);
    uint8_t date = fromBcd(r[3] & 0x3F), month = fromBcd(r[4] & 0x1F), dow = r[5] & 0x07;
    uint8_t yy = fromBcd(r[6]);
    if (sec > 59 || min > 59 || hour > 23 || dow < 1 || dow > 7 || month < 1 || month > 12 || date < 1 ||
        date > 31 || yy > 99)
        return false;
    if (ram[0] != RAM_MAGIC || ram[1] < 1 || ram[1] > 14) return false;

    uint32_t days = daysSince2000(yy, month, date);
    c.day = (uint8_t)(dow - 1); // the chip counts 1 to 7; the controller counts Monday as 0
    c.minute = (uint16_t)(hour * 60 + min);
    c.second = sec;
    c.count14 = (uint8_t)((ram[1] - 1 + days) % 14 + 1);
    uint32_t base =
        (uint32_t)ram[2] | (uint32_t)ram[3] << 8 | (uint32_t)ram[4] << 16 | (uint32_t)ram[5] << 24;
    c.dayNumber = base + days;
    return true;
}

void Ds1302::write(const Clock& c) {
    writeReg(CMD_WP_W, 0x00); // allow writes

    const uint8_t r[8] = {
        toBcd(c.second),                 // seconds; bit 7 clear starts the clock
        toBcd((uint8_t)(c.minute % 60)), // minutes
        toBcd((uint8_t)(c.minute / 60)), // hours, 24-hour mode
        toBcd(1),                        // date: 1st
        toBcd(1),                        // month: January
        (uint8_t)(c.day + 1),            // day of the week, 1 = Monday
        toBcd(0),                        // year: 2000
        0x00,                            // write-protect off
    };
    startXfer();
    writeByte(CMD_CLOCK_BURST_W);
    for (uint8_t i = 0; i < 8; i++) writeByte(r[i]);
    endXfer();

    const uint8_t ram[6] = { RAM_MAGIC,
                             c.count14,
                             (uint8_t)c.dayNumber,
                             (uint8_t)(c.dayNumber >> 8),
                             (uint8_t)(c.dayNumber >> 16),
                             (uint8_t)(c.dayNumber >> 24) };
    startXfer();
    writeByte(CMD_RAM_BURST_W);
    for (uint8_t i = 0; i < sizeof ram; i++) writeByte(ram[i]);
    endXfer();
}
