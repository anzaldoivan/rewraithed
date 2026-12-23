/* The checks of a test, and the scenario that a failed one names. */
#ifndef REWRAITHED_TEST_CHECK_H
#define REWRAITHED_TEST_CHECK_H

#include <stdio.h>
#include <stdlib.h>

#ifdef VERSION_RETAIL
#define VARIANT "retail"
#else
#define VARIANT "jly14"
#endif

#define COUNT(w)            ((int)(sizeof(w) / sizeof((w)[0])))

static const char *scenario;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s %s (%d): %s\n", VARIANT, scenario, __LINE__, #expr); \
        abort(); \
    } \
} while (0)

#endif
