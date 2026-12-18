#define _GNU_SOURCE
#define PORT_CONTENT_IMPLEMENTATION
#include "content_linux.h"
#include "proto_disc.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <SDL_stdinc.h>
#include <archive.h>
#include <archive_entry.h>

// Publish only a complete image set. Discard staging on every failure.
int port_unpack(const char *archive, const char *folder)
{
    char source[MAX_PATH];
    char target[MAX_PATH];
    char stage[MAX_PATH];
    char image[MAX_PATH];

    if (!port_host_path(archive, source) || !port_host_path(folder, target) ||
        snprintf(stage, sizeof(stage), "%s.tmp.XXXXXX", target) >= MAX_PATH || !mkdtemp(stage))
    {
        return 0;
    }
    struct archive *reader = archive_read_new();
    struct archive_entry *entry;
    int ok = 0;
    if (!reader)
    {
        goto cleanup;
    }
    archive_read_support_format_zip(reader);
    archive_read_support_format_7zip(reader);
    if (archive_read_open_filename(reader, source, 65536) != ARCHIVE_OK)
    {
        goto cleanup;
    }
    int status;
    while ((status = archive_read_next_header(reader, &entry)) == ARCHIVE_OK)
    {
        const char *name = archive_entry_pathname(entry);
        if (!name || !*name || *name == '/' || strchr(name, ':') || strchr(name, '\\') || strstr(name, "../") ||
            !strcmp(name, "..") || archive_entry_hardlink(entry) || archive_entry_symlink(entry))
        {
            goto cleanup;
        }
        if (archive_entry_filetype(entry) == AE_IFDIR)
        {
            continue;
        }
        if (archive_entry_filetype(entry) != AE_IFREG)
        {
            goto cleanup;
        }
        const char *base = strrchr(name, '/');
        base = base ? base + 1 : name;
        const char *ext = strrchr(base, '.');
        if (strlen(base) >= 8 && !SDL_strcasecmp(base + strlen(base) - 8, ".img.bin"))
        {
            continue;
        }
        if (!ext || (SDL_strcasecmp(ext, ".cue") && SDL_strcasecmp(ext, ".bin") && SDL_strcasecmp(ext, ".img")))
        {
            continue;
        }
        char file[MAX_PATH];
        if (snprintf(file, sizeof(file), "%s/%s", stage, base) >= MAX_PATH)
        {
            goto cleanup;
        }
        int fd = open(file, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
        if (fd < 0)
        {
            goto cleanup;
        }
        int result = archive_read_data_into_fd(reader, fd);
        if (close(fd) || result != ARCHIVE_OK)
        {
            goto cleanup;
        }
    }
    if (status == ARCHIVE_EOF && proto_disc_image_in(stage, image, sizeof(image)))
    {
        ProtoBigFile *big = proto_bigfile_open(image);
        if (big)
        {
            proto_bigfile_close(big);
            ok = rename(stage, target) == 0;
        }
    }
cleanup:
    archive_read_free(reader);
    if (!ok)
    {
        DIR *dir = opendir(stage);
        if (dir)
        {
            struct dirent *item;
            int descriptor = dirfd(dir);
            while (descriptor >= 0 && (item = readdir(dir)))
            {
                unlinkat(descriptor, item->d_name, 0);
            }
            closedir(dir);
        }
        rmdir(stage);
    }
    return ok;
}
