/* Preserve PSX addresses without replacing existing Linux mappings. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "port/memory_map.h"

extern char *_scratchData; /* PsyCross libetc */

static void *map_fixed(uintptr_t address, size_t size, const char *what)
{
    void *p =
        mmap((void *)address, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

    if (p != (void *)address)
    {
        /* Older kernels can treat an unknown flag as a non-fixed hint. */
        int error = errno;
        if (p != MAP_FAILED)
        {
            munmap(p, size);
            error = EEXIST;
        }

        fprintf(stderr, "[rewraithed] cannot map the PSX %s at 0x%08X (%s)\n", what, (unsigned int)address,
                strerror(error));
        exit(EXIT_FAILURE);
    }

    return p;
}

void port_map_psx_memory(void)
{
    _scratchData = map_fixed(PORT_PSX_SCRATCHPAD, 0x1000, "scratchpad");
    map_fixed(PORT_PSX_RAM, PORT_PSX_RAM_SIZE, "main RAM");
    map_fixed(PORT_EXTRA_RAM, PORT_EXTRA_RAM_SIZE, "port data area");
}

void *port_extra_alloc(size_t size)
{
    static size_t used;
    void *p;

    if (size > PORT_EXTRA_RAM_SIZE - used)
    {
        return NULL;
    }

    p = (void *)(uintptr_t)(PORT_EXTRA_RAM + used);
    used += (size + 15) & ~(size_t)15;
    return p;
}
