/* Host runtime services unavailable in the decompiled C environment. */
#include <fcntl.h>
#include <unistd.h>

#include <SDL_stdinc.h>

/* The original SUPPORT.c symbol is renamed by overrides.txt. */
int strcmpi(char *left, char *right)
{
    return SDL_strcasecmp(left, right);
}

/* Both streams and PsyCross append to the same file. */
void port_redirect_log(const char *path)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0600);
    if (fd >= 0)
    {
        dup2(fd, STDOUT_FILENO);
        dup2(fd, STDERR_FILENO);
        if (fd > STDERR_FILENO)
        {
            close(fd);
        }
    }
}
