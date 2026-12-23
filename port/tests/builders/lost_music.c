/* uncut_lost_music.c: small units with no music go through the builder and
 * the game's loader, then the game's music code (SOUND_ProcessMusicLoad) says
 * which music it loads in each. */
#include "uncut_lost_music.h"
#include "Game/LOAD3D.h"
#include "Game/SOUND.h"
#include "Game/STREAM.h"
#include "Game/PSX/AADLIB.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s (%d): %s\n", scenario, __LINE__, #expr); \
        abort(); \
    } \
} while (0)

#define TABLE       2048    /* the pointer table of a file with few pointers */
#define NAME_AT     ((long)((sizeof(Level) + 3) & ~3))
#define BODY        (NAME_AT + 12)
#define FILE_SIZE   (TABLE + BODY)
#define UNITS       58      /* 14 of the Retreat, 40 of the Smokestack, 4 forges */
#define EDITED      3       /* the unit that an edit gives a music */

_Static_assert(offsetof(Level, dynamicMusicName) == 0xF4, "Level");

GameTracker gameTrackerX;
extern MusicLoadInfo musicInfo;

static const char *scenario;
static AadMemoryStruct aad;
static Instance raziel;
static Level *current;
static char loaded[64];
static int missing = -1, edited, reads, adds;
static unsigned char *built[UNITS];
static long builtSize[UNITS];
static char paths[UNITS][64];

static void put(unsigned char *p, long v)
{
    memcpy(p, &v, 4);
}

/* unit `n`: a pointer to its name, its unit flags, and a music if edited */
static unsigned char *unit_file(int n)
{
    unsigned char *file = calloc(1, FILE_SIZE), *body = file + TABLE;
    int named = edited && (n == EDITED);

    put(file, 1 + named);
    put(file + 4, offsetof(Level, worldName));
    put(body + offsetof(Level, worldName), NAME_AT);
    put(body + offsetof(Level, unitFlags), n);
    snprintf((char *)body + NAME_AT, 8, "unit%d", n);

    if (named)
    {
        put(file + 8, offsetof(Level, dynamicMusicName));
        put(body + offsetof(Level, dynamicMusicName), NAME_AT + 8);
        memcpy(body + NAME_AT + 8, "ch", 3);
    }

    return file;
}

static unsigned char *read_unit(void *ctx, const char *path, long *size)
{
    int n = reads++;

    CHECK(ctx == NULL && n < UNITS);
    snprintf(paths[n], sizeof(paths[n]), "%s", path);
    *size = FILE_SIZE;

    return (n == missing) ? NULL : unit_file(n);
}

static void add_unit(void *ctx, const char *path, const unsigned char *data, long size)
{
    int n = reads - 1;

    CHECK(ctx == NULL && strcmp(path, paths[n]) == 0);
    built[n] = malloc((size_t)size);
    memcpy(built[n], data, (size_t)size);
    builtSize[n] = size;
    adds++;
}

static void build(void)
{
    int i;

    for (i = 0; i < UNITS; i++)
    {
        free(built[i]);
        built[i] = NULL;
    }

    reads = adds = 0;

    uncut_lost_music(read_unit, add_unit);
    CHECK(reads == UNITS);
}

/* Raziel enters the unit in `plane` with no music on: `loaded` is the file the game asks for */
static void enter(unsigned char *file, long size, int plane)
{
    LOAD_RelocBinaryData((void *)file, size);
    current = (Level *)file;
    memset(&musicInfo, 0, sizeof(musicInfo));
    musicInfo.currentMusicPlane = plane;
    memset(loaded, 0, sizeof(loaded));
    SOUND_ProcessMusicLoad();
}

/* the unit's music, and the flags that join its own */
static const char *music_of(const char *path, long *flags)
{
    *flags = 0;

    if (strstr(path, "treat") != NULL)
    {
        return "kn";
    }

    if ((strstr(path, "lair") != NULL) || (strstr(path, "mrlock") != NULL))
    {
        return "ml";
    }

    *flags = 0x100;

    return "al";
}

int main(void)
{
    unsigned char *file;
    char expected[64];
    const char *music, *realm;
    long flags;
    int i, k;

    aadMem = &aad;
    gameTrackerX.playerInstance = &raziel;

    scenario = "a unit as the Lost Levels have it";
    file = unit_file(0);
    enter(file, FILE_SIZE, 0);
    CHECK(loaded[0] == '\0');
    free(file);

    scenario = "each unit plays its area's music";
    build();
    CHECK(adds == UNITS);

    for (i = 0; i < UNITS; i++)
    {
        for (k = 0; k < i; k++)
        {
            CHECK(strcmp(paths[i], paths[k]) != 0);
        }

        music = music_of(paths[i], &flags);
        realm = (i & 1) ? "sp" : "ma";
        snprintf(expected, sizeof(expected), "\\kain2\\music\\%s%s\\%s%s.snd", music, realm, music, realm);
        enter(built[i], builtSize[i], i & 1);
        CHECK(strcmp(loaded, expected) == 0);
        CHECK(current->unitFlags == (i | flags));
        CHECK(strncmp(current->worldName, "unit", 4) == 0 && atoi(current->worldName + 4) == i);
    }

    scenario = "a missing unit, and one edited to name a music";
    missing = 5;
    edited = 1;
    build();
    CHECK(adds == UNITS - 2 && built[missing] == NULL && built[EDITED] == NULL);

    return 0;
}

Level *STREAM_GetLevelWithID(long id)
{
    (void)id;
    return current;
}

long __wrap_LOAD_DoesFileExist(char *fileName)
{
    (void)fileName;
    return 1;
}

int aadLoadDynamicSoundBank(char *sndFileName, char *smpFileName, int dynamicBankIndex, int loadOption, void (*retProc)())
{
    (void)smpFileName, (void)dynamicBankIndex, (void)loadOption, (void)retProc;
    snprintf(loaded, sizeof(loaded), "%s", sndFileName);

    return 0;
}

void port_uncut_music_wait(int state)
{
    (void)state;
}
