/**
 * @file test_framework.h
 * @brief A deliberately tiny unit-test harness with no dependencies.
 *
 * Embedded projects often avoid large test frameworks so the same tests can
 * build with the target toolchain. TEST() registers a function; CHECK() and
 * CHECK_EQ() record failures without stopping the test, so one run shows every
 * broken expectation.
 */
#pragma once
#include <stdio.h>

struct TestCase {
    const char* name;
    void (*fn)();
};

int& testCount();
TestCase* testTable();
int& failures();
void registerTest(const char* name, void (*fn)());

struct TestRegistrar {
    TestRegistrar(const char* name, void (*fn)()) { registerTest(name, fn); }
};

#define TEST(name)                                                                                           \
    static void name();                                                                                      \
    static TestRegistrar name##_registrar(#name, name);                                                      \
    static void name()

#define CHECK(cond)                                                                                          \
    do {                                                                                                     \
        if (!(cond)) {                                                                                       \
            failures()++;                                                                                    \
            printf("    FAIL %s:%d  CHECK(%s)\n", __FILE__, __LINE__, #cond);                                \
        }                                                                                                    \
    } while (0)

#define CHECK_EQ(actual, expected)                                                                           \
    do {                                                                                                     \
        long long a_ = (long long)(actual), e_ = (long long)(expected);                                      \
        if (a_ != e_) {                                                                                      \
            failures()++;                                                                                    \
            printf("    FAIL %s:%d  %s == %lld, expected %lld\n", __FILE__, __LINE__, #actual, a_, e_);      \
        }                                                                                                    \
    } while (0)
