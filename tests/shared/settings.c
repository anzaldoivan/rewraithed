#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "settings.h"

static int file_contents(const char *path, char *buffer, size_t size)
{
    FILE *file = fopen(path, "rb");
    size_t length;

    if (file == NULL)
    {
        return 0;
    }
    length = fread(buffer, 1, size - 1, file);
    buffer[length] = '\0';
    return fclose(file) == 0;
}

int main(void)
{
    char path[] = "/tmp/rewraithed-settings-test-XXXXXX";
    char firstSave[32768];
    char secondSave[32768];
    PortSettings settings;
    struct stat fileStatus;
    int descriptor = mkstemp(path);
    FILE *file;

    if (descriptor < 0)
    {
        return 1;
    }

    file = fdopen(descriptor, "w");
    if (file == NULL)
    {
        close(descriptor);
        unlink(path);
        return 2;
    }

    fputs("[Game]\nGameVersion=July14\nPCMovies=Yes\nParameters=--fixture\n"
          "[Mods]\nOldFolder=Yes\n"
          "[Future]\nArea=must-not-override\nCustom=kept\n"
          "[EmptyFuture]\n; comment only\n",
          file);
    if (fclose(file) != 0)
    {
        unlink(path);
        return 3;
    }

    port_settings_defaults(&settings);
    if (!port_settings_load(&settings, path) || settings.gameVersion != GAME_JULY14 ||
        settings.gameMovies != MOVIES_PC || strcmp(settings.parameters, "--fixture") != 0 ||
        strcmp(settings.area, "") != 0 || settings.folderModCount != 1)
    {
        unlink(path);
        return 4;
    }

    settings.mods[0] = 0;
    settings.folderModCount = 0;
    settings.keys[0][0] = 0;
    if (!port_settings_save(&settings, path) || !file_contents(path, firstSave, sizeof(firstSave)))
    {
        unlink(path);
        return 5;
    }

    /* Removing a mapped folder and clearing a primary binding are explicit edits. */
    port_settings_defaults(&settings);
    if (!port_settings_load(&settings, path) || settings.folderModCount != 0 || settings.keys[0][0] != 0)
    {
        unlink(path);
        return 8;
    }
    if (stat(path, &fileStatus) != 0 || (fileStatus.st_mode & 0777) != 0600 ||
        strstr(firstSave, "SR2Intro=No\n") == NULL ||
        strstr(firstSave, "[Future]\nArea=must-not-override\nCustom=kept\n") == NULL ||
        strstr(firstSave, "[EmptyFuture]\n; comment only\n") == NULL || strstr(firstSave, "PCMovies=") != NULL)
    {
        unlink(path);
        return 6;
    }

    if (!port_settings_save(&settings, path) || !file_contents(path, secondSave, sizeof(secondSave)) ||
        strcmp(firstSave, secondSave) != 0)
    {
        unlink(path);
        return 7;
    }

    /* Seven writer sections plus two extra headers exceed the Linux index.
     * A rejected save must leave the previous file intact. */
    strcpy(settings.parameters, "test\n[Extra1]\n[Extra2]");
    if (port_settings_save(&settings, path) || !file_contents(path, secondSave, sizeof(secondSave)) ||
        strcmp(firstSave, secondSave) != 0)
    {
        unlink(path);
        return 9;
    }

    unlink(path);
    return 0;
}
