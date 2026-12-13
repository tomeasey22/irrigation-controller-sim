/**
 * @file test_comms.cpp
 * @brief The text command protocol: parsing, replies and buffer safety.
 */
#include <string.h>
#include "fixture.h"
#include "settings.h"
#include "test_framework.h"

static bool has(const char* s, const char* part) { return strstr(s, part) != nullptr; }

TEST(status_reports_zones_pumps_programs_and_flow) {
    Rig r;
    r.ctl.startProgram(P_TUNNELS);
    r.advance(1);
    const char* s = r.send("STATUS");
    CHECK(has(s, "\"zones\":\"pp00000000000000\"")); // pump 1 priming
    CHECK(has(s, "\"pumps\":\"10\""));
    CHECK(has(s, "\"progs\":\"RIIIII\""));
    r.advance(30);
    s = r.send("STATUS");
    CHECK(has(s, "\"zones\":\"1100000000000000\""));
    CHECK(has(s, "\"flow\":1.34"));
    CHECK(has(s, "\"low\":0.80"));
}

TEST(commands_are_case_insensitive) {
    Rig r;
    CHECK(has(r.send("start 3"), "\"ok\":true"));
    CHECK_EQ(r.ctl.runs[P_MIST].state, P_QUEUED);
}

TEST(bad_and_out_of_range_commands_are_rejected) {
    Rig r;
    const char* bad[] = { "START 29",   "MAN 17 10",   "TIME 8 10:00", "TIME 1 24:00",
                          "ENABLE 1 2", "PUMP 3 10",   "GPCT 9 100",   "OPT 99",
                          "OPT 20 7",   "VOLCLR SOME", "NEXT 0",       "FOO" };
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) CHECK(has(r.send(bad[i]), "\"err\""));
    CHECK(has(r.send(""), "\"err\":\"empty\""));
}

TEST(stop_all_and_stop_one_program) {
    Rig r;
    r.send("START 1");
    r.send("START 3");
    r.advance(1);
    CHECK(has(r.send("STOP 3"), "\"stopped\":3"));
    CHECK_EQ(r.ctl.runs[P_MIST].state, P_IDLE);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_RUNNING);
    CHECK(has(r.send("STOP ALL"), "\"stopped\":\"all\""));
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_IDLE);
}

TEST(percent_commands_clamp_and_save) {
    Rig r;
    CHECK(has(r.send("BUDGET 999"), "\"manual_pct\":250"));
    CHECK(has(r.send("PPCT 2 80"), "\"pct\":80"));
    CHECK(has(r.send("GPCT 3 120"), "\"pct\":120"));
    static Settings stored;
    CHECK(loadSettings(r.hal, stored));
    CHECK_EQ(stored.opt.manualPercent, 250);
    CHECK_EQ(stored.programs[1].percent, 80);
    CHECK_EQ(stored.groupPercent[2], 120);
}

TEST(time_command_sets_clock_and_day_count) {
    Rig r;
    r.send("TIME 3 14:05 9");
    CHECK_EQ(r.ctl.clock.day, WED);
    CHECK_EQ(r.ctl.clock.minute, 14 * 60 + 5);
    CHECK_EQ(r.ctl.clock.count14, 9);
}

TEST(prog_reply_shows_the_grid_and_start_rules) {
    Rig r;
    const char* s = r.send("PROG 2");
    CHECK(has(s, "\"grid\":[[[7,900],[8,900],[9,900]],[[10,900],[11,900],[12,900]]]"));
    CHECK(has(s, "\"days\":{\"mode\":\"weekdays\",\"mask\":21"));
    s = r.send("PROG 3");
    CHECK(has(s, "\"cycle\":{\"from\":\"10:00\",\"to\":\"16:01\",\"every\":120}"));
}

TEST(zone_reply_shows_limits_in_litres_per_second) {
    Rig r;
    const char* s = r.send("ZONE 7");
    CHECK(has(s, "\"low\":0.55"));
    CHECK(has(s, "\"high\":1.28"));
    CHECK(has(s, "\"group\":2"));
    CHECK(has(s, "\"pumps\":\"10\""));
}

TEST(option_commands_list_read_and_set) {
    Rig r;
    CHECK(has(r.send("OPT"), "[20,2]"));
    CHECK(has(r.send("OPT 20"), "\"max\":6"));
    CHECK(has(r.send("OPT 20 4"), "\"value\":4"));
    CHECK_EQ(r.ctl.settings.opt.parallelPrograms, 4);
}

TEST(next_pump_and_auto_disable_commands) {
    Rig r;
    r.noPrime();
    r.send("START 1");
    r.advance(1);
    CHECK(has(r.send("NEXT 1"), "\"ok\":true"));
    CHECK(has(r.send("PUMP 2 60"), "\"ok\":true"));
    CHECK(r.ctl.pumps[1].on);
    CHECK(has(r.send("ADISABLE 1"), "\"ok\":true"));
    CHECK(has(r.send("STATUS"), "\"auto\":0"));
}

TEST(log_commands_list_newest_first) {
    Rig r;
    r.noPrime();
    r.ctl.manualZone(4, 10);
    CHECK(has(r.send("LOG 3"), "\"ev\":\"Manual run\",\"arg\":5")); // then pump on, zone on
    r.advance(10);
    CHECK(has(r.send("ZLOG 1"), "\"zone\":5,\"prog\":0"));
    r.hal.extraMls = 500;
    r.advance(70);
    CHECK(has(r.send("FLOG 1"), "\"ev\":\"LEAK\""));
    CHECK(has(r.send("VOLCLR ALL"), "\"ok\":true"));
    CHECK_EQ(r.ctl.flow.totalL, 0);
}

TEST(small_reply_buffer_never_overflows) {
    Rig r;
    char buf[24];
    memset(buf, 'X', sizeof buf);
    r.comms.handleLine("PROG 1", buf, 16);
    CHECK_EQ(buf[15], 0);
    CHECK_EQ(buf[16], 'X');
    r.comms.handleLine("STATUS", buf, 16);
    CHECK_EQ(buf[16], 'X');
    r.comms.handleLine("OPT", buf, 16);
    CHECK_EQ(buf[16], 'X');
}
