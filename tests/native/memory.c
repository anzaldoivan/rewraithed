/* Run the production mapper in private address spaces, including conflicts. */
#include <assert.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include "port/memory_map.h"

char *_scratchData;
void port_map_psx_memory(void);

static void check_mapping(uintptr_t conflict)
{
    int status;
    pid_t child = fork();

    assert(child >= 0);
    if (child == 0)
    {
        if (conflict != 0)
        {
            void *reserved =
                mmap((void *)conflict, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
            assert(reserved == (void *)conflict);
        }
        port_map_psx_memory();
        assert((uintptr_t)_scratchData == PORT_PSX_SCRATCHPAD);
        assert((uintptr_t)port_extra_alloc(1) == PORT_EXTRA_RAM);
        assert((uintptr_t)port_extra_alloc(17) == PORT_EXTRA_RAM + 16);
        assert(port_extra_alloc(SIZE_MAX) == NULL);
        assert((uintptr_t)port_extra_alloc(PORT_EXTRA_RAM_SIZE - 48) == PORT_EXTRA_RAM + 48);
        assert(port_extra_alloc(1) == NULL);
        _exit(0);
    }

    assert(waitpid(child, &status, 0) == child);
    assert(WIFEXITED(status));
    assert(WEXITSTATUS(status) == (conflict == 0 ? 0 : EXIT_FAILURE));
}

int main(void)
{
    check_mapping(0);
    check_mapping(PORT_PSX_SCRATCHPAD);
    check_mapping(PORT_PSX_RAM);
    check_mapping(PORT_EXTRA_RAM);
    return 0;
}
