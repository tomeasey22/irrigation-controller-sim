/**
 * @file test_main.cpp
 * @brief Runs every registered test and returns non-zero if any check failed.
 */
#include <string.h>
#include "test_framework.h"

static const int MAX_TESTS = 128;
static TestCase table[MAX_TESTS];

int& testCount() {
    static int n = 0;
    return n;
}
TestCase* testTable() { return table; }
int& failures() {
    static int f = 0;
    return f;
}

void registerTest(const char* name, void (*fn)()) {
    if (testCount() < MAX_TESTS) table[testCount()++] = TestCase{ name, fn };
}

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0, failedTests = 0;
    for (int i = 0; i < testCount(); i++) {
        if (filter && !strstr(table[i].name, filter)) continue;
        int before = failures();
        table[i].fn();
        run++;
        bool ok = failures() == before;
        if (!ok) failedTests++;
        printf("%s %s\n", ok ? "  ok  " : "  FAIL", table[i].name);
    }
    printf("\n%d tests, %d failed, %d failed checks\n", run, failedTests, failures());
    return failures() == 0 ? 0 : 1;
}
