/*
 * -uncut's day and night (uncut_daylight.c), through the game's own unit load,
 * plane shift, vertex objects, sun test, music variables and save.
 */
#include "common.h"
#include "Game/GAMELOOP.h"
#include "Game/HASM.h"
#include "Game/SAVEINFO.h"
#include "Game/SOUND.h"
#include "Game/STREAM.h"
#include "Game/MONSTER/MONLIB.h"
#include "Game/PSX/AADLIB.h"
#include "Game/RAZIEL/RAZIEL.h"
#include "uncut_daylight.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s, %04d (%d): %s\n", uncut ? "uncut" : "release", gameTrackerX.timeOfDay, __LINE__, #expr); \
        abort(); \
    } \
} while (0)

#define VERTICES    4       /* 0 terrain, 1 a sunbeam, 2 and 3 a vertex object */
#define WHITE       0x7FFF  /* 248 of 255 a channel */
#define SPECTRAL    0x2108  /* 64 */
#define SUNBEAM     0x40

extern MusicLoadInfo musicInfo;

void GAMELOOP_CalcGameTime(void);
void MORPH_Continue(void);
void SAVE_Init_psx(GameTracker *gt);
void SAVE_UpdateGlobalSaveTracker(void);
void SAVE_RestoreGlobalSaveTracker(void);

static int uncut;
static StreamUnit *unit = &StreamTracker.StreamList[3];
static Level level;
static Terrain terrain;
static TVertex vertices[VERTICES];
static MorphColor morph[VERTICES];
static MorphVertex noMorph = {.vindex = -1};
static TFace face = {.face = {1, 1, 1}};
static BSPLeaf leaf = {.faceList = &face, .numFaces = 1};
static BSPTree trees[2];
static long noPortals;
static unsigned char noObjects = 255;
static VMObject object;
static VMOffsetTable *tables[1];
static long table[2];
static short objectVertices[2][3] = {{2, 0, 0}, {0}};
static VMInterpolated halfway = {3, 0, 2, 2048};
static InstanceList instances;
static Instance raziel;
static ObjectTracker objects[48];
static AadMemoryStruct aad;
static AadSequenceSlot slots[8];

int port_has_flag(const char *name)
{
    return uncut && (strcmp(name, "-uncut") == 0);
}

int port_mod_has_file(const char *path)
{
    return 0;
}

char *MEMPACK_Malloc(unsigned long size, unsigned char type)
{
    return calloc(1, size);
}

long LOAD_DoesFileExist(char *name)
{
    return 0;
}

#define UNUSED(function) function { }

UNUSED(void STREAM_NextLoadAsNormal())
UNUSED(void LIGHT_CalcDQPTable(Level *unused))
UNUSED(void EVENT_LoadEventsForLevel(long id, Level *unused))
UNUSED(void PLANAPI_InitPlanMkrList(StreamUnit *unused))
UNUSED(void EVENT_AddStreamToInstanceList(StreamUnit *unused))
UNUSED(void MORPH_ChangeAreaPalettes(long unused))
UNUSED(void GAMEPAD_Shock1(int speed, int time))
UNUSED(void GAMEPAD_EnableDualShock())
UNUSED(void ExitCriticalSection(void))
UNUSED(void aadUpdateSlotVolPan(AadSequenceSlot *unused))
UNUSED(void GAMEPAD_DisableDualShock())

int EnterCriticalSection(void)
{
    return 1;
}

int GAMEPAD_DualShockEnabled()
{
    return 1;
}

uintptr_t INSTANCE_Query(Instance *instance, int query)
{
    return 0;
}

static void at(int time)
{
    GAMELOOP_SetGameTime(time);
    GAMELOOP_CalcGameTime();
}

/* the unit as the disc has it, then loaded by the game */
static void load(const char *name, long flags, int realm)
{
    static const short light[4][3] = {{1024, 1024, 2048}, {4096, 3072, 2048}, {4096, 4096, 4096}, {2048, 1024, 4096}};
    static const unsigned char back[4][3] = {{3, 7, 20}, {53, 47, 30}, {1, 2, 3}, {13, 37, 40}};
    int i;

    memset(&level, 0, sizeof(level));
    memset(unit, 0, sizeof(*unit));
    memcpy(level.TODLighting, light, sizeof(light));
    memcpy(level.TODbackColor, back, sizeof(back));

    for (i = 0; i < VERTICES; i++)
    {
        vertices[i] = (TVertex){.rgb15 = WHITE, .r0 = 248, .g0 = 248, .b0 = 248};
        morph[i].morphColor15 = SPECTRAL;
    }

    trees[1] = (BSPTree){.bspRoot = (BSPNode *)&leaf, .startLeaves = &leaf, .endLeaves = &leaf + 1, .flags = SUNBEAM};
    terrain = (Terrain){.numVertices = VERTICES, .vertexList = vertices, .MorphDiffList = &noMorph, .MorphColorList = morph,
                        .numBSPTrees = 2, .BSPTreeArray = trees, .StreamUnits = &noPortals};

    table[0] = 1;
    table[1] = 0;
    tables[0] = (VMOffsetTable *)table;
    object = (VMObject){.flags = 0x4 | 0x2, .numVMOffsetTables = 1, .vmoffsetTableList = tables, .curVMOffsetTable = tables[0],
                        .numVMVertices = 1, .vmvertexList = objectVertices, .numVMInterpolated = 1, .vminterpolatedList = &halfway};

    level.terrain = &terrain;
    level.numVMObjects = 1;
    level.vmobjectList = &object;
    level.objectNameList = &noObjects;
    level.waterZLevel = 1;
    level.worldName = (char *)name;
    level.unitFlags = flags;
    level.backColorR = 60;
    level.backColorG = 61;
    level.backColorB = 62;

    unit->level = &level;
    unit->StreamUnitID = level.streamUnitID = gameTrackerX.StreamUnitID = 7;
    strcpy(unit->baseAreaName, name);
    gameTrackerX.gameData.asmData.MorphType = realm;
    gameTrackerX.gameData.asmData.MorphTime = 1000;

    STREAM_FinishLoad(unit);
    CHECK(unit->used == 2);
    CHECK(memcmp(&unit->FogColor, &level.backColorR, 3) == 0);
}

static int is(int vertex, int r, int g, int b)
{
    TVertex *v = &vertices[vertex];

    if ((v->r0 != r) || (v->g0 != g) || (v->b0 != b))
    {
        fprintf(stderr, "vertex %d is %d %d %d, not %d %d %d\n", vertex, v->r0, v->g0, v->b0, r, g, b);
    }

    return (v->r0 == r) && (v->g0 == g) && (v->b0 == b);
}

static int back(int r, int g, int b)
{
    return (level.backColorR == r) && (level.backColorG == g) && (level.backColorB == b);
}

/* one time of day: the terrain and the background, as loaded and as updated */
static void phase(int time, int r, int g, int b, int br, int bg, int bb, int beam)
{
    int loaded;

    for (loaded = 0; loaded < 2; loaded++)
    {
        /* far from `time`, so that the update sees a change */
        at((time == 1200) ? 0 : 1200);
        port_daylight_update();

        if (!loaded)
        {
            load("cliff1", 0x2, 0);
        }

        at(time);

        if (loaded)
        {
            load("cliff1", 0x2, 0);
        }
        else
        {
            port_daylight_update();
        }

        CHECK(is(0, r, g, b));
        CHECK(is(1, beam, beam, beam));
        CHECK(back(br, bg, bb));
    }
}

static void check_light(void)
{
    if (!uncut)
    {
        phase(0, 248, 248, 248, 60, 61, 62, 248);
        CHECK(level.unitFlags == 0x2);
        load("filtuna1", 0, 0);
        CHECK(level.unitFlags == 0);
        return;
    }

    phase(600, 62, 62, 124, 3, 7, 20, 0);           /* 600 is still night */
    phase(615, 155, 124, 124, 28, 27, 25, 62);      /* half-way to dawn's own light */
    phase(630, 248, 186, 124, 53, 47, 30, 124);
    phase(700, 248, 248, 248, 60, 61, 62, 248);     /* the unit's own background */
    phase(1815, 186, 155, 248, 36, 49, 51, 186);
    phase(1830, 124, 62, 248, 13, 37, 40, 124);
    phase(1845, 93, 62, 186, 8, 22, 30, 62);

    /* a room open to the sky, and one that is not */
    at(0);
    load("Filtuna1", 0, 0);
    CHECK(is(0, 62, 62, 124));
    load("filtuna", 0, 0);
    CHECK(is(0, 248, 248, 248) && back(60, 61, 62));
    CHECK(is(1, 0, 0, 0));
}

/* Material to Spectral and back at `time` */
static void check_shift(int time, int r, int g, int b)
{
    int realm, steps;

    at(time);
    load("cliff1", 0x2, 0);

    for (realm = 1; realm >= 0; realm--)
    {
        gameTrackerX.gameData.asmData.MorphTime = 0;

        for (steps = 0; gameTrackerX.gameData.asmData.MorphTime < 1000; steps++)
        {
            int last = vertices[0].r0;

            CHECK(steps < 1000);
            MORPH_Continue();

            /* one way, with no flash of full light */
            CHECK((realm == (r < 64)) ? (vertices[0].r0 >= last) : (vertices[0].r0 <= last));
            CHECK(!uncut || (time != 0) || (vertices[1].r0 == 0));
        }

        CHECK(gameTrackerX.gameData.asmData.MorphType == realm);
        CHECK(realm ? is(0, 64, 64, 64) : is(0, r, g, b));
        CHECK((!uncut || (time != 0)) ? (vertices[1].r0 == (realm ? 64 : 248)) : (vertices[1].r0 == 0));

        /* the Spectral realm keeps its own light */
        at(1200);
        port_daylight_update();
        CHECK(!realm || is(0, 64, 64, 64));
        at(0);
        port_daylight_update();
        CHECK(!realm || is(0, 64, 64, 64));
        at(time);
    }

    load("cliff1", 0x2, 1);
    CHECK(is(0, 64, 64, 64));
}

static void check_vertex_object(void)
{
    signed char *offset = (signed char *)&table[1];

    at(0);
    load("cliff1", 0x2, 0);
    offset[0] = 100;
    offset[1] = -100;
    VM_ProcessVMObjectSetColor_S(&level, &object);
    /* 255 and 148 of 255, then the light. Vertex 3 is half-way to vertex 0 */
    CHECK(uncut ? is(2, 63, 37, 124) : is(2, 255, 148, 248));
    CHECK(uncut ? is(3, 62, 49, 124) : is(3, 251, 198, 248));

    /* it keeps its colour when only the light changes */
    at(1200);
    port_daylight_update();
    at(1);
    port_daylight_update();
    CHECK(!uncut || is(2, 63, 37, 124));

    gameTrackerX.gameData.asmData.MorphType = 1;
    VM_ProcessVMObjectSetColor_S(&level, &object);
    CHECK(is(2, 164, 0, 64));

    gameTrackerX.gameData.asmData.MorphType = 0;
    level.unitFlags = 0;
    VM_ProcessVMObjectSetColor_S(&level, &object);
    CHECK(is(2, 255, 148, 248));
}

static void check_sun(void)
{
    static const struct { int time, burns; } times[] = {{659, 0}, {700, 1}, {1759, 1}, {1800, 0}};
    int i;

    for (i = 0; i < 4; i++)
    {
        int burns = (times[i].burns || !uncut) ? 0x40 : 0;

        at(times[i].time);
        raziel.currentStreamUnitID = 7;
        level.unitFlags = 0x2;
        trees[0].flags = 0;
        CHECK(MON_CheckTerrain(&raziel, &trees[0], &face) == burns);
        trees[0].flags = 0x8;       /* in the shade */
        CHECK(MON_CheckTerrain(&raziel, &trees[0], &face) == 0);
        level.unitFlags = 0;
        CHECK(MON_CheckTerrain(&raziel, &trees[1], &face) == burns);
        trees[0].flags = 0x20;      /* fire burns at any time */
        CHECK(MON_CheckTerrain(&raziel, &trees[0], &face) == 0x20);
    }
}

/* the variable of the extra music, for a unit of `music` */
static int extra(char *music, long flags, int time)
{
    at(time);
    level.dynamicMusicName = music;
    level.unitFlags = flags;
    ProcessInteractiveMusic(&raziel);

    return aad.userVariables[3];
}

static void check_music(void)
{
    static char *const banks[] = {"al", "ct", "pl", "sk", "st", "uw", "wc", "ml", "uc", "kn", "ch"};
    AadSequenceSlot *slot = &slots[1];
    int i;

    for (i = 0; i < 11; i++)
    {
        int mix = uncut && (i < 7);

        snprintf(musicInfo.currentMusicName, 8, "%sma", banks[i]);
        CHECK(extra(banks[i], 0x2, 1200) == 0);
        CHECK(extra(banks[i], 0x2, 1859) == 0);
        CHECK(extra(banks[i], 0x2, 1900) == mix);
        CHECK(extra(banks[i], 0, 1900) == 0);
        CHECK(extra(banks[i], 0x4002, 1200) == 1);
        CHECK(extra(banks[i], 0x4000, 1900) == 1);

        /* the last unit's music still plays */
        musicInfo.state = MUSIC_STATE_MAIN_MUSIC_ENDED;
        CHECK(extra(banks[i], 0x2, 1900) == 0);
        musicInfo.state = MUSIC_STATE_IDLE;
        CHECK(extra("xx", 0x2, 1900) == 0);
    }

    /* Kain's: channel 13 by day, 7 at night */
    strcpy(musicInfo.currentMusicName, "knma");
    slot->channelMute = 0xA0;
    CHECK(extra("kn", 0x2, 1200) == 0 && slot->channelMute == 0xA0);
    CHECK(extra("kn", 0x2, 1900) == 0 && slot->channelMute == (uncut ? 0x2020 : 0xA0));
    CHECK(extra("kn", 0x2, 601) == 0 && slot->channelMute == 0xA0);

    /* its script goes to combat, without either, and stays there by day */
    extra("kn", 0x2, 1900);
    slot->channelMute = 0x20C2;
    extra("kn", 0x2, 1900);
    CHECK(slot->channelMute == 0x20C2);
    extra("kn", 0x2, 1200);
    CHECK(slot->channelMute == 0x20C2);

    /* the other piece has channel 7 without 13: it is not the night's, after
     * another song or while one loads */
    for (i = 0; i < 2; i++)
    {
        slot->channelMute = 0xA0;
        extra("kn", 0x2, 1900);
        musicInfo.state = i ? MUSIC_STATE_MAIN_MUSIC_ENDED : MUSIC_STATE_IDLE;
        strcpy(musicInfo.currentMusicName, "uwma");
        extra("uw", 0x2, 1900);
        musicInfo.state = MUSIC_STATE_IDLE;
        strcpy(musicInfo.currentMusicName, "knma");
        slot->channelMute = 0x276D;
        CHECK(extra("kn", 0x4000, 1900) == 1 && slot->channelMute == 0x276D);
    }
}

static void check_save(void)
{
    static const int times[] = {1200, 0, 1159};    /* the first minute of the clock, the middle and the last */
    int i;

    for (i = 0; i < 3; i++)
    {
        at(times[i]);
        GlobalSave->flags = 0x1;
        SAVE_UpdateGlobalSaveTracker();
        CHECK((GlobalSave->flags & 0xD) == 0x1);
        CHECK(uncut || !(GlobalSave->flags & ~0x3));

        at(1530);
        SAVE_RestoreGlobalSaveTracker();
        GAMELOOP_CalcGameTime();
        CHECK(gameTrackerX.timeOfDay == (uncut ? times[i] : 1530));
    }

    /* a new game, and a save from before */
    at(2200);
    SAVE_ClearMemory(&gameTrackerX);
    CHECK(gameTrackerX.timeOfDay == (uncut ? 1200 : 2200));
    SAVE_UpdateGlobalSaveTracker();
    GlobalSave->flags = 0x2;
    at(2200);
    SAVE_RestoreGlobalSaveTracker();
    CHECK(gameTrackerX.timeOfDay == (uncut ? 1200 : 2200));
}

int main(void)
{
    int i, status;
    pid_t release;

    /* each has its own process: the port asks for -uncut once */
    release = fork();
    uncut = (release != 0);

    /* the PSX scratchpad, for the hand-written routines */
    mmap((void *)0x1F800000, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);

    gameTrackerX.multGameTime = 10;
    gameTrackerX.level = &level;
    gameTrackerX.instanceList = &instances;
    gameTrackerX.GlobalObjects = objects;
    gameTrackerX.playerInstance = &raziel;
    raziel.object = calloc(1, sizeof(Object));
    aadMem = &aad;
    aad.numSlots = 8;

    for (i = 0; i < 8; i++)
    {
        aad.sequenceSlots[i] = &slots[i];
    }

    SAVE_Init_psx(&gameTrackerX);

    check_light();
    check_shift(1200, 248, 248, 248);
    check_shift(0, uncut ? 62 : 248, uncut ? 62 : 248, uncut ? 124 : 248);
    check_vertex_object();
    check_sun();
    check_music();
    check_save();

    if (release != 0)
    {
        waitpid(release, &status, 0);
        return (WIFEXITED(status) && (WEXITSTATUS(status) == 0)) ? 0 : 1;
    }

    return 0;
}
