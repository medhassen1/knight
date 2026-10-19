#ifndef KNIGHT_UTIL_H
#define KNIGHT_UTIL_H

#include <time.h>

#include "types.h"

/* Monotonic wall clock in milliseconds. */
static inline long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long)ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

#endif
