/**
 * @file fixture.h
 * @brief Shared set-up: a simulated board and a controller, plus time helpers.
 */
#pragma once
#include "comms.h"
#include "controller.h"
#include "sim_hal.h"

struct Rig {
    SimHal hal;
    Controller ctl;
    Comms comms;
    char reply[COMMS_REPLY_SIZE];

    Rig() : ctl(hal), comms(ctl), reply() {
        hal.ctl = &ctl;
        ctl.begin();
    }

    /// Advance simulated time, calling update() every 100 ms like a busy main loop.
    void advance(uint32_t seconds) {
        for (uint32_t i = 0; i < seconds * 10; i++) {
            hal.ms += 100;
            ctl.update();
        }
    }

    /// Set the clock to day d (0 = Monday) at hh:mm:00.
    void at(uint8_t d, uint8_t hh, uint8_t mm) { ctl.setClock(d, (uint16_t)(hh * 60 + mm)); }

    /// Pumps start without priming, so zones open in the same second they are requested.
    void noPrime() {
        for (uint8_t i = 0; i < NUM_PUMPS; i++) ctl.settings.pumps[i].primeSeconds = 0;
        ctl.commit();
    }

    const char* send(const char* line) {
        comms.handleLine(line, reply, sizeof reply);
        return reply;
    }

    bool logged(uint8_t code, int16_t arg) const {
        for (uint8_t i = 0; i < ctl.log.count; i++) {
            const Event& e = ctl.log.recent(i);
            if (e.code == code && e.arg == arg) return true;
        }
        return false;
    }

    bool faultLogged(uint8_t code) const {
        for (uint8_t i = 0; i < ctl.faultLog.count; i++)
            if (ctl.faultLog.recent(i).code == code) return true;
        return false;
    }
};

// Program and zone numbers in the factory settings (0-based).
enum { P_TUNNELS = 0, P_BEDS = 1, P_MIST = 2, P_CONTAINERS = 3, P_FEED = 4, P_EMPTY = 5 };
enum { MON = 0, TUE = 1, WED = 2, THU = 3, FRI = 4, SAT = 5, SUN = 6 };
