#ifndef REWRAITHED_PSX_RNG_H
#define REWRAITHED_PSX_RNG_H

#include <stdlib.h>

int port_psx_rand(void);
void port_psx_srand(unsigned int seed);

#ifndef PORT_NATIVE
#define rand port_psx_rand
#define srand port_psx_srand
#endif

#endif
