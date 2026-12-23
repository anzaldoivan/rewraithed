#include <stdlib.h>

int rng_host_next(void)
{
    return rand();
}

void rng_host_seed(unsigned int seed)
{
    srand(seed);
}
