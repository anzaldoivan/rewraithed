#include <stdlib.h>

int rng_peer_next(void)
{
    return rand();
}

void rng_peer_seed(unsigned int seed)
{
    srand(seed);
}
