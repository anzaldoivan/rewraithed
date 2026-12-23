/* uncut_morlock_water.c: mrlock4's puzzle, its two scenes and its water. The
 * room is a small one of the test's own, with the objects and the statements
 * that the builder looks for. The built room goes through the game's loader, its
 * scripts run in EVENT.c, and SAVEINFO.c saves and restores it in the game's
 * order (STREAM_FinishLoad). */
#include "uncut_routes.h"
#include "../common/small_room.h"
#include "Game/CAMERA.h"
#include "Game/GAMELOOP.h"
#include "Game/INSTANCE.h"
#include "Game/LOAD3D.h"
#include "Game/PHYSOBS.h"
#include "Game/PIPE3D.h"
#include "Game/SOUND.h"
#include "Game/STATE.h"
#include "Game/SAVEINFO.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

static const char *scenario;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s (%d): %s\n", scenario, __LINE__, #expr); \
        abort(); \
    } \
} while (0)

enum { LOW = 1000, HIGH = 2600, RISE = 1450, FRAMES = 250, WAIT = 30 }; /* the scene waits for less than the move */
enum { ON = 0x1, ENABLED = 0x2, TURNING_ON = 0x4, TURNING_OFF = 0x8 };  /* a switch's status */
enum { GROUPS = 5, FLOOR = 5780 };                                      /* the crank in the Lost Levels is lower */

GameTracker gameTrackerX;
Camera theCamera;
extern STracker StreamTracker;
void SAVE_Init_psx(GameTracker *gt);
void EVENT_Init(void);
void EVENT_DoProcess(void);
void EVENT_ProcessEvents(EventPointers *eventPointers, Level *level);
void EVENT_AddStreamToInstanceList(StreamUnit *stream);
void EVENT_LoadEventsForLevel(long levelID, Level *level);
void EVENT_SaveEventsFromLevel(long levelID, Level *level);

/* --- the room --- */

static const SmallObject object[] =
{
    { "raziel", 0, 913, { 0, 0, FLOOR }, 0 }, { "mmcrank", 1, 903, { 400, 300, 5606 }, 0 }, { "marker", 2, 911, { 0, 0, HIGH }, 0 },
    { "marker", 1, 904, { 0, 0, LOW }, 0 }, { "lngswch", 1, 912, { 0, 900, FLOOR }, 0 },
    { "morlock", 1, 914, { 0, 1200, FLOOR }, 0 }, { "campath", 1, 905, { 0, 0, 100 }, 1 }, { "campath", 2, 906, { 0, 0, 100 }, 1 },
    { "campath", 3, 907, { 0, 0, 100 }, 1 }, { "campath", 4, 909, { 0, 0, 100 }, 1 }, { "campath", 6, 908, { 0, 0, 100 }, 1 }
};

enum { O_LEVER, O_PUZZLE, O_CRANK, O_LOADED, O_AREA, O_LOW, O_HIGH, O_PATH1, O_PATH2, O_PATH3, O_PATH4, O_PATH6, O_GROUP };     /* the group with number k is O_GROUP + k - 1 */

/* the statements are not in the Lost Levels' order, and OTHER is only the test's */
#define OTHER           VARIABLE(O_PUZZLE, 4), NUM(9), SET
#define SHOT(from, to)  OTHER, CAMERA(ATTR_SMOOTH), NUM(0), SET, OTHER, CAMERA_TARGET(to), OTHER, CAMERA(ATTR_SPLINE0), OBJ(from), SET, OTHER, CAMERA_START, OTHER
#define WIPE(type, time) GAME, ATTR(ATTR_SCREENWIPE), (type), (time), END

#define GROUP(k)        OBJ(O_GROUP + (k) - 1)
#define WATER(marker)   OBJ(O_AREA), ATTR(ATTR_WATERLEVEL), OBJ(marker), ATTR(ATTR_POSITION), ATTR(ATTR_Z), SET

static const short loaded[] = { IF, OBJ(O_LOADED), ATTR(ATTR_CROSSED), END, ENDIF };
static const short lock[] =
{
    DO, GROUP(3), ATTR(ATTR_HIDE), END, GROUP(2), ATTR(ATTR_HIDE), END, GROUP(4), ATTR(ATTR_HIDE), END, GROUP(5), ATTR(ATTR_HIDE), END,
    WATER(O_LOW), OBJ(O_CRANK), ATTR(ATTR_DISABLE), END, VARIABLE(O_PUZZLE, 0), NUM(1), SET, DONE
};
static const short pulled[] = { IF, VARIABLE(O_PUZZLE, 0), NUM(1), AND, OBJ(O_LEVER), ATTR(ATTR_SWITCHON), NUM(1), AND, ENDIF };
static const short unlock[] =
{
    DO, OBJ(O_CRANK), ATTR(ATTR_ENABLE), END, VARIABLE(O_PUZZLE, 0), NUM(2), SET, TIMER(3), WIPE(11, -15), SHOT(O_PATH6, O_PATH2),
    CAMERA(ATTR_RESTOREMODE), END, TIMER(7), PLAYER, ATTR(ATTR_STARTCONTROL), END, OTHER, WIPE(11, 15), DONE
};
static const short turned[] = { IF, VARIABLE(O_PUZZLE, 0), NUM(2), AND, OBJ(O_CRANK), ATTR(ATTR_SWITCHON), END, ENDIF };
static const short scene[] =
{
    DO, PLAYER, ATTR(ATTR_STOPCONTROL), END, WIPE(11, -15), VARIABLE(O_PUZZLE, 0), NUM(3), SET, OTHER, TIMER(10), PLAYER, ATTR(ATTR_MOVETOPOS), OBJ(O_LOW), SET, TIMER(4),
    SHOT(O_PATH1, O_PATH2), GROUP(3), ATTR(ATTR_UNHIDE), END, GROUP(5), ATTR(ATTR_UNHIDE), END, GROUP(4), ATTR(ATTR_UNHIDE), END, TIMER(6),
    SHOT(O_PATH3, O_PATH2), TIMER(12), SHOT(O_PATH4, O_PATH2), GROUP(1), ATTR(ATTR_WATERMOVEZ), RISE, FRAMES, END, TIMER(WAIT),
    SHOT(O_PATH3, O_PATH2), TIMER(2), GROUP(1), ATTR(ATTR_HIDE), END, GROUP(3), ATTR(ATTR_HIDE), END, GROUP(4), ATTR(ATTR_HIDE), END, GROUP(5), ATTR(ATTR_HIDE), END,
    GROUP(2), ATTR(ATTR_UNHIDE), END, WATER(O_HIGH), OBJ(O_CRANK), ATTR(ATTR_SWITCHOFF), END, OBJ(O_CRANK), ATTR(ATTR_DISABLE), END,
    TIMER(5), CAMERA(ATTR_RESTOREMODE), END, OTHER, PLAYER, ATTR(ATTR_STARTCONTROL), END, OTHER, WIPE(11, 15), DONE
};

static Drm room;

/* An event with the room's objects and one action. Attribute `to` takes the
 * place of `from`, for a room that is not as expected. */
static void add_event_of(int number, const short *condition, int conditionWords, const short *action, int actionWords, int from, int to)
{
    static const long id[O_GROUP] = { 912, 0, 903, 0, 0, 904, 911, 905, 906, 907, 909, 908 };
    static const int type[O_GROUP] = { EVENT_ID_INSTANCE, EVENT_ID_EVENT, EVENT_ID_INSTANCE, EVENT_ID_SIGNAL, EVENT_ID_AREA, EVENT_ID_INSTANCE, EVENT_ID_INSTANCE,
        EVENT_ID_INSTANCE, EVENT_ID_INSTANCE, EVENT_ID_INSTANCE, EVENT_ID_INSTANCE, EVENT_ID_INSTANCE };
    static const int num[O_GROUP] = { 0, 1, 0, -4 };
    long ev = add_event(&room, number), unit = hash_unit("mrlock4");
    short w[COUNT(scene)];
    int i;

    for (i = 0; i < O_GROUP + GROUPS; i++)
    {
        CHECK(event_object(&room, ev, (i < O_GROUP) ? type[i] : EVENT_ID_TGROUP, (i < O_GROUP) ? num[i] : i - O_GROUP + 1, unit, (i < O_GROUP) ? id[i] : 0) == i);
    }

    for (i = 0; i < actionWords; i++)
    {
        w[i] = ((action[i] == from) && (action[i - 1] == 2)) ? (short)to : action[i];
    }

    add_action(&room, ev, condition, conditionWords, w, actionWords, NULL);
}

/* nighta5: a marker with two sounds of one sfx, and their bank */
static Drm donor;
static unsigned char blocks[WATER_ROOMS][CRM_SIZE], snf[0x18], smf[0x10 + 0x18 + 16];
static const Bank donorBank = { snf, smf, sizeof(snf), sizeof(smf) };
static Bank bank;

static const Piece4 piece[] =
{
    { { { 0, 0, 0 }, { 100, 0, 0 }, { 100, 0, 100 }, { 0, 0, 100 } }, 0, NULL }, { { { 200, 0, 0 }, { 300, 0, 0 }, { 300, 0, 100 }, { 200, 0, 100 } }, 0, NULL },
    { { { 400, 0, 0 }, { 500, 0, 0 }, { 500, 0, 100 }, { 400, 0, 100 } }, 0, NULL }
};

static unsigned short *texel(int k, int x, int y)
{
    return (unsigned short *)(blocks[k] + CRM_HEADER) + y * BLOCK_W + x;
}

static void make_donor(void)
{
    static const SmallRoom plan = { "nighta5", 0, NULL, 0, object, 1, 1, 0 };
    long marker, data;
    int i;

    drm_free(&donor);
    small_room(&donor, &plan);
    marker = append(&donor, sizeof(SFXMkr));
    data = append(&donor, 4 + 2 * 16);
    p32(&donor, L_SOUNDS, 1);
    point_at(&donor, L_SOUNDS + 4, marker);
    point_at(&donor, marker, data);
    p32(&donor, marker + 4, 3530);
    memcpy(donor.body + data, "\xBE\xEF\x02", 3);

    for (i = 0; i < 2; i++)
    {
        donor.body[data + 4 + i * 16] = 1;
        donor.body[data + 5 + i * 16] = 1;
        p16(&donor, data + 4 + i * 16 + 14, 285);
    }

    snf[0x0A] = smf[0x08] = 1;
    snf[0x14] = smf[0x10] = 285 & 0xFF;
    snf[0x15] = smf[0x11] = 285 >> 8;
    smf[0x10 + 0x14] = 16;
}

/* A script of event `event` has attribute `to` in place of `from`. */
static void make_room(int event, int from, int to)
{
    static const SmallRoom plan = { "mrlock4", 0, piece, COUNT(piece), object, COUNT(object), GROUPS, 0 };
    static const int box[6] = { 0, 0, 0, 500, 100, 100 };
    int i, y;

    drm_free(&room);
    small_room(&room, &plan);

    for (i = 3; i <= 5; i++)        /* groups 3, 4 and 5 have one piece each */
    {
        put_tree(&room, i, (i - 3) * 2, 2, box, 0, i);
    }

    add_event(&room, 1);        /* the camera's, whose variable is the puzzle's */
    add_event_of(4, turned, COUNT(turned), scene, COUNT(scene), (event == 4) ? from : 0, to);
    add_event_of(3, pulled, COUNT(pulled), unlock, COUNT(unlock), (event == 3) ? from : 0, to);
    add_event_of(2, loaded, COUNT(loaded), lock, COUNT(lock), (event == 2) ? from : 0, to);
    make_donor();
    memset(blocks, 0, sizeof(blocks));

    for (i = 0; i < WATER_ROOMS; i++)
    {
        for (y = 0; y < PICTURE_LINES; y++)
        {
            *texel(i, 0, y) = (unsigned short)(1000 + y);
            *texel(i, 16, y) = (unsigned short)(2000 + y);
            *texel(i, 47, y) = (unsigned short)(3000 + y);
        }
    }
}

static int build(void)
{
    unsigned char *const image[WATER_ROOMS] = { blocks[0], blocks[1], blocks[2] };

    free(bank.snf);
    free(bank.smf);
    memset(&bank, 0, sizeof(bank));

    return morlock_water(&room, image, &bank, &donor, &donorBank) && !room.bad;
}

/* --- the game --- */

static Level *level;
static MultiSignal loadedSignal;
static Instance raziel, crank, lever;
static InstanceList list;
static G2AnimKeylist *clips[2];
static Object switchObject = { .numAnims = 2, .animList = clips };
static int status[2], control;          /* of the crank and the lever */
static int pose = -1;                   /* the lever's clip * 100 + frame */
static int leverSaved = ENABLED;        /* its status in the save (PHYSOBS.c, 0x100007) */

/* what the scripts do, as "tick what" lines */
static char trace[4096];
static int tick;

static void say(const char *format, ...)
{
    size_t used = strlen(trace);
    va_list args;

    used += (size_t)snprintf(trace + used, sizeof(trace) - used, "%d ", tick);
    va_start(args, format);
    vsnprintf(trace + used, sizeof(trace) - used, format, args);
    va_end(args);
    CHECK(strlen(trace) < sizeof(trace) - 64);
    strcat(trace, "\n");
}

static void check_trace(const char *expected)
{
    if (strcmp(trace, expected) != 0)
    {
        fprintf(stderr, "%s, got:\n%sexpected:\n%s", scenario, trace, expected);
        abort();
    }

    trace[0] = '\0';
}

static int groups(void);

static int *status_of(Instance *instance)
{
    CHECK((instance == &crank) || (instance == &lever));

    return &status[instance == &lever];
}

static void put_instance(Instance *instance, long id, Instance *next)
{
    Intro *intro = INSTANCE_FindIntro(level->streamUnitID, id);

    memset(instance, 0, sizeof(*instance));
    CHECK(intro != NULL);
    intro->instance = instance;
    intro->flags &= ~0x4000;
    instance->intro = intro;
    instance->object = &switchObject;
    instance->introUniqueID = id;
    instance->currentStreamUnitID = level->streamUnitID;
    instance->next = next;
}

static void run(int frames)
{
    for (; frames > 0; frames--, tick++)
    {
        int shown = groups(), k;

        EVENT_DoProcess();
        EVENT_ProcessEvents(level->PuzzleInstances, level);
        loadedSignal.flags = 0;

        if (groups() != shown)
        {
            say("groups %d", groups());
        }

        if (gameTrackerX.wipeTime != 0)
        {
            say("wipe %d %d", gameTrackerX.wipeType, gameTrackerX.wipeTime);
            gameTrackerX.wipeTime = 0;
        }

        for (k = 0; k < 2; k++)         /* a switch is one frame on its way */
        {
            status[k] &= ~(TURNING_ON | TURNING_OFF);
        }
    }
}

/* the room comes from the disc again, as STREAM_FinishLoad does it */
static void load_room(void)
{
    StreamUnit *unit = &StreamTracker.StreamList[0];
    long size, i;
    unsigned char *file = drm_save(&room, &size);

    CHECK(file != NULL);
    free(level);
    level = malloc((size_t)size);
    memcpy(level, file, (size_t)size);
    free(file);
    LOAD_RelocBinaryData((intptr_t *)level, size);
    unit->used = 2;
    unit->StreamUnitID = level->streamUnitID;
    unit->level = level;
    level->waterZLevel = 77;
    level->startUnitLoadedSignal = &loadedSignal;
    EVENT_Init();
    EVENT_LoadEventsForLevel(unit->StreamUnitID, level);
    loadedSignal.flags = 1;

    for (i = 0; i < level->numIntros; i++)
    {
        level->introList[i].flags |= 0x4000;    /* a marker has no object (LoadLevelObjects) */
    }

    put_instance(&crank, 903, &lever);
    put_instance(&lever, 912, NULL);
    status[0] = ENABLED;
    status[1] = leverSaved;
    pose = -1;
    list.first = &crank;
    SAVE_UpdateLevelWithSave(unit);
    EVENT_AddStreamToInstanceList(unit);
    run(3);
}

/* he leaves and comes back */
static void leave(void)
{
    EVENT_SaveEventsFromLevel(level->streamUnitID, level);
    SAVE_CreatedSavedLevel(level->streamUnitID, level);
    leverSaved = status[1];
    load_room();
}

static int variable(void)
{
    long i;

    for (i = 0; i < level->PuzzleInstances->numPuzzles; i++)
    {
        if (level->PuzzleInstances->eventInstances[i]->eventNumber == 1)
        {
            return level->PuzzleInstances->eventInstances[i]->eventVariables[0];
        }
    }

    return -1;
}

/* the groups that are drawn, as bits */
static int groups(void)
{
    int shown = 0, i;

    for (i = 0; i < level->terrain->numBSPTrees; i++)
    {
        BSPTree *tree = &level->terrain->BSPTreeArray[i];

        if ((tree->ID > 0) && !(tree->flags & 0x1))
        {
            shown |= 1 << tree->ID;
        }
    }

    return shown;
}

static void check_state(int state)
{
    CHECK(variable() == state);
    CHECK(level->waterZLevel == ((state == 3) ? HIGH : LOW));
    CHECK(groups() == ((state == 3) ? 1 << 2 : 1 << 1));
    CHECK(status[0] == ((state == 2) ? ENABLED : 0));
    CHECK(status[1] == ((state == 1) ? (ON | ENABLED) : 0));
    CHECK((state != 1) || (pose == 15));            /* it leans */
    trace[0] = '\0';
}

static void test_places(void)
{
    static const short crankAt[3] = { 4587, 23429, FLOOR };
    long morlock, path;
    int i;

    scenario = "the crank and its camera are at February's places";
    make_room(0, 0, 0);
    CHECK(build());

    for (i = 0; i < 3; i++)
    {
        CHECK(g16(&room, find_intro(&room, "mmcrank", 1) + 0x20 + i * 2) == crankAt[i]);
    }

    path = ptr(&room, ptr(&room, ptr(&room, find_intro(&room, "campath", 1) + 0x38)));
    CHECK((g16(&room, find_intro(&room, "campath", 1) + 0x24) == 6319) && (g16(&room, path + 6) == 6319) && (g16(&room, path + 0x20 + 6) == 6319));
    CHECK(g16(&room, find_intro(&room, "campath", 2) + 0x24) == 100);

    scenario = "the Turelim comes back";
    morlock = ptr(&room, find_intro(&room, "morlock", 1) + 0x30);
    CHECK((morlock != 0) && (g32(&room, morlock) == 9) && (g32(&room, morlock + 4) == 0));     /* a command, and the end */

    scenario = "the sounds";
    CHECK((g32(&room, L_SOUNDS) == 1) && (g32(&room, ptr(&room, L_SOUNDS + 4) + 4) == 6608) && bank_has(&bank, 285));
}

/* the colour and code of a corner of the group's face, or its texture page */
static unsigned long corner_of(int group, int corner)
{
    long face = ptr(&room, ptr(&room, ptr(&room, T(&room) + T_TREES) + group * TREE_SIZE + 4) + 8);

    return (corner < 0) ? (unsigned long)g16(&room, ptr(&room, T(&room) + T_TEXSTART) + g16(&room, face + 10) + 6) :
        (unsigned long)g32(&room, ptr(&room, T(&room) + T_VERTICES) + g16(&room, face + corner * 2) * VERTEX_SIZE + 8);
}

static void test_look(void)
{
    int k;

    scenario = "the fall is clear, and its foot has less light";
    make_room(0, 0, 0);

    for (k = 0; k < 4 * 3; k++)
    {
        p32(&room, ptr(&room, T(&room) + T_VERTICES) + k * VERTEX_SIZE + 8, 0x34506070);
    }

    CHECK(build());

    for (k = 0; k < 3; k++)
    {
        CHECK(corner_of(3, k) == 0x36506070);
        CHECK(corner_of(4, k) == 0x34141414);
        CHECK(corner_of(5, k) == 0x34506070);
    }

    CHECK((corner_of(3, -1) == 0x20) && (corner_of(4, -1) == 0));
}

/* The game's own code moves the pictures (PIPE3D_AnimateTerrainTextures), in
 * the block of each room that shows them. */
static void test_pictures(void)
{
    static unsigned long pool[4096], ot[3072];
    static const int first[3] = { 2000, 3000, 1000 }, column[3] = { 16, 47, 0 };
    PrimPool prims;
    long frame;
    int k, y, i;

    scenario = "the pictures move";
    make_room(0, 0, 0);
    CHECK(build());
    load_room();

    for (k = 0; k < WATER_ROOMS; k++)
    {
        for (frame = 0; frame < 126; frame++)
        {
            unsigned long *prim;

            memset(&prims, 0, sizeof(prims));
            prims.nextPrim = pool;
            prims.lastPrim = pool + COUNT(pool) - 1;
            PIPE3D_AnimateTerrainTextures(level->terrain->aniList, frame, &prims, (unsigned long **)ot);

            for (prim = pool; prim < prims.nextPrim; prim += 6)
            {
                RECT16 *to = (RECT16 *)&prim[4];
                short *from = (short *)&prim[3];

                for (y = 0; y < to->h; y++)
                {
                    memmove(texel(k, to->x - BLOCK_W, to->y + y), texel(k, from[0] - BLOCK_W, from[1] + y), (size_t)to->w * 2);
                }
            }

            for (i = 0; i < 3; i++)
            {
                int moved = (i < 2) ? frame * 3 : frame / 2;

                for (y = 0; y < PICTURE_LINES; y++)
                {
                    CHECK(*texel(k, column[i], y) == first[i] + (moved + y) % PICTURE_LINES);
                }
            }
        }

        level->terrain->aniList = NULL;
        load_room();
    }
}

static const char leverTrace[] =
    "0 crank 0x800021\n0 lever 0x800022\n0 lever 15 still\n8 lever 7 still\n9 lever 6 still\n10 lever 5 still\n11 lever 4 still\n12 lever 3 still\n"
    "13 lever 1\n15 lever 100\n27 camera 3 to 2\n27 wipe 11 -15\n72 camera back\n72 control 1\n72 wipe 11 15\n";

/* The engine waits one frame after STOPCONTROL.
 * The groups are bits: 2 is the low water, 4 the high water, 24 the fall and its foot */
static const char crankTrace[] =
    "0 control 0\n1 wipe 11 -15\n81 camera 1 to 2\n81 sound 0 on\n81 groups 26\n87 sound 0 pitch -250 508\n87 sound 0 volume -20 508\n89 sound 1 on\n"
    "95 sound 1 pitch -250 500\n95 sound 1 volume -20 500\n111 crank 0x800020\n111 raziel 0x40014\n171 camera 3 to 2\n183 camera 4 to 2\n"
    "433 sound 0 volume -60 55\n433 sound 1 volume -60 55\n475 wipe 10 -18\n493 crank 0x800022\n493 sound 0 off\n493 sound 1 off\n"
    "493 camera back\n493 control 1\n493 groups 4\n493 wipe 10 18\n511 wipe 11 15\n";

/* a change looks after the words of the change before it */
static void test_edits(void)
{
    static const short timer[] = { GAME, ATTR(ATTR_TIMER), ANY, END }, two[] = { TIMER(3), TIMER(4) }, one[] = { TIMER(5) };
    static const short expected[] = { DO, TIMER(3), TIMER(4), TIMER(5), DONE };
    static const Edit edit[] = { { timer, COUNT(timer), NULL, 0, two, COUNT(two) }, { timer, COUNT(timer), NULL, 0, one, COUNT(one) }, { timer, COUNT(timer), NULL, 0, KEEP } };
    short w[COUNT(expected)] = { DO, TIMER(1), TIMER(2), DONE };

    scenario = "changes of a script";
    CHECK(edit_words(w, 13, edit, 2) == COUNT(expected));
    CHECK(memcmp(w, expected, sizeof(expected)) == 0);
    CHECK(edit_words(w, COUNT(expected), &edit[2], 1) == COUNT(expected));
}

static void test_puzzle(void)
{
    scenario = "the first visit";
    make_room(0, 0, 0);
    CHECK(build());
    load_room();
    check_state(1);

    scenario = "a return before the lever";
    leave();
    check_state(1);

    scenario = "the lever";
    INSTANCE_Post(&lever, 0x800020, 0);
    trace[0] = '\0';
    tick = 0;
    run(80);
    check_trace(leverTrace);
    check_state(2);

    scenario = "a save in this state is loaded while the lever leans";
    status[1] = ON | ENABLED;
    leave();
    check_state(2);

    scenario = "the crank";
    INSTANCE_Post(&crank, 0x800020, 0);
    trace[0] = '\0';
    tick = 0;
    run(492);
    CHECK((variable() == 3) && (control == 0) && (level->waterZLevel != HIGH));
    run(40);
    CHECK(control == 1);
    check_trace(crankTrace);
    check_state(3);

    scenario = "a return to the raised water";
    leave();
    check_state(3);
    INSTANCE_Post(&lever, 0x800020, 0);        /* the lever does nothing now */
    run(3);
    check_state(3);
    leave();
    check_state(3);
    status[1] = ON | ENABLED;
    leave();
    check_state(3);
}

/* a room that is not as expected gives 0 */
static void test_refusals(void)
{
    static const struct
    {
        const char *what;
        int event, from, to;
    } fault[] =
    {
        { "event 2 does not lock the crank", 2, ATTR_DISABLE, ATTR_ENABLE },
        { "the lever's scene has no timer", 3, ATTR_TIMER, ATTR_VARIABLE },
        { "the lever's scene has no camera", 3, ATTR_SPLINE0, ATTR_SPLINE1 },
        { "the lever's scene keeps its camera", 3, ATTR_RESTOREMODE, ATTR_DISTANCE },
        { "the lever's scene does not end", 3, ATTR_STARTCONTROL, ATTR_STOPCONTROL },
        { "the scene keeps its camera", 4, ATTR_RESTOREMODE, ATTR_DISTANCE },
        { "the scene shows no solid fall", 4, ATTR_UNHIDE, ATTR_HIDE },
        { "the scene has no bars", 4, ATTR_SCREENWIPE, ATTR_WATERMOVEZ },
        { "event 2 does not set the variable", 2, ATTR_VARIABLE, ATTR_TIMER },
        { "the scene moves no water", 4, ATTR_WATERMOVEZ, ATTR_MOVEZ },
        { "the scene does not hide the old water", 4, ATTR_HIDE, ATTR_UNHIDE },
        { "the scene does not lock the crank", 4, ATTR_DISABLE, ATTR_ENABLE },
        { "no timer after the move", 4, ATTR_TIMER, ATTR_VARIABLE }
    };
    int i;

    for (i = 0; i < COUNT(fault); i++)
    {
        scenario = fault[i].what;
        make_room(fault[i].event, fault[i].from, fault[i].to);
        CHECK(!build());
    }

    scenario = "the crank is somewhere else";
    make_room(0, 0, 0);
    p16(&room, find_intro(&room, "mmcrank", 1) + 0x24, FLOOR);
    CHECK(!build());

    scenario = "the Turelim has settings";
    make_room(0, 0, 0);
    point_at(&room, find_intro(&room, "morlock", 1) + 0x30, append(&room, 4));
    CHECK(!build());

    for (i = 0; i < 4; i++)
    {
        static const char *const name[] = { "mmcrank", "morlock", "lngswch", "campath" };

        scenario = name[i];         /* the room has none with its number */
        make_room(0, 0, 0);
        p32(&room, find_intro(&room, name[i], (i == 3) ? 3 : 1) + 0x10, 9);
        CHECK(!build());
    }

    scenario = "a camera without a path";
    make_room(0, 0, 0);
    cut_pointer(&room, find_intro(&room, "campath", 1) + 0x38);
    CHECK(!build());

    scenario = "no fall";
    make_room(0, 0, 0);
    p16(&room, ptr(&room, T(&room) + T_TREES) + 3 * TREE_SIZE + 0x1A, 9);
    CHECK(!build());

    scenario = "a face of the fall has no picture";
    make_room(0, 0, 0);
    p16(&room, ptr(&room, T(&room) + T_FACES) + 10, 0xFFFF);
    append(&room, 0x12000);     /* the place that it seems to name is in the room */
    CHECK(!build());

    for (i = 0; i < WATER_ROOMS; i++)
    {
        scenario = "a room has a picture at a copy's place";
        make_room(0, 0, 0);
        *texel(i, 480 + 15, 141 + 82) = 1;
        CHECK(!build());
        *texel(i, 480 + 15, 141 + 82) = 0;
        *texel(i, 480 + 15, 141 + 83) = 1;      /* the line after it */
        make_room(0, 0, 0);
        *texel(i, 480 + 15, 141 + 83) = 1;
        CHECK(build());
    }

    scenario = "the room has moving pictures";
    make_room(0, 0, 0);
    point_at(&room, T(&room) + 0x28, append(&room, 4));
    CHECK(build());                             /* an empty list */
    make_room(0, 0, 0);
    point_at(&room, T(&room) + 0x28, append(&room, 4));
    p32(&room, ptr(&room, T(&room) + 0x28), 1);
    CHECK(!build());

    scenario = "nighta5 has another marker";
    make_room(0, 0, 0);
    p32(&donor, L_SOUNDS, 2);
    CHECK(!build());

    scenario = "event 2 has no condition";
    make_room(0, 0, 0);
    cut_pointer(&room, ptr(&room, find_event(&room, 2) + E_CONDITIONS));
    CHECK(!build());

    for (i = 2; i <= 4; i++)
    {
        scenario = "no such event";
        make_room(0, 0, 0);
        p16(&room, find_event(&room, i), 9);
        CHECK(!build());

        scenario = "an event with more actions";
        make_room(0, 0, 0);
        add_action(&room, find_event(&room, i), loaded, COUNT(loaded), lock, COUNT(lock), NULL);
        CHECK(!build());
    }
}

int main(void)
{
    memset(&StreamTracker, 0, sizeof(StreamTracker));
    gameTrackerX.playerInstance = &raziel;
    gameTrackerX.instanceList = &list;
    gameTrackerX.timeMult = 4096;
    SAVE_Init_psx(&gameTrackerX);

    test_places();
    test_look();
    test_edits();
    test_puzzle();
    test_pictures();
    test_refusals();
    drm_free(&room);
    drm_free(&donor);
    free(bank.snf);
    free(bank.smf);
    free(level);
    puts("PASS morlock water");

    return 0;
}

/* --- the game's functions that the modules call --- */

StreamUnit *STREAM_GetStreamUnitWithID(long id)
{
    return (id == level->streamUnitID) ? &StreamTracker.StreamList[0] : NULL;
}

Level *STREAM_GetLevelWithID(long id)
{
    return (id == level->streamUnitID) ? level : NULL;
}

StreamUnit *STREAM_WhichUnitPointerIsIn(void *pointer)
{
    (void)pointer;

    return &StreamTracker.StreamList[0];
}

Intro *INSTANCE_FindIntro(long areaID, long introUniqueID)
{
    int i;

    for (i = 0; (areaID == level->streamUnitID) && (i < level->numIntros); i++)
    {
        if (level->introList[i].UniqueID == introUniqueID)
        {
            return &level->introList[i];
        }
    }

    return NULL;
}

Instance *INSTANCE_Find(long introUniqueID)
{
    return (introUniqueID == 903) ? &crank : (introUniqueID == 912) ? &lever : NULL;
}

unsigned long INSTANCE_Query(Instance *instance, int query)
{
    CHECK(query == queryPhysicalStatus);

    return *status_of(instance);
}

void INSTANCE_Post(Instance *instance, int message, intptr_t data)
{
    int *now;

    if (instance == &raziel)
    {
        if (message == 0x4000E)
        {
            control = (data == 0);
            say("control %d", control);
        }
        else
        {
            say("raziel 0x%x", message);
        }

        return;
    }

    now = status_of(instance);

    if (message == 0x8000008)
    {
        evAnimationInstanceSwitchData *clip = (evAnimationInstanceSwitchData *)data;

        CHECK((instance == &lever) && (clip->frames == 0));     /* its model has no blend */
        pose = clip->anim * 100 + clip->frame;
        say("lever %d%s", pose, (clip->mode == 0) ? " still" : "");
        return;
    }

    say("%s 0x%x", (instance == &lever) ? "lever" : "crank", message);

    switch (message)
    {
    case 0x800020:                              /* SwitchPhysOb */
        if (*now & ENABLED)
        {
            *now = (*now & ON) ? ((*now & ~ON) | TURNING_OFF) : (*now | ON | TURNING_ON);
        }

        break;
    case 0x800021:
        *now |= ENABLED;
        break;
    case 0x800022:
        *now &= ~ENABLED;
        break;
    default:
        CHECK(!"another message");
    }
}

intptr_t SetAnimationInstanceSwitchData(Instance *instance, int anim, int frame, int frames, int mode)
{
    static evAnimationInstanceSwitchData clip;

    clip.instance = instance;
    clip.anim = anim;
    clip.frame = frame;
    clip.frames = frames;
    clip.mode = mode;

    return (intptr_t)&clip;
}

static int path_number(MultiSpline *path)
{
    int i;

    for (i = 0; i < level->numIntros; i++)
    {
        if (level->introList[i].multiSpline == path)
        {
            return level->introList[i].intronum;
        }
    }

    return -1;
}

void CAMERA_SetSmoothValue(Camera *camera, long smooth)
{
    (void)camera;
    CHECK(smooth == 0);
}

void CAMERA_SetMode(Camera *camera, long mode)
{
    CHECK(mode == 5);
    say("camera %d to %d", path_number(camera->Spline00), path_number(camera->Spline01));
}

void CAMERA_RestoreMode(Camera *camera)
{
    (void)camera;
    say("camera back");
}

int SOUND_IsInstanceSoundLoaded(unsigned char *sfxFileData, long soundNumber)
{
    CHECK((sfxFileData[0] == 0xBE) && (soundNumber < sfxFileData[2]));

    return 1;
}

static int sound_number(SoundInstance *sound)
{
    return (int)(sound - level->SFXMarkerList[0].sfxTbl);
}

void SOUND_StartInstanceSound(SoundInstance *soundInstance)
{
    say("sound %d on", sound_number(soundInstance));
}

void SOUND_StopInstanceSound(SoundInstance *soundInstance)
{
    say("sound %d off", sound_number(soundInstance));
}

void SOUND_SetInstanceSoundPitch(SoundInstance *soundInstance, long pitchChangeAmt, long timeInFrames)
{
    say("sound %d pitch %ld %ld", sound_number(soundInstance), pitchChangeAmt, timeInFrames);
}

void SOUND_SetInstanceSoundVolume(SoundInstance *soundInstance, long volumeChangeAmt, long timeInFrames)
{
    say("sound %d volume %ld %ld", sound_number(soundInstance), volumeChangeAmt, timeInFrames);
}

void port_daylight_restore(void)
{
}

char *MEMPACK_Malloc(unsigned long allocSize, unsigned char memType)
{
    static char memory[SAVE_BYTES];

    (void)memType;
    CHECK(allocSize <= sizeof(memory));

    return memory;
}
