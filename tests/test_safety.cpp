/**
 * @file test_safety.cpp
 * @brief Weather holds, the suspend and start inputs, and flow monitoring.
 */
#include "fixture.h"
#include "test_framework.h"

// ---------------------------------------------------------------- weather

TEST(rain_holds_a_program_and_resumes_with_time_kept) {
    Rig r;
    r.noPrime();
    r.ctl.startProgram(P_BEDS); // rain-inhibited, 900 s per zone
    r.advance(10);
    CHECK_EQ(r.ctl.zones[6].remaining, 891);
    r.hal.in[IN_RAIN] = true;
    r.advance(5);
    CHECK_EQ(r.ctl.runs[P_BEDS].state, P_PAUSED);
    CHECK(!r.ctl.zones[6].on);
    CHECK_EQ(r.ctl.zones[6].remaining, 890);
    CHECK(r.logged(EV_RAIN_HOLD, 2));
    CHECK(!r.hal.out[OUT_PUMP1]); // nothing to pump while held
    r.hal.in[IN_RAIN] = false;
    r.advance(1);
    CHECK_EQ(r.ctl.runs[P_BEDS].state, P_RUNNING);
    CHECK(r.ctl.zones[6].on);
    CHECK_EQ(r.ctl.zones[6].remaining, 890);
    CHECK(r.logged(EV_RESUME, 2));
}

TEST(rain_switch_option_off_ignores_rain) {
    Rig r;
    r.ctl.setOption(7, 0);
    r.hal.in[IN_RAIN] = true;
    r.ctl.startProgram(P_BEDS);
    r.advance(2);
    CHECK_EQ(r.ctl.runs[P_BEDS].state, P_RUNNING);
}

TEST(rain_does_not_hold_an_indoor_program_or_manual_zones) {
    Rig r;
    r.hal.in[IN_RAIN] = true;
    r.ctl.startProgram(P_TUNNELS);
    CHECK(r.ctl.manualZone(15, 60));
    r.advance(6);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_RUNNING);
    CHECK(r.ctl.zones[15].on);
}

TEST(wind_above_limit_holds_a_program) {
    Rig r; // Beds wind limit: 30 km/h
    r.hal.wind = 31;
    r.ctl.startProgram(P_BEDS);
    r.advance(2);
    CHECK_EQ(r.ctl.runs[P_BEDS].state, P_PAUSED);
    CHECK_EQ(r.ctl.openCount(), 0);
    r.hal.wind = 30; // at the limit is allowed
    r.advance(1);
    CHECK_EQ(r.ctl.runs[P_BEDS].state, P_RUNNING);
}

// ---------------------------------------------------------------- inputs

TEST(suspend_input_holds_every_program_and_resumes) {
    Rig r; // option 9 = 1 (suspend)
    r.noPrime();
    r.ctl.startProgram(P_TUNNELS);
    r.advance(10);
    r.hal.in[IN_SUSPEND] = true;
    r.advance(1);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_PAUSED);
    CHECK(r.ctl.suspendActive());
    CHECK_EQ(r.ctl.openCount(), 0);
    r.hal.in[IN_SUSPEND] = false;
    r.advance(1);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_RUNNING);
    CHECK(r.ctl.zones[0].on);
}

TEST(suspend_input_in_stop_mode_stops_and_blocks_starts) {
    Rig r;
    r.ctl.setOption(9, 2);
    r.ctl.startProgram(P_TUNNELS);
    r.advance(2);
    r.hal.in[IN_SUSPEND] = true;
    r.advance(1);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_IDLE);
    CHECK(!r.ctl.startProgram(P_TUNNELS));
    r.hal.in[IN_SUSPEND] = false;
    r.advance(1);
    CHECK(r.ctl.startProgram(P_TUNNELS));
}

TEST(suspend_input_ignored_when_option_is_off) {
    Rig r;
    r.ctl.setOption(9, 0);
    r.ctl.startProgram(P_TUNNELS);
    r.hal.in[IN_SUSPEND] = true;
    r.advance(2);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_RUNNING);
}

TEST(start_input_starts_once_per_closure) {
    Rig r;
    r.ctl.setOption(40, 3); // Mist bench
    r.hal.in[IN_START] = true;
    r.advance(1);
    CHECK(r.ctl.runs[P_MIST].state != P_IDLE);
    CHECK(r.logged(EV_START_INPUT, 3));
    r.ctl.stopProgram(P_MIST);
    r.advance(5); // still closed: no new start
    CHECK_EQ(r.ctl.runs[P_MIST].state, P_IDLE);
    r.hal.in[IN_START] = false;
    r.advance(1);
    r.hal.in[IN_START] = true;
    r.advance(1);
    CHECK(r.ctl.runs[P_MIST].state != P_IDLE);
}

TEST(start_input_in_continuous_mode_restarts_while_closed) {
    Rig r;
    r.ctl.setOption(40, 3);
    r.ctl.setOption(41, 1);
    r.hal.in[IN_START] = true;
    r.advance(1);
    r.ctl.stopProgram(P_MIST);
    r.advance(1);
    CHECK(r.ctl.runs[P_MIST].state != P_IDLE);
}

// ---------------------------------------------------------------- flow

TEST(flow_reading_and_volumes_follow_the_meter) {
    Rig r;
    r.noPrime();
    r.ctl.startProgram(P_TUNNELS); // zones 1 and 2: 0.67 L/s each
    r.advance(30);
    CHECK_EQ(r.ctl.flow.mls, 1340); // 13.4 pulses of 100 mL per second, averaged over 10 s
    r.advance(600);
    CHECK_EQ(r.ctl.zoneLog.recent(0).litres, 402);
    CHECK(r.ctl.flow.dailyL >= 804 && r.ctl.flow.dailyL <= 860);
    r.ctl.clearVolume(true, false);
    CHECK_EQ(r.ctl.flow.dailyL, 0);
    CHECK(r.ctl.flow.totalL > 0);
}

TEST(normal_flow_raises_no_faults) {
    Rig r;
    r.noPrime();
    r.ctl.startProgram(P_TUNNELS);
    r.advance(1800);
    CHECK_EQ(r.ctl.flow.faults, 0);
    CHECK_EQ(r.ctl.alarm, ALARM_NONE);
}

TEST(high_flow_faults_stop_everything_after_the_limit) {
    Rig r; // option 32: stop after 3 faults
    r.noPrime();
    r.ctl.startProgram(P_TUNNELS);
    r.advance(1);
    r.hal.extraMls = 2000; // burst pipe
    r.advance(18);         // the 15 s test delay counts from the second the zones opened
    CHECK_EQ(r.ctl.flow.faults, 0);
    r.advance(1); // ...then 5 s out of range confirms the first fault
    CHECK_EQ(r.ctl.flow.faults, 1);
    r.advance(80);
    CHECK_EQ(r.ctl.alarm, ALARM_FLOW);
    CHECK_EQ(r.ctl.openCount(), 0);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_IDLE);
    CHECK(r.faultLogged(EV_HIGH_FLOW));
    CHECK(r.faultLogged(EV_FLOW_STOP));
    CHECK(r.hal.out[OUT_ALARM_LED]);
}

TEST(low_flow_fault_can_advance_to_the_next_row) {
    Rig r;
    r.noPrime();
    r.ctl.setOption(30, 1);
    r.ctl.setOption(32, 0);  // never stop
    r.hal.flowScalePct = 30; // blocked filter
    r.ctl.startProgram(P_TUNNELS);
    r.advance(25);
    CHECK_EQ(r.ctl.flow.faults, 1);
    CHECK(r.logged(EV_ADVANCE, 1));
    CHECK(!r.ctl.zones[0].on);
    CHECK(r.ctl.zones[2].on);
}

TEST(flow_test_off_or_no_meter_raises_no_faults) {
    Rig r;
    r.noPrime();
    r.ctl.setOption(29, 0);
    r.ctl.startProgram(P_TUNNELS);
    r.hal.extraMls = 3000;
    r.advance(120);
    CHECK_EQ(r.ctl.flow.faults, 0);
    r.ctl.setOption(28, 0);
    r.ctl.stopAll();
    r.advance(120); // no meter: no leak alarm either
    CHECK_EQ(r.ctl.alarm, ALARM_NONE);
}

TEST(leak_alarm_after_a_minute_with_every_zone_shut) {
    Rig r;
    r.hal.extraMls = 500;
    r.advance(55);
    CHECK_EQ(r.ctl.alarm, ALARM_NONE);
    r.advance(15);
    CHECK_EQ(r.ctl.alarm, ALARM_LEAK);
    CHECK(r.faultLogged(EV_LEAK));
}

TEST(flow_at_the_leak_threshold_is_not_a_leak) {
    Rig r;
    r.hal.extraMls = 100; // exactly the 0.10 L/s threshold
    r.advance(200);
    CHECK_EQ(r.ctl.alarm, ALARM_NONE);
}

TEST(clearing_an_alarm_resets_faults_and_the_led) {
    Rig r;
    r.hal.extraMls = 500;
    r.advance(70);
    r.hal.extraMls = 0;
    r.ctl.clearAlarm();
    CHECK_EQ(r.ctl.alarm, ALARM_NONE);
    CHECK_EQ(r.ctl.flow.faults, 0);
    CHECK(!r.hal.out[OUT_ALARM_LED]);
    CHECK(r.logged(EV_ALARM_CLEARED, 0));
}
