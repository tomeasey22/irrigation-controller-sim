/**
 * @file test_scheduler.cpp
 * @brief Scheduling, the program state machine, parallel limits and the water budget.
 */
#include "fixture.h"
#include "test_framework.h"

TEST(scheduled_start_runs_on_a_matching_day) {
    Rig r;
    r.at(MON, 5, 59);
    r.advance(61); // 06:00 start time passes
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_RUNNING);
    CHECK(r.ctl.valves[0].on);
    CHECK(r.ctl.valves[1].on);
    CHECK(!r.ctl.valves[2].on); // Tunnels runs 2 valves at a time
}

TEST(day_mask_skips_days_not_selected) {
    Rig r; // Beds: Mon, Wed, Fri at 05:30
    r.at(TUE, 5, 29);
    r.advance(61);
    CHECK_EQ(r.ctl.runs[P_BEDS].state, P_IDLE);
    r.at(WED, 5, 29);
    r.advance(61);
    CHECK_EQ(r.ctl.runs[P_BEDS].state, P_RUNNING);
    CHECK_EQ(r.ctl.openCount(), 3);
}

TEST(disabled_program_does_not_start) {
    Rig r;
    r.ctl.setProgramEnabled(P_TUNNELS, false);
    r.at(MON, 5, 59);
    r.advance(61);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_IDLE);
    CHECK_EQ(r.ctl.openCount(), 0);
}

TEST(steps_run_in_order_and_the_program_ends) {
    Rig r;
    r.at(MON, 5, 59);
    r.advance(61);  // 06:00:01, valves 1-2
    r.advance(600); // 06:10:01, valves 3-4
    CHECK(!r.ctl.valves[0].on);
    CHECK(r.ctl.valves[2].on);
    CHECK(r.ctl.valves[3].on);
    r.advance(1200); // 06:30:01, all six done
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_IDLE);
    CHECK_EQ(r.ctl.openCount(), 0);
    CHECK(r.logged(EV_PROG_END, 1));
}

TEST(system_parallel_limit_queues_later_programs) {
    Rig r;
    r.at(MON, 8, 0);
    CHECK(r.ctl.startProgram(P_TUNNELS));    // 2 valves
    CHECK(r.ctl.startProgram(P_BEDS));       // 3 valves
    CHECK(r.ctl.startProgram(P_MIST));       // gets 1 of its 2
    CHECK(r.ctl.startProgram(P_CONTAINERS)); // must wait
    r.advance(1);
    CHECK_EQ(r.ctl.openCount(), MAX_PARALLEL);
    CHECK_EQ(r.ctl.runs[P_MIST].state, P_RUNNING);
    CHECK_EQ(r.ctl.runs[P_MIST].active, 1);
    CHECK_EQ(r.ctl.runs[P_CONTAINERS].state, P_QUEUED);
}

TEST(starting_an_active_program_is_ignored) {
    Rig r;
    CHECK(r.ctl.startProgram(P_TUNNELS));
    CHECK(!r.ctl.startProgram(P_TUNNELS));
}

TEST(empty_or_out_of_range_program_cannot_start) {
    Rig r;
    CHECK(!r.ctl.startProgram(P_EMPTY));
    CHECK(!r.ctl.startProgram(NUM_PROGRAMS));
}

TEST(water_budget_scales_run_time) {
    Rig r;
    r.ctl.setBudget(50); // Mist: 120 s -> 60 s
    r.ctl.startProgram(P_MIST);
    r.advance(1);
    CHECK_EQ(r.ctl.valves[12].remaining, 60);
    r.advance(60);
    CHECK(!r.ctl.valves[12].on);
}

TEST(zero_budget_skips_every_step) {
    Rig r;
    r.ctl.setBudget(0);
    r.ctl.startProgram(P_TUNNELS);
    r.advance(1);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_IDLE);
    CHECK_EQ(r.ctl.openCount(), 0);
    CHECK(!r.logged(EV_PROG_START, 1));
}

TEST(budget_is_clamped_to_maximum) {
    Rig r;
    r.ctl.setBudget(400);
    CHECK_EQ(r.ctl.settings.budgetPct, MAX_BUDGET_PCT);
}

TEST(manual_run_and_extend) {
    Rig r;
    CHECK(r.ctl.manualValve(15, 30));
    CHECK(r.logged(EV_MANUAL, 16));
    r.advance(10);
    CHECK_EQ(r.ctl.valves[15].remaining, 20);
    CHECK(r.ctl.manualValve(15, 100)); // extends the running valve
    r.advance(99);
    CHECK(r.ctl.valves[15].on);
    r.advance(1);
    CHECK(!r.ctl.valves[15].on);
}

TEST(manual_run_refused_at_parallel_limit) {
    Rig r;
    for (uint8_t v = 0; v < MAX_PARALLEL; v++) CHECK(r.ctl.manualValve(v, 60));
    CHECK(!r.ctl.manualValve(MAX_PARALLEL, 60));
    CHECK(!r.ctl.manualValve(NUM_VALVES, 60)); // no such valve
    CHECK(!r.ctl.manualValve(10, 0));          // zero seconds
}

TEST(stop_program_closes_only_its_own_valves) {
    Rig r;
    r.ctl.startProgram(P_TUNNELS);
    r.advance(1);
    r.ctl.manualValve(15, 300);
    r.ctl.stopProgram(P_TUNNELS);
    CHECK(!r.ctl.valves[0].on);
    CHECK(!r.ctl.valves[1].on);
    CHECK(r.ctl.valves[15].on);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_IDLE);
    CHECK(r.logged(EV_PROG_STOPPED, 1));
}

TEST(outputs_follow_valve_state) {
    Rig r;
    r.ctl.startProgram(P_TUNNELS);
    r.advance(1);
    CHECK(r.hal.out[0]);
    CHECK(r.hal.out[1]);
    CHECK(!r.hal.out[2]);
    CHECK(r.hal.out[OUT_PUMP]);
    CHECK(r.hal.out[OUT_MASTER]);
    r.ctl.stopAll();
    CHECK(!r.hal.out[OUT_PUMP]);
}

TEST(clock_rolls_over_midnight_into_next_day) {
    Rig r;
    r.at(SUN, 23, 59);
    r.advance(60);
    CHECK_EQ(r.ctl.clock.day, MON);
    CHECK_EQ(r.ctl.clock.minute, 0);
}

TEST(timing_survives_millis_wraparound) {
    Rig r;
    r.hal.ms = 0xFFFFF000u; // 4.1 s before the 32-bit counter wraps
    r.ctl.begin();
    r.advance(10);
    CHECK_EQ(r.ctl.clock.second, 10);
}

TEST(event_log_ring_keeps_newest_entries) {
    Rig r;
    for (int i = 0; i < 40; i++) r.ctl.log.add(r.ctl.clock, EV_MANUAL, (int16_t)i);
    CHECK_EQ(r.ctl.log.count, LOG_SIZE);
    CHECK_EQ(r.ctl.log.recent(0).arg, 39);
    CHECK_EQ(r.ctl.log.recent(LOG_SIZE - 1).arg, 40 - LOG_SIZE);
}

TEST(watchdog_is_kicked_on_every_update) {
    Rig r;
    uint32_t before = r.hal.watchdogKicks;
    for (int i = 0; i < 5; i++) r.ctl.update();
    CHECK_EQ(r.hal.watchdogKicks - before, 5);
}
