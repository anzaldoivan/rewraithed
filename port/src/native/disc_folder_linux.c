/* Find the selected disc image beside the Linux game executable. */
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <SDL_filesystem.h>
#include <SDL_stdinc.h>

void port_exe_folder(char *out, size_t size)
{
    char *basePath = SDL_GetBasePath();

    if (basePath != NULL)
    {
        size_t pathLength = strlen(basePath);
        if (pathLength > 1 && basePath[pathLength - 1] == '/')
        {
            basePath[pathLength - 1] = '\0';
        }
    }

    snprintf(out, size, "%s", basePath != NULL ? basePath : ".");
    SDL_free(basePath);
}

void port_disc_folder(char *out, size_t size)
{
    char executableDirectory[1024];

    port_exe_folder(executableDirectory, sizeof(executableDirectory));
#if defined(PORT_RETAIL) && !PORT_RETAIL
    snprintf(out, size, "%s/proto/1999-07-14", executableDirectory);
#else
    snprintf(out, size, "%s/disc", executableDirectory);
#endif
}

int port_find_disc_in(const char *discDirectory, char *out, size_t size)
{
    static const char *const choices[] = {
        "Legacy of Kain - Soul Reaver (v1.1).cue",
        "Legacy of Kain - Soul Reaver (v1.1).bin",
        ".cue",
        ".bin",
        ".img",
    };
    DIR *directory;
    struct dirent *entry;
    int directoryDescriptor;
    const size_t choiceCount = sizeof(choices) / sizeof(choices[0]);
    size_t bestChoice = choiceCount;
    char bestName[256] = {0};

    directory = opendir(discDirectory);
    if (directory == NULL)
    {
        return 0;
    }
    directoryDescriptor = dirfd(directory);
    if (directoryDescriptor < 0)
    {
        closedir(directory);
        return 0;
    }

    while ((entry = readdir(directory)) != NULL)
    {
        const char *name = entry->d_name;
        const char *extension = strrchr(name, '.');
        struct stat fileStatus;
        size_t choice;

        if (extension == NULL || strlen(discDirectory) + 1 + strlen(name) >= size)
        {
            continue;
        }

        for (choice = 0; choice < choiceCount && choice <= bestChoice; choice++)
        {
            const char *candidate = choices[choice][0] == '.' ? extension : name;
            if (SDL_strcasecmp(choices[choice], candidate) == 0 &&
                fstatat(directoryDescriptor, name, &fileStatus, 0) == 0 && S_ISREG(fileStatus.st_mode))
            {
                if (choice == bestChoice && strcmp(name, bestName) >= 0)
                {
                    break;
                }
                SDL_strlcpy(bestName, name, sizeof(bestName));
                snprintf(out, size, "%s/%s", discDirectory, name);
                bestChoice = choice;
                break;
            }
        }
    }

    closedir(directory);
    return bestChoice < choiceCount;
}

int port_find_disc(char *out, size_t size)
{
    char directory[1024];
    port_disc_folder(directory, sizeof(directory));
    return port_find_disc_in(directory, out, size);
}
