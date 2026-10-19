#ifndef KNIGHT_TEST_HARNESS_H
#define KNIGHT_TEST_HARNESS_H

#include <stdio.h>
#include <string.h>

static int t_checks;
static int t_fails;

#define CHECK(cond)                                                              \
    do {                                                                         \
        t_checks++;                                                              \
        if (!(cond)) {                                                           \
            t_fails++;                                                           \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);               \
        }                                                                        \
    } while (0)

#define CHECK_EQ_U64(actual, expected)                                           \
    do {                                                                         \
        unsigned long long a_ = (actual), e_ = (expected);                       \
        t_checks++;                                                              \
        if (a_ != e_) {                                                          \
            t_fails++;                                                           \
            printf("FAIL %s:%d: %s = %llu, expected %llu\n", __FILE__, __LINE__, \
                   #actual, a_, e_);                                             \
        }                                                                        \
    } while (0)

#define CHECK_STR(actual, expected)                                              \
    do {                                                                         \
        const char *a_ = (actual), *e_ = (expected);                             \
        t_checks++;                                                              \
        if (strcmp(a_, e_) != 0) {                                               \
            t_fails++;                                                           \
            printf("FAIL %s:%d: got \"%s\", expected \"%s\"\n", __FILE__,        \
                   __LINE__, a_, e_);                                            \
        }                                                                        \
    } while (0)

#define RUN(fn)                                                                  \
    do {                                                                         \
        int before_ = t_fails;                                                   \
        fn();                                                                    \
        printf("%-34s %s\n", #fn, t_fails == before_ ? "ok" : "FAILED");         \
    } while (0)

#endif
