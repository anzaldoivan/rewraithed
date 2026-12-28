/*
 * The folders of the user's own game files (game_folders.h).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "game_folders.h"

const char *const game_folder_keys[FOLDER_COUNT] = { "Disc", "July14", "Proto", "Dreamcast", "Movies", "SR2", "Remaster" };

static const char *const default_names[FOLDER_COUNT] = { "disc", NULL, "proto", "dreamcast", "movies", "sr2", "remaster" };

static void exe_folder(char *out, size_t size)
{
    char exe[MAX_PATH];
    char *slash;
    DWORD n = GetModuleFileNameA(NULL, exe, sizeof(exe));

    if ((n == 0) || (n >= sizeof(exe)))
    {
        snprintf(out, size, ".");
        return;
    }

    slash = strrchr(exe, '\\');

    if (slash != NULL)
    {
        *slash = '\0';
    }

    snprintf(out, size, "%s", exe);
}

void game_folder_default(int which, char *out, size_t size)
{
    char exe[MAX_PATH];

    if (which == FOLDER_JULY14)
    {
        char proto[FOLDER_PATH];

        game_folder(FOLDER_PROTO, proto, sizeof(proto));
        snprintf(out, size, "%s\\1999-07-14", proto);
        return;
    }

    exe_folder(exe, sizeof(exe));
    snprintf(out, size, "%s\\%s", exe, default_names[which]);
}

/* the folder chosen in [Folders] of rewraithed.ini: 1, or 0 if none is */
static int chosen_folder(const char *key, char *out, size_t size)
{
    char line[600];
    char path[MAX_PATH + 20];
    int inside = 0;
    int found = 0;
    FILE *f;

    exe_folder(path, MAX_PATH);
    strcat(path, "\\rewraithed.ini");
    f = fopen(path, "r");

    if (f == NULL)
    {
        return 0;
    }

    while (!found && (fgets(line, sizeof(line), f) != NULL))
    {
        size_t n = strlen(line);
        char *eq;

        while ((n > 0) && ((unsigned char)line[n - 1] <= ' '))
        {
            line[--n] = '\0';
        }

        if (line[0] == '[')
        {
            inside = _stricmp(line, "[Folders]") == 0;
            continue;
        }

        eq = strchr(line, '=');

        if (inside && (eq != NULL) && (eq[1] != '\0'))
        {
            *eq = '\0';

            if (_stricmp(line, key) == 0)
            {
                snprintf(out, size, "%s", eq + 1);
                found = 1;
            }
        }
    }

    fclose(f);
    return found;
}

void game_folder(int which, char *out, size_t size)
{
    /* read each time: the launcher can change it while it runs */
    if (!chosen_folder(game_folder_keys[which], out, size))
    {
        game_folder_default(which, out, size);
    }
}
