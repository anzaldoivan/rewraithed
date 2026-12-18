#define _GNU_SOURCE
#define PORT_CONTENT_IMPLEMENTATION
#include "content_linux.h"

#include <dirent.h>
#include <errno.h>
#include <fnmatch.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <SDL_stdinc.h>

struct PortSearch
{
    char folder[MAX_PATH];
    char pattern[256];
    struct dirent **items;
    int count;
    int index;
};

DWORD port_module_path(char *path, size_t size)
{
    ssize_t length = readlink("/proc/self/exe", path, size);

    if (length < 0 || (size_t)length >= size)
    {
        return 0;
    }
    path[length] = '\0';
    for (char *p = path; *p; p++)
    {
        if (*p == '/')
        {
            *p = '\\';
        }
    }
    return (DWORD)length;
}

static int compare_entries(const struct dirent **a, const struct dirent **b)
{
    int diff = SDL_strcasecmp((*a)->d_name, (*b)->d_name);
    return diff ? diff : strcmp((*a)->d_name, (*b)->d_name);
}

// Resolve Windows-originated paths component by component. Reject links,
// parent references and multiple folded matches for a missing spelling.
int port_host_path(const char *path, char *out)
{
    char copy[MAX_PATH];
    char *state;

    if (strlen(path) >= sizeof(copy))
    {
        return 0;
    }
    strcpy(copy, path);
    strcpy(out, (*path == '/' || *path == '\\') ? "" : ".");
    for (char *part = strtok_r(copy, "/\\", &state); part; part = strtok_r(NULL, "/\\", &state))
    {
        if (!strcmp(part, ".."))
        {
            return 0;
        }
        if (!strcmp(part, "."))
        {
            continue;
        }
        size_t n = strlen(out);
        if (n + strlen(part) + 2 > MAX_PATH)
        {
            return 0;
        }
        out[n] = '/';
        strcpy(out + n + 1, part);
        struct stat st;
        if (lstat(out, &st) != 0)
        {
            if (errno != ENOENT)
            {
                return 0;
            }
            out[n] = 0;
            DIR *dir = opendir(n ? out : "/");
            out[n] = '/';
            if (!dir)
            {
                return 0;
            }
            int matches = 0;
            struct dirent *item;
            while ((item = readdir(dir)))
            {
                if (!SDL_strcasecmp(part, item->d_name))
                {
                    if (strlen(item->d_name) + n + 2 > MAX_PATH)
                    {
                        closedir(dir);
                        return 0;
                    }
                    strcpy(out + n + 1, item->d_name);
                    matches++;
                }
            }
            closedir(dir);
            if (matches > 1)
            {
                fprintf(stderr, "Ambiguous content path %s\n", path);
                return 0;
            }
            if (!matches)
            {
                return !*state;
            }
            if (lstat(out, &st) != 0)
            {
                return 0;
            }
        }
        if (!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode))
        {
            return 0;
        }
    }
    return *out != 0;
}

FILE *port_content_open(const char *path, const char *mode)
{
    char file[MAX_PATH];
    return port_host_path(path, file) ? fopen(file, mode) : NULL;
}

int port_stat(const char *path, WIN32_FIND_DATAA *data)
{
    char file[MAX_PATH];
    struct stat st;
    if (!port_host_path(path, file) || lstat(file, &st))
    {
        return 0;
    }
    data->dwFileAttributes = S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : 0;
    data->nFileSizeHigh = (DWORD)((uint64_t)st.st_size >> 32);
    data->nFileSizeLow = (DWORD)st.st_size;
    return 1;
}

DWORD port_attributes(const char *path)
{
    WIN32_FIND_DATAA data;
    return port_stat(path, &data) ? data.dwFileAttributes : INVALID_FILE_ATTRIBUTES;
}

void port_mkdir(const char *path)
{
    char dir[MAX_PATH];
    if (port_host_path(path, dir))
    {
        mkdir(dir, 0700);
    }
}

int port_move(const char *from, const char *to)
{
    char source[MAX_PATH];
    char target[MAX_PATH];

    return port_host_path(from, source) && port_host_path(to, target) && rename(source, target) == 0;
}

int port_delete(const char *path)
{
    char file[MAX_PATH];
    return port_host_path(path, file) && unlink(file) == 0;
}

void port_find_close(HANDLE s)
{
    for (int i = 0; i < s->count; i++)
    {
        free(s->items[i]);
    }
    free(s->items);
    free(s);
}

int port_find_next(HANDLE s, WIN32_FIND_DATAA *data)
{
    while (s->index < s->count)
    {
        const char *name = s->items[s->index++]->d_name;
        char file[MAX_PATH];
        if (!strcmp(name, ".") || !strcmp(name, "..") || strchr(name, '\\') || fnmatch(s->pattern, name, FNM_CASEFOLD))
        {
            continue;
        }
        if (snprintf(file, sizeof(file), "%s/%s", s->folder, name) >= MAX_PATH || !port_stat(file, data))
        {
            continue;
        }
        strcpy(data->cFileName, name);
        return 1;
    }
    return 0;
}

HANDLE port_find_first(const char *pattern, WIN32_FIND_DATAA *data)
{
    char path[MAX_PATH];
    if (strlen(pattern) >= MAX_PATH)
    {
        return NULL;
    }
    strcpy(path, pattern);
    for (char *p = path; *p; p++)
    {
        if (*p == '\\')
        {
            *p = '/';
        }
    }
    char *tail = strrchr(path, '/');
    if (!tail || strlen(tail + 1) > 255)
    {
        return NULL;
    }
    *tail++ = 0;
    HANDLE s = calloc(1, sizeof(*s));
    if (!s)
    {
        return NULL;
    }
    strcpy(s->pattern, tail);
    if (port_host_path(path, s->folder))
    {
        s->count = scandir(s->folder, &s->items, NULL, compare_entries);
        if (port_find_next(s, data))
        {
            return s;
        }
    }
    port_find_close(s);
    return NULL;
}
