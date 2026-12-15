#ifndef PROBE_H
#define PROBE_H

#include <math.h>
#include <stdio.h>
#include "vixx.h"

static int probe_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
        ++probe_failures; \
    } \
} while (0)

#define CHECK_INT(actual, expected) do { \
    long long a_ = (actual), e_ = (expected); \
    if (a_ != e_) { \
        printf("%s:%d: %s: got %lld, expected %lld\n", __FILE__, __LINE__, #actual, a_, e_); \
        ++probe_failures; \
    } \
} while (0)

#define CHECK_NEAR(actual, expected, eps) do { \
    double a_ = (actual), e_ = (expected); \
    if (!(fabs(a_ - e_) <= (eps))) { \
        printf("%s:%d: %s: got %g, expected %g (+/- %g)\n", __FILE__, __LINE__, #actual, a_, e_, (double)(eps)); \
        ++probe_failures; \
    } \
} while (0)

#define PROBE_END() return probe_failures ? 1 : 0

#endif // PROBE_H
