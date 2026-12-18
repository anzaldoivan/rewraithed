/* Resolve the first quoted FILE entry without changing the spelling of -cd. */
#include "port/disc_image.h"

#include <sys/stat.h>

#include <SDL_stdinc.h>

/* PsyCross reads the raw MODE2/2352 image. Accepts the image itself, or a
 * .cue whose first FILE entry is resolved relative to the cue's folder. */
const char *port_resolve_disc_image(const char *path)
{
    static char image[1024];
    char line[1024];
    const char *ext;
    const char *slash;
    char *name;
    char *closingQuote;
    FILE *cue;
    size_t directoryLength;

    ext = SDL_strrchr(path, '.');

    if ((ext == NULL) || (SDL_strcasecmp(ext, ".cue") != 0))
    {
        return path;
    }

    cue = fopen(path, "r");

    if (cue == NULL)
    {
        fprintf(stderr, "[rewraithed] cannot open cue sheet '%s'\n", path);
        return path;
    }

    image[0] = '\0';

    while (fgets(line, sizeof(line), cue) != NULL)
    {
        name = SDL_strstr(line, "FILE");

        if (name == NULL)
        {
            continue;
        }

        name = SDL_strchr(name, '"');

        if ((name == NULL) || ((closingQuote = SDL_strchr(name + 1, '"')) == NULL))
        {
            continue;
        }

        *closingQuote = '\0';
        name++;

        /* Only normalize separators inside the cue. The explicit -cd path
         * is a Linux filename and may itself contain a backslash. */
        for (char *cursor = name; *cursor != '\0'; cursor++)
        {
            if (*cursor == '\\')
            {
                *cursor = '/';
            }
        }
        slash = SDL_strrchr(path, '/');
        directoryLength = (slash != NULL && *name != '/') ? (size_t)(slash - path + 1) : 0;

        if (*name == '\0' || directoryLength + SDL_strlen(name) >= sizeof(image))
        {
            fprintf(stderr, "[rewraithed] invalid FILE path in '%s'\n", path);
            fclose(cue);
            return NULL;
        }
        SDL_snprintf(image, sizeof(image), "%.*s%s", (int)directoryLength, path, name);
        break;
    }

    fclose(cue);

    if (image[0] == '\0')
    {
        fprintf(stderr, "[rewraithed] missing FILE entry in '%s'\n", path);
        return NULL;
    }
    return image;
}

FILE *port_open_disc_image(const char *path)
{
    /* PsyCross copies this path into g_cdImageBinaryFileName[2048].
     * Linux fopen alone also accepts directories. */
    struct stat status;
    if (SDL_strlen(path) >= 2048 || stat(path, &status) != 0 || !S_ISREG(status.st_mode))
    {
        return NULL;
    }
    return fopen(path, "rb");
}
