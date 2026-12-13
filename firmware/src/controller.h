/**
 * @file controller.h
 * @brief The irrigation scheduler: program state machines, valve timing,
 * sensor holds, flow protection and output driving.
 *
 * Call update() from the main loop as often as possible. It does its work once
 * per elapsed second, measured from Hal::millis(), so a slow loop never loses
 * time and a fast loop never double-counts it.
 */
#pragma once
#include "hal.h"
#include "model.h"

enum Alarm : uint8_t { ALARM_NONE, ALARM_LEAK, ALARM_HIGH_FLOW };

class Controller {
  public:
    explicit Controller(Hal& hal);

    /// Power-up: load settings (or factory defaults), reset run state, log it.
    void begin();

    /// Main-loop hook. Kicks the watchdog and runs one tick per elapsed second.
    void update();

    // ---- commands (from the keypad, the comms port or the web app) --------
    bool startProgram(uint8_t p); ///< false if out of range, empty or already active
    void stopProgram(uint8_t p);
    void stopAll();
    bool manualValve(uint8_t v, uint16_t seconds); ///< false if busy or at the parallel limit
    void setBudget(uint16_t pct);                  ///< clamps to MAX_BUDGET_PCT and saves
    bool setProgramEnabled(uint8_t p, bool on);    ///< saves; false if out of range
    void factoryReset();                           ///< stops everything, restores defaults, saves
    void clearAlarm();
    void setClock(uint8_t day, uint16_t minute);

    // ---- read-only views for the display and comms --------------------------
    uint8_t openCount() const;
    uint16_t expectedFlow() const;
    bool rainWet() const { return rain_; }
    uint16_t wind() const { return wind_; }
    uint16_t flow() const { return flow_; }
    bool pumpOn() const { return openCount() > 0; }
    bool isHeld(uint8_t p) const;

    Settings settings;             ///< persisted configuration
    ValveState valves[NUM_VALVES]; ///< live valve state
    ProgramRun runs[NUM_PROGRAMS]; ///< live program state
    Clock clock;
    EventLog log;
    Alarm alarm;

  private:
    void tickSecond();
    void readSensors();
    void checkStarts();
    void serviceValves();
    void runPrograms();
    void checkFlow();
    void driveOutputs();
    void openValve(uint8_t v, uint16_t seconds, int8_t owner);
    void closeValve(uint8_t v, bool keepTime);
    void resetRunState();
    void persist();

    Hal& hal_;
    uint32_t lastMs_;
    bool rain_;
    uint16_t wind_;
    uint16_t flow_;
    uint16_t leakTimer_;
    uint16_t highFlowTimer_;
};
