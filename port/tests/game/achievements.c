/*
 * What the achievements' set sees of the game (achievements.c). It sees Raziel's state and the
 * creatures' kinds by the original's addresses, and a room before its scripts run.
 * rcheevos checks the triggers. The triggers are this test's, in the form of the set's.
 */
#include "common.h"
#include "Game/CAMERA.h"
#include "Game/COLLIDE.h"
#include "Game/DEBUG.h"
#include "Game/DRAW.h"
#include "Game/EVENT.h"
#include "Game/FX.h"
#include "Game/G2/ANMG2ILF.h"
#include "Game/GAMELOOP.h"
#include "Game/GENERIC.h"
#include "Game/INSTANCE.h"
#include "Game/LIGHT3D.h"
#include "Game/LOAD3D.h"
#include "Game/MEMPACK.h"
#include "Game/MONSTER/HUMAN.h"
#include "Game/MONSTER/MONAPI.h"
#include "Game/PIPE3D.h"
#include "Game/PLAN/PLANAPI.h"
#include "Game/RAZIEL/PUPPET.h"
#include "Game/RAZIEL/RAZIEL.h"
#include "Game/SAVEINFO.h"
#include "Game/SIGNAL.h"
#include "Game/STREAM.h"
#include "Game/STRMLOAD.h"
#include "Game/VM.h"
#include "Game/VOICEXA.h"
#include "Game/VRAM.h"
#include "uncut_daylight.h"
#include "Overlays/wallcr/wallcr.h"
#include "port/cd_drive.h"
#include "port/memory_map.h"
#include "rc_runtime_types.h"
#include "settings.h"
#include "../common/check.h"

#include <string.h>
#include <sys/mman.h>

GameTracker gameTrackerX;
MainTracker mainTrackerX;
PortSettings port_settings;
Camera theCamera;
XAVoiceTracker voiceTracker;
WarpGateLoadInformation WarpGateLoadInfo;
GlobalSaveTracker *GlobalSave;
InstanceList *instanceList;
InstancePool *instancePool;
short gEndGameNow;
long VRAM_NeedToUpdateMorph;
volatile int gameTimer;
int gamePadControllerOut;

void GAMELOOP_Process(GameTracker *gameTracker);
void port_achievements_init(void);
void port_achievements_frame(void);
unsigned int port_ra_read(unsigned int address, unsigned char *buffer, unsigned int count);

void StateHandlerPuppetShow(CharacterState *In, int CurrentSection, intptr_t Data);     /* RAZIEL.c, no header has it */

/* --- the rooms, in the original's memory --- */

enum { HOME = 100, NEXT = 200, SCENE = 0x10 };

typedef struct
{
    Level level;
    EventPointers events;
    Event event;
    MultiSignal arrival;
} Room;

static struct { InstancePool pool; Room room[2]; } *ram = (void *)0x80150000;
static Player player;
static EngagedInstance engaged[15];
static Instance raziel;
static int visited;
static GlobalSaveTracker save;

static int script;                  /* the next room's: */
enum { NO_SCRIPT, ON_ARRIVAL, LATER, END_OF_SCENE };
static int updates, skipping;

void *port_ra_raziel(void) { return &player; }
void *port_ra_engaged(void) { return engaged; }

/* a room's script gets the signal of the room change in the same update, as EVENT.c does */
void EVENT_ProcessEvents(EventPointers *events, Level *level)
{
    Room *next = &ram->room[1];

    if (level != &next->level)
    {
        return;
    }

    updates++;

    if (((script == ON_ARRIVAL) && (next->arrival.flags & 0x1)) || ((script == LATER) && (updates == 5)))
    {
        events->eventInstances[0]->eventVariables[0] = 1;
    }

    next->arrival.flags &= ~0x1;

    /* the scene brings Raziel into the next room, and then gives control back */
    if (script == END_OF_SCENE)
    {
        if (updates == 60)
        {
            gameTrackerX.SwitchToNewStreamUnit = 1;
        }
        else if (updates == 90)
        {
            events->eventInstances[0]->eventVariables[0] = 1;
        }
        else if (updates == 120)
        {
            gameTrackerX.gameFlags &= ~SCENE;
        }
    }
}

/* --- the set's triggers --- */

#define IN_GAME     "0xX0d1280=1_"
#define NEXT_FLAG   "I:0xW0d1038_I:0xW0000dc_I:0xW000004_"
#define MONSTER(n)  "I:0xW0d1048_0xX" n "=h"

static struct { const char *condition; rc_trigger_t *trigger; int count; } set[] =
{
    { IN_GAME "0xX0d1188=200_d0xX0d1188=200_" NEXT_FLAG "d0x 000006=0_" NEXT_FLAG "0x 000006=1" },
    { IN_GAME "0xW0d5284=h09aa98" },
    { IN_GAME "0xW0d5284=h09ae34" },
    { MONSTER("000104") "8007cdd8" },       /* the pool's first */
    { MONSTER("000104") "8007e414" },
    { MONSTER("000104") "80125e9c" },
    { MONSTER("000104") "800b12d0" },
    { MONSTER("008efc") "8007cdd8" },       /* and its number 59, the last one of the set */
    { "0xX0d1280=6_0xX0d1288=3" }
};

enum { FLAG, STANDS, MOVES, HUMAN, VAMPIRE, ZEPHONIM, RAZIEL, LAST_HUMAN, ENDING };

static uint32_t RC_CCONV peek(uint32_t address, uint32_t size, void *unused)
{
    unsigned int value = 0;

    (void)unused;
    CHECK(port_ra_read(address, (unsigned char *)&value, size) == size);

    return value;
}

void port_ra_frame(int checks)
{
    int i;

    while (checks-- > 0)
    {
        for (i = 0; i < COUNT(set); i++)
        {
            set[i].count += rc_evaluate_trigger(set[i].trigger, peek, NULL, NULL) == RC_TRIGGER_STATE_TRIGGERED;
        }
    }
}

static int value(unsigned int address, unsigned int size) { return (int)peek(address, size, NULL); }

int port_ra_start(const char *user, const char *token, const char *name, const unsigned char *exe, unsigned int size)
{
    (void)user, (void)token, (void)name, (void)exe, (void)size;

    return 1;
}

/* the US release's disc: its root directory has the program */
int port_cd_read_data(int lba, unsigned char *sector)
{
    memset(sector, 0, 2048);

    if (lba == 16)
    {
        memcpy(&sector[1], "CD001", 5);
        sector[156 + 2] = 20;
        sector[156 + 11] = 8;
    }
    else if (lba == 20)
    {
        sector[0] = 48;
        sector[2] = 21;
        sector[10] = 1;
        sector[32] = 11;
        memcpy(&sector[33], "SLUS_007.08", 11);
    }

    return 1;
}

/* --- the game around it --- */

static int clock_now;

int VSync(int mode) { (void)mode; return clock_now; }
unsigned long TIMER_GetTimeMS() { return clock_now * 16; }
unsigned long TIMER_TimeDiff(unsigned long since) { (void)since; return 0; }
Uint32 __wrap_SDL_GetTicks(void) { return clock_now * 16; }
G2Bool G2Anim_Install() { return 1; }
int GetRCnt(int counter) { (void)counter; return 0; }
int port_option_count(void) { return 0; }
void port_world_map_visit(void) { visited = raziel.currentStreamUnitID; }     /* the world map's */
char *MEMPACK_Malloc(unsigned long size, unsigned char type) { (void)type; return calloc(1, size); }
void *port_prim_base(long size) { return calloc(1, size); }
const char *port_arg(const char *name) { (void)name; return NULL; }
int port_has_flag(const char *name) { (void)name; return 0; }
int port_fps_locked(void) { return 1; }
unsigned int port_min_frame_ms(unsigned int lock) { return lock; }
int port_rooms_changed(void) { return 0; }
int port_debug_key_pressed(void) { return 0; }
int port_game_ticks(long *accumulator) { (void)accumulator; return 1; }
int STREAM_IsCdBusy(long *numberInQueue) { (void)numberInQueue; return 0; }
unsigned short CINE_Pad(int pad) { return ((pad == 0) && skipping) ? (unsigned short)~0x4000 : 0xFFFF; }

#define NOTHING(function) function { }

NOTHING(void port_warpgate_push_covers(void))
NOTHING(void port_warpgate_restore_covers(void))
NOTHING(void port_daylight_update(void))
NOTHING(void port_block_first(void))
NOTHING(void port_block_wait(void))
NOTHING(void port_memory_retail_heap(void))
NOTHING(void EVENT_DoProcess())
NOTHING(void EVENT_BSPProcess(StreamUnit *unit))
NOTHING(void EVENT_ProcessHints())
NOTHING(void EVENT_ResetAllOneTimeVariables())
NOTHING(void EVENT_AddSignalToReset(MultiSignal *signal))
NOTHING(void SIGNAL_HandleSignal(Instance *instance, Signal *signal, int now))
NOTHING(void CAMERA_CalcVVClipInfo(Camera *camera))
NOTHING(void CAMERA_Process(Camera *camera))
NOTHING(void COLLIDE_InstanceList(InstanceList *instanceList))
NOTHING(void COLLIDE_InstanceListTerrain(InstanceList *instanceList))
NOTHING(void COLLIDE_InstanceListWithSignals(InstanceList *instanceList))
NOTHING(void DEBUG_Process(GameTracker *gameTracker))
NOTHING(void FX_ProcessList(FXTracker *fxTracker))
NOTHING(void OBTABLE_ClearObjectReferences())
NOTHING(void EVENT_Init())
NOTHING(void G2Instance_BuildTransformsForList(Instance *listHead))
NOTHING(void __wrap_GAMELOOP_DisplayFrame_psx(GameTracker *gameTracker))
NOTHING(void INSTANCE_AdditionalCollideFunctions(InstanceList *instanceList))
NOTHING(void INSTANCE_CleanUpInstanceList(InstanceList *list, long reset))
NOTHING(void INSTANCE_DeactivateFarInstances(GameTracker *gameTracker))
NOTHING(void INSTANCE_Post(Instance *Inst, int Message, intptr_t Data))
NOTHING(void INSTANCE_ProcessFunctions(InstanceList *instanceList))
NOTHING(void INSTANCE_SpatialRelationships(InstanceList *instanceList))
NOTHING(void INSTANCE_UpdateFamilyStreamUnitID(Instance *instance))
NOTHING(void LIGHT_CalcShadowPositions(GameTracker *gameTracker))
NOTHING(void LOAD_AbortDirectoryChange(char *name))
NOTHING(void LOAD_AbortFileLoad(char *fileName, void *retFunc))
NOTHING(void LOAD_ChangeDirectory(char *name))
NOTHING(void MONAPI_ProcessGenerator())
NOTHING(void PIPE3D_CalculateWCTransform(CameraCore *cameraCore))
NOTHING(void PIPE3D_InvertTransform(MATRIX *target, MATRIX *source))
NOTHING(void PLANAPI_UpdatePlanningDatabase(GameTracker *gameTracker, Instance *player))
NOTHING(void SAVE_IntroduceBufferIntros())
NOTHING(void STREAM_NextLoadAsNormal())
NOTHING(void __wrap_PreloadAllConnectedUnits(StreamUnit *streamUnit, SVector *offset))
NOTHING(void __wrap_STREAM_LoadMainVram(GameTracker *gameTracker, char *baseAreaName, StreamUnit *streamUnit))
NOTHING(void VM_ProcessVMObjectList_S(Level *level, Camera *camera))
NOTHING(void VM_Tick(long time))

/* only their addresses matter */
NOTHING(void StateHandlerPuppetShow(CharacterState *In, int CurrentSection, intptr_t Data))
NOTHING(void StateHandlerMoveToPosition(CharacterState *In, int CurrentSection, intptr_t Data))
NOTHING(void StateHandlerIdle(CharacterState *In, int CurrentSection, intptr_t Data))
unsigned long RazielQuery(Instance *instance, unsigned long Query) { return 0; }
unsigned long GenericQuery(Instance *instance, unsigned long query) { return 0; }
unsigned long WALLCR_Query(Instance *instance, unsigned long query) { return 0; }
uintptr_t HUMAN_Query(Instance *instance, unsigned long query) { return 0; }
uintptr_t MonsterQuery(Instance *instance, unsigned long query) { return 0; }

/* --- the scenarios --- */

static void frame(void)
{
    clock_now += 2;         /* 30 frames a second */
    GAMELOOP_Process(&gameTrackerX);
}

static void frames(int count)
{
    while (count-- > 0)
    {
        frame();
    }
}

/* Raziel stands in the first room, and the second one is loaded beside it */
static void start(const char *name, int room_script)
{
    static BSPNode root;
    static BSPTree tree = { .bspRoot = &root };
    static Terrain terrain = { .BSPTreeArray = &tree };
    static char buffer[COUNT(set)][2048];
    int i;

    scenario = name;
    script = room_script;
    updates = skipping = 0;
    memset(ram, 0, sizeof(*ram));
    memset(&player, 0, sizeof(player));

    for (i = 0; i < 2; i++)
    {
        Room *room = &ram->room[i];
        StreamUnit *unit = &StreamTracker.StreamList[i];

        room->level.terrain = &terrain;
        room->level.streamUnitID = i ? NEXT : HOME;
        room->level.startUnitMainSignal = &room->arrival;
        room->level.PuzzleInstances = &room->events;
        room->events.numPuzzles = 1;
        room->events.eventInstances[0] = &room->event;
        unit->used = 2;
        unit->StreamUnitID = room->level.streamUnitID;
        unit->level = &room->level;
        strcpy(unit->baseAreaName, i ? "next" : "home");
    }

    memset(&gameTrackerX, 0, sizeof(gameTrackerX));
    GAMELOOP_InitGameTracker();
    gameTrackerX.level = &ram->room[0].level;
    gameTrackerX.StreamUnitID = raziel.currentStreamUnitID = HOME;
    gameTrackerX.playerInstance = &raziel;
    gameTrackerX.instancePool = &ram->pool;
    strcpy(gameTrackerX.S_baseAreaName, "next");
    gameTrackerX.moveRazielToStreamID = NEXT;
    gameTrackerX.SwitchToNewWarpIndex = -1;
    mainTrackerX.mainState = 1;

    for (i = 0; i < COUNT(set); i++)
    {
        CHECK((rc_trigger_size(set[i].condition) > 0) && (rc_trigger_size(set[i].condition) <= (int)sizeof(buffer[i])));
        set[i].trigger = rc_parse_trigger(buffer[i], set[i].condition, NULL, 0);
        set[i].count = 0;
    }

    frames(3);
}

static void test_raziel(void)
{
    static const struct { const char *name; void (*process)(); unsigned int seen; } states[] =
    {
        { "Raziel stands in a scene", (void *)StateHandlerPuppetShow, 0x8009AA98 },
        { "Raziel moves in a scene", (void *)StateHandlerMoveToPosition, 0x8009AE34 },
        { "Raziel plays", (void *)StateHandlerIdle, 0 },
        { "Raziel has no state", NULL, 0 }
    };
    int i;

    for (i = 0; i < COUNT(states); i++)
    {
        unsigned int seen = states[i].seen ? states[i].seen : (unsigned int)states[i].process;

        start(states[i].name, NO_SCRIPT);
        player.State.SectionList[0].Process = states[i].process;
        player.State.SectionList[1].Process = (void *)StateHandlerPuppetShow;
        player.State.SectionList[0].Data1 = (int)StateHandlerPuppetShow;
        frames(3);
        CHECK((set[STANDS].count == (i == 0)) && (set[MOVES].count == (i == 1)));
        CHECK((unsigned int)value(0x0D5284, 4) == seen);

        /* the fields around it, and the other body sections */
        CHECK(value(0x0D5280, 4) == *(int *)((char *)&player + 8));
        CHECK(value(0x0D5278 + offsetof(Player, State.SectionList[0].Data1), 4) == (int)StateHandlerPuppetShow);
        CHECK(value(0x0D5278 + offsetof(Player, State.SectionList[1].Process), 4) == (int)StateHandlerPuppetShow);
    }
}

static void test_creatures(void)
{
    static const struct { const char *name; void *query; int trigger; unsigned int seen; } kinds[] =
    {
        { "a human", HUMAN_Query, HUMAN, 0x8007CDD8 },
        { "a vampire", MonsterQuery, VAMPIRE, 0x8007E414 },
        { "a Zephonim", WALLCR_Query, ZEPHONIM, 0x80125E9C },
        { "Raziel", RazielQuery, RAZIEL, 0x800B12D0 },
        { "an object", GenericQuery, -1, 0 },
        { "a free place", NULL, -1, 0 }
    };
    unsigned int address = (unsigned int)&ram->pool.instance[7] - PORT_PSX_RAM;
    int i, k;

    for (i = 0; i < COUNT(kinds); i++)
    {
        start(kinds[i].name, NO_SCRIPT);
        ram->pool.instance[0].queryFunc = kinds[i].query;
        frames(3);

        for (k = HUMAN; k <= RAZIEL; k++)
        {
            CHECK(set[k].count == (k == kinds[i].trigger));
        }

        /* another field, and the same value in another place */
        ram->pool.instance[7].queryFunc = kinds[i].query;
        ram->pool.instance[7].messageFunc = (void *)0x01020304;
        CHECK((unsigned int)value(address + offsetof(Instance, queryFunc), 4) == (kinds[i].seen ? kinds[i].seen : (unsigned int)kinds[i].query));
        CHECK(value(address + offsetof(Instance, messageFunc), 4) == 0x01020304);
        ram->room[1].level.streamUnitID = (int)kinds[i].query;
        CHECK(value((unsigned int)&ram->room[1].level.streamUnitID - PORT_PSX_RAM, 4) == (int)kinds[i].query);
    }

    start("a human in the last place that the set looks at", NO_SCRIPT);
    ram->pool.instance[59].queryFunc = (void *)HUMAN_Query;
    frames(3);
    CHECK((set[LAST_HUMAN].count == 1) && (set[HUMAN].count == 0));

    start("the menu: no pool", NO_SCRIPT);
    gameTrackerX.instancePool = NULL;
    CHECK(value(address + offsetof(Instance, queryFunc), 4) == 0);
}

static void test_rooms(void)
{
    int skip, shown;

    start("a room's script raises its flag on arrival", ON_ARRIVAL);
    gameTrackerX.SwitchToNewStreamUnit = 1;
    frame();
    CHECK((gameTrackerX.StreamUnitID == NEXT) && (ram->room[1].event.eventVariables[0] == 1) && (visited == NEXT));
    frames(5);
    CHECK(set[FLAG].count == 1);

    start("a room's script raises its flag later", LATER);
    gameTrackerX.SwitchToNewStreamUnit = 1;
    frames(10);
    CHECK((ram->room[1].event.eventVariables[0] == 1) && (set[FLAG].count == 1));

    start("a room that Raziel knows", NO_SCRIPT);
    ram->room[1].event.eventVariables[0] = 1;
    gameTrackerX.SwitchToNewStreamUnit = 1;
    frames(10);
    CHECK((gameTrackerX.StreamUnitID == NEXT) && (set[FLAG].count == 0));

    start("the flag of a room beside him", LATER);
    frames(10);
    CHECK((ram->room[1].event.eventVariables[0] == 1) && (set[FLAG].count == 0));

    for (skip = 0; skip < 2; skip++)
    {
        start(skip ? "a skipped scene goes into the next room" : "a scene goes into the next room", END_OF_SCENE);
        skipping = skip;
        gameTrackerX.gameFlags = SCENE;
        theCamera.mode = 5;

        for (shown = 0; gameTrackerX.gameFlags & SCENE; shown++)
        {
            frame();
        }

        CHECK(skip ? (shown < 40) : (shown > 110));
        frames(3);
        CHECK((gameTrackerX.StreamUnitID == NEXT) && (set[FLAG].count == 1));
    }
}

static void test_ending(void)
{
    start("the ending's movie", NO_SCRIPT);
    mainTrackerX.mainState = 6;
    mainTrackerX.movieNum = 2;
    port_achievements_frame();
    CHECK(set[ENDING].count == 0);
    mainTrackerX.movieNum = 3;
    port_achievements_frame();
    CHECK(set[ENDING].count == 1);
}

int main(void)
{
    static const unsigned int areas[2][2] = { { PORT_PSX_RAM, 0x200000 }, { PORT_PSX_SCRATCHPAD, 0x1000 } };
    static MATRIX matrix;
    int i;

    for (i = 0; i < 2; i++)
    {
        void *want = (void *)areas[i][0];

        CHECK(mmap(want, areas[i][1], PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == want);
    }

    theCamera.core.cwTransform2 = theCamera.core.wcTransform2 = &matrix;
    GAMELOOP_AllocStaticMemory();
    GlobalSave = &save;
    port_settings.achievements = 1;
    strcpy(port_settings.raUser, "a");
    strcpy(port_settings.raToken, "b");
    port_achievements_init();

    test_raziel();
    test_creatures();
    test_rooms();
    test_ending();

    return 0;
}
