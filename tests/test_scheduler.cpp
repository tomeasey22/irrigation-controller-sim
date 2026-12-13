/**
 * @file test_scheduler.cpp
 * @brief Start types, the program grid, the queue, percentages, manual runs and pumps.
 */
#include "fixture.h"
#include "test_framework.h"

// ---------------------------------------------------------------- start types

TEST(auto_start_runs_every_day) {
    Rig r;
    r.at(MON, 5, 59);
    r.advance(61); // 06:00 start passes
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_RUNNING);
    r.at(SAT, 17, 59);
    r.ctl.stopAll();
    r.advance(61); // 18:00 is the second start time
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_RUNNING);
}

TEST(weekday_starts_follow_the_day_mask) {
    Rig r; // Beds: Mon, Wed, Fri at 05:30
    r.at(TUE, 5, 29);
    r.advance(61);
    CHECK_EQ(r.ctl.runs[P_BEDS].state, P_IDLE);
    r.at(WED, 5, 29);
    r.advance(61);
    CHECK_EQ(r.ctl.runs[P_BEDS].state, P_RUNNING);
}

TEST(odd_and_even_days_follow_the_14_day_count) {
    Rig r; // Containers: 07:00 on even days
    r.ctl.setCount14(3);
    r.at(TUE, 6, 59);
    r.advance(61);
    CHECK_EQ(r.ctl.runs[P_CONTAINERS].state, P_IDLE);
    r.ctl.setCount14(4);
    r.at(TUE, 6, 59);
    r.advance(61);
    CHECK_EQ(r.ctl.runs[P_CONTAINERS].state, P_RUNNING);
}

TEST(skip_day_starts_run_then_skip) {
    Rig r; // Feed run: 14:00, run then skip 2 days
    r.ctl.setProgramEnabled(P_FEED, true);
    const uint32_t days[] = { 0, 1, 2, 3 };
    const ProgState expect[] = { P_RUNNING, P_IDLE, P_IDLE, P_RUNNING };
    for (int i = 0; i < 4; i++) {
        r.ctl.stopAll();
        r.ctl.clock.dayNumber = days[i];
        r.at(MON, 13, 59);
        r.advance(61);
        CHECK_EQ(r.ctl.runs[P_FEED].state, expect[i]);
    }
}

TEST(cycling_starts_repeat_between_start_and_end) {
    Rig r; // Mist bench: every 120 min from 10:00, none at or after 16:01
    const uint8_t hours[] = { 10, 11, 12, 16, 18 };
    const bool runs[] = { true, false, true, true, false };
    for (int i = 0; i < 5; i++) {
        r.ctl.stopAll();
        r.at(MON, (uint8_t)(hours[i] - 1), 59);
        r.advance(61);
        CHECK_EQ(r.ctl.runs[P_MIST].state != P_IDLE, runs[i]);
    }
}

TEST(auto_disable_stops_automatic_starts_only) {
    Rig r;
    CHECK(r.ctl.setAutoDisabled(true));
    r.at(MON, 5, 59);
    r.advance(61);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_IDLE);
    CHECK(r.ctl.startProgram(P_TUNNELS)); // a manual start still works
    r.ctl.setOption(11, 0);               // option 11 off: the key does nothing
    CHECK(!r.ctl.setAutoDisabled(false));
}

TEST(disabled_program_does_not_start_automatically) {
    Rig r;
    r.ctl.setProgramEnabled(P_TUNNELS, false);
    r.at(MON, 5, 59);
    r.advance(61);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_IDLE);
}

// ---------------------------------------------------------------- the grid

TEST(rows_run_in_sequence_and_columns_together) {
    Rig r;
    r.noPrime();
    r.ctl.startProgram(P_TUNNELS); // rows (1,2) (3,4) (5,6), 600 s each
    r.advance(1);
    CHECK(r.ctl.zones[0].on && r.ctl.zones[1].on);
    CHECK(!r.ctl.zones[2].on);
    r.advance(600);
    CHECK(!r.ctl.zones[0].on);
    CHECK(r.ctl.zones[2].on && r.ctl.zones[3].on);
    r.advance(1200);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_IDLE);
    CHECK(r.logged(EV_PROG_END, 1));
    CHECK_EQ(r.ctl.zoneLog.count, 6);
}

TEST(zone_delay_separates_rows) {
    Rig r; // Beds: 5 s between rows
    r.noPrime();
    r.ctl.startProgram(P_BEDS);
    r.advance(901); // first row finishes
    CHECK(!r.ctl.zones[6].on);
    r.advance(4);
    CHECK(!r.ctl.zones[9].on);
    r.advance(1);
    CHECK(r.ctl.zones[9].on);
}

TEST(manual_advance_skips_to_the_next_row) {
    Rig r;
    r.noPrime();
    r.ctl.startProgram(P_TUNNELS);
    r.advance(1);
    CHECK(r.ctl.advanceProgram(P_TUNNELS));
    CHECK(!r.ctl.zones[0].on);
    CHECK(r.logged(EV_ADVANCE, 1));
    r.advance(1);
    CHECK(r.ctl.zones[2].on);
    CHECK(!r.ctl.advanceProgram(P_BEDS)); // not running
}

TEST(manual_advance_keeps_the_pump_running) {
    Rig r; // pump 1 primes for 5 s
    r.ctl.startProgram(P_TUNNELS);
    r.advance(6);
    CHECK(r.ctl.zones[0].on);
    r.ctl.advanceProgram(P_TUNNELS);
    CHECK(r.ctl.pumps[0].on);
    CHECK_EQ(r.ctl.pumps[0].primeLeft, 0);
    CHECK(r.ctl.zones[2].on); // opens at once: no second priming
}

// ---------------------------------------------------------------- queue and limits

TEST(parallel_limit_and_back_up_queue) {
    Rig r;
    r.ctl.setOption(20, 1); // one program at a time
    r.ctl.setOption(48, 1); // one start may wait
    CHECK(r.ctl.startProgram(P_TUNNELS));
    r.advance(1);
    CHECK(r.ctl.startProgram(P_MIST));        // waits in the back-up queue
    CHECK(!r.ctl.startProgram(P_CONTAINERS)); // queue full
    r.advance(1);
    CHECK_EQ(r.ctl.runs[P_MIST].state, P_QUEUED);
    r.ctl.stopProgram(P_TUNNELS);
    r.advance(1);
    CHECK_EQ(r.ctl.runs[P_MIST].state, P_RUNNING);
}

TEST(overlapping_automatic_start_is_skipped_and_logged) {
    Rig r;
    r.ctl.setOption(20, 1);
    r.ctl.setOption(48, 0);
    r.ctl.startProgram(P_BEDS);
    r.at(MON, 5, 59);
    r.advance(61);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_IDLE);
    CHECK(r.logged(EV_START_SKIPPED, 1));
}

TEST(starting_an_active_or_empty_program_fails) {
    Rig r;
    CHECK(r.ctl.startProgram(P_TUNNELS));
    CHECK(!r.ctl.startProgram(P_TUNNELS));
    CHECK(!r.ctl.startProgram(P_EMPTY));
    CHECK(!r.ctl.startProgram(NUM_PROGRAMS));
    r.ctl.setOption(6, 2); // only programs 1 and 2 in use
    CHECK(!r.ctl.startProgram(P_MIST));
}

TEST(output_limit_keeps_extra_zones_waiting) {
    Rig r;
    r.noPrime();
    r.ctl.setOption(20, 3);
    r.ctl.startProgram(P_TUNNELS); // 2 zones
    r.ctl.startProgram(P_BEDS);    // 3 zones
    r.ctl.startProgram(P_MIST);    // 2 zones: only 1 fits
    r.advance(1);
    CHECK_EQ(r.ctl.openCount(), MAX_OPEN_ZONES);
    CHECK_EQ(r.ctl.pendingCount(), 1);
}

// ---------------------------------------------------------------- percentages

TEST(manual_program_and_group_percents_multiply) {
    Rig r; // Mist bench: 120 s, group 3, pump 2 (no priming)
    r.ctl.setManualPercent(50);
    r.ctl.setProgramPercent(P_MIST, 50);
    r.ctl.setGroupPercent(3, 200);
    r.ctl.startProgram(P_MIST);
    r.advance(1);
    CHECK_EQ(r.ctl.zones[12].remaining, 60); // 120 x 0.5 x 0.5 x 2
}

TEST(zero_percent_prevents_a_program_running) {
    Rig r;
    r.ctl.setProgramPercent(P_TUNNELS, 0);
    CHECK(!r.ctl.startProgram(P_TUNNELS));
    r.ctl.setProgramPercent(P_TUNNELS, 100);
    r.ctl.setManualPercent(0);
    CHECK(!r.ctl.startProgram(P_TUNNELS));
}

TEST(zero_group_percent_skips_only_that_groups_cells) {
    Rig r;
    r.noPrime();
    r.ctl.settings.programs[P_TUNNELS].grid[0][1].zone = 13; // zone 13 is group 3
    r.ctl.setGroupPercent(1, 0);                             // zones 1-6 skipped
    CHECK(r.ctl.startProgram(P_TUNNELS));
    r.advance(1);
    CHECK(r.ctl.zones[12].on);
    CHECK(!r.ctl.zones[0].on);
    r.advance(600);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_IDLE); // the other rows had nothing to run
}

TEST(percents_are_clamped) {
    Rig r;
    r.ctl.setManualPercent(400);
    CHECK_EQ(r.ctl.settings.opt.manualPercent, MAX_PERCENT);
    CHECK(!r.ctl.setGroupPercent(0, 100));
    CHECK(!r.ctl.setGroupPercent(NUM_GROUPS + 1, 100));
}

// ---------------------------------------------------------------- manual runs and pumps

TEST(pump_primes_before_its_zones_open) {
    Rig r; // pump 1 primes for 5 s
    CHECK(r.ctl.manualZone(0, 60));
    CHECK(r.hal.out[OUT_PUMP1]);
    CHECK(r.ctl.zones[0].pending);
    r.advance(4);
    CHECK(!r.ctl.zones[0].on);
    r.advance(1);
    CHECK(r.ctl.zones[0].on);
    CHECK(r.hal.out[0]);
}

TEST(pump_stops_when_its_zones_finish) {
    Rig r;
    r.noPrime();
    r.ctl.manualZone(12, 10); // pump 2
    CHECK(r.hal.out[OUT_PUMP2]);
    CHECK(!r.hal.out[OUT_PUMP1]);
    r.advance(10);
    CHECK(!r.hal.out[OUT_PUMP2]);
    CHECK(r.logged(EV_PUMP_OFF, 2));
}

TEST(manual_pump_run) {
    Rig r;
    CHECK(r.ctl.startPump(1, 30));
    CHECK(r.hal.out[OUT_PUMP2]);
    r.advance(30);
    CHECK(!r.hal.out[OUT_PUMP2]);
    CHECK(!r.ctl.startPump(NUM_PUMPS, 30));
}

TEST(manual_run_and_extend) {
    Rig r;
    r.noPrime();
    CHECK(r.ctl.manualZone(15, 30));
    CHECK(r.logged(EV_MANUAL, 16));
    r.advance(10);
    CHECK_EQ(r.ctl.zones[15].remaining, 20);
    CHECK(r.ctl.manualZone(15, 100));
    r.advance(99);
    CHECK(r.ctl.zones[15].on);
    r.advance(1);
    CHECK(!r.ctl.zones[15].on);
}

TEST(manual_run_refusals) {
    Rig r;
    for (uint8_t z = 0; z < MAX_OPEN_ZONES; z++) CHECK(r.ctl.manualZone(z, 60));
    CHECK(!r.ctl.manualZone(MAX_OPEN_ZONES, 60)); // output limit
    CHECK(!r.ctl.manualZone(NUM_ZONES, 60));      // no such zone
    CHECK(!r.ctl.manualZone(10, 0));              // zero seconds
}

TEST(manual_zones_alongside_a_program_are_limited) {
    Rig r;
    r.ctl.setOption(21, 1);
    r.ctl.startProgram(P_TUNNELS);
    r.advance(1);
    CHECK(r.ctl.manualZone(14, 60));
    CHECK(!r.ctl.manualZone(15, 60));
    CHECK(!r.ctl.manualZone(0, 60)); // owned by the running program
}

TEST(stop_program_closes_only_its_own_zones) {
    Rig r;
    r.noPrime();
    r.ctl.startProgram(P_TUNNELS);
    r.advance(1);
    r.ctl.manualZone(15, 300);
    r.ctl.stopProgram(P_TUNNELS);
    CHECK(!r.ctl.zones[0].on);
    CHECK(r.ctl.zones[15].on);
    CHECK(r.logged(EV_PROG_STOPPED, 1));
}

// ---------------------------------------------------------------- clock, logs, watchdog

TEST(midnight_advances_day_counts_and_clears_daily_volume) {
    Rig r;
    r.ctl.setCount14(14);
    r.ctl.flow.dailyL = 500;
    r.ctl.flow.totalL = 500;
    r.at(SUN, 23, 59);
    r.advance(60);
    CHECK_EQ(r.ctl.clock.day, MON);
    CHECK_EQ(r.ctl.clock.count14, 1);
    CHECK_EQ(r.ctl.clock.dayNumber, 1);
    CHECK_EQ(r.ctl.flow.dailyL, 0);
    CHECK_EQ(r.ctl.flow.totalL, 500);
}

TEST(timing_survives_millis_wraparound) {
    Rig r;
    r.hal.ms = 0xFFFFF000u;
    r.ctl.begin();
    r.advance(10);
    CHECK_EQ(r.ctl.clock.second, 10);
}

TEST(logs_are_rings_that_keep_the_newest) {
    Rig r;
    for (int i = 0; i < 100; i++) r.ctl.log.add(r.ctl.clock, EV_MANUAL, (int16_t)i);
    CHECK_EQ(r.ctl.log.count, LOG_SIZE);
    CHECK_EQ(r.ctl.log.recent(0).arg, 99);
    ZoneRun z;
    memset(&z, 0, sizeof z);
    for (int i = 0; i < 40; i++) {
        z.zone = (uint8_t)i;
        r.ctl.zoneLog.push(z);
    }
    CHECK_EQ(r.ctl.zoneLog.count, ZONE_LOG_SIZE);
    CHECK_EQ(r.ctl.zoneLog.recent(0).zone, 39);
}

TEST(watchdog_is_kicked_on_every_update) {
    Rig r;
    uint32_t before = r.hal.watchdogKicks;
    for (int i = 0; i < 5; i++) r.ctl.update();
    CHECK_EQ(r.hal.watchdogKicks - before, 5);
}
