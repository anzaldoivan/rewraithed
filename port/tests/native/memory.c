/* The PSX addresses: held at startup, mapped by psx_memory_win32.c, refused when taken. */
#include <assert.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include "port/memory_map.h"

char *_scratchData;
void port_map_psx_memory(void);
void port_hold(uintptr_t address, size_t size);

static void check_taken(uintptr_t address)
{
    int status;
    pid_t child = fork();

    assert(child >= 0);
    if (child == 0)
    {
        port_hold(address, 4096);
        _exit(0);
    }
    assert(waitpid(child, &status, 0) == child);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 1);
}

int main(void)
{
    check_taken(PORT_PSX_SCRATCHPAD);
    check_taken(PORT_PSX_RAM);
    check_taken(PORT_EXTRA_RAM);
    port_map_psx_memory();
    assert((uintptr_t)_scratchData == PORT_PSX_SCRATCHPAD);
    _scratchData[0xFFF] = 1;
    ((volatile char *)PORT_PSX_RAM)[PORT_PSX_RAM_SIZE - 1] = 1;
    ((volatile char *)PORT_EXTRA_RAM)[PORT_EXTRA_RAM_SIZE - 1] = 1;
    assert((uintptr_t)port_extra_alloc(1) == PORT_EXTRA_RAM);
    assert((uintptr_t)port_extra_alloc(17) == PORT_EXTRA_RAM + 16);
    assert((uintptr_t)port_extra_alloc(PORT_EXTRA_RAM_SIZE - 48) == PORT_EXTRA_RAM + 48);
    assert(port_extra_alloc(1) == NULL);
    return 0;
}
