/**
 * @file controller.h
 * @brief The irrigation scheduler: program state machines, zone timing, pumps,
 * inputs, weather holds, flow monitoring and output driving.
 *
 * Call update() from the main loop as often as possible. It does its work once
 * per elapsed second, measured from Hal::millis(), so a slow loop never loses
 * time and a fast loop never double-counts it.
 */
#pragma once
#include "hal.h"
#include "model.h"

enum Alarm : uint8_t { ALARM_NONE, ALARM_LEAK, ALARM_FLOW };

/// Option numbers that exist, in menu order.
extern const uint8_t OPTION_NUMBERS[];
extern const uint8_t OPTION_COUNT;
const char* optionName(uint8_t n);

class Controller {
  public:
    explicit Controller(Hal& hal);

    /// Power-up: load settings (or factory defaults), reset run state, log it.
    void begin();

    /// Main-loop hook. Kicks the watchdog and runs one tick per elapsed second.
    void update();

    // ---- commands (keypad, comms port, web app) --------------------------------
    bool startProgram(uint8_t p); ///< false if not startable or no slot free
    void stopProgram(uint8_t p);
    void stopAll();                               ///< programs, zones and manual pump runs
    bool advanceProgram(uint8_t p);               ///< skip to the next row (manual advance)
    bool manualZone(uint8_t z, uint16_t seconds); ///< manual run, or extend a manual run
    bool startPump(uint8_t pump, uint16_t seconds);
    void clearAlarm();
    void clearVolume(bool daily, bool total);
    void setClock(uint8_t day, uint16_t minute);
    void setCount14(uint8_t c);

    // ---- settings changes (each one is saved) -------------------------------------
    void setManualPercent(uint16_t pct);
    bool setProgramPercent(uint8_t p, uint16_t pct);
    bool setGroupPercent(uint8_t g, uint16_t pct); ///< g = 1..NUM_GROUPS
    bool setProgramEnabled(uint8_t p, bool on);
    bool setAutoDisabled(bool on);             ///< false if option 11 forbids it
    bool setOption(uint8_t n, uint16_t value); ///< false if unknown or out of range
    bool getOption(uint8_t n, uint16_t& value, uint16_t& min, uint16_t& max) const;
    void factoryReset();
    void commit(); ///< save after editing settings directly

    // ---- read-only views ------------------------------------------------------------
    uint8_t openCount() const;
    uint8_t pendingCount() const;
    uint8_t runningCount() const; ///< programs RUNNING or PAUSED
    uint8_t queuedCount() const;
    uint8_t parallelLimit() const;
    uint32_t expectedLowMls() const;  ///< sum of lower limits of open zones
    uint32_t expectedHighMls() const; ///< sum of upper limits of open zones
    uint32_t mlPerPulse() const;
    /// Pulses to millilitres. Exact for rotor meters whatever the K-factor
    /// (450 pulses per litre would give 2 mL, not 2.22 mL, through mlPerPulse).
    uint32_t pulsesToMl(uint64_t pulses) const;
    uint32_t effectiveSeconds(uint8_t p, const Cell& c) const; ///< after all percentages
    bool rainActive() const { return rain_; }
    uint16_t wind() const { return wind_; }
    bool suspendActive() const { return suspendIn_ && settings.opt.suspendMode != 0; }
    bool isHeld(uint8_t p) const;

    Settings settings;
    ZoneState zones[NUM_ZONES];
    ProgramRun runs[NUM_PROGRAMS];
    PumpState pumps[NUM_PUMPS];
    FlowState flow;
    Clock clock;
    EventLog log;
    ZoneLog zoneLog;
    FaultLog faultLog;
    Alarm alarm;

  private:
    void tickSecond();
    void newDay();
    void readSensors();
    void checkStarts();
    void servicePumps();
    void serviceZones();
    void runPrograms();
    void stepProgram(uint8_t p);
    bool startRow(uint8_t p);
    void endProgram(uint8_t p);
    bool programBusy(uint8_t p) const;
    bool hasWork(uint8_t p) const;
    bool dayMatches(const ProgramConfig& pc) const;
    void updatePumps();
    bool pumpsReady(uint8_t z) const;
    void checkFlow();
    void driveOutputs();
    void requestZone(uint8_t z, uint16_t seconds, int8_t owner);
    void openZone(uint8_t z);
    void holdZone(uint8_t z);
    void finishZone(uint8_t z);
    void resetRunState();
    void fault(uint8_t code, int16_t arg);

    Hal& hal_;
    uint32_t lastMs_;
    bool rain_;
    uint16_t wind_;
    bool suspendIn_;
    bool startIn_;
    uint16_t queueSeq_;
};
