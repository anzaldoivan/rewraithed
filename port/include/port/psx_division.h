#ifndef REWRAITHED_PSX_DIVISION_H
#define REWRAITHED_PSX_DIVISION_H

#include <stdint.h>

/* R3000 DIVU results, as modeled by tools/hasm2c.py. */
static inline uint32_t port_psx_udiv(uint32_t numerator, uint32_t divisor)
{
    return divisor == 0 ? UINT32_MAX : numerator / divisor;
}

static inline uint32_t port_psx_urem(uint32_t numerator, uint32_t divisor)
{
    return divisor == 0 ? numerator : numerator % divisor;
}

#endif
