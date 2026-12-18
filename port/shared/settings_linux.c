/* Linux display discovery and durable settings-file replacement. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "settings_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <SDL.h>

extern void port_exe_folder(char *out, size_t size);

void port_settings_display_defaults(PortSettings *settings)
{
    SDL_DisplayMode displayMode;

    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0)
    {
        return;
    }

    if (SDL_GetDesktopDisplayMode(0, &displayMode) == 0 && displayMode.w >= 640 && displayMode.h >= 480)
    {
        settings->width = displayMode.w;
        settings->height = displayMode.h;
        settings->refresh = displayMode.refresh_rate;
    }

    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

void port_settings_path(char *out, size_t size)
{
    char executableDirectory[1024];

    port_exe_folder(executableDirectory, sizeof(executableDirectory));
    snprintf(out, size, "%s/rewraithed.ini", executableDirectory);
}

/* Bound the index by the maximum serialized lines instead of rescanning the
 * generated document for every entry from the old file. */
enum
{
    MAX_EMITTED_PAIRS = 256,
    MAX_EMITTED_SECTIONS = 8
};

/* Split the private serialization buffer only after writing it verbatim.
 * A NULL key marks a section header, including sections with no entries. */
typedef struct EmittedPair
{
    const char *section;
    const char *key;
} EmittedPair;

typedef struct EmittedSettings
{
    EmittedPair entries[MAX_EMITTED_PAIRS + MAX_EMITTED_SECTIONS];
    size_t count;
} EmittedSettings;

static int index_emitted_settings(char *serialized, EmittedSettings *index)
{
    const char *section = NULL;
    size_t sections = 0;
    size_t pairs = 0;
    char *state;

    index->count = 0;
    for (char *line = strtok_r(serialized, "\n", &state); line != NULL; line = strtok_r(NULL, "\n", &state))
    {
        size_t length = strlen(line);
        char *separator = strchr(line, '=');

        if (*line == '[' && length >= 2 && line[length - 1] == ']')
        {
            if (++sections > MAX_EMITTED_SECTIONS)
            {
                return 0;
            }
            line[length - 1] = '\0';
            section = line + 1;
            index->entries[index->count++] = (EmittedPair){section, NULL};
        }
        else if (section != NULL && separator != NULL)
        {
            if (++pairs > MAX_EMITTED_PAIRS)
            {
                return 0;
            }
            *separator = '\0';
            index->entries[index->count++] = (EmittedPair){section, line};
        }
    }
    return 1;
}

static int emitted(const EmittedSettings *index, const char *section, const char *key)
{
    for (size_t i = 0; i < index->count; i++)
    {
        const EmittedPair *entry = &index->entries[i];
        if ((entry->key == NULL) != (key == NULL))
        {
            continue;
        }
        if ((key == NULL || SDL_strcasecmp(entry->key, key) == 0) && SDL_strcasecmp(entry->section, section) == 0)
        {
            return 1;
        }
    }
    return 0;
}

static int preserve_unknown(const char *settingsPath, const EmittedSettings *emittedSettings, FILE *output)
{
    FILE *input = fopen(settingsPath, "r");
    char *line = NULL;
    char *section = NULL;
    size_t capacity = 0;
    int success = 1;
    int writeSectionHeader = 0;
    int knownSection = 0;

    if (input == NULL)
    {
        return errno == ENOENT;
    }

    while (success && getline(&line, &capacity, input) >= 0)
    {
        char *cursor = line;
        char *separator;

        while (*cursor == ' ' || *cursor == '\t')
        {
            cursor++;
        }

        if (*cursor == '[' && (separator = strchr(cursor, ']')) != NULL)
        {
            *separator = '\0';
            free(section);
            section = strdup(cursor + 1);
            if (section == NULL)
            {
                success = 0;
                break;
            }

            knownSection = emitted(emittedSettings, section, NULL);
            writeSectionHeader = 1;
            *separator = ']';
            if (!knownSection)
            {
                success = fputs(line, output) != EOF;
                writeSectionHeader = 0;
            }
        }
        else if (section != NULL && !knownSection)
        {
            success = fputs(line, output) != EOF;
        }
        else if (section != NULL && *cursor != ';' && *cursor != '#' && (separator = strchr(cursor, '=')) != NULL)
        {
            char *keyEnd = separator;
            char savedCharacter;
            int knownKey;

            while (keyEnd > cursor && (keyEnd[-1] == ' ' || keyEnd[-1] == '\t'))
            {
                keyEnd--;
            }

            savedCharacter = *keyEnd;
            *keyEnd = '\0';
            knownKey = SDL_strcasecmp(section, "Mods") == 0 || emitted(emittedSettings, section, cursor) ||
                       (SDL_strcasecmp(section, "Game") == 0 && SDL_strcasecmp(cursor, "PCMovies") == 0);
            *keyEnd = savedCharacter;

            if (knownKey)
            {
                continue;
            }

            if (writeSectionHeader)
            {
                success = fprintf(output, "[%s]\n", section) >= 0;
            }
            writeSectionHeader = 0;
            if (success)
            {
                success = fputs(line, output) != EOF;
            }
        }
    }

    if (!feof(input) || ferror(input) || ferror(output))
    {
        success = 0;
    }

    free(section);
    free(line);
    if (fclose(input) != 0)
    {
        success = 0;
    }
    return success;
}

int port_settings_save(const PortSettings *settings, const char *path)
{
    char *serializedSettings = NULL;
    size_t serializedLength = 0;
    FILE *memoryFile = open_memstream(&serializedSettings, &serializedLength);
    EmittedSettings emittedSettings;
    char temporaryPath[4096];
    FILE *output;
    int fileDescriptor;
    int success;

    if (memoryFile == NULL)
    {
        return 0;
    }

    success = port_settings_write(memoryFile, settings);
    if (fclose(memoryFile) != 0)
    {
        success = 0;
    }
    if (!success || serializedSettings == NULL ||
        snprintf(temporaryPath, sizeof(temporaryPath), "%s.tmp.XXXXXX", path) >= (int)sizeof(temporaryPath))
    {
        free(serializedSettings);
        return 0;
    }

    fileDescriptor = mkstemp(temporaryPath);
    if (fileDescriptor < 0)
    {
        free(serializedSettings);
        return 0;
    }

    output = fdopen(fileDescriptor, "wb");
    if (output == NULL)
    {
        close(fileDescriptor);
        unlink(temporaryPath);
        free(serializedSettings);
        return 0;
    }

    success = fchmod(fileDescriptor, S_IRUSR | S_IWUSR) == 0 &&
              fwrite(serializedSettings, 1, serializedLength, output) == serializedLength &&
              index_emitted_settings(serializedSettings, &emittedSettings) &&
              preserve_unknown(path, &emittedSettings, output) && fflush(output) == 0 && fsync(fileDescriptor) == 0;
    if (fclose(output) != 0)
    {
        success = 0;
    }
    free(serializedSettings);

    if (!success || rename(temporaryPath, path) != 0)
    {
        unlink(temporaryPath);
        return 0;
    }

    return 1;
}

char *port_key_slot(PortSettings *s, int slot)
{
    return slot < BIND_COUNT ? s->keys[slot] : s->keys2[slot - BIND_COUNT];
}

static void assign_name(PortSettings *s, int slot, const char *name, int pad)
{
    char *target = pad ? s->joy[slot] : port_key_slot(s, slot);
    int count = pad ? BIND_COUNT : 2 * BIND_COUNT;

    if (strlen(name) >= sizeof(s->keys[0]))
    {
        return;
    }
    for (int i = 0; i < count; ++i)
    {
        char *other = pad ? s->joy[i] : port_key_slot(s, i);
        if (i != slot && *name && (!pad || strcmp(name, "none")) && !SDL_strcasecmp(other, name))
        {
            strcpy(other, target);
        }
    }

    strcpy(target, name);
}

void port_assign_key(PortSettings *s, int slot, const char *name)
{
    if (slot >= 0 && slot < 2 * BIND_COUNT)
    {
        assign_name(s, slot, name, 0);
    }
}

void port_assign_button(PortSettings *s, int pad, int slot, int value)
{
    if (slot < 0 || slot >= (pad ? BIND_COUNT : MOUSE_COUNT) || value < 0 ||
        value >= (pad ? JOY_BUTTON_COUNT : MOUSE_BUTTON_COUNT))
    {
        return;
    }
    if (pad)
    {
        assign_name(s, slot, port_joy_button_names[value], 1);
        return;
    }
    for (int i = 0; i < MOUSE_COUNT; ++i)
    {
        if (i != slot && value != MOUSE_NONE && s->mouse[i] == value)
        {
            s->mouse[i] = s->mouse[slot];
        }
    }
    s->mouse[slot] = value;
}

int port_debug_active(const PortSettings *s)
{
#ifdef NDEBUG
    (void)s;
    return 0;
#else
    return s->debugMenu;
#endif
}

int port_experimental(const PortSettings *s)
{
    return s->pgxp || s->dcModels;
}
