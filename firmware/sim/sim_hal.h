/**
 * @file sim_hal.h
 * @brief A simulated board for running the firmware on a PC.
 *
 * Outputs are stored, inputs are set by the caller, and the flow meter produces
 * pulses from the nominal flow of every open zone (midway between its limits)
 * plus any injected extra flow. The non-volatile memory is a byte array that can
 * be loaded from and saved to a file, so settings survive a simulated power cycle.
 */
#pragma once
#include <stdio.h>
#include <string.h>
#include "controller.h"

class SimHal : public Hal {
  public:
    uint32_t ms = 0;
    bool out[OUT_COUNT] = {};
    bool in[IN_COUNT] = {};
    uint16_t wind = 0;
    uint32_t extraMls = 0;       ///< extra flow (mL/s): a burst pipe, a stuck valve or a leak
    uint32_t flowScalePct = 100; ///< scales zone flow, e.g. 50 = half flow (blocked filter)
    const Controller* ctl = nullptr;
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

    /// Flow present right now (mL/s), from the open outputs.
    uint32_t trueFlowMls() const {
        uint64_t f = 0;
        if (ctl)
            for (uint8_t z = 0; z < NUM_ZONES; z++)
                if (out[z]) f += (ctl->settings.zones[z].lowMls + ctl->settings.zones[z].highMls) / 2;
        f = f * flowScalePct / 100 + extraMls;
        return (uint32_t)f;
    }

    uint32_t flowPulses() override {
        // Integrate flow since the last reading and turn whole meter volumes into pulses.
        uint32_t dt = ms - lastFlowMs_;
        lastFlowMs_ = ms;
        mlAcc_ += (uint64_t)trueFlowMls() * dt / 1000;
        uint32_t per = ctl ? ctl->mlPerPulse() : 1000;
        pulses_ += (uint32_t)(mlAcc_ / per);
        mlAcc_ %= per;
        return pulses_;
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

  private:
    uint32_t lastFlowMs_ = 0;
    uint64_t mlAcc_ = 0;
    uint32_t pulses_ = 0;
};
