/**
 * @file esp32_hal.h
 * @brief The Hal interface on a real ESP32, wired as in board_pins.h.
 *
 * Zones 1 to 16 go through a PCA9685 on the I2C bus; pumps and the alarm LED use
 * ESP32 pins. Flow pulses are counted by an interrupt. Settings live in a 16 KB file
 * on the LittleFS flash file system, mirrored in RAM so reads cost nothing.
 */
#pragma once
#include "config.h"
#include "hal.h"

class EspHal : public Hal {
  public:
    /// Sets up pins, I2C, the PCA9685, the flow interrupt, flash storage and the watchdog.
    void begin();

    uint32_t millis() override;
    void setOutput(uint8_t id, bool on) override;
    bool readInput(uint8_t id) override;
    uint16_t windSpeedKph() override;
    uint32_t flowPulses() override;
    bool nvRead(uint16_t addr, void* buf, uint16_t len) override;
    bool nvWrite(uint16_t addr, const void* buf, uint16_t len) override;
    void kickWatchdog() override;

    bool pcaFound() const { return pcaOk_; }
    bool storageOk() const { return fsOk_; }
    bool output(uint8_t id) const { return id < OUT_COUNT && out_[id]; }

  private:
    static bool pcaWrite(uint8_t reg, const uint8_t* data, uint8_t len);
    void pcaChannel(uint8_t ch, bool on);

    bool out_[OUT_COUNT] = {};
    bool sent_[OUT_COUNT] = {};
    bool pcaOk_ = false;
    bool fsOk_ = false;
    uint8_t nv_[NV_SIZE] = {};
};
