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
#include "../common/level_image.h"
#include "Game/COLLIDE.h"
#include "Game/SIGNAL.h"

/* the offsets the builder writes at */
_Static_assert(offsetof(Level, SignalListEnd) == 0xD4, "Level");
_Static_assert(sizeof(BSPTree) == 0x24 && offsetof(BSPTree, flags) == 0x12 && offsetof(BSPTree, ID) == 0x1A &&
               offsetof(BSPTree, splineID) == 0x1C, "BSPTree");
_Static_assert(sizeof(BSPLeaf) == 0x30 && sizeof(TFace) == FACE_SIZE && sizeof(TVertex) == VERTEX_SIZE &&
               sizeof(StreamUnitPortal) == PORTAL_SIZE, "Terrain");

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

static Drm rooms[LEVELS], disc[CATHEDRAL];      /* the body and its pointers, as uncut_image.c saves them */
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
    point_at(d, offsetof(Level, SignalListEnd), signals);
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
#define CAMERA_TO(a, o) CAMERA(a), OBJ(o), SET
#define FILM(c, t)      CAMERA_TO(ATTR_SPLINE1, t), CAMERA(ATTR_SMOOTH), NUM(0), SET, CAMERA_TO(ATTR_SPLINE0, c), CAMERA(ATTR_MODE), NUM(5), SET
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
        PATH(S2, ATTR_PLAYTO, 44), TIMER(3), FLOOR(F1, 1), FLOOR(F2, 1), MOVE_TO(M5), TIMER(9), PATH(S1, ATTR_FRAME, 1), VARIABLE(SELF, 4), NUM(1), SET, DONE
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

static void make_images(void)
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

enum { UNIT_COUNT = LEVELS, INSTANCES = 4 };

#include "../common/event_game.h"

static int voice_length(int number)
{
    (void)number;
    CHECK(!"a voice");
    return 0;
}

/* the floors that carry him: 1 solid, 0 not */
static const char *floors(void)
{
    static char solid[] = " floors 000";

    for (int i = 0; i < levels[LAIR33]->terrain->numBSPTrees; i++)
    {
        BSPTree *tree = &levels[LAIR33]->terrain->BSPTreeArray[i];

        if (tree->ID > 0)
        {
            CHECK(tree->ID <= 3);
            solid[7 + tree->ID] = (tree->flags & 2) ? '0' : '1';
        }
    }
    return solid;
}

/* the built rooms, loaded, with lair2's blade and each of the three splines */
static void start_game(const char *name)
{
    static const Prop prop[INSTANCES] = { { LAIR2, 433 }, { LAIR33, 6513 }, { LAIR33, 6514 }, { LAIR33, 6519 } };

    scenario = name;
    make_images();
    CHECK(build(NULL, 0) == 1);
    for (int room = 0; room < LEVELS; room++)
    {
        load_unit(room, built[room][0].file, built[room][0].size);
    }
    start_units(prop);
    place_note = floors;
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
    Spline *path = find_intro(LAIR33, id)->multiSpline->positional;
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
    CHECK((find_intro(LAIR33, 6522)->rotation.z == 713) && (find_intro(RETREAT6, 6526)->position.z == 3873));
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
    expect("position raziel 0 0 -11220 floors 100\n"
           "play spldum#1 to 77\n"
           "wait 14\n"
           "camera campath#200 campath#201\n"
           "position raziel 2642 -418 1044 floors 110\n"
           "play spldum#2 to 44\n"
           "wait 3\n"
           "position raziel 4195 -983 3873 floors 000\n"
           "wait 22\n"
           "walk raziel 4607 -1084 3873\n"
           "wait 6\n"
           "position raziel 4428 -1040 3873 floors 000\n"
           "wait 2\n"
           "spline spldum#1 frame 1\n");
    CHECK(raziel.currentStreamUnitID == levels[RETREAT6]->streamUnitID);
    CHECK((levels[RETREAT6]->fogFar == 11000) && (levels[RETREAT6]->fogNear == 8671));
    cross(400, 5);
    expect("");             /* its condition: variable 4 */
    CHECK(gameTrackerX.wipeTime == 0);
}

static void check_fall(void)
{
    start_game("the way down");
    cross(500, 20);
    expect("position raziel 0 0 -775 floors 001\n"
           "spline spldum#3 frame 5\n"
           "wait 3\n"
           "camera campath#7 campath#6\n"
           "position raziel 0 0 -11894 floors 001\n");
    CHECK(gameTrackerX.wipeTime == 0);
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
    expect("post raziel 4000e 1\n"
           "camera campath#7 campath#8\n"
           "wait 150\n"
           "post raziel 4000e 0\n");
    CHECK(!(props[0].flags & 0x800) && (fan->eventVariables[3] == 1));

    /* a return: event 4 hides the blade as the room loads, and the scene is over */
    props[0].flags = 0x800;
    run(2);
    expect("");
    CHECK(!(props[0].flags & 0x800));
    CHECK(gameTrackerX.wipeTime == 0);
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

/* --- refusals --- */

static long textures_of(int room) { return g32(&rooms[room], g32(&rooms[room], 0) + T_TEXSTART); }
static long signals_of(int room) { return g32(&rooms[room], g32(&rooms[room], 0) + T_SIGNALS); }
static long intros_of(int room) { return g32(&disc[room], offsetof(Level, introList)); }
static long event_of(Drm *d) { return g32(d, g32(d, offsetof(Level, PuzzleInstances)) + 4); }

static void no_file(int file) { missing = file; }
static void short_textures(int room) { cut = room; }
static void other_doorway(int num) { p16(&rooms[LAIR33], signals_of(LAIR33) + 40 + 4, num); }
static void other_trigger(int num) { p16(&rooms[RETREAT6], signals_of(RETREAT6) + 12 + 4, num); }
static void other_image(int bits) { rooms[RETREAT7].body[textures_of(RETREAT7) + 2] ^= bits; }
static void other_depth(int bits) { rooms[RETREAT7].body[textures_of(RETREAT7) + 6] ^= bits; }
static void own_event(int size) { point_at(&rooms[LAIR33], offsetof(Level, PuzzleInstances), append(&rooms[LAIR33], size)); }
static void own_group(int id) { p16(&rooms[LAIR33], g32(&rooms[LAIR33], g32(&rooms[LAIR33], 0) + T_TREES) + 0x1A, id); }
static void other_ride(int letter) { disc[CATHY15].body[intros_of(CATHY15)] = letter; }
static void other_opening(int letter) { disc[CATHY8].body[intros_of(CATHY8) + INTRO_SIZE] = letter; }
static void other_unit(int id) { p32(&disc[CATHY8], g32(&disc[CATHY8], g32(&disc[CATHY8], event_of(&disc[CATHY8]) + offsetof(Event, instanceList))) + 4, id); }
static void fewer_actions(int actions) { disc[CATHY8].body[event_of(&disc[CATHY8]) + 4] = actions; }
static void no_objects(int room) { p32(&rooms[room], offsetof(Level, objectNameList), 0); }
static void more_objects(int count) { p32(&rooms[LAIR2], g32(&rooms[LAIR2], 0) + offsetof(Terrain, numIntros), count); }
static void lost_objects(int past) { p32(&rooms[LAIR2], offsetof(Level, objectNameList), rooms[LAIR2].size + past); }
static void more_events(int count) { p32(&disc[CATHY8], g32(&disc[CATHY8], offsetof(Level, PuzzleInstances)), count); }
static void other_fan(int number) { p16(&rooms[LAIR2], event_of(&rooms[LAIR2]), number); }

#define NO_ROOM     "a room's file is missing or not as expected"
#define NO_DOORWAY  "the doorways are not as expected"
#define NO_IMAGE    "the textures are not as expected"
#define NO_RIDE     "lair33 has scenes already, or its triggers or the disc's cathy15 are not as expected"
#define NO_FAN      "lair2's fan or the disc's cathy8 is not as expected"

static const Refusal refusals[] =
{
    { "no retreat7", no_file, RETREAT7 * 2, NO_ROOM },
    { "no textures of treat10", no_file, TREAT10 * 2 + 1, NO_ROOM },
    { "textures of retreat8 that end early", short_textures, RETREAT8, NO_ROOM },
    { "another doorway in lair33", other_doorway, 78, NO_DOORWAY },
    { "another trigger in retreat6", other_trigger, 78, NO_DOORWAY },
    { "another image in retreat7", other_image, 1, NO_IMAGE },
    { "an image of retreat7 with more colours", other_depth, 0x80, NO_IMAGE },
    { "an event in lair33", own_event, 4, NO_RIDE },
    { "a terrain group 2 in lair33", own_group, 2, NO_RIDE },
    { "no event 7 in lair2", other_fan, 8, NO_FAN },
    { "no cathy8", no_file, ROOMS * 2 + CATHY8, "the disc's cathy15 or cathy8 is missing or not as expected" },
    { "another object in cathy15's scene", other_ride, 'x', NO_RIDE },
    { "another camera in cathy8's scene", other_opening, 'x', NO_FAN },
    { "another unit's event in cathy8's scene", other_unit, 7, NO_FAN },
    { "fewer actions in cathy8", fewer_actions, 3, NO_FAN },
    { "more objects than bytes in lair2", more_objects, 100000, NO_ROOM },
    { "lair2's object list is outside the file", lost_objects, 4, NO_ROOM },
    { "more events than bytes in cathy8", more_events, 0x7FFFFFFF, "the disc's cathy15 or cathy8 is missing or not as expected" },
    { "no object list in lair33", no_objects, LAIR33, "a room is not as expected" },
};

int main(void)
{
    char report[128];

    scenario = "the report";
    make_images();
    CHECK((build(report, sizeof(report)) == 1) && (strcmp(report, "two doorways, the ride up and the way down, lair2's fan") == 0));
    check_link();
    check_triggers();
    check_paths();
    check_ride();
    check_fall();
    check_fan();
    check_textures();
    for (int i = 0; i < COUNT(refusals); i++)
    {
        check_refusal(&refusals[i]);
    }
    free_units();
    return 0;
}
