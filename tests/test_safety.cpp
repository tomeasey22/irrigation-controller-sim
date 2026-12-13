/**
 * @file test_safety.cpp
 * @brief Weather holds, flow protection and the remote stop input.
 */
#include "fixture.h"
#include "test_framework.h"

TEST(rain_holds_a_program_and_resumes_with_time_kept) {
    Rig r;
    r.ctl.startProgram(P_BEDS); // rain-inhibited, 900 s per valve
    r.advance(10);
    CHECK_EQ(r.ctl.valves[6].remaining, 891);
    r.hal.in[IN_RAIN] = true;
    r.advance(5);
    CHECK_EQ(r.ctl.runs[P_BEDS].state, P_PAUSED);
    CHECK(!r.ctl.valves[6].on);
    CHECK_EQ(r.ctl.valves[6].remaining, 890); // time left is kept while held
    CHECK(r.logged(EV_RAIN_HOLD, 2));
    r.hal.in[IN_RAIN] = false;
    r.advance(1);
    CHECK_EQ(r.ctl.runs[P_BEDS].state, P_RUNNING);
    CHECK(r.ctl.valves[6].on);
    CHECK_EQ(r.ctl.valves[6].remaining, 890);
    CHECK(r.logged(EV_RESUME, 2));
}

TEST(rain_does_not_hold_an_indoor_program) {
    Rig r;
    r.ctl.startProgram(P_TUNNELS);
    r.hal.in[IN_RAIN] = true;
    r.advance(5);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_RUNNING);
}

TEST(wind_above_limit_keeps_a_program_waiting) {
    Rig r; // Beds wind limit: 30 km/h
    r.hal.wind = 31;
    r.ctl.startProgram(P_BEDS);
    r.advance(1);
    CHECK_EQ(r.ctl.runs[P_BEDS].state, P_QUEUED);
    CHECK(r.ctl.isHeld(P_BEDS));
    CHECK_EQ(r.ctl.openCount(), 0);
    r.hal.wind = 30; // at the limit is allowed
    r.advance(1);
    CHECK_EQ(r.ctl.runs[P_BEDS].state, P_RUNNING);
}

TEST(manual_run_refused_on_a_valve_held_by_a_program) {
    Rig r;
    r.ctl.startProgram(P_BEDS);
    r.advance(1);
    r.hal.in[IN_RAIN] = true;
    r.advance(1);
    CHECK(!r.ctl.valves[6].on);
    CHECK(!r.ctl.manualValve(6, 60)); // still owned by Beds
}

TEST(high_flow_shuts_everything_down) {
    Rig r;
    r.ctl.startProgram(P_TUNNELS); // expects 80 L/min
    r.advance(1);
    r.hal.leak = 200; // 280 L/min > 150 % of 80
    r.advance(19);
    CHECK_EQ(r.ctl.alarm, ALARM_NONE);
    r.advance(1);
    CHECK_EQ(r.ctl.alarm, ALARM_HIGH_FLOW);
    CHECK_EQ(r.ctl.openCount(), 0);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_IDLE);
    CHECK(r.hal.out[OUT_ALARM_LED]);
}

TEST(normal_flow_variation_does_not_trip) {
    Rig r;
    r.ctl.startProgram(P_TUNNELS);
    r.advance(1);
    r.hal.leak = 40; // 120 L/min = exactly 150 %
    r.advance(60);
    CHECK_EQ(r.ctl.alarm, ALARM_NONE);
}

TEST(leak_alarm_after_a_minute_with_valves_shut) {
    Rig r;
    r.hal.leak = 10;
    r.advance(59);
    CHECK_EQ(r.ctl.alarm, ALARM_NONE);
    r.advance(1);
    CHECK_EQ(r.ctl.alarm, ALARM_LEAK);
    CHECK(r.logged(EV_LEAK_ALARM, 10));
}

TEST(small_flow_at_the_threshold_is_not_a_leak) {
    Rig r;
    r.hal.leak = LEAK_LPM_LIMIT;
    r.advance(120);
    CHECK_EQ(r.ctl.alarm, ALARM_NONE);
}

TEST(clearing_an_alarm_turns_the_led_off) {
    Rig r;
    r.hal.leak = 10;
    r.advance(60);
    r.hal.leak = 0;
    r.ctl.clearAlarm();
    CHECK_EQ(r.ctl.alarm, ALARM_NONE);
    CHECK(!r.hal.out[OUT_ALARM_LED]);
    CHECK(r.logged(EV_ALARM_CLEARED, 0));
}

TEST(remote_stop_input_stops_everything) {
    Rig r;
    r.ctl.startProgram(P_TUNNELS);
    r.advance(1);
    r.hal.in[IN_REMOTE_STOP] = true;
    r.advance(1);
    CHECK_EQ(r.ctl.openCount(), 0);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_IDLE);
}
