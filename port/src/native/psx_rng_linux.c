#include "port/psx_rng.h"

#include <stdint.h>

// Retail 0x800BCDDC and July 0x800BC8E8 share a zero-initialized word
// between the resident executable and all loaded monster overlays.
static uint32_t state;

int port_psx_rand(void)
{
    state = state * 1103515245u + 12345u;
    return (int)((state >> 16) & 0x7fff);
}

void port_psx_srand(unsigned int seed)
{
    state = seed;
}
