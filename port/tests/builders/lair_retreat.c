/* uncut_lair_retreat.c: the way from the Smokestack to Kain's Retreat. The
 * test makes small rooms in the layout of the Lost Levels', with only the
 * doorways, textures and scripts that the builder looks for. The cathedral's
 * rooms have short scenes of the test's own, with each object that the
 * builder replaces. The built rooms
 * go through the game's loader (LOAD_RelocBinaryData). The game's code then
 * crosses the triggers (COLLIDE.c), finds the signals (SIGNAL.c), reads the
 * paths (SPLINE.c) and runs the scripts (EVENT.c). The stubs write what the
 * scripts do into a trace. */
#include "uncut_lair_retreat.h"
#include "uncut_link.h"
#include "uncut_script.h"
#include "Game/CAMERA.h"
#include "Game/COLLIDE.h"
#include "Game/EVENT.h"
#include "Game/EXTRA.h"
#include "Game/INSTANCE.h"
#include "Game/LOAD3D.h"
#include "Game/SCRIPT.h"
#include "Game/SIGNAL.h"
#include "Game/SPLINE.h"
#include "Game/STREAM.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *scenario;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s (%d): %s\n", scenario, __LINE__, #expr); \
        abort(); \
    } \
} while (0)

/* the offsets the builder writes at */
_Static_assert(offsetof(Level, SignalListEnd) == 0xD4 && offsetof(Level, objectNameList) == 0x8C, "Level");
_Static_assert(sizeof(BSPTree) == 0x24 && offsetof(BSPTree, flags) == 0x12 && offsetof(BSPTree, ID) == 0x1A &&
               offsetof(BSPTree, splineID) == 0x1C, "BSPTree");
_Static_assert(sizeof(BSPLeaf) == 0x30 && sizeof(TFace) == FACE_SIZE && sizeof(TVertex) == VERTEX_SIZE &&
               sizeof(StreamUnitPortal) == PORTAL_SIZE, "Terrain");

GameTracker gameTrackerX;
Camera theCamera;
extern STracker StreamTracker;
void EVENT_Init(void);
void EVENT_DoProcess(void);
void EVENT_ProcessEvents(EventPointers *eventPointers, Level *level);
void EVENT_AddStreamToInstanceList(StreamUnit *stream);
long COLLIDE_LineWithSignals(SVector *startPoint, SVector *endPoint, MultiSignal **signalList, long maxSignals, Level *level);

/* --- small rooms --- */

enum { LAIR2, LAIR33, RETREAT6, RETREAT7, RETREAT8, TREAT10, ROOMS, LEVELS = RETREAT7 + 1 };

static const char *const room_path[ROOMS] =
{
    "\\kain2\\area\\lair\\bin\\lair2", "\\kain2\\area\\lair\\bin\\lair33", "\\kain2\\area\\retreat\\bin\\retreat6",
    "\\kain2\\area\\retreat\\bin\\retreat7", "\\kain2\\area\\retreat\\bin\\retreat8", "\\kain2\\area\\treat\\bin\\treat10"
};

typedef struct
{
    unsigned char *file;
    long size;
} File;

enum { CATHY15, CATHY8, CATHEDRAL };

static const char *const disc_path[CATHEDRAL] = { "\\kain2\\area\\cathy\\bin\\cathy15.drm", "\\kain2\\area\\cathy\\bin\\cathy8.drm" };

static Drm rooms[LEVELS], disc[CATHEDRAL];      /* the body and its pointers, as uncut_forges.c saves them */
static unsigned short blocks[ROOMS][BLOCK_H][BLOCK_W];
static File built[ROOMS][2];            /* .drm, .crm */
static int added, missing, cut;         /* a file that is not there, one that ends early */

static void point_at(Drm *d, long at, long target)
{
    p32(d, at, target);
    add_reloc(d, at);
}

/* A textured face, then the faces of the triggers `num` (0: none): two each,
 * 200 wide and 400 high, at x 1000, 3000 and 5000. */
typedef struct
{
    int num[3], linked;
    const unsigned char (*entry)[ENTRY_SIZE];
    int entries;
} Shape;

static void make_room(int room, const Shape *shape)
{
    static const int corner[2][3][2] = { { { 0, 0 }, { 1, 0 }, { 1, 1 } }, { { 0, 0 }, { 1, 1 }, { 0, 1 } } };
    Drm *d = &rooms[room];
    int triggers = (shape->num[0] == 0) ? 0 : (shape->num[2] == 0) ? 2 : 3, faces = shape->entries + triggers * 2, i, k, c;
    long t, vertices, list, normals, trees, signals, units, names;

    memset(d, 0, sizeof(*d));
    append(d, sizeof(Level));
    t = append(d, sizeof(Terrain));
    point_at(d, offsetof(Level, terrain), t);
    p32(d, offsetof(Level, streamUnitID), hash_unit(strrchr(room_path[room], '\\') + 1));
    p32(d, offsetof(Level, vramSize), 0);

    units = append(d, 4 + 3 * PORTAL_SIZE);
    p32(d, units, shape->linked ? triggers : 0);
    point_at(d, t + T_PORTALS, units);
    signals = append(d, 3 * 40);
    point_at(d, t + T_SIGNALS, signals);
    point_at(d, offsetof(Level, SignalListStart), signals);
    vertices = append(d, faces * 3 * VERTEX_SIZE);
    point_at(d, t + T_VERTICES, vertices);
    p32(d, t + T_NUMVERTICES, faces * 3);
    list = append(d, faces * FACE_SIZE);
    point_at(d, t + T_FACES, list);
    p32(d, t + T_NUMFACES, faces);
    normals = append(d, 3 * 6);
    p16(d, normals + 2, 4096);
    p16(d, normals + 2 * 6 + 4, 4096);      /* the last one points up */
    point_at(d, t + offsetof(Terrain, normalList), normals);
    p32(d, t + offsetof(Terrain, numNormals), 3);
    point_at(d, t + T_MORPHCOLOR, append(d, faces * 3 * 2));
    point_at(d, t + T_MORPHNORMALS, append(d, faces * 2));

    point_at(d, t + T_TEXSTART, append(d, shape->entries * ENTRY_SIZE));
    point_at(d, t + T_TEXEND, g32(d, t + T_TEXSTART) + shape->entries * ENTRY_SIZE);
    for (i = 0; i < shape->entries; i++)
    {
        memcpy(d->body + g32(d, t + T_TEXSTART) + i * ENTRY_SIZE, shape->entry[i], ENTRY_SIZE);
        p16(d, list + i * FACE_SIZE + 10, i * ENTRY_SIZE);
    }

    for (i = 0; i < triggers; i++)
    {
        long signal = signals + i * (shape->linked ? 40 : 12);
        long end = signal + (shape->linked ? 36 : 8);

        p16(d, signal + 4, shape->num[i]);
        p32(d, end, SIGNAL_END);
        if (shape->linked)
        {
            long portal = units + 4 + i * PORTAL_SIZE;

            set_name16(d, portal, "lair33,52");
            p32(d, portal + 0x10, shape->num[i]);
            p32(d, portal + 0x14, hash_unit("retreat6"));
            p32(d, signal, 1);
            p32(d, signal + 8, SIGNAL_STREAM);
            set_name16(d, signal + 20, "lair33,52");
        }
        point_at(d, offsetof(Level, SignalListEnd), end + 4);
        for (k = 0; k < 2; k++)
        {
            long f = list + (shape->entries + i * 2 + k) * FACE_SIZE;

            for (c = 0; c < 3; c++)
            {
                int v = (shape->entries + i * 2 + k) * 3 + c;

                p16(d, f + c * 2, v);
                p16(d, vertices + v * VERTEX_SIZE, 1000 + i * 2000);
                p16(d, vertices + v * VERTEX_SIZE + 2, corner[k][c][0] * 200);
                p16(d, vertices + v * VERTEX_SIZE + 4, 2784 + corner[k][c][1] * 400);
            }
            d->body[f + 6] = 0x44;
            p16(d, f + 8, (shape->num[i] == 52) ? 2 : 1);    /* the bottom faces up */
            p16(d, f + 10, (int)(signal - signals));
        }
    }

    /* the drawn faces' tree, and the signals' (ID -1): one leaf each */
    trees = append(d, 2 * sizeof(BSPTree));
    point_at(d, t + T_TREES, trees);
    p32(d, t + T_NUMTREES, 2);
    for (i = 0; i < 2; i++)
    {
        long leaf = append(d, sizeof(BSPLeaf));

        point_at(d, leaf + 8, list + ((i == 0) ? 0 : shape->entries * FACE_SIZE));
        p16(d, leaf + 0xC, (i == 0) ? shape->entries : triggers * 2);
        p16(d, leaf + 0xE, 2);
        for (k = 0; k < 3; k++)
        {
            point_at(d, trees + i * sizeof(BSPTree) + k * 4, leaf + ((k == 2) ? sizeof(BSPLeaf) : 0));
        }
        p16(d, trees + i * sizeof(BSPTree) + 0x1A, -i);
    }
    names = append(d, 20);
    d->body[names] = 255;
    point_at(d, offsetof(Level, objectNameList), names);
}

/* 64 x 63 texels at (u, 0 or 63) of a page (64 words) with a colour table,
 * and the blend mode 2 */
#define ENTRY(page, mode, u, v, cx, cy) \
    { u, v, ((cx) + 512) / 16 | ((cy) << 6 & 255), (cy) >> 2, (u) + 62, v, (page) + 8 | 0x40 | ((mode) << 7 & 255), (mode) >> 1, (u) + 62, (v) + 62, 0, 0 }

/* The shaft's image. The Retreat's: one that both rooms have, one with 256
 * colours and one with none. */
static const unsigned char shaft_entry[1][ENTRY_SIZE] = { ENTRY(0, 0, 0, 63, 16, 254) };
static const unsigned char retreat6_entry[2][ENTRY_SIZE] = { ENTRY(4, 0, 0, 0, 192, 255), ENTRY(1, 1, 0, 0, 0, 253) };
static const unsigned char retreat7_entry[2][ENTRY_SIZE] = { ENTRY(4, 0, 0, 0, 192, 255), ENTRY(7, 2, 0, 0, -512, 0) };

typedef struct
{
    int type;                   /* EVENT_ID_* */
    const char *name;           /* an instance: its intro, new in the room. NULL for an intro of lair33 */
    int num;
    long id;
} Thing;

typedef struct
{
    const short *w;
    int n;
} Words;

/* an event of `actions` actions, each with a condition or none, and its objects in the room's intro list */
static void make_event(Drm *d, int number, const Thing *thing, int things, const Words (*script)[2], int actions)
{
    long unit = g32(d, offsetof(Level, streamUnitID)), t = g32(d, 0), list = append(d, 8), ev = append(d, sizeof(Event));
    long objects = append(d, things * 4), field[2] = { append(d, actions * 4), append(d, actions * 4) };
    long intros = append(d, things * INTRO_SIZE), it = intros;
    int i, k, m;

    p32(d, list, 1);
    point_at(d, list + 4, ev);
    point_at(d, offsetof(Level, PuzzleInstances), list);
    p16(d, ev, number);
    p16(d, ev + 2, things);
    d->body[ev + 4] = actions;
    point_at(d, ev + offsetof(Event, instanceList), objects);
    point_at(d, ev + offsetof(Event, conditionalList), field[0]);
    point_at(d, ev + offsetof(Event, actionList), field[1]);
    for (i = 0; i < things; i++)
    {
        long ob = append(d, sizeof(EventInstanceObject));
        int instance = (thing[i].type == EVENT_ID_INSTANCE);

        p16(d, ob, thing[i].type);
        p16(d, ob + 2, instance ? 0 : thing[i].num);
        p32(d, ob + 4, (instance && (thing[i].name == NULL)) ? hash_unit("lair33") : unit);
        p32(d, ob + 8, thing[i].id);
        point_at(d, objects + i * 4, ob);
        if (instance && (thing[i].name != NULL))
        {
            strcpy((char *)d->body + it, thing[i].name);
            p32(d, it + offsetof(Intro, intronum), thing[i].num);
            p32(d, it + offsetof(Intro, UniqueID), thing[i].id);
            if (strcmp(thing[i].name, "campath") == 0)
            {
                point_at(d, it + offsetof(Intro, multiSpline), append(d, sizeof(MultiSpline)));
            }
            it += INTRO_SIZE;
        }
    }
    for (i = 0; i < actions * 2; i++)
    {
        const Words *words = &script[i / 2][i % 2];
        long code = append(d, 8);

        if (words->w != NULL)
        {
            p16(d, code, words->n);
            point_at(d, code + 4, append(d, words->n * 2));
            for (m = 0; m < words->n; m++)
            {
                p16(d, g32(d, code + 4) + m * 2, words->w[m]);
            }
            point_at(d, field[i % 2] + i / 2 * 4, code);
        }
    }
    k = (int)((it - intros) / INTRO_SIZE);
    p32(d, offsetof(Level, numIntros), k);
    point_at(d, offsetof(Level, introList), intros);
    p32(d, t + offsetof(Terrain, numIntros), k);
    point_at(d, t + offsetof(Terrain, introList), intros);
}

#define SCRIPT(w)       { w, COUNT(w) }
#define MOVE_TO(o)      PLAYER, ATTR(ATTR_SETPOSITION), OBJ(o), ATTR(ATTR_POSITION), SET
#define FLOOR(o, off)   OBJ(o), ATTR(ATTR_NOCOLLIDE), NUM(off), SET
#define PATH(o, a, n)   OBJ(o), ATTR(ATTR_SPLINE), ATTR(a), NUM(n), SET
#define FILM(c, t)      CAMERA_TARGET(t), CAMERA_PATH(c), CAMERA_START
#define CONTROL(a)      PLAYER, ATTR(a), END

static void make_fan(void)
{
    static const Thing thing[] =
    {
        { EVENT_ID_EVENT, NULL, 7 }, { EVENT_ID_INSTANCE, "blade", 1, 433 }, { EVENT_ID_INSTANCE, NULL, 0, 436 },
        { EVENT_ID_INSTANCE, "campath", 7, 455 }, { EVENT_ID_INSTANCE, "campath", 8, 454 }
    };
    /* a condition with no action, then the fan's start with one that is never true */
    static const short ready[] = { IF, VARIABLE(0, 1), NUM(1), AND, ENDIF };
    static const short never[] = { IF, VARIABLE(0, 2), NUM(1), AND, ENDIF };
    static const short start[] = { DO, OBJ(1), ATTR(ATTR_UNHIDE), NUM(1), SET, OBJ(2), ATTR(ATTR_UNHIDE), NUM(1), SET, DONE };
    static const Words script[][2] = { { SCRIPT(ready) }, { SCRIPT(never), SCRIPT(start) } };

    make_event(&rooms[LAIR2], 7, thing, COUNT(thing), script, COUNT(script));
}

static void make_cathedral(void)
{
    enum { SELF, UP, DOWN, F1, F2, F3, S1, S2, S3, C7, C6, C200, C201, M2, M4, M5, M6, M7 };
    static const Thing shaft[] =
    {
        { EVENT_ID_EVENT, NULL, 1 }, { EVENT_ID_SIGNAL, NULL, 400 }, { EVENT_ID_SIGNAL, NULL, 500 },
        { EVENT_ID_TGROUP, NULL, 1 }, { EVENT_ID_TGROUP, NULL, 2 }, { EVENT_ID_TGROUP, NULL, 3 },
        { EVENT_ID_INSTANCE, "spldus", 1, 31 }, { EVENT_ID_INSTANCE, "spldum", 2, 32 }, { EVENT_ID_INSTANCE, "spldus", 2, 33 },
        { EVENT_ID_INSTANCE, "campath", 7, 34 }, { EVENT_ID_INSTANCE, "campath", 6, 35 }, { EVENT_ID_INSTANCE, "campath", 200, 36 },
        { EVENT_ID_INSTANCE, "campath", 201, 37 }, { EVENT_ID_INSTANCE, "marker", 2, 38 }, { EVENT_ID_INSTANCE, "marker", 4, 39 },
        { EVENT_ID_INSTANCE, "marker", 5, 40 }, { EVENT_ID_INSTANCE, "marker", 6, 41 }, { EVENT_ID_INSTANCE, "marker", 7, 42 }
    };
    static const short up_if[] = { IF, OBJ(UP), ATTR(ATTR_CROSSED), NUM(1), AND, VARIABLE(SELF, 4), NUM(0), AND, ENDIF };
    static const short up_do[] =
    {
        DO, FLOOR(F1, 0), MOVE_TO(M2), PATH(S1, ATTR_PLAYTO, 77), TIMER(15), FLOOR(F2, 0), FILM(C200, C201), MOVE_TO(M4),
        PATH(S2, ATTR_PLAYTO, 44), TIMER(3), FLOOR(F2, 1), FLOOR(F1, 1), MOVE_TO(M5), TIMER(9), PATH(S1, ATTR_FRAME, 1), VARIABLE(SELF, 4), NUM(1), SET, DONE
    };
    static const short down_if[] = { IF, OBJ(DOWN), ATTR(ATTR_CROSSED), NUM(1), AND, ENDIF };
    static const short down_do[] = { DO, FLOOR(F3, 0), MOVE_TO(M6), PATH(S3, ATTR_FRAME, 5), TIMER(4), FILM(C7, C6), MOVE_TO(M7), DONE };
    static const Words rides[6][2] = { [1] = { SCRIPT(down_if), SCRIPT(down_do) }, [5] = { SCRIPT(up_if), SCRIPT(up_do) } };
    static const Thing hall[] =
    {
        { EVENT_ID_EVENT, NULL, 1 }, { EVENT_ID_INSTANCE, "ventsc", 1, 23 }, { EVENT_ID_INSTANCE, "campath", 2, 22 },
        { EVENT_ID_INSTANCE, "dust", 1, 24 }, { EVENT_ID_INSTANCE, "campath", 1, 21 }
    };
    static const short vents[] =
    {
        DO, CONTROL(ATTR_STOPCONTROL), FILM(4, 2), VARIABLE(0, 3), NUM(1), SET, PATH(1, ATTR_PLAYTO, 9), TIMER(8),
        OBJ(3), ATTR(ATTR_UNHIDE), NUM(1), SET, TIMER(7), CONTROL(ATTR_STARTCONTROL), DONE
    };
    static const Words opening[4][2] = { [3] = { { NULL, 0 }, SCRIPT(vents) } };
    int i;

    for (i = 0; i < CATHEDRAL; i++)
    {
        drm_free(&disc[i]);
        memset(&disc[i], 0, sizeof(disc[i]));
        append(&disc[i], sizeof(Level));
        point_at(&disc[i], offsetof(Level, terrain), append(&disc[i], sizeof(Terrain)));
        p32(&disc[i], offsetof(Level, streamUnitID), 100 + i);
    }
    make_event(&disc[CATHY15], 1, shaft, COUNT(shaft), rides, COUNT(rides));
    make_event(&disc[CATHY8], 1, hall, COUNT(hall), opening, COUNT(opening));
}

/* The blocks: noise that differs in each room, then the images. Neighbouring
 * colours of a table are alike, as in a real picture. */
static void make_blocks(void)
{
    int room, x, y;

    srand(7);
    for (room = 0; room < ROOMS; room++)
    {
        for (y = 0; y < BLOCK_H; y++)
        {
            for (x = 0; x < BLOCK_W; x++)
            {
                blocks[room][y][x] = (unsigned short)rand();
            }
        }
    }
    for (x = 0; x < 16; x++)
    {
        blocks[LAIR33][254][16 + x] = (unsigned short)(x * 2 | (x << 5));
        blocks[RETREAT6][255][192 + x] = blocks[RETREAT7][255][192 + x] = (unsigned short)((x == 0) ? 0 : 0x8000 | (31 - x));
    }
    for (x = 0; x < 256; x++)
    {
        blocks[RETREAT6][253][x] = (unsigned short)(0x8000 | (x >> 4) | ((x >> 4) + (x >> 6)) << 5);
    }
    for (y = 0; y < 63; y++)
    {
        memcpy(&blocks[RETREAT7][y][256], &blocks[RETREAT6][y][256], 16 * 2);
        for (x = 0; x < 64; x++)
        {
            blocks[RETREAT7][y][448 + x] = (unsigned short)((x >> 3) | (y >> 3) << 10);
        }
    }
}

static void make_rooms(void)
{
    static const Shape shape[LEVELS] =
    {
        { { 0 }, 0, shaft_entry, 1 }, { { 74, 76, 52 }, 1, shaft_entry, 1 },
        { { 75, 77 }, 0, retreat6_entry, 2 }, { { 0 }, 0, retreat7_entry, 2 }
    };
    int room;

    missing = cut = -1;
    for (room = 0; room < LEVELS; room++)
    {
        drm_free(&rooms[room]);
        make_room(room, &shape[room]);
    }
    make_fan();
    make_cathedral();
    make_blocks();
}

/* --- the builder --- */

static int room_of(const char *path, int *image)
{
    int room = 0;

    while ((room < ROOMS) && (strncmp(path, room_path[room], strlen(room_path[room])) != 0 || path[strlen(room_path[room])] != '.'))
    {
        room++;
    }
    CHECK(room < ROOMS);
    *image = (strcmp(path + strlen(room_path[room]), ".crm") == 0);
    CHECK(*image || (strcmp(path + strlen(room_path[room]), ".drm") == 0));
    return room;
}

static unsigned char *read_file(void *ctx, const char *path, long *size)
{
    int image, room, i;
    unsigned char *file;

    CHECK(ctx == built);
    for (i = 0; i < CATHEDRAL; i++)
    {
        if (strcmp(path, disc_path[i]) == 0)
        {
            return (missing == ROOMS * 2 + i) ? NULL : drm_save(&disc[i], size);
        }
    }
    room = room_of(path, &image);
    if (missing == room * 2 + image)
    {
        return NULL;
    }
    if (!image)
    {
        return drm_save(&rooms[room], size);
    }
    *size = (cut == room) ? CRM_SIZE - 4 : CRM_SIZE;
    file = calloc(1, CRM_SIZE);
    memcpy(file + CRM_HEADER, blocks[room], sizeof(blocks[room]));
    return file;
}

static void add_file(void *ctx, const char *path, const unsigned char *data, long size)
{
    int image, room = room_of(path, &image);

    CHECK(ctx == built);
    free(built[room][image].file);
    built[room][image].file = malloc((size_t)size);
    memcpy(built[room][image].file, data, (size_t)size);
    built[room][image].size = size;
    added++;
}

static int build(char *report, size_t size)
{
    added = 0;
    return uncut_lair_retreat(read_file, add_file, built, report, size);
}

/* --- the game around the rooms --- */

static Level *levels[LEVELS];
static Instance raziel, props[4];
static Object prop_object;
static InstanceList instance_list;
static SplineDef spline_def;
static G2AnimKeylist *no_keylist;
static int place[3], waited;
static char trace[4096];

/* one line of the trace, after the ticks that passed since the last one */
static void note(const char *format, ...)
{
    size_t used = strlen(trace);
    va_list args;

    if (waited > 0)
    {
        used += (size_t)snprintf(trace + used, sizeof(trace) - used, "wait %d\n", waited);
        waited = 0;
    }
    va_start(args, format);
    used += (size_t)vsnprintf(trace + used, sizeof(trace) - used, format, args);
    va_end(args);
    CHECK(used + 2 < sizeof(trace));
    strcat(trace, "\n");
}

static const char *name_of(Instance *instance)
{
    static char name[32];

    snprintf(name, sizeof(name), "%s#%ld", instance->intro->name, instance->intro->intronum);
    return (instance == &raziel) ? "raziel" : name;
}

/* the floors that carry him: 1 solid, 0 not */
static const char *floors(void)
{
    static char solid[4];
    int i, k;

    for (i = 0; i < 3; i++)
    {
        for (k = 0; k < levels[LAIR33]->terrain->numBSPTrees; k++)
        {
            BSPTree *tree = &levels[LAIR33]->terrain->BSPTreeArray[k];

            if (tree->ID == i + 1)
            {
                solid[i] = (tree->flags & 2) ? '0' : '1';
            }
        }
    }
    return solid;
}

static Intro *room_intro(int room, long id)
{
    int i;

    for (i = 0; i < levels[room]->numIntros; i++)
    {
        if (levels[room]->introList[i].UniqueID == id)
        {
            return &levels[room]->introList[i];
        }
    }
    return NULL;
}

/* the built rooms, loaded as the game loads a level, and an instance for
 * lair2's blade and each of the three splines */
static void start_game(const char *name)
{
    static const struct { int room; long id; } prop[4] = { { LAIR2, 433 }, { LAIR33, 6513 }, { LAIR33, 6514 }, { LAIR33, 6519 } };
    int room, i;

    scenario = name;
    make_rooms();
    CHECK(build(NULL, 0) == 1);
    memset(&StreamTracker, 0, sizeof(StreamTracker));
    memset(&gameTrackerX, 0, sizeof(gameTrackerX));
    memset(&theCamera, 0, sizeof(theCamera));
    memset(props, 0, sizeof(props));
    trace[0] = 0;
    waited = 0;
    prop_object.animList = &no_keylist;     /* an object with animations */
    raziel.object = &prop_object;
    gameTrackerX.playerInstance = &raziel;
    gameTrackerX.instanceList = &instance_list;
    gameTrackerX.timeMult = 4096;
    EVENT_Init();
    for (room = 0; room < LEVELS; room++)
    {
        intptr_t *data;

        free(levels[room]);
        data = malloc((size_t)built[room][0].size);
        memcpy(data, built[room][0].file, (size_t)built[room][0].size);
        LOAD_RelocBinaryData(data, built[room][0].size);
        levels[room] = (Level *)data;
        StreamTracker.StreamList[room].used = 2;
        StreamTracker.StreamList[room].StreamUnitID = levels[room]->streamUnitID;
        StreamTracker.StreamList[room].level = levels[room];
        for (i = 0; i < levels[room]->numIntros; i++)
        {
            levels[room]->introList[i].flags |= 0x4000;     /* an intro with no object (LoadLevelObjects) */
        }
    }
    for (i = 0; i < COUNT(props); i++)
    {
        props[i].intro = room_intro(prop[i].room, prop[i].id);
        CHECK(props[i].intro != NULL);
        props[i].intro->flags &= ~0x4000;
        props[i].introUniqueID = prop[i].id;
        props[i].object = &prop_object;
        props[i].currentStreamUnitID = levels[prop[i].room]->streamUnitID;
        props[i].next = (i + 1 < COUNT(props)) ? &props[i + 1] : NULL;
    }
    instance_list.first = props;
    for (room = 0; room < LEVELS; room++)
    {
        if (levels[room]->PuzzleInstances != NULL)
        {
            EVENT_AddStreamToInstanceList(&StreamTracker.StreamList[room]);
        }
    }
}

static void run(int ticks)
{
    int i;

    for (; ticks > 0; ticks--)
    {
        EVENT_ProcessEvents(levels[LAIR2]->PuzzleInstances, levels[LAIR2]);
        EVENT_ProcessEvents(levels[LAIR33]->PuzzleInstances, levels[LAIR33]);
        EVENT_DoProcess();
        for (i = 0; i < COUNT(props); i++)
        {
            if (props[i].targetFrame != 0)
            {
                note("%s to frame %d", name_of(&props[i]), props[i].targetFrame);
                props[i].targetFrame = 0;
            }
        }
        if (gameTrackerX.wipeTime != 0)
        {
            note("wipe %d %d", gameTrackerX.wipeType, gameTrackerX.wipeTime);
            gameTrackerX.wipeTime = 0;
        }
        waited++;
    }
}

static void expect(const char *expected)
{
    if (strcmp(trace, expected) != 0)
    {
        fprintf(stderr, "%s: the trace is\n%s", scenario, trace);
    }
    CHECK(strcmp(trace, expected) == 0);
    trace[0] = 0;
    waited = 0;
}

/* --- the link --- */

static MultiSignal *crossed(int room, int x, int y, int from, int to)
{
    SVector start = { (short)x, (short)y, (short)from, 0 }, end = { (short)x, (short)y, (short)to, 0 };
    MultiSignal *list[8];
    long count = COLLIDE_LineWithSignals(&start, &end, list, COUNT(list), levels[room]);

    CHECK(count <= 1);
    return (count == 1) ? list[0] : NULL;
}

/* portal `index` and both faces of its trigger, after the `drawn` faces */
static void check_portal(int room, int drawn, int index, int num, const char *to)
{
    Terrain *terrain = levels[room]->terrain;
    StreamUnitPortal *portal = &((StreamUnitPortal *)((long *)terrain->StreamUnits + 1))[index];
    int i;

    CHECK((portal->MSignalID == num) && (strcmp(portal->tolevelname, to) == 0));
    for (i = 0; i < 2; i++)
    {
        MultiSignal *signal = (MultiSignal *)((char *)terrain->signals + terrain->faceList[drawn + index * 2 + i].textoff);

        CHECK((signal->signalNum == num) && (signal->numSignals == 1) && (signal->signalList[0].id == SIGNAL_STREAM));
        CHECK(strcmp(signal->signalList[0].data.StreamLevel.toname, to) == 0);
    }
}

static void check_link(void)
{
    StreamUnitPortal *portal;

    start_game("the link");
    check_portal(LAIR33, 1, 0, 74, "retreat6,75");
    check_portal(LAIR33, 1, 1, 76, "retreat6,77");
    check_portal(RETREAT6, 2, 0, 75, "lair33,74");
    check_portal(RETREAT6, 2, 1, 77, "lair33,76");
    CHECK(*(long *)levels[RETREAT6]->terrain->StreamUnits == 2);
    portal = (StreamUnitPortal *)((long *)levels[RETREAT6]->terrain->StreamUnits + 1);
    CHECK((portal->streamID == levels[LAIR33]->streamUnitID) && (portal[1].streamID == portal->streamID));
    CHECK((portal[1].minx == 3000) && (portal[1].maxy == 200) && (portal[1].minz == 2784) && (portal[1].maxz == 3184));
    CHECK((portal[1].t1[2].x == 3000) && (portal[1].t1[2].z == 3184) && (portal[1].t2[2].y == 0) && (portal[1].t2[2].z == 3184));
}

/* each trigger works from one side, all over the shaft */
static void check_triggers(void)
{
    int i;

    start_game("the triggers");
    for (i = -1; i <= 1; i++)
    {
        MultiSignal *up = crossed(LAIR33, i * 3500 + 40, i * 3600, -11600, -11200), *down = crossed(LAIR33, i * 3500 + 40, i * 3600, 900, 500);

        CHECK((up != NULL) && (up == SIGNAL_FindSignal(levels[LAIR33], 400)));
        CHECK((down != NULL) && (down == SIGNAL_FindSignal(levels[LAIR33], 500)));
        CHECK(crossed(LAIR33, i * 3500 + 40, i * 3600, -11200, -11600) == NULL);
        CHECK(crossed(LAIR33, i * 3500 + 40, i * 3600, 500, 900) == NULL);
    }
}

/* --- the scenes --- */

static void check_path(long id, int frame, int x, int y, int z)
{
    Spline *path = room_intro(LAIR33, id)->multiSpline->positional;
    SVector point;

    CHECK((SplineSetDef2FrameNumber(path, &spline_def, (short)frame) == 0) && (SplineGetData(path, &spline_def, &point) != 0));
    CHECK((abs(point.x - x) <= 1) && (abs(point.y - y) <= 1) && (abs(point.z - z) <= 1));
}

static void check_paths(void)
{
    BSPTree *tree;
    int i, found = 0;

    start_game("the paths and floors");
    /* the rise is slow at its ends: a fifth of the frames is a tenth of the way */
    check_path(6514, 0, 2642, -418, 1065);
    check_path(6514, 10, 2642, -418, 1065 + 2484 * 104 / 1000);
    check_path(6514, 25, 2642, -418, 1065 + 1242);
    check_path(6513, 0, 0, 37, -11021);
    check_path(6519, 0, 0, 382, -1338);
    for (i = 0; i < levels[LAIR33]->terrain->numBSPTrees; i++)
    {
        static const struct { long spline; int x, z; } floor[3] = { { 6513, 0, -11154 }, { 6514, 2642, 1019 }, { 6519, 0, -1032 } };

        tree = &levels[LAIR33]->terrain->BSPTreeArray[i];
        if (tree->ID > 0)
        {
            BSPLeaf *leaf = (BSPLeaf *)tree->bspRoot;
            TVertex *v = &levels[LAIR33]->terrain->vertexList[leaf->faceList->face.v0];

            CHECK((tree->flags == 3) && (tree->splineID == floor[tree->ID - 1].spline) && (leaf->numFaces == 2));
            CHECK((leaf->faceList->textoff == 0xFFFF) && (leaf->sphere.position.x == floor[tree->ID - 1].x));
            CHECK((v->vertex.z == floor[tree->ID - 1].z) && (leaf->box.minZ == v->vertex.z) && (leaf->box.minX < v->vertex.x + 1));
            found++;
        }
    }
    CHECK(found == 3);
    CHECK((room_intro(LAIR33, 6522)->rotation.z == 713) && (room_intro(RETREAT6, 6526)->position.z == 3873));
    CHECK(strcmp(levels[LAIR33]->objectNameList, "spldum") == 0);
}

static void cross(int signal, int ticks)
{
    SIGNAL_FindSignal(levels[LAIR33], signal)->flags |= 1;
    run(1);
    SIGNAL_FindSignal(levels[LAIR33], signal)->flags &= ~1;
    run(ticks - 1);
}

/* the cathedral's scene with this room's objects, the ledge's fog and the way through the doorway */
static void check_ride(void)
{
    start_game("the ride up");
    cross(400, 100);
    expect("position 0 0 -11220 floors 100\n"
           "spldum#1 to frame 77\n"
           "wait 14\n"
           "camera campath#200 campath#201 smooth 0\n"
           "position 2642 -418 1044 floors 110\n"
           "spldum#2 to frame 44\n"
           "wait 3\n"
           "position 4195 -983 3873 floors 000\n"
           "wait 22\n"
           "walk 4607 -1084 3873\n"
           "wait 6\n"
           "position 4428 -1040 3873 floors 000\n"
           "wait 2\n"
           "spldum#1 at frame 1\n");
    CHECK(raziel.currentStreamUnitID == levels[RETREAT6]->streamUnitID);
    CHECK((levels[RETREAT6]->fogFar == 11000) && (levels[RETREAT6]->fogNear == 8671));
    cross(400, 5);
    expect("");             /* its condition: variable 4 */
}

static void check_fall(void)
{
    start_game("the way down");
    cross(500, 20);
    expect("position 0 0 -775 floors 001\n"
           "spldum#3 at frame 5\n"
           "wait 3\n"
           "camera campath#7 campath#6 smooth 0\n"
           "position 0 0 -11894 floors 001\n");
}

static void check_fan(void)
{
    Event *fan;

    start_game("the fan");
    fan = levels[LAIR2]->PuzzleInstances->eventInstances[0];
    props[0].flags = 0x800;
    run(5);
    CHECK((props[0].flags & 0x800) && (gameTrackerX.gameFlags == 0));      /* off until lair9's puzzle */
    trace[0] = 0;
    waited = 0;
    fan->eventVariables[1] = 1;
    run(200);
    expect("control off\n"
           "camera campath#7 campath#8 smooth 0\n"
           "wait 150\n"
           "control on\n");
    CHECK(!(props[0].flags & 0x800) && (fan->eventVariables[3] == 1));

    /* a return: event 4 hides the blade as the room loads, and the scene is over */
    props[0].flags = 0x800;
    run(2);
    expect("");
    CHECK(!(props[0].flags & 0x800));
}

/* --- textures --- */

/* the colour that an entry shows at (u, v) of its image, with a room's block */
static int colour_at(const unsigned char *e, const unsigned short *block, int u, int v)
{
    int page = e[6] | (e[7] << 8), clut = e[2] | (e[3] << 8), mode = (page >> 7) & 3, per = 4 >> mode;
    int x = e[0] + u, word = block[(e[1] + v) * BLOCK_W + (page & 15) * 64 - BLOCK_W + x / per];

    if (mode == 2)
    {
        return word;
    }
    word = (word >> ((x % per) * (4 << mode))) & ((1 << (4 << mode)) - 1);
    return block[(clut >> 6) * BLOCK_W + (clut & 63) * 16 - BLOCK_W + word];
}

/* image `index` of `room` looks as before with the block of each room of `from` */
static void check_image(int room, int index, const unsigned char *before, unsigned int from, int exact)
{
    const unsigned char *after = (const unsigned char *)levels[room]->terrain->StartTextureList + index * ENTRY_SIZE;
    int there, u, v, k;

    CHECK((after[6] & 0x60) == (before[6] & 0x60));
    for (there = 0; there < ROOMS; there++)
    {
        const unsigned short *block = (const unsigned short *)(built[there][1].file + CRM_HEADER);
        long wrong = 0;

        if (!(from & (1u << there)))
        {
            continue;
        }
        for (v = 0; v < 63; v++)
        {
            for (u = 0; u < 63; u++)
            {
                int old = colour_at(before, blocks[room][0], u, v), new = colour_at(after, block, u, v);

                CHECK(((old == 0) == (new == 0)) && ((old & 0x8000) == (new & 0x8000)));
                for (k = 0; k < 15; k += 5)
                {
                    wrong += abs(((old >> k) & 31) - ((new >> k) & 31));
                }
            }
        }
        CHECK(exact ? (wrong == 0) : (wrong < 63 * 63 * 3 / 2));    /* under half a step for each channel */
    }
}

static void check_textures(void)
{
    start_game("the textures and the music");
    CHECK(added == 9);
    CHECK((memcmp(levels[LAIR33]->dynamicMusicName, "ml", 3) == 0) && (memcmp(levels[RETREAT7]->dynamicMusicName, "kn", 3) == 0));
    check_image(LAIR33, 0, shaft_entry[0], 1 << LAIR33 | 1 << RETREAT6, 1);
    check_image(RETREAT6, 0, retreat6_entry[0], 1 << LAIR33 | 1 << RETREAT6 | 1 << RETREAT7, 1);
    check_image(RETREAT6, 1, retreat6_entry[1], 1 << LAIR33 | 1 << RETREAT6 | 1 << RETREAT7, 0);
    check_image(RETREAT7, 0, retreat7_entry[0], 1 << RETREAT6 | 1 << RETREAT7 | 1 << RETREAT8, 1);
    check_image(RETREAT7, 1, retreat7_entry[1], 1 << RETREAT6 | 1 << RETREAT7 | 1 << RETREAT8 | 1 << TREAT10, 0);
}

/* --- refusals: no file, and the reason --- */

static void check_refusal(const char *name, void (*spoil)(void), const char *why)
{
    char report[128];

    scenario = name;
    make_rooms();
    spoil();
    CHECK((build(report, sizeof(report)) == 0) && (added == 0));
    CHECK(strcmp(report, why) == 0);
}

static void no_level(void) { missing = RETREAT7 * 2; }
static void no_textures(void) { missing = TREAT10 * 2 + 1; }
static void short_textures(void) { cut = RETREAT8; }
static void other_doorway(void) { p16(&rooms[LAIR33], g32(&rooms[LAIR33], g32(&rooms[LAIR33], 0) + T_SIGNALS) + 40 + 4, 78); }
static void other_trigger(void) { p16(&rooms[RETREAT6], g32(&rooms[RETREAT6], g32(&rooms[RETREAT6], 0) + T_SIGNALS) + 12 + 4, 78); }
static void other_image(void) { rooms[RETREAT7].body[g32(&rooms[RETREAT7], g32(&rooms[RETREAT7], 0) + T_TEXSTART) + 2] ^= 1; }
static void other_depth(void) { rooms[RETREAT7].body[g32(&rooms[RETREAT7], g32(&rooms[RETREAT7], 0) + T_TEXSTART) + 6] ^= 0x80; }
static void own_event(void) { point_at(&rooms[LAIR33], offsetof(Level, PuzzleInstances), append(&rooms[LAIR33], 4)); }
static void own_group(void) { p16(&rooms[LAIR33], g32(&rooms[LAIR33], g32(&rooms[LAIR33], 0) + T_TREES) + 0x1A, 2); }
static void no_cathedral(void) { missing = ROOMS * 2 + CATHY8; }
static void other_ride(void) { strcpy((char *)disc[CATHY15].body + g32(&disc[CATHY15], offsetof(Level, introList)), "spldud"); }
static void other_opening(void) { strcpy((char *)disc[CATHY8].body + g32(&disc[CATHY8], offsetof(Level, introList)) + INTRO_SIZE, "camera"); }
static void other_unit(void)
{
    long ev = g32(&disc[CATHY8], g32(&disc[CATHY8], offsetof(Level, PuzzleInstances)) + 4);

    p32(&disc[CATHY8], g32(&disc[CATHY8], g32(&disc[CATHY8], ev + offsetof(Event, instanceList))) + 4, 7);
}
static void fewer_actions(void) { disc[CATHY8].body[g32(&disc[CATHY8], g32(&disc[CATHY8], offsetof(Level, PuzzleInstances)) + 4) + 4] = 3; }
static void other_fan(void) { p16(&rooms[LAIR2], g32(&rooms[LAIR2], g32(&rooms[LAIR2], offsetof(Level, PuzzleInstances)) + 4), 8); }

int main(void)
{
    char report[128];

    scenario = "the report";
    make_rooms();
    CHECK((build(report, sizeof(report)) == 1) && (strcmp(report, "two doorways, the ride up and the way down, lair2's fan") == 0));
    check_link();
    check_triggers();
    check_paths();
    check_ride();
    check_fall();
    check_fan();
    check_textures();
    check_refusal("no retreat7", no_level, "a room's file is missing or not as expected");
    check_refusal("no textures of treat10", no_textures, "a room's file is missing or not as expected");
    check_refusal("textures of retreat8 that end early", short_textures, "a room's file is missing or not as expected");
    check_refusal("another doorway in lair33", other_doorway, "the doorways are not as expected");
    check_refusal("another trigger in retreat6", other_trigger, "the doorways are not as expected");
    check_refusal("another image in retreat7", other_image, "the textures are not as expected");
    check_refusal("an image of retreat7 with more colours", other_depth, "the textures are not as expected");
    check_refusal("an event in lair33", own_event, "lair33 has scenes already, or its triggers or the disc's cathy15 are not as expected");
    check_refusal("a terrain group 2 in lair33", own_group, "lair33 has scenes already, or its triggers or the disc's cathy15 are not as expected");
    check_refusal("no event 7 in lair2", other_fan, "lair2's fan or the disc's cathy8 is not as expected");
    check_refusal("no cathy8", no_cathedral, "the disc's cathy15 or cathy8 is missing or not as expected");
    check_refusal("another object in cathy15's scene", other_ride, "lair33 has scenes already, or its triggers or the disc's cathy15 are not as expected");
    check_refusal("another camera in cathy8's scene", other_opening, "lair2's fan or the disc's cathy8 is not as expected");
    check_refusal("another unit's event in cathy8's scene", other_unit, "lair2's fan or the disc's cathy8 is not as expected");
    check_refusal("fewer actions in cathy8", fewer_actions, "lair2's fan or the disc's cathy8 is not as expected");
    return 0;
}

/* --- the game's functions that the event code calls --- */

StreamUnit *STREAM_GetStreamUnitWithID(long id)
{
    int room;

    for (room = 0; room < LEVELS; room++)
    {
        if (StreamTracker.StreamList[room].StreamUnitID == id)
        {
            return &StreamTracker.StreamList[room];
        }
    }
    return NULL;
}

Level *STREAM_GetLevelWithID(long id)
{
    StreamUnit *unit = STREAM_GetStreamUnitWithID(id);

    return (unit != NULL) ? unit->level : NULL;
}

StreamUnit *STREAM_WhichUnitPointerIsIn(void *pointer)
{
    int room;

    for (room = 0; room < LEVELS; room++)
    {
        if (((Intro *)pointer >= levels[room]->introList) && ((Intro *)pointer < levels[room]->introList + levels[room]->numIntros))
        {
            return &StreamTracker.StreamList[room];
        }
    }
    CHECK(!"an intro of no room");
    return NULL;
}

Intro *INSTANCE_FindIntro(long areaID, long introUniqueID)
{
    int room;

    for (room = 0; room < LEVELS; room++)
    {
        if ((levels[room] != NULL) && (levels[room]->streamUnitID == areaID))
        {
            return room_intro(room, introUniqueID);
        }
    }
    return NULL;
}

intptr_t SetPositionData(int x, int y, int z)
{
    place[0] = x;
    place[1] = y;
    place[2] = z;
    return 0;
}

intptr_t SetAnimationInstanceSwitchData(Instance *instance, int anim, int frame, int frames, int mode)
{
    CHECK((instance == &raziel) && (frame == 0));
    note("animation %d frames %d mode %d", anim, frames, mode);
    return 0;
}

void INSTANCE_Post(Instance *instance, int message, intptr_t data)
{
    CHECK(instance == &raziel);
    switch (message)
    {
    case 0x4000A:
        note("position %d %d %d floors %s", place[0], place[1], place[2], floors());
        break;
    case 0x4000B:
        note("rotation %d", place[2]);
        break;
    case 0x40016:
        note("walk %d %d %d", place[0], place[1], place[2]);
        break;
    case 0x40018:
        note("turn to %d %d %d", place[0], place[1], place[2]);
        break;
    case 0x4000E:
        note("control %s", data ? "off" : "on");
        break;
    case 0x40014:
        note("idle");
        break;
    default:
        CHECK(message == 0x8000008);        /* an animation: its stub wrote the line */
    }
}

/* the intro that owns a camera path */
static int path_number(MultiSpline *multi)
{
    int room, i;

    for (room = 0; room < LEVELS; room++)
    {
        for (i = 0; i < levels[room]->numIntros; i++)
        {
            if ((levels[room]->introList[i].multiSpline == multi) && (multi != NULL))
            {
                return (int)levels[room]->introList[i].intronum;
            }
        }
    }
    CHECK(!"a path of no intro");
    return 0;
}

static long smooth;

void CAMERA_SetSmoothValue(Camera *camera, long value)
{
    (void)camera;
    smooth = value;
}

void CAMERA_SetMode(Camera *camera, long mode)
{
    if (mode == 5)
    {
        note("camera campath#%d campath#%d smooth %ld", path_number(camera->Spline00), path_number(camera->Spline01), smooth);
    }
    else
    {
        note("camera mode %ld smooth %ld", mode, smooth);
    }
}

void CAMERA_RestoreMode(Camera *camera)
{
    (void)camera;
    note("camera restore");
}

void CAMERA_Adjust_distance(Camera *camera, long distance)
{
    (void)camera;
    note("camera distance %ld", distance);
}

void CAMERA_Adjust_tilt(Camera *camera, long tilt)
{
    (void)camera;
    note("camera tilt %ld", tilt * 360 / 4096);
}

MultiSpline *SCRIPT_GetMultiSpline(Instance *instance, unsigned long *isParent, unsigned long *isClass)
{
    *isParent = *isClass = 0;
    return instance->intro->multiSpline;
}

SplineDef *SCRIPT_GetPosSplineDef(Instance *instance, MultiSpline *multi, unsigned long isParent, unsigned long isClass)
{
    (void)instance, (void)multi, (void)isParent, (void)isClass;
    return &spline_def;
}

void SCRIPT_InstanceSplineSet(Instance *instance, short frameNum, SplineDef *splineDef, SplineDef *rsplineDef, SplineDef *ssplineDef)
{
    (void)splineDef, (void)rsplineDef, (void)ssplineDef;
    note("%s at frame %d", name_of(instance), frameNum);
}

int SCRIPT_GetSplineFrameNumber(Instance *instance, SplineDef *splineDef)
{
    (void)instance, (void)splineDef;
    return 0;
}

short SCRIPTCountFramesInSpline(Instance *instance)
{
    return instance->intro->multiSpline->positional->key[0].count;
}

uintptr_t INSTANCE_Query(Instance *instance, int query)
{
    (void)instance, (void)query;
    return 0;
}
