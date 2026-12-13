/**
 * @file test_comms.cpp
 * @brief The text command protocol: parsing, replies and buffer safety.
 */
#include <string.h>
#include "fixture.h"
#include "settings.h"
#include "test_framework.h"

static bool has(const char* s, const char* part) { return strstr(s, part) != nullptr; }

TEST(status_reports_valves_programs_and_pump) {
    Rig r;
    r.ctl.startProgram(P_TUNNELS);
    r.advance(1);
    const char* s = r.send("STATUS");
    CHECK(has(s, "\"valves\":\"1100000000000000\""));
    CHECK(has(s, "\"progs\":\"RIIIII\""));
    CHECK(has(s, "\"pump\":1"));
    CHECK(has(s, "\"expected\":80"));
}

TEST(commands_are_case_insensitive) {
    Rig r;
    CHECK(has(r.send("start 3"), "\"ok\":true"));
    CHECK_EQ(r.ctl.runs[P_MIST].state, P_QUEUED);
}

TEST(bad_and_out_of_range_commands_are_rejected) {
    Rig r;
    CHECK(has(r.send("START 7"), "\"err\""));
    CHECK(has(r.send("MAN 17 10"), "\"err\""));
    CHECK(has(r.send("TIME 8 10:00"), "\"err\""));
    CHECK(has(r.send("TIME 1 24:00"), "\"err\""));
    CHECK(has(r.send("ENABLE 1 2"), "\"err\""));
    CHECK(has(r.send("FOO"), "\"err\""));
    CHECK(has(r.send(""), "\"err\":\"empty\""));
}

TEST(stop_all_and_stop_one_program) {
    Rig r;
    r.send("START 1");
    r.send("START 2");
    r.advance(1);
    CHECK(has(r.send("STOP 2"), "\"stopped\":2"));
    CHECK_EQ(r.ctl.runs[P_BEDS].state, P_IDLE);
    CHECK_EQ(r.ctl.runs[P_TUNNELS].state, P_RUNNING);
    CHECK(has(r.send("STOP ALL"), "\"stopped\":\"all\""));
    CHECK_EQ(r.ctl.openCount(), 0);
}

TEST(budget_command_clamps_and_saves) {
    Rig r;
    CHECK(has(r.send("BUDGET 999"), "\"budget\":250"));
    Settings stored;
    CHECK(loadSettings(r.hal, stored));
    CHECK_EQ(stored.budgetPct, 250);
}

TEST(time_command_sets_the_clock) {
    Rig r;
    r.send("TIME 3 14:05");
    CHECK_EQ(r.ctl.clock.day, WED);
    CHECK_EQ(r.ctl.clock.minute, 14 * 60 + 5);
}

TEST(prog_reply_lists_start_times_and_steps) {
    Rig r;
    const char* s = r.send("PROG 3");
    CHECK(has(s, "\"starts\":[\"10:00\",\"12:00\",\"14:00\",\"16:00\"]"));
    CHECK(has(s, "\"steps\":[[13,120],[14,120]]"));
    CHECK(has(s, "\"state\":\"I\""));
}

TEST(enable_command_turns_a_program_off) {
    Rig r;
    CHECK(has(r.send("ENABLE 1 0"), "\"enabled\":0"));
    CHECK(!r.ctl.settings.programs[P_TUNNELS].enabled);
}

TEST(log_reply_lists_newest_first) {
    Rig r;
    r.ctl.manualValve(4, 10);
    const char* s = r.send("LOG 2");
    CHECK(has(s, "\"ev\":\"Manual run\",\"arg\":5"));
    CHECK(strstr(s, "Manual run") < strstr(s, "Valve on"));
}

TEST(small_reply_buffer_never_overflows) {
    Rig r;
    char buf[24];
    memset(buf, 'X', sizeof buf);
    r.comms.handleLine("PROG 1", buf, 16); // reply is far longer than 16 bytes
    CHECK_EQ(buf[15], 0);
    CHECK_EQ(buf[16], 'X'); // nothing written past the limit
    r.comms.handleLine("LOG 10", buf, 16);
    CHECK_EQ(buf[16], 'X');
}
