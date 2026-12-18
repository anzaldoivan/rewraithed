/* Mod discovery uses the same case folding and directory order as the launcher.
 * Only the callback's game path uses a leading backslash and PSX separators. */
#define PORT_CONTENT_IMPLEMENTATION
#include "content_linux.h"
#include <stdio.h>
#include <sys/stat.h>

#include <SDL_stdinc.h>

void port_exe_folder(char *out, size_t size);
typedef void (*port_mod_file_cb)(const char *game_path, const char *disk_path, void *ctx);

static void scan(const char *folder, const char *game, int loose, port_mod_file_cb cb, void *ctx)
{
    char query[MAX_PATH];
    WIN32_FIND_DATAA entry;
    if (snprintf(query, sizeof(query), "%s/*", folder) >= MAX_PATH)
    {
        return;
    }
    HANDLE search = port_find_first(query, &entry);
    if (!search)
    {
        return;
    }
    do
    {
        char path[MAX_PATH];
        char disk[MAX_PATH];
        char internal[MAX_PATH];
        struct stat status;
        if (!*game && !SDL_strcasecmp(entry.cFileName, "mod.ini"))
        {
            continue;
        }
        if (snprintf(path, sizeof(path), "%s/%s", folder, entry.cFileName) >= MAX_PATH ||
            snprintf(internal, sizeof(internal), "%s\\%s", game, entry.cFileName) >= MAX_PATH ||
            !port_host_path(path, disk) || lstat(disk, &status) != 0)
        {
            continue;
        }
        if (S_ISDIR(status.st_mode))
        {
            if (loose && (snprintf(query, sizeof(query), "%s/mod.ini", disk) >= MAX_PATH ||
                          port_attributes(query) != INVALID_FILE_ATTRIBUTES))
            {
                continue;
            }
            scan(disk, internal, 0, cb, ctx);
        }
        else if (S_ISREG(status.st_mode))
        {
            cb(internal, disk, ctx);
        }
    } while (port_find_next(search, &entry));
    port_find_close(search);
}

void port_scan_folder(const char *folder, port_mod_file_cb cb, void *ctx)
{
    scan(folder, "", 0, cb, ctx);
}

void port_scan_mod_folder(const char *name, port_mod_file_cb cb, void *ctx)
{
    char exe[MAX_PATH];
    char folder[MAX_PATH];

    port_exe_folder(exe, sizeof(exe));
    /* A NULL name selects loose files in the mods directory. */
    int length = name ? snprintf(folder, sizeof(folder), "%s/mods/%s", exe, name)
                      : snprintf(folder, sizeof(folder), "%s/mods", exe);
    if (length >= 0 && length < MAX_PATH)
    {
        scan(folder, "", name == NULL, cb, ctx);
    }
}

void port_scan_mods_folder(port_mod_file_cb cb, void *ctx)
{
    port_scan_mod_folder(NULL, cb, ctx);
}
