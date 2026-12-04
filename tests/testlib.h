/* testlib.h - a tiny test harness (no external dependencies). */
#ifndef VMTC_TESTLIB_H
#define VMTC_TESTLIB_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int t_pass, t_fail;

#define CHECK(cond) do { \
    if (cond) { t_pass++; } \
    else { t_fail++; printf("  \033[31m✘ FAIL\033[0m %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

#define CHECK_EQ(a, b) do { \
    long long _a = (long long)(a), _b = (long long)(b); \
    if (_a == _b) { t_pass++; } \
    else { t_fail++; printf("  \033[31m✘ FAIL\033[0m %s:%d  %s == %s  (got %lld, expected %lld)\n", \
                            __FILE__, __LINE__, #a, #b, _a, _b); } \
} while (0)

#define TEST(name) static void name(void)
#define RUN(name) do { printf("  • %s\n", #name); name(); } while (0)
#define TEST_DONE() do { \
    printf("  %s%d passed, %d failed\033[0m\n", t_fail ? "\033[31m" : "\033[32m", t_pass, t_fail); \
    return t_fail ? 1 : 0; } while (0)

#endif
