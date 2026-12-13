/**
 * @file sim_hal.h
 * @brief A simulated board for running the firmware on a PC.
 *
 * Outputs are just stored, inputs are set by the caller, the flow meter reads
 * the expected flow of every open valve plus any injected leak, and the
 * non-volatile memory is a byte array that can be loaded from and saved to a
 * file so settings survive a "power cycle" of the simulator.
 */
#pragma once
#include <stdio.h>
#include <string.h>
#include "hal.h"
#include "model.h"

class SimHal : public Hal {
  public:
    uint32_t ms = 0;
    bool out[OUT_COUNT] = {};
    bool in[IN_COUNT] = {};
    uint16_t wind = 0;
    uint16_t leak = 0;                  ///< extra flow, e.g. a burst pipe
    const Settings* settings = nullptr; ///< for valve flow rates
    uint8_t nv[NV_SIZE];
    uint32_t watchdogKicks = 0;
    bool nvFail = false; ///< simulate a failed EEPROM

    SimHal() { memset(nv, 0xFF, sizeof nv); } // erased flash reads as 0xFF

    uint32_t millis() override { return ms; }
    void setOutput(uint8_t id, bool on) override {
        if (id < OUT_COUNT) out[id] = on;
    }
    bool readInput(uint8_t id) override { return id < IN_COUNT && in[id]; }
    uint16_t windSpeedKph() override { return wind; }
    uint16_t flowLpm() override {
        uint32_t f = leak;
        if (settings)
            for (uint8_t v = 0; v < NUM_VALVES; v++)
                if (out[v]) f += settings->valves[v].expectedLpm;
        return (uint16_t)(f > 0xFFFF ? 0xFFFF : f);
    }
    bool nvRead(uint16_t addr, void* buf, uint16_t len) override {
        if (nvFail || (uint32_t)addr + len > NV_SIZE) return false;
        memcpy(buf, nv + addr, len);
        return true;
    }
    bool nvWrite(uint16_t addr, const void* buf, uint16_t len) override {
        if (nvFail || (uint32_t)addr + len > NV_SIZE) return false;
        memcpy(nv + addr, buf, len);
        return true;
    }
    void kickWatchdog() override { watchdogKicks++; }

    bool loadNvFile(const char* path) {
        FILE* f = fopen(path, "rb");
        if (!f) return false;
        size_t n = fread(nv, 1, sizeof nv, f);
        fclose(f);
        return n == sizeof nv;
    }
    bool saveNvFile(const char* path) const {
        FILE* f = fopen(path, "wb");
        if (!f) return false;
        size_t n = fwrite(nv, 1, sizeof nv, f);
        fclose(f);
        return n == sizeof nv;
    }
};
