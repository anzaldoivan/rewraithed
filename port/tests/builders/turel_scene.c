/* uncut_turel_scene.c: the level files of Turel's fight. The test makes small
 * levels in the layout of the Lost Levels' four units and of the disc's
 * nighta4, and the objects of Turel and a Turelim. It also makes small sound
 * files. They hold only the intros, objects, statements and sounds that the
 * builder looks for. Event 6 of mrlock6 and event -1 of nighta4 have their
 * statements at the disc's numbers, because the builder takes them by number.
 * The built files go through the game's loader (LOAD_RelocBinaryData) and
 * its level relocation (EVENT_UpdatePuzzlePointers). Their scripts run in the
 * game's event code (EVENT.c). The stubs write what the scripts do into a
 * trace. */
#include "uncut_turel_scene.h"
#include "Game/CAMERA.h"
#include "Game/EVENT.h"
#include "Game/GAMELOOP.h"
#include "Game/INSTANCE.h"
#include "Game/LOAD3D.h"
#include "Game/MONSTER/MONSTER.h"
#include "Game/SAVEINFO.h"
#include "Game/SCRIPT.h"
#include "Game/SOUND.h"
#include "Game/SPLINE.h"
#include "Game/STREAM.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef VERSION_RETAIL
#define VARIANT "retail"
#else
#define VARIANT "jly14"
#endif

static const char *scenario;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s %s (%d): %s\n", VARIANT, scenario, __LINE__, #expr); \
        abort(); \
    } \
} while (0)

/* the offsets the builder writes at */
_Static_assert(sizeof(void *) == 4, "game level ABI must be 32-bit");
_Static_assert(offsetof(Level, objectNameList) == 0x8C && offsetof(Level, PuzzleInstances) == 0xDC &&
               offsetof(Level, streamUnitID) == 0xF8 && offsetof(Level, numIntros) == 0x78 &&
               offsetof(Level, NumberOfSFXMarkers) == 0xE8 && offsetof(Level, SFXMarkerList) == 0xEC, "Level");
_Static_assert(offsetof(Terrain, numIntros) == 0x08 && offsetof(Terrain, introList) == 0x0C, "Terrain");
_Static_assert(sizeof(Intro) == 0x4C && offsetof(Intro, flags) == 0x2C && offsetof(Intro, multiSpline) == 0x38, "Intro");
_Static_assert(sizeof(Event) == 0x1C && sizeof(EventInstanceObject) == 0x14 && sizeof(MultiSpline) == 0x50 &&
               sizeof(SplineKey) == 0x20 && sizeof(SFXMkr) == 0x24, "Event");

short gEndGameNow;                  /* GAMELOOP.c */
GlobalSaveTracker *GlobalSave;      /* SAVEINFO.c */

/* --- script words (EVENT_ParseOpcode) and attributes (EXTRA.h) --- */

#define OBJ(o)          1, (o)
#define ATTR(a)         2, (a)
#define END             5
#define SET             3, END
#define AND             4, END
#define IF              6, END
#define ENDIF           7
#define DO              8, END
#define DONE            9
#define NUM(n)          12, (n)
#define GAME            28
#define PLAYER          29
#define TIMER(n)        GAME, ATTR(ATTR_TIMER), (n), END
#define VARIABLE(o, v)  OBJ(o), ATTR(ATTR_VARIABLE), (v)
#define CALL(o)         OBJ(o), ATTR(ATTR_CALL), END
#define COUNT(w)        ((int)(sizeof(w) / sizeof((w)[0])))
#define CAMERA(a)           GAME, ATTR(ATTR_CAMERA), ATTR(a)
#define CAMERA_TARGET(o)    CAMERA(ATTR_SPLINE1), OBJ(o), SET
#define CAMERA_START        CAMERA(ATTR_MODE), NUM(5), SET
#define RAZIEL(a)           PLAYER, ATTR(ATTR_ANIMATE), ATTR(a)
#define EFFECT(o, n)        OBJ(o), ATTR(ATTR_STARTEFFECT), NUM(n), SET
#define SOUL_TO(o, n)       OBJ(o), ATTR(ATTR_SPLINE), ATTR(ATTR_PLAYTO), NUM(n), SET

/* --- level images --- */

enum
{
    MAX_BODY = 65536,
    MAX_RELOCS = 4096,
    MAX_LIST = 32,
};

/* the game loads the first four. The others are only files of the builder. The last two are Turel's object and the Turelim's */
enum { ARENA_INDEX, BELOW_INDEX, WAY_IN_INDEX, WAY_OUT_INDEX, UNIT_COUNT, DUMAH_INDEX = UNIT_COUNT, ROCK_INDEX, RUSH_INDEX, OBJECT_INDEX, TURELIM_INDEX, IMAGE_COUNT };

/* the files the builder reads: the first nine are the images of the same index */
enum
{
    TURELIM_SNF_FILE = IMAGE_COUNT, TURELIM_SMF_FILE, DUMAH_SNF_FILE, DUMAH_SMF_FILE, ROCK_SNF_FILE, ROCK_SMF_FILE,
    RUSH_SNF_FILE, RUSH_SMF_FILE, FILE_COUNT, SNF_FILE = TURELIM_SNF_FILE
};

/* the files it makes: the four units, Turel's object, his bank, mrlock6's bank */
enum { OBJECT_OUT = UNIT_COUNT, TUREL_SNF_OUT, TUREL_SMF_OUT, ARENA_SNF_OUT, ARENA_SMF_OUT, OUT_COUNT };

typedef struct
{
    unsigned char body[MAX_BODY];
    long size;
    long relocs[MAX_RELOCS];
    int count;
    long unit;
    long intros[MAX_LIST];
    int introCount;
    long events[MAX_LIST];
    int eventCount;
} Image;

static Image images[IMAGE_COUNT];
static const char *const unit_name[IMAGE_COUNT] = { "mrlock6", "mrlock13", "mrlock5", "mrlock11", "nighta4", "skinnr1", "nighta5", "morboss", "morlock" };
static int missing_file = -1;
static int cut_file = -1;       /* a unit that the reader gives with no pointer table */

/* the Turelim's .snf and .smf, then those of nighta4, skinnr1 and nighta5 */
static struct
{
    unsigned char data[128];
    long size;
} sounds[FILE_COUNT - SNF_FILE];

static void put16(unsigned char *p, unsigned int v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
}

static void put32(unsigned char *p, unsigned long v)
{
    put16(p, (unsigned int)v);
    put16(p + 2, (unsigned int)(v >> 16));
}

static unsigned int get16(const unsigned char *p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8);
}

static unsigned long get32(const unsigned char *p)
{
    return get16(p) | ((unsigned long)get16(p + 2) << 16);
}

/* `size` zero bytes at the end of the body, 4-aligned */
static long reserve(Image *im, long size)
{
    long at = (im->size + 3) & ~3L;

    CHECK(at + size <= MAX_BODY);
    memset(im->body + at, 0, (size_t)size);
    im->size = at + size;
    return at;
}

static void pointer(Image *im, long at, long target)
{
    CHECK(im->count < MAX_RELOCS);
    put32(im->body + at, (unsigned long)target);
    im->relocs[im->count++] = at;
}

/* a level with its terrain, `trees` terrain groups (ID 0 on) and one object name */
static void level(Image *im, const char *unit, int trees)
{
    long terrain, list, names;

    memset(im, 0, sizeof(*im));
    im->unit = hash_unit(unit);
    reserve(im, sizeof(Level));
    terrain = reserve(im, sizeof(Terrain));
    pointer(im, offsetof(Level, terrain), terrain);
    put32(im->body + offsetof(Level, streamUnitID), (unsigned long)im->unit);
    list = reserve(im, trees * (long)sizeof(BSPTree));
    for (int i = 0; i < trees; i++)
    {
        put16(im->body + list + i * sizeof(BSPTree) + offsetof(BSPTree, ID), (unsigned int)i);
    }
    put32(im->body + terrain + offsetof(Terrain, numBSPTrees), (unsigned long)trees);
    pointer(im, terrain + offsetof(Terrain, BSPTreeArray), list);
    names = reserve(im, 16 + 4);
    strcpy((char *)im->body + names, "raziel");
    im->body[names + 16] = 255;
    pointer(im, offsetof(Level, objectNameList), names);
}

/* an intro, with a MultiSpline of its own for a camera path */
static void intro(Image *im, const char *name, int num, long id, int x, int y, int z)
{
    long at = reserve(im, sizeof(Intro));

    CHECK(im->introCount < MAX_LIST);
    strcpy((char *)im->body + at, name);
    put32(im->body + at + offsetof(Intro, intronum), (unsigned long)num);
    put32(im->body + at + offsetof(Intro, UniqueID), (unsigned long)id);
    put16(im->body + at + offsetof(Intro, position), (unsigned int)x);
    put16(im->body + at + offsetof(Intro, position) + 2, (unsigned int)y);
    put16(im->body + at + offsetof(Intro, position) + 4, (unsigned int)z);
    im->intros[im->introCount++] = at;
}

static long object(Image *im, int type, int number, long unit, long id)
{
    long at = reserve(im, sizeof(EventInstanceObject));

    put16(im->body + at, (unsigned int)type);
    put16(im->body + at + 2, (unsigned int)number);
    put32(im->body + at + 4, (unsigned long)unit);
    put32(im->body + at + 8, (unsigned long)id);
    return at;
}

static long script(Image *im, const short *w, int n)
{
    long code, data;

    if (w == NULL)
    {
        return 0;
    }
    code = reserve(im, sizeof(ScriptPCode));
    data = reserve(im, n * 2L);
    put16(im->body + code, (unsigned int)n);
    pointer(im, code + 4, data);
    for (int i = 0; i < n; i++)
    {
        put16(im->body + data + i * 2, (unsigned int)w[i]);
    }
    return code;
}

/* an event: its objects, then `actions` pairs of a condition (0 for none) and an action */
static void event(Image *im, int number, const long *objects, int count, const long *codes, int actions)
{
    long at = reserve(im, sizeof(Event)), list = reserve(im, count * 4L + 4);
    long conditions = reserve(im, actions * 4L + 4), actionList = reserve(im, actions * 4L + 4);

    CHECK(im->eventCount < MAX_LIST);
    put16(im->body + at, (unsigned int)number);
    put16(im->body + at + 2, (unsigned int)count);
    im->body[at + 4] = (unsigned char)actions;
    pointer(im, at + offsetof(Event, instanceList), list);
    pointer(im, at + offsetof(Event, conditionalList), conditions);
    pointer(im, at + offsetof(Event, actionList), actionList);
    for (int i = 0; i < count; i++)
    {
        pointer(im, list + i * 4, objects[i]);
    }
    for (int i = 0; i < actions; i++)
    {
        if (codes[i * 2] != 0)
        {
            pointer(im, conditions + i * 4, codes[i * 2]);
        }
        pointer(im, actionList + i * 4, codes[i * 2 + 1]);
    }
    im->events[im->eventCount++] = at;
}

/* an event with one action and no condition */
static void scene(Image *im, int number, const long *objects, int count, const short *w, int n)
{
    long codes[2] = { 0, script(im, w, n) };

    event(im, number, objects, count, codes, 1);
}

/* the intro list (the level's and the terrain's are the same) and the event list */
static void finish(Image *im)
{
    long terrain = (long)get32(im->body), list = reserve(im, im->introCount * (long)sizeof(Intro) + 4), events;

    for (int i = 0; i < im->introCount; i++)
    {
        long at = list + i * (long)sizeof(Intro) + offsetof(Intro, multiSpline);

        memcpy(im->body + list + i * sizeof(Intro), im->body + im->intros[i], sizeof(Intro));
        if (get32(im->body + at) != 0)
        {
            pointer(im, at, (long)get32(im->body + at));
        }
    }
    put32(im->body + offsetof(Level, numIntros), (unsigned long)im->introCount);
    pointer(im, offsetof(Level, introList), list);
    put32(im->body + terrain + offsetof(Terrain, numIntros), (unsigned long)im->introCount);
    pointer(im, terrain + offsetof(Terrain, introList), list);

    events = reserve(im, 4 + im->eventCount * 4L);
    put32(im->body + events, (unsigned long)im->eventCount);
    for (int i = 0; i < im->eventCount; i++)
    {
        pointer(im, events + 4 + i * 4, im->events[i]);
    }
    pointer(im, offsetof(Level, PuzzleInstances), events);
}

/* the sfx of nighta4's marker: in both banks, only in nighta4's, in no bank.
 * Then the ones the builder asks for in skinnr1 and nighta5. */
enum { SHARED_SFX = 702, DUMAH_SFX = 701, NO_SFX = 703, ROCK_SFX = 293, RUSH_SFX = 285 };

/* The sound data of nighta4's marker (SOUND.c): 0xBE 0xEF and the count. Then
 * per sound a header of 14 bytes (type 1, the count of its sfx) and its sfx IDs. */
static const unsigned char sound_data[] =
{
    0xBE, 0xEF, 2, 0,
    1, 1, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, SHARED_SFX & 255, SHARED_SFX >> 8,
    1, 2, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, NO_SFX & 255, NO_SFX >> 8, DUMAH_SFX & 255, DUMAH_SFX >> 8,
};

/* a marker of skinnr1 or nighta5: four sounds with one sfx */
#define FOUR_SOUNDS(sfx) \
    0xBE, 0xEF, 4, 0, \
    1, 1, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, (sfx) & 255, (sfx) >> 8, 1, 1, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, (sfx) & 255, (sfx) >> 8, \
    1, 1, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, (sfx) & 255, (sfx) >> 8, 1, 1, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, (sfx) & 255, (sfx) >> 8

static const unsigned char rock_data[] = { FOUR_SOUNDS(ROCK_SFX) };
static const unsigned char rush_data[] = { FOUR_SOUNDS(RUSH_SFX) };

/* a sound marker with `size` bytes of sound data (none for 0), in the list at `list` */
static void sound_marker(Image *im, long list, int index, long id, const unsigned char *data, long size)
{
    long at = list + index * (long)sizeof(SFXMkr);

    put32(im->body + at + offsetof(SFXMkr, uniqueID), (unsigned long)id);
    if (size != 0)
    {
        pointer(im, at, reserve(im, size));
        memcpy(im->body + get32(im->body + at), data, (size_t)size);
    }
}

/* the level's list of `count` sound markers */
static long sound_markers(Image *im, int count)
{
    long list = reserve(im, count * (long)sizeof(SFXMkr));

    put32(im->body + offsetof(Level, NumberOfSFXMarkers), (unsigned long)count);
    pointer(im, offsetof(Level, SFXMarkerList), list);
    return list;
}

/* --- the units --- */

enum
{
    /* mrlock6 */
    GATE_A_ID = 922, GATE_B_ID = 924, CHUNK_ID = 926, LEDGE_ID = 971, FLOOD_CAMERA_ID = 983, FLOOD_TARGET_ID,
    CEILING_CAMERA_ID, CEILING_TARGET_ID, WATER_MARKER_ID, LOW_MARKER_ID,
    TUREL_ID = 939,                                         /* mrlock13 */
    DUMAH_OTHER_ID = 300, DUMAH_SOUND_ID, DUMAH_ID,         /* nighta4 */
    /* the builder's */
    OPEN_ID = 6484, DROWN_ID, LINE_CAMERA_ID, LINE_TARGET_ID, HOLE_CAMERA_ID, HOLE_TARGET_ID, FALL_CAMERA_ID, FALL_TARGET_ID,
    DEATH_CAMERA_ID, DEATH_TARGET_ID, ORBIT_CAMERA_ID, ORBIT_TARGET_ID, DASH_CAMERA_ID, DASH_TARGET_ID, WIDE_CAMERA_ID, HIGH_CAMERA_ID,
    SOUL_ID, BLAST_ID = SOUL_ID + 4, FLASH_ID, POSE_ID, SOUND_ID, RUSH_SOUND_ID, ROCK_SOUND_ID, TURN_ID, NEAR_CAMERA_ID,
};

/* the terrain groups of mrlock6, by ID */
enum
{
    WATER_TREE = 1, CEILING_TREE = 3, GATE_A_TREE = 4, GATE_B_TREE = 6, OLD_CEILING_TREE = 8, CHUTE_TREE = 9,
    PILLAR_TREE = 10, CHUNK_TREE = 14, ROCK_TREE = 16, LAST_CHUNK_TREE = 20, TREES
};

/* The water's height in the fight, and the height that the game finds at a
 * load (STREAM_CalculateWaterLevel): the unit's water faces are at -2. Both
 * are in the unit. */
enum { LOW_Z = -1664, LOADED_Z = -2 };

/* The move of mrlock6 in the world at a load (STREAM.c, RelocateLevel). The
 * tests move what the height reads: the Z of the intros, the trees and the
 * water. The game gives -1817 when the unit is the first one. */
static int unit_z = -1817;

static const short ledge_place[3] = { -9699, 19192, 1273 };

/* what a variant of mrlock6 lacks */
enum
{
    AS_THE_DISC, NO_INTRO_END, NO_CONTROL, HAS_MODIFIER, FLOOD_NO_CAMERA, FLOOD_OTHER_CAMERA, FLOOD_NO_TIMER, FLOOD_NO_WATER, FLOOD_TWO_ACTIONS,
    GATE_A_NO_KEY, GATE_B_NO_KEY, RESET_NO_CAMERA, RESET_NO_LEVEL
};

static int vertexCount, textureCount;
static int chute_page = 0x8;

static short flood_words[600];
static int flood_count;

static void words(const short *w, int n, int times)
{
    while (times-- > 0)
    {
        CHECK(flood_count + n <= COUNT(flood_words));
        memcpy(flood_words + flood_count, w, (size_t)n * sizeof(short));
        flood_count += n;
    }
}

#define WORDS(times, ...) do { const short w_[] = { __VA_ARGS__ }; words(w_, COUNT(w_), times); } while (0)

/* The objects of event 6, and its action with the disc's 63 statements.
 * Each of the disc's seven chunks is the one chunk here. */
enum
{
    F_FIGHT, F_FLOOD_CAMERA, F_FLOOD_TARGET, F_OLD_CEILING, F_CEILING, F_CHUNK_TREE, F_LAST_CHUNK_TREE,
    F_CEILING_CAMERA, F_CEILING_TARGET, F_CHUNK, F_CHUTE, F_AREA, F_WATER_MARKER, F_WATER, F_OBJECTS
};

/* The group `tree` gets one leaf with `count` faces of their own vertices.
 * Each vertex has the code `code`, and the first face has the clear one.
 * `page` is the page of each texture. The second face of rock has light. */
static void faces(Image *im, int tree, int count, int code, int page)
{
    long terrain = (long)get32(im->body), trees = (long)get32(im->body + terrain + offsetof(Terrain, BSPTreeArray));
    long at = trees + tree * (long)sizeof(BSPTree), leaf = reserve(im, sizeof(BSPLeaf)), list = reserve(im, count * (long)sizeof(TFace));
    long vertices = (long)get32(im->body + terrain + offsetof(Terrain, vertexList));
    long textures = (long)get32(im->body + terrain + offsetof(Terrain, StartTextureList));

    pointer(im, at + offsetof(BSPTree, startLeaves), leaf);
    pointer(im, at + offsetof(BSPTree, endLeaves), leaf + (long)sizeof(BSPLeaf));
    pointer(im, leaf + offsetof(BSPLeaf, faceList), list);
    put16(im->body + leaf + offsetof(BSPLeaf, numFaces), (unsigned int)count);
    for (int i = 0; i < count; i++, vertexCount += 3, textureCount++)
    {
        long face = list + i * (long)sizeof(TFace);

        im->body[face + offsetof(TFace, attr)] = 0x55;
        put16(im->body + face + offsetof(TFace, textoff), (unsigned int)(textureCount * sizeof(TextureFT3)));
        put16(im->body + textures + textureCount * sizeof(TextureFT3) + offsetof(TextureFT3, tpage), (unsigned int)((i == 0) ? page | 0x20 : page));
        for (int k = 0; k < 3; k++)
        {
            long vertex = vertices + (vertexCount + k) * (long)sizeof(TVertex);

            put16(im->body + face + k * 2, (unsigned int)(vertexCount + k));
            memset(im->body + vertex + offsetof(TVertex, r0), (i == 1) ? 100 : 39, 3);
            im->body[vertex + offsetof(TVertex, code)] = (unsigned char)((i == 0) ? code | 2 : code);
        }
    }
}

static void make_flood(int lack)
{
    flood_count = 0;
    WORDS(1, DO, PLAYER, ATTR(ATTR_STOPCONTROL), END, GAME, ATTR(ATTR_SCREENWIPE), 11, -15, END);
    /* 3 to 16 */
    WORDS(1, CAMERA(ATTR_SMOOTH), NUM(2), SET);     /* the disc has 0: 2 does not show in the scene */
    WORDS(1, CAMERA(ATTR_SPLINE0), OBJ(F_FLOOD_CAMERA), SET, CAMERA_TARGET(F_FLOOD_TARGET), CAMERA_START);
    WORDS(1, OBJ(F_OLD_CEILING), ATTR(ATTR_HIDE), END, OBJ(F_CEILING), ATTR(ATTR_UNHIDE), END);
    WORDS(6, OBJ(F_CHUNK_TREE), ATTR(ATTR_UNHIDE), END);
    WORDS(1, OBJ(F_LAST_CHUNK_TREE), ATTR(ATTR_UNHIDE), END, TIMER(20));
    /* 17 to 21 */
    if (lack == FLOOD_NO_CAMERA)
    {
        WORDS(1, PLAYER, ATTR(ATTR_STOPCONTROL), END);
    }
    else
    {
        WORDS(1, CAMERA(ATTR_SMOOTH), NUM(0), SET);
    }
    WORDS(1, CAMERA(ATTR_SPLINE0), OBJ(F_CEILING_CAMERA), SET, CAMERA_TARGET(F_CEILING_TARGET), CAMERA_START, TIMER(10));
    /* 22 to 45: the chunks shake, then fly */
    WORDS(7, OBJ(F_CHUNK), ATTR(ATTR_SPLINE), ATTR(ATTR_PLAYTO), NUM(20), SET);
    WORDS(1, TIMER(20));
    WORDS(7, OBJ(F_CHUNK), ATTR(ATTR_SPLINE), ATTR(ATTR_FRAME), NUM(0), SET);
    WORDS(1, TIMER(1));
    WORDS(7, OBJ(F_CHUNK), ATTR(ATTR_SPLINE), ATTR(ATTR_PLAYTO), NUM(30), SET);
    WORDS(1, TIMER(30));
    /* 46 to 53: the disc hides six of the seven */
    WORDS(6, OBJ(F_CHUNK_TREE), ATTR(ATTR_HIDE), END);
    WORDS(1, OBJ(F_CHUTE), ATTR(ATTR_UNHIDE), END);
    if (lack == FLOOD_NO_TIMER)
    {
        WORDS(1, OBJ(F_CHUTE), ATTR(ATTR_UNHIDE), END);
    }
    else
    {
        WORDS(1, TIMER(10));
    }
    /* 54 to 63: the water, with the data words of its move */
    WORDS(1, CAMERA(ATTR_SPLINE0), OBJ(F_FLOOD_CAMERA), SET, CAMERA_TARGET(F_FLOOD_TARGET), CAMERA_START);
    WORDS(1, OBJ(F_AREA), ATTR(ATTR_WATERLEVEL), OBJ(F_WATER_MARKER), ATTR(ATTR_POSITION), ATTR(ATTR_Z), SET);
    if (lack == FLOOD_NO_WATER)
    {
        WORDS(1, OBJ(F_WATER), ATTR(ATTR_UNHIDE), END);
    }
    else
    {
        WORDS(1, OBJ(F_WATER), ATTR(ATTR_WATERMOVEZ), 1280, 163, END);
    }
    WORDS(1, TIMER(163), CAMERA(ATTR_RESTOREMODE), END, GAME, ATTR(ATTR_SCREENWIPE), 11, 15, END);
    WORDS(1, PLAYER, ATTR(ATTR_STARTCONTROL), END, VARIABLE(F_FIGHT, 0), NUM(2), SET, DONE);
}

static void path_intro(Image *im, const char *name, int num, long id)
{
    intro(im, name, num, id, 0, 0, 0);
    pointer(im, im->intros[im->introCount - 1] + offsetof(Intro, multiSpline), reserve(im, sizeof(MultiSpline)));
}

/* a gate's event: an action that is not the key's, then the debug key's */
static void gate(Image *im, int number, int tree, long door, int value, int key)
{
    const short other_if[] = { IF, VARIABLE(0, 0), NUM(9), AND, ENDIF };
    const short other_do[] = { DO, VARIABLE(0, 0), NUM(8), SET, DONE };
    const short key_if[] = { IF, GAME, ATTR(ATTR_KEYPAD), NUM(144), AND, VARIABLE(0, 0), NUM(value), AND, ENDIF };
    const short no_key_if[] = { IF, VARIABLE(0, 0), NUM(value), AND, ENDIF };
    const short key_do[] =
    {
        DO, OBJ(1), ATTR(ATTR_SPLINE), ATTR(ATTR_PLAYTO), NUM(90 + number), SET, TIMER(90 + number),
        OBJ(2), ATTR(ATTR_HIDE), END, VARIABLE(0, 0), NUM(value + 1), SET, DONE
    };
    long objects[3], codes[4];

    objects[0] = object(im, EVENT_ID_EVENT, 1, im->unit, 0);
    objects[1] = object(im, EVENT_ID_INSTANCE, 0, im->unit, door);
    objects[2] = object(im, EVENT_ID_TGROUP, tree, im->unit, 0);
    codes[0] = script(im, other_if, COUNT(other_if));
    codes[1] = script(im, other_do, COUNT(other_do));
    codes[2] = key ? script(im, key_if, COUNT(key_if)) : script(im, no_key_if, COUNT(no_key_if));
    codes[3] = script(im, key_do, COUNT(key_do));
    event(im, number, objects, 3, codes, 2);
}

/* a signal that the level runs at a load: its event object */
static long load_signal(Image *im, long field, int number)
{
    pointer(im, field, reserve(im, sizeof(MultiSignal)));

    return object(im, EVENT_ID_SIGNAL, number, im->unit, 0);
}

/* mrlock6. Event -2 ends Turel's scene. Events 1 and 2 run at a load (the
 * level's two signals). Events 4 and 3 open the gates with the debug key.
 * Event 6 is the flood. */
static void make_arena(int lack)
{
    static const short intro_end[] = { DO, TIMER(30), PLAYER, ATTR(ATTR_STARTCONTROL), END, TIMER(5), DONE };
    static const short no_control[] = { DO, TIMER(30), PLAYER, ATTR(ATTR_STOPCONTROL), END, TIMER(5), DONE };
    static const short has_modifier[] =
    {
        DO, GAME, ATTR(ATTR_SETMUSICMODIFIER), NUM(4), SET, PLAYER, ATTR(ATTR_STARTCONTROL), END, DONE
    };
    static const short crossed[] = { IF, OBJ(0), ATTR(ATTR_CROSSED), END, ENDIF };
    static const short hide[] =
    {
        DO, OBJ(1), ATTR(ATTR_HIDE), END, OBJ(2), ATTR(ATTR_HIDE), END, OBJ(3), ATTR(ATTR_HIDE), END,
        OBJ(4), ATTR(ATTR_HIDE), END, OBJ(5), ATTR(ATTR_HIDE), END, DONE
    };
    static const short reset[] =
    {
        DO, TIMER(1), CAMERA(ATTR_DISTANCE), NUM(1250), SET, CAMERA(ATTR_SMOOTH), NUM(45), SET, CAMERA(ATTR_MODE), NUM(4), SET,
        OBJ(2), ATTR(ATTR_WATERLEVEL), OBJ(3), ATTR(ATTR_POSITION), ATTR(ATTR_Z), SET, VARIABLE(1, 0), NUM(1), SET, DONE
    };
    static const short reset_no_camera[] =
    {
        DO, TIMER(1), OBJ(2), ATTR(ATTR_WATERLEVEL), OBJ(3), ATTR(ATTR_POSITION), ATTR(ATTR_Z), SET, VARIABLE(1, 0), NUM(1), SET, DONE
    };
    static const short reset_no_level[] = { DO, TIMER(1), CAMERA(ATTR_MODE), NUM(4), SET, VARIABLE(1, 0), NUM(1), SET, DONE };
    static const short key_if[] = { IF, VARIABLE(F_FIGHT, 0), NUM(1), AND, GAME, ATTR(ATTR_KEYPAD), NUM(144), AND, ENDIF };
    Image *im = &images[ARENA_INDEX];
    long objects[F_OBJECTS], codes[4], trees;
    const short *w = intro_end;
    int n = COUNT(intro_end);

    level(im, unit_name[ARENA_INDEX], TREES);
    trees = (long)get32(im->body + get32(im->body) + offsetof(Terrain, BSPTreeArray));
    for (int i = 0; i < 4; i++)
    {
        put16(im->body + trees + (PILLAR_TREE + i) * sizeof(BSPTree) + offsetof(BSPTree, flags), 0x200);
    }
    pointer(im, (long)get32(im->body) + offsetof(Terrain, vertexList), reserve(im, 40 * sizeof(TVertex)));
    pointer(im, (long)get32(im->body) + offsetof(Terrain, StartTextureList), reserve(im, 14 * sizeof(TextureFT3)));
    vertexCount = textureCount = 0;
    faces(im, CHUTE_TREE, 3, 0x34, chute_page);
    faces(im, ROCK_TREE, 2, 0x34, 0x9);
    faces(im, ROCK_TREE + 1, 2, 0x34, 0x9);
    intro(im, "marker", 3, LEDGE_ID, ledge_place[0], ledge_place[1], ledge_place[2]);
    put16(im->body + im->intros[0] + offsetof(Intro, rotation) + 4, 1223);
    path_intro(im, "campath", 3, FLOOD_CAMERA_ID);
    path_intro(im, "campath", 4, FLOOD_TARGET_ID);
    path_intro(im, "campath", 1, CEILING_CAMERA_ID);
    path_intro(im, "campath", 2, CEILING_TARGET_ID);
    intro(im, "marker", 1, WATER_MARKER_ID, -4557, 13853, 0);
    intro(im, "marker", 2, LOW_MARKER_ID, -4614, 13853, LOW_Z);
    path_intro(im, "spldum", 5, CHUNK_ID);
    path_intro(im, "spldum", 1, GATE_A_ID);
    path_intro(im, "spldum", 3, GATE_B_ID);

    if (lack == NO_CONTROL)
    {
        w = no_control;
        n = COUNT(no_control);
    }
    if (lack == HAS_MODIFIER)
    {
        w = has_modifier;
        n = COUNT(has_modifier);
    }
    scene(im, (lack == NO_INTRO_END) ? -9 : -2, NULL, 0, w, n);

    objects[0] = load_signal(im, offsetof(Level, startUnitMainSignal), -5);
    objects[1] = object(im, EVENT_ID_EVENT, 1, im->unit, 0);
    objects[2] = object(im, EVENT_ID_AREA, 0, im->unit, 0);
    objects[3] = object(im, EVENT_ID_INSTANCE, 0, im->unit, LOW_MARKER_ID);
    w = (lack == RESET_NO_CAMERA) ? reset_no_camera : (lack == RESET_NO_LEVEL) ? reset_no_level : reset;
    n = (lack == RESET_NO_CAMERA) ? COUNT(reset_no_camera) : (lack == RESET_NO_LEVEL) ? COUNT(reset_no_level) : COUNT(reset);
    codes[0] = script(im, crossed, COUNT(crossed));
    codes[1] = script(im, w, n);
    event(im, 1, objects, 4, codes, 1);

    objects[0] = load_signal(im, offsetof(Level, startUnitLoadedSignal), -4);
    objects[1] = object(im, EVENT_ID_TGROUP, WATER_TREE, im->unit, 0);
    objects[2] = object(im, EVENT_ID_TGROUP, CEILING_TREE, im->unit, 0);
    objects[3] = object(im, EVENT_ID_TGROUP, CHUTE_TREE, im->unit, 0);
    objects[4] = object(im, EVENT_ID_TGROUP, CHUNK_TREE, im->unit, 0);
    objects[5] = object(im, EVENT_ID_TGROUP, LAST_CHUNK_TREE, im->unit, 0);
    codes[0] = script(im, crossed, COUNT(crossed));
    codes[1] = script(im, hide, COUNT(hide));
    event(im, 2, objects, 6, codes, 1);

    gate(im, 3, GATE_A_TREE, GATE_A_ID, 3, lack != GATE_A_NO_KEY);
    gate(im, 4, GATE_B_TREE, GATE_B_ID, 2, lack != GATE_B_NO_KEY);

    make_flood(lack);
    objects[F_FIGHT] = object(im, EVENT_ID_EVENT, 1, im->unit, 0);
    objects[F_FLOOD_CAMERA] = object(im, EVENT_ID_INSTANCE, 0, im->unit, FLOOD_CAMERA_ID);
    objects[F_FLOOD_TARGET] = object(im, EVENT_ID_INSTANCE, 0, im->unit, FLOOD_TARGET_ID);
    objects[F_OLD_CEILING] = object(im, EVENT_ID_TGROUP, OLD_CEILING_TREE, im->unit, 0);
    objects[F_CEILING] = object(im, EVENT_ID_TGROUP, CEILING_TREE, im->unit, 0);
    objects[F_CHUNK_TREE] = object(im, EVENT_ID_TGROUP, CHUNK_TREE, im->unit, 0);
    objects[F_LAST_CHUNK_TREE] = object(im, EVENT_ID_TGROUP, LAST_CHUNK_TREE, im->unit, 0);
    objects[F_CEILING_CAMERA] = object(im, EVENT_ID_INSTANCE, 0, im->unit, (lack == FLOOD_OTHER_CAMERA) ? CHUNK_ID : CEILING_CAMERA_ID);
    objects[F_CEILING_TARGET] = object(im, EVENT_ID_INSTANCE, 0, im->unit, CEILING_TARGET_ID);
    objects[F_CHUNK] = object(im, EVENT_ID_INSTANCE, 0, im->unit, CHUNK_ID);
    objects[F_CHUTE] = object(im, EVENT_ID_TGROUP, CHUTE_TREE, im->unit, 0);
    objects[F_AREA] = object(im, EVENT_ID_AREA, 0, im->unit, 0);
    objects[F_WATER_MARKER] = object(im, EVENT_ID_INSTANCE, 0, im->unit, WATER_MARKER_ID);
    objects[F_WATER] = object(im, EVENT_ID_TGROUP, WATER_TREE, im->unit, 0);
    codes[0] = script(im, key_if, COUNT(key_if));
    codes[1] = script(im, flood_words, flood_count);
    codes[2] = codes[0];
    codes[3] = codes[1];
    event(im, 6, objects, F_OBJECTS, codes, (lack == FLOOD_TWO_ACTIONS) ? 2 : 1);
    finish(im);
}

/* mrlock13 has Turel. The two other units have nothing the builder reads. */
static void make_others(void)
{
    level(&images[BELOW_INDEX], unit_name[BELOW_INDEX], 1);
    intro(&images[BELOW_INDEX], "Morboss", 0, TUREL_ID, 0, 0, 0);
    finish(&images[BELOW_INDEX]);
    for (int u = WAY_IN_INDEX; u <= WAY_OUT_INDEX; u++)
    {
        level(&images[u], unit_name[u], 1);
        finish(&images[u]);
    }
}

/* an object with `clips` animations, and with the combat data of a monster
 * for each of its `kinds`: the evade weights and the range */
static void make_monster(Image *im, int clips, const MonsterCombatAttributes *combat, int kinds)
{
    long list, at, data, subs;

    memset(im, 0, sizeof(*im));
    reserve(im, sizeof(Object));
    put16(im->body + offsetof(Object, numAnims), (unsigned int)clips);
    list = reserve(im, clips * 4L);
    pointer(im, offsetof(Object, animList), list);
    for (int i = 0; i < clips; i++)
    {
        at = reserve(im, sizeof(G2AnimKeylist));
        put16(im->body + at + offsetof(G2AnimKeylist, keyCount), (unsigned int)(100 + i));
        pointer(im, list + i * 4, at);
    }
    data = reserve(im, sizeof(MonsterAttributes));
    pointer(im, offsetof(Object, data), data);
    im->body[data + offsetof(MonsterAttributes, numSubAttributes)] = (unsigned char)kinds;
    subs = reserve(im, kinds * 4L + 4);
    pointer(im, data + offsetof(MonsterAttributes, subAttributesList), subs);
    for (int i = 0; i < kinds; i++)
    {
        long sub = reserve(im, sizeof(MonsterSubAttributes));

        pointer(im, subs + i * 4, sub);
        if (combat[i].numAttacks == 0)
        {
            continue;
        }
        at = reserve(im, sizeof(MonsterCombatAttributes));
        memcpy(im->body + at, &combat[i], sizeof(MonsterCombatAttributes));
        pointer(im, sub + offsetof(MonsterSubAttributes, combatAttributes), at);
    }
}

/* Turel's object: its clips have no sounds. Its first kind has no combat
 * data (no attack here), and the last one has an evade weight. */
static const MonsterCombatAttributes turel_combat[3] =
{
    { .numAttacks = 0 }, { .numAttacks = 1, .enemyAttackRange = 500 }, { .numAttacks = 1, .evadeProbability = { 0, 0, 0, 0, 7 }, .enemyAttackRange = 510 }
};

static void make_object(int clips)
{
    make_monster(&images[OBJECT_INDEX], clips, turel_combat, COUNT(turel_combat));
}

/* the Turelim's object: the sounds of its clips, and its kinds */
static const MonsterCombatAttributes turelim_combat[2] =
{
    { .numAttacks = 1, .evadeProbability = { 1, 1 }, .enemyAttackRange = 610 },
    { .evadeProbability = { 31, 0, 32, 0, 33, 0, 34, 0, 35, 0, 36, 37 }, .enemyAttackRange = 620, .numAttacks = 9 }
};

#define TURELIM_CLIPS       29
#define TURELIM_SFX(c, n)   ((c) * 10 + (n))
#define TURELIM_VOLUME(c, n) (50 + (c) + (n))
#define TURELIM_PITCH(c, n) (-7 * (c) - (n))

static int silent = -1;         /* a clip whose last sound is another kind of effect */

static void make_turelim(void)
{
    static const struct { int clip, sounds, section; } loud[] = { { 0, 4, 0 }, { 4, 2, 0 }, { 14, 2, 1 }, { 19, 1, 1 }, { 28, 2, 0 } };
    Image *im = &images[TURELIM_INDEX];

    make_monster(im, TURELIM_CLIPS, turelim_combat, COUNT(turelim_combat));
    for (int i = 0; i < COUNT(loud); i++)
    {
        int c = loud[i].clip, n = loud[i].sounds;
        long list = (long)get32(im->body + offsetof(Object, animList)), at = reserve(im, n * 12 + 2);

        pointer(im, (long)get32(im->body + list + c * 4) + offsetof(G2AnimKeylist, fxList), at);
        for (int k = 0; k < n; k++, at += 12)
        {
            G2AnimFxHeader *fx = (G2AnimFxHeader *)(im->body + at);
            AnimSoundData *sound = (AnimSoundData *)&fx[1];

            fx->sizeAndSection = (unsigned char)(0x30 | loud[i].section);
            fx->type = (c == silent) && (k == n - 1);
            fx->keyframeID = 60;
            sound->sfxToneID = (short)TURELIM_SFX(c, k);
            sound->volume = (short)TURELIM_VOLUME(c, k);
            sound->pitch = (short)TURELIM_PITCH(c, k);
            sound->minVolDistance = 9000;
        }
        put16(im->body + at, 0xFF00);
    }
}

static int soul_keys = 15;
static int soul_waits = 50;     /* the frames of the last key but one */
static int soul_first = 14;     /* the first key's. The second key makes up for them. */

/* the first and the last statement of each block of nighta4's event -1 that the reward scene takes */
static const short dumah_blocks[][2] = { { 145, 180 }, { 182, 238 }, { 239, 239 }, { 243, 253 } };

static short dumah_words[2000];
static int dumah_count, dumah_statement;
static int spoiled;             /* the scene has a voice line in place of this statement (0: none) */

static void next_statement(const short *w, int n)
{
    static const short line[] = { GAME, ATTR(ATTR_VOICEPLAY), NUM(999), SET };

    if (dumah_statement == spoiled && spoiled != 0)
    {
        w = line;
        n = COUNT(line);
    }
    CHECK(dumah_count + n <= COUNT(dumah_words));
    memcpy(dumah_words + dumah_count, w, (size_t)n * sizeof(short));
    dumah_count += n;
    dumah_statement++;
}

/* Statement `k` (0 is the DO). The statements before it are timers of 1 in a
 * block, and a voice line outside: no scene here may have the line. */
static void statement(int k, const short *w, int n)
{
    static const short timer[] = { TIMER(1) }, line[] = { GAME, ATTR(ATTR_VOICEPLAY), NUM(999), SET };

    while (dumah_statement < k)
    {
        int inside = 0;

        for (int i = 0; i < COUNT(dumah_blocks); i++)
        {
            inside |= dumah_statement >= dumah_blocks[i][0] && dumah_statement <= dumah_blocks[i][1];
        }
        next_statement(inside ? timer : line, inside ? COUNT(timer) : COUNT(line));
    }
    CHECK(dumah_statement == k);
    next_statement(w, n);
}

#define AT(k, ...) do { static const short w_[] = { __VA_ARGS__ }; statement(k, w_, COUNT(w_)); } while (0)

/* The props of the scene, from object 2 on. The last one is Dumah, who has no
 * part in the reward scene. */
enum { D_SOUNDS = 1, D_SOUL, D_BLAST = D_SOUL + 4, D_FLASH, D_HOST, D_CAMERA, D_DUMAH = D_CAMERA + 4, D_OBJECTS };

/* the words of nighta4's event -1, which have each object one time in the blocks */
static void make_dumah_scene(int stranger)
{
    dumah_count = dumah_statement = 0;
    AT(0, DO);
    /* the data words have the values of script words (END and an object) */
    AT(2, CAMERA(ATTR_SHAKE), 5, 1, END);
    AT(145, GAME, ATTR(ATTR_PAD_SHOCK), 1, 2, 3, 4, END);
    AT(146, EFFECT(D_BLAST, 5));
    AT(147, OBJ(D_SOUL), ATTR(ATTR_UNHIDE), END);
    AT(148, OBJ(D_SOUL + 1), ATTR(ATTR_UNHIDE), END);
    AT(149, OBJ(D_SOUL + 2), ATTR(ATTR_UNHIDE), END);
    AT(150, OBJ(D_SOUL + 3), ATTR(ATTR_UNHIDE), END);
    AT(151, OBJ(D_SOUNDS), ATTR(ATTR_SOUND), 2, ATTR(ATTR_START), END);
    AT(152, OBJ(D_SOUNDS), ATTR(ATTR_SOUND), 3, ATTR(ATTR_START), END);
    AT(160, SOUL_TO(D_SOUL, 121));
    AT(161, SOUL_TO(D_SOUL + 1, 122));
    AT(162, SOUL_TO(D_SOUL + 2, 123));
    AT(163, SOUL_TO(D_SOUL + 3, 124));
    if (stranger)
    {
        AT(170, OBJ(D_DUMAH), ATTR(ATTR_HIDE), END);
    }
    AT(180, TIMER(4));
    AT(182, CAMERA(ATTR_SMOOTH), NUM(0), SET);
    AT(183, CAMERA(ATTR_SPLINE0), OBJ(D_CAMERA), SET);
    AT(184, CAMERA_TARGET(D_CAMERA + 1));
    AT(185, CAMERA_START);
    AT(200, RAZIEL(ATTR_HOSTINSTANCE), OBJ(D_HOST), SET);
    AT(201, RAZIEL(ATTR_ANIMATION), NUM(3), SET);
    AT(202, RAZIEL(ATTR_START), END);
    AT(206, CAMERA(ATTR_SPLINE0), OBJ(D_CAMERA + 2), SET);
    AT(207, CAMERA_TARGET(D_CAMERA + 3));
    AT(208, CAMERA_START);
    AT(215, OBJ(D_SOUL), ATTR(ATTR_HIDE), END);
    AT(216, OBJ(D_SOUL + 1), ATTR(ATTR_HIDE), END);
    AT(217, OBJ(D_SOUL + 2), ATTR(ATTR_HIDE), END);
    AT(218, OBJ(D_SOUL + 3), ATTR(ATTR_HIDE), END);
    AT(223, EFFECT(D_FLASH, 6));
    AT(236, RAZIEL(ATTR_ANIMATION), NUM(9), SET);
    AT(238, RAZIEL(ATTR_PLAYLOOP), END);
    AT(239, TIMER(12));
    AT(243, RAZIEL(ATTR_ANIMATION), NUM(8), SET);
    AT(245, RAZIEL(ATTR_START), END);
    AT(253, TIMER(14));
    AT(255, OBJ(D_DUMAH), ATTR(ATTR_HIDE), END);
    AT(256, DONE);
}

/* nighta4: event -1 starts sound 3 of its second sound marker. `magic` is
 * the first byte of that marker's sound data. With `stranger` a block of the
 * scene has Dumah in it. */
static void make_dumah(int magic, int stranger)
{
    static const struct { const char *name; short num; } prop[D_OBJECTS - D_SOUL] =
    {
        { "walsoul", 1 }, { "walsoul", 2 }, { "walsoul", 3 }, { "walsoul", 4 }, { "comblst", 1 }, { "comblst", 2 }, { "boshost", 0 },
        { "campath", 36 }, { "campath", 37 }, { "campath", 38 }, { "campath", 39 }, { "dumah", 0 }
    };
    Image *im = &images[DUMAH_INDEX];
    long objects[D_OBJECTS], list;

    level(im, unit_name[DUMAH_INDEX], 1);
    list = sound_markers(im, 2);
    sound_marker(im, list, 0, DUMAH_OTHER_ID, NULL, 0);
    sound_marker(im, list, 1, DUMAH_SOUND_ID, sound_data, sizeof(sound_data));
    im->body[get32(im->body + list + sizeof(SFXMkr))] = (unsigned char)magic;
    objects[0] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DUMAH_OTHER_ID);
    objects[D_SOUNDS] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DUMAH_SOUND_ID);
    /* Raziel's marker, and a soul with 15 keys: 14 frames for 12 keys, 32 to
     * frame 200, then the dash. Key i is i * 100 from the circle's middle. */
    intro(im, "marker", 3, 1, 1000, 2000, 3000);
    for (int i = 0; i < COUNT(prop); i++)
    {
        path_intro(im, prop[i].name, prop[i].num, DUMAH_ID + i);
        objects[D_SOUL + i] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DUMAH_ID + i);
    }
    make_dumah_scene(stranger);
    scene(im, -1, objects, D_OBJECTS, dumah_words, dumah_count);
    {
        long multi = (long)get32(im->body + im->intros[1] + offsetof(Intro, multiSpline));
        long path = reserve(im, sizeof(Spline)), keys = reserve(im, soul_keys * (long)sizeof(SplineKey));

        pointer(im, multi, path);
        pointer(im, path, keys);
        put16(im->body + path + offsetof(Spline, numkeys), (unsigned int)soul_keys);
        for (int i = 0; i < soul_keys; i++)
        {
            long key = keys + i * (long)sizeof(SplineKey);

            put16(im->body + key, (unsigned int)((i == 0) ? soul_first : (i == 1) ? 28 - soul_first : (i < 12) ? 14 : (i == 12) ? 32 : (i == 13) ? soul_waits : 0));
            put16(im->body + key + 2, (unsigned int)(1000 - 4327 + i * 100));
            put16(im->body + key + 4, (unsigned int)(2000 + 117 - i * 100));
            put16(im->body + key + 6, (unsigned int)(3000 + i * 10));
        }
    }
    finish(im);
}

/* skinnr1 or nighta5: its first sound marker is the scene's. The UniqueID is
 * another one on the July disc. */
static void make_donor(int index, const unsigned char *data, long size)
{
    Image *im = &images[index];
    long list;

    level(im, unit_name[index], 1);
    list = sound_markers(im, 2);
    sound_marker(im, list, 0, 3530 + index, data, size);
    sound_marker(im, list, 1, 3520 + index, sound_data, sizeof(sound_data));
    finish(im);
}

/* a .snf: its header, the count of sfx, their IDs and one zero ID */
static void snf(int file, int first, int second, int third)
{
    unsigned char *p = sounds[file - SNF_FILE].data;
    int count = (third != 0) ? 3 : 2;

    put16(p + 0x0A, (unsigned int)count);
    put16(p + 0x14, (unsigned int)first);
    put16(p + 0x16, (unsigned int)second);
    put16(p + 0x18, (unsigned int)third);
    sounds[file - SNF_FILE].size = (0x14 + (count + 1) * 2 + 3) & ~3L;
}

/* One more sfx for a .smf: a record of 24 bytes with its ID and the size of
 * its wave, then the wave. `fill` is each other byte. */
static void smf(int file, int id, int wave, int fill)
{
    unsigned char *p = sounds[file - SNF_FILE].data;
    long at = (sounds[file - SNF_FILE].size != 0) ? sounds[file - SNF_FILE].size : 16;

    CHECK(at + 24 + wave <= (long)sizeof(sounds[0].data));
    put16(p + 8, get16(p + 8) + 1);
    memset(p + at, fill, (size_t)(24 + wave));
    put16(p + at, (unsigned int)id);
    put32(p + at + 0x14, (unsigned long)wave);
    sounds[file - SNF_FILE].size = at + 24 + wave;
}

enum { SHARED_RECORD = 16 + 24 + 8 + 24 + 12, SHARED_RECORD_SIZE = 24 + 4, DUMAH_RECORD = 16 + 24 + 8, DUMAH_RECORD_SIZE = 24 + 12 };

static void make_images(void)
{
    make_arena(AS_THE_DISC);
    make_others();
    make_dumah(0xBE, 0);
    make_donor(ROCK_INDEX, rock_data, sizeof(rock_data));
    make_donor(RUSH_INDEX, rush_data, sizeof(rush_data));
    make_object(14);
    make_turelim();
    memset(sounds, 0, sizeof(sounds));
    snf(TURELIM_SNF_FILE, 75, 41, 0);
    smf(TURELIM_SMF_FILE, 75, 4, 0x11);
    /* nighta4's two headers: the builder gives them to mrlock6's bank */
    snf(DUMAH_SNF_FILE, 900, DUMAH_SFX, SHARED_SFX);
    memcpy(sounds[DUMAH_SNF_FILE - SNF_FILE].data, "FNSa\0\1\x78", 8);
    smf(DUMAH_SMF_FILE, 900, 8, 0x33);
    smf(DUMAH_SMF_FILE, DUMAH_SFX, 12, 0x44);
    smf(DUMAH_SMF_FILE, SHARED_SFX, 4, 0x55);
    memcpy(sounds[DUMAH_SMF_FILE - SNF_FILE].data, "FMSa\0\1\x78", 8);
    snf(ROCK_SNF_FILE, 900, ROCK_SFX, 0);
    smf(ROCK_SMF_FILE, ROCK_SFX, 8, 0x66);
    snf(RUSH_SNF_FILE, 900, RUSH_SFX, 0);
    smf(RUSH_SMF_FILE, RUSH_SFX, 4, 0x77);
    missing_file = -1;
    cut_file = -1;
}

/* --- the builder's files --- */

static const char *const read_paths[FILE_COUNT] =
{
    UNCUT_TUREL_MRLOCK6, UNCUT_TUREL_MRLOCK13, UNCUT_TUREL_MRLOCK5, UNCUT_TUREL_MRLOCK11, UNCUT_TUREL_NIGHTA4,
    UNCUT_TUREL_SKINNR1, UNCUT_TUREL_NIGHTA5, UNCUT_TUREL_MORBOSS, UNCUT_TUREL_TURELIM, UNCUT_TUREL_TURELIM_SNF, UNCUT_TUREL_TURELIM_SMF,
    UNCUT_TUREL_NIGHTA4_SNF, UNCUT_TUREL_NIGHTA4_SMF, UNCUT_TUREL_SKINNR1_SNF, UNCUT_TUREL_SKINNR1_SMF, UNCUT_TUREL_NIGHTA5_SNF, UNCUT_TUREL_NIGHTA5_SMF
};
static const char *const made_paths[OUT_COUNT] =
{
    UNCUT_TUREL_MRLOCK6, UNCUT_TUREL_MRLOCK13, UNCUT_TUREL_MRLOCK5, UNCUT_TUREL_MRLOCK11, UNCUT_TUREL_MORBOSS,
    UNCUT_TUREL_SNF, UNCUT_TUREL_SMF, UNCUT_TUREL_MRLOCK6_SNF, UNCUT_TUREL_MRLOCK6_SMF
};

static struct
{
    unsigned char *data;
    long size;
} built[OUT_COUNT];
static int added;

static unsigned char *file_of(const Image *im, long *size)
{
    long table = ((im->count + 512) / 512) * 512 * 4;
    unsigned char *file = calloc(1, (size_t)(table + im->size));

    put32(file, (unsigned long)im->count);
    for (int i = 0; i < im->count; i++)
    {
        put32(file + 4 + 4 * i, (unsigned long)im->relocs[i]);
    }
    memcpy(file + table, im->body, (size_t)im->size);
    *size = table + im->size;
    return file;
}

static int file_number(const char *const *paths, int count, const char *path)
{
    int i = 0;

    while (i < count && strcmp(path, paths[i]) != 0)
    {
        i++;
    }
    CHECK(i < count);
    return i;
}

static unsigned char *read_file(void *ctx, const char *path, long *size)
{
    int i = file_number(read_paths, FILE_COUNT, path);
    unsigned char *file;

    CHECK(ctx == built);
    if (i == missing_file)
    {
        *size = 64;     /* a reader that tells a size and gives no data */
        return NULL;
    }
    if (i < SNF_FILE)
    {
        file = file_of(&images[i], size);
        if (i == cut_file)
        {
            *size = 2;
        }
        return file;
    }
    *size = sounds[i - SNF_FILE].size;
    file = malloc((size_t)*size + 1);
    memcpy(file, sounds[i - SNF_FILE].data, (size_t)*size);
    return file;
}

static void add_file(void *ctx, const char *path, const unsigned char *data, long size)
{
    int i = file_number(made_paths, OUT_COUNT, path);

    CHECK(ctx == built);
    free(built[i].data);
    built[i].data = malloc((size_t)size);
    memcpy(built[i].data, data, (size_t)size);
    built[i].size = size;
    added++;
}

static int build(char *report, size_t size)
{
    added = 0;
    return uncut_turel_scene(read_file, add_file, built, report, size);
}

/* --- the game around the event code --- */

enum { TUREL_PROP, CHUNK_PROP, GATE_A_PROP, GATE_B_PROP, SOUL_PROP, SOUL_2_PROP, SOUL_3_PROP, SOUL_4_PROP, BLAST_PROP, FLASH_PROP, POSE_PROP, INSTANCES, EFFECTS = 16, VOICE_FRAMES = 170, REWARD_FRAMES = 493 };

static Level *levels[UNIT_COUNT];
static void *buffers[UNIT_COUNT];
static void *old_buffers[UNIT_COUNT];
static Instance raziel;
static Instance props[INSTANCES];
static Object prop_object;
static ObjectEffect effects[EFFECTS];
static G2AnimKeylist *no_keylist;
static InstanceList instance_list;
static SplineDef spline_def;
static int voice_frames;
static int waited;
static int place[3];            /* the last SetPositionData */
static char trace[8192];

/* one line of the trace, after the frames that passed since the last one */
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

    if (instance == &raziel)
    {
        return "raziel";
    }
    snprintf(name, sizeof(name), "%s#%ld", instance->intro->name, instance->intro->intronum);
    return name;
}

/* the intro that owns a camera path's MultiSpline */
static const char *path_of(MultiSpline *multi)
{
    static char name[2][32];
    static int turn;

    turn ^= 1;
    strcpy(name[turn], "-");
    for (int u = 0; u < UNIT_COUNT && multi != NULL; u++)
    {
        for (int i = 0; levels[u] != NULL && i < levels[u]->numIntros; i++)
        {
            if (levels[u]->introList[i].multiSpline == multi)
            {
                snprintf(name[turn], sizeof(name[turn]), "%s#%ld", levels[u]->introList[i].name, levels[u]->introList[i].intronum);
            }
        }
    }
    return name[turn];
}

/* the marker of a sound, and the sound's number */
static const char *sound_of(SoundInstance *soundInst)
{
    static char name[32];

    for (int u = 0; u < UNIT_COUNT; u++)
    {
        for (int i = 0; i < levels[u]->NumberOfSFXMarkers; i++)
        {
            SFXMkr *marker = &levels[u]->SFXMarkerList[i];

            if (soundInst >= marker->sfxTbl && soundInst < marker->sfxTbl + 4)
            {
                snprintf(name, sizeof(name), "%ld %d", marker->uniqueID, (int)(soundInst - marker->sfxTbl));
                return name;
            }
        }
    }
    CHECK(!"a sound of no marker");
    return NULL;
}

static Intro *find_intro(int unit, long id)
{
    for (int i = 0; i < levels[unit]->numIntros; i++)
    {
        if (levels[unit]->introList[i].UniqueID == id)
        {
            return &levels[unit]->introList[i];
        }
    }
    return NULL;
}

static Event *find_event(int unit, int number)
{
    EventPointers *events = levels[unit]->PuzzleInstances;

    for (int i = 0; i < events->numPuzzles; i++)
    {
        if (events->eventInstances[i]->eventNumber == number)
        {
            return events->eventInstances[i];
        }
    }
    return NULL;
}

/* A built file, loaded as the game loads a level: relocated in place, the
 * body moved to the start. Every pointer the loader resolved must land in
 * the level. */
static void load_unit(int unit)
{
    long size = built[unit].size, table, count, offset;
    unsigned char *file = built[unit].data;
    intptr_t *data, *moved;

    count = (long)get32(file);
    data = malloc((size_t)size);
    memcpy(data, file, (size_t)size);
    table = LOAD_RelocBinaryData(data, size);
    CHECK(table == ((count + 512) / 512) * 512 * 4);
    for (long i = 0; i < count; i++)
    {
        uintptr_t target = *(uintptr_t *)((char *)data + get32(file + 4 + 4 * i));
        CHECK(target >= (uintptr_t)data && target <= (uintptr_t)data + (uintptr_t)(size - table));
    }
    /* The level's events move to a copy, as MEMPACK_RelocateAreaType moves a
     * level. A list, an object or a script that two events share moves two
     * times, and the scripts then fail. */
    moved = malloc((size_t)size);
    memcpy(moved, data, (size_t)size);
    offset = (long)((char *)moved - (char *)data);
    levels[unit] = (Level *)moved;
    levels[unit]->PuzzleInstances = (EventPointers *)((char *)levels[unit]->PuzzleInstances + offset);
    EVENT_UpdatePuzzlePointers(levels[unit]->PuzzleInstances, offset);
    for (int i = 0; i < ((Level *)data)->PuzzleInstances->numPuzzles; i++)
    {
        memset(((Level *)data)->PuzzleInstances->eventInstances[i], 0xEE, sizeof(Event));     /* the old events */
    }
    buffers[unit] = moved;
    old_buffers[unit] = data;       /* the intros and the terrain stay here */
    CHECK(levels[unit]->streamUnitID == images[unit].unit);
}

/* The four units as loaded stream units, with an instance for each prop of
 * the scripts. Raziel is in mrlock6, and Turel is an instance of mrlock13. */
static void start_game(void)
{
    static const struct { int unit; long id; } prop[INSTANCES] =
    {
        { BELOW_INDEX, TUREL_ID }, { ARENA_INDEX, CHUNK_ID }, { ARENA_INDEX, GATE_A_ID }, { ARENA_INDEX, GATE_B_ID },
        { ARENA_INDEX, SOUL_ID }, { ARENA_INDEX, SOUL_ID + 1 }, { ARENA_INDEX, SOUL_ID + 2 }, { ARENA_INDEX, SOUL_ID + 3 },
        { ARENA_INDEX, BLAST_ID }, { ARENA_INDEX, FLASH_ID }, { ARENA_INDEX, POSE_ID },
    };

    memset(&StreamTracker, 0, sizeof(StreamTracker));
    memset(&gameTrackerX, 0, sizeof(gameTrackerX));
    memset(&theCamera, 0, sizeof(theCamera));
    memset(&raziel, 0, sizeof(raziel));
    memset(props, 0, sizeof(props));
    memset(&instance_list, 0, sizeof(instance_list));
    trace[0] = 0;
    voice_frames = 0;
    waited = 0;
    prop_object.numberOfEffects = EFFECTS;
    prop_object.effectList = effects;
    prop_object.animList = &no_keylist;     /* an object with animations */
    gameTrackerX.playerInstance = &raziel;
    gameTrackerX.instanceList = &instance_list;
    gameTrackerX.timeMult = 4096;
    gameTrackerX.debugFlags = 0x80000;      /* voices on */
    raziel.currentStreamUnitID = images[ARENA_INDEX].unit;
    raziel.object = &prop_object;
    EVENT_Init();

    for (int u = 0; u < UNIT_COUNT; u++)
    {
        free(buffers[u]);
        free(old_buffers[u]);
        load_unit(u);
        StreamTracker.StreamList[u].used = 2;
        StreamTracker.StreamList[u].StreamUnitID = images[u].unit;
        StreamTracker.StreamList[u].level = levels[u];
        /* an intro with no object, as LoadLevelObjects (STREAM.c) marks the
         * markers and the camera paths (the props lose the mark below) */
        for (int i = 0; i < levels[u]->numIntros; i++)
        {
            levels[u]->introList[i].flags |= 0x4000;
            levels[u]->introList[i].position.z += (u == ARENA_INDEX) ? unit_z : 0;
        }
    }
    for (int i = 0; i < INSTANCES; i++)
    {
        Intro *in = find_intro(prop[i].unit, prop[i].id);

        CHECK(in != NULL);
        in->flags &= ~0x4000;
        props[i].intro = in;
        props[i].introUniqueID = in->UniqueID;
        props[i].object = &prop_object;
        props[i].currentStreamUnitID = images[prop[i].unit].unit;
        props[i].flags = (in->flags & 0x80) ? 0x800 : 0;      /* INSTANCE_IntroduceInstance */
        props[i].next = (i + 1 < INSTANCES) ? &props[i + 1] : NULL;
    }
    instance_list.first = props;
    for (int u = 0; u < UNIT_COUNT; u++)
    {
        EVENT_AddStreamToInstanceList(&StreamTracker.StreamList[u]);
    }
    for (int i = 0; i < levels[ARENA_INDEX]->terrain->numBSPTrees; i++)
    {
        levels[ARENA_INDEX]->terrain->BSPTreeArray[i].globalOffset.z = unit_z;
    }
    levels[ARENA_INDEX]->waterZLevel = LOADED_Z + unit_z;
}

/* `frames` of the game's event processing. The game moves the water before the
 * scripts (GAMELOOP_Process), so its first step comes one frame later there. */
static void run(int frames)
{
    for (int f = 0; f < frames; f++)
    {
        for (int u = 0; u < UNIT_COUNT; u++)
        {
            EVENT_ProcessEvents(levels[u]->PuzzleInstances, levels[u]);
        }
        EVENT_DoProcess();
        /* PLAYTO gives an instance its last frame. The line comes after the
         * frame's other lines. */
        for (int i = 0; i < INSTANCES; i++)
        {
            if (props[i].targetFrame != 0)
            {
                note("play %s to %d", name_of(&props[i]), props[i].targetFrame);
                props[i].targetFrame = 0;
            }
        }
        voice_frames -= (voice_frames > 0);
        waited++;
    }
}

static void expect(const char *expected)
{
    if (strcmp(trace, expected) != 0)
    {
        fprintf(stderr, "%s %s: the trace is\n%s", VARIANT, scenario, trace);
    }
    CHECK(strcmp(trace, expected) == 0);
    trace[0] = 0;
    waited = 0;
}

/* the builder's files from fresh images with `change`, loaded */
static void build_and_start(const char *name, void (*change)(void))
{
    scenario = name;
    make_images();
    if (change != NULL)
    {
        change();
    }
    CHECK(build(NULL, 0) == 1);
    start_game();
}

static BSPTree *tree(int id)
{
    return &levels[ARENA_INDEX]->terrain->BSPTreeArray[id];
}

/* one frame with the level's two load signals, as a load of the unit gives them */
static void load_arena(void)
{
    levels[ARENA_INDEX]->startUnitLoadedSignal->flags |= 0x1;
    levels[ARENA_INDEX]->startUnitMainSignal->flags |= 0x1;
    run(1);
    levels[ARENA_INDEX]->startUnitLoadedSignal->flags &= ~0x1;
    levels[ARENA_INDEX]->startUnitMainSignal->flags &= ~0x1;
}

/* the pillars of `mask` are broken, and the others stand */
static void break_pillars(int mask)
{
    for (int i = 0; i < 4; i++)
    {
        tree(PILLAR_TREE + i)->flags = (mask & (1 << i)) ? 0x203 : 0x200;
    }
}

/* --- what the builder made --- */

#define REFUSAL "the scripts of mrlock6 or the scene's sounds and souls on the disc aren't as expected"
#define OBJECT_REFUSAL "the clips or the combat data of morboss or morlock aren't as expected"

/* The nine files. Each unit names the Turelim music, and its other data
 * loads as before. Turel's bank is the Turelim's. */
static void check_build(void)
{
    char report[256];

    scenario = "the nine files";
    make_images();
    CHECK(build(report, sizeof(report)) == 1 && added == OUT_COUNT);
    CHECK(strcmp(report, "the Turelim music in mrlock6, mrlock13, mrlock5 and mrlock11, the fight's music after his scene, "
                         "the Turelim's sounds for Turel, his ways through mrlock6, the fight's end in mrlock6 with its water and sounds") == 0);
    for (int i = 0; i < 2; i++)
    {
        CHECK(built[TUREL_SNF_OUT + i].size == sounds[i].size &&
              memcmp(built[TUREL_SNF_OUT + i].data, sounds[i].data, (size_t)sounds[i].size) == 0);
    }
    /* the three other units: the old body with one more pointer, the music's */
    for (int u = BELOW_INDEX; u < UNIT_COUNT; u++)
    {
        const Image *im = &images[u];
        const unsigned char *body = built[u].data + ((im->count + 1 + 512) / 512) * 512 * 4;
        long music = offsetof(Level, dynamicMusicName);

        CHECK((int)get32(built[u].data) == im->count + 1 && (long)get32(body + music) >= im->size);
        CHECK(memcmp(body, im->body, (size_t)music) == 0 &&
              memcmp(body + music + 4, im->body + music + 4, (size_t)(im->size - music - 4)) == 0);
    }
    start_game();
    for (int u = 0; u < UNIT_COUNT; u++)
    {
        CHECK(strcmp(levels[u]->dynamicMusicName, "ml") == 0);
    }
    CHECK(find_intro(BELOW_INDEX, TUREL_ID) != NULL && levels[BELOW_INDEX]->numIntros == 1);
}

/* His clips have the sounds as the game's animation code reads them
 * (_G2AnimSection_TriggerEffects), and the rest of the file is the old one */
static void check_clip_sounds(void)
{
    static const struct
    {
        int clip;
        struct { int key, from, sound; } sound[5];      /* a sound of the Turelim's clip */
    } clips[] =
    {
        { 0, { { 1, 0, 1 }, { 1, 0, 0 }, { 20, 0, 3 }, { 20, 0, 2 } } },
        { 2, { { 9, 14, 1 }, { 9, 14, 0 } } },
        { 4, { { 8, 4, 1 } } },
        { 5, { { 8, 4, 1 } } },
        { 8, { { 4, 19, 0 } } },
        { 10, { { 15, 28, 0 }, { 15, 28, 1 } } },
    };
    enum { WALK = 0, ROW_START = 3 };       /* the walk loops. The rows of his data start their clips at key 3 */
    const Image *im = &images[OBJECT_INDEX];
    int count = COUNT(clips), next = 0;
    const unsigned char *file = built[OBJECT_OUT].data, *body = file + ((im->count + count + 512) / 512) * 512 * 4;
    long list = (long)get32(body + offsetof(Object, animList));

    scenario = "the sounds of his clips";
    CHECK((int)get32(file) == im->count + count);
    for (int i = 0; i < 14; i++)
    {
        const unsigned char *clip = body + get32(body + list + i * 4);
        long at = (long)get32(clip + offsetof(G2AnimKeylist, fxList));

        CHECK((int)get16(clip + offsetof(G2AnimKeylist, keyCount)) == 100 + i);
        if (next == count || clips[next].clip != i)
        {
            CHECK(at == 0);
            continue;
        }
        CHECK(at >= im->size && !(at & 3));
        for (int k = 0; clips[next].sound[k].key != 0; k++)
        {
            const G2AnimFxHeader *fx = (const G2AnimFxHeader *)(body + at);
            const AnimSoundData *sound = (const AnimSoundData *)&fx[1];
            int from = clips[next].sound[k].from, n = clips[next].sound[k].sound;

            CHECK(fx->type == 0 && (fx->sizeAndSection & 0xF) == 0 && (fx->sizeAndSection & 0xF0) >> 2 == 12);
            /* a clip that plays one time has only the sounds after its first key */
            CHECK(i == WALK || fx->keyframeID > ROW_START);
            CHECK(fx->keyframeID == clips[next].sound[k].key && sound->sfxToneID == TURELIM_SFX(from, n) &&
                  sound->volume == TURELIM_VOLUME(from, n) && sound->pitch == TURELIM_PITCH(from, n) &&
                  sound->minVolDistance == 14000);
            at += 12;
        }
        CHECK(((const G2AnimFxHeader *)(body + at))->type == -1);
        next++;
    }
    CHECK(next == count);
}

/* His kind with no evade weight gets the weights and the range of the grown
 * Turelim, and nothing else of it. The other kind keeps its own. */
static void check_evade(void)
{
    const Image *im = &images[OBJECT_INDEX];
    const unsigned char *file = built[OBJECT_OUT].data, *body = file + (get32(file) + 512) / 512 * 512 * 4;
    long subs = (long)get32(im->body + get32(im->body + offsetof(Object, data)) + offsetof(MonsterAttributes, subAttributesList));

    scenario = "his evade weights";
    for (int i = 1; i < COUNT(turel_combat); i++)
    {
        MonsterCombatAttributes expected = turel_combat[i];
        long at = (long)get32(im->body + get32(im->body + subs + i * 4) + offsetof(MonsterSubAttributes, combatAttributes));

        if (i == 1)
        {
            memcpy(expected.evadeProbability, turelim_combat[1].evadeProbability, sizeof(expected.evadeProbability));
            expected.enemyAttackRange = turelim_combat[1].enemyAttackRange;
        }
        CHECK(memcmp(body + at, &expected, sizeof(expected)) == 0);
    }
}

/* the ways of Turel through the arena: each marker is his, not the shared
 * planner's, and leads to the first one in the end */
static void check_ways(void)
{
    const Level *arena = levels[ARENA_INDEX];

    scenario = "Turel's ways";
    CHECK(arena->NumberOfPlanMarkers == 10);
    for (int i = 0; i < arena->NumberOfPlanMarkers; i++)
    {
        const PlanMkr *marker = &arena->PlanMarkerList[i];
        int at = i, steps = 0;

        CHECK((marker->id & 0xF000) == 0x1000);
        while (at != 0)
        {
            at = arena->PlanMarkerList[at].id & 0xFFF;
            CHECK(at < arena->NumberOfPlanMarkers && ++steps < 8);
        }
    }
    CHECK((arena->PlanMarkerList[0].id & 0xFFF) == 0);
    /* the ramp, and the north shelf */
    CHECK(arena->PlanMarkerList[0].pos.x == -8800 && arena->PlanMarkerList[0].pos.y == 19800 && arena->PlanMarkerList[0].pos.z == 814);
    CHECK(arena->PlanMarkerList[3].pos.x == -8850 && arena->PlanMarkerList[3].pos.z == 957 && (arena->PlanMarkerList[3].id & 0xFFF) == 2);
    CHECK(levels[BELOW_INDEX]->NumberOfPlanMarkers == 0);
}

/* Turel's scene ends with the fight's music statement before Raziel gets control */
static void check_intro_music(void)
{
    build_and_start("the music after Turel's scene", NULL);
    /* the script's count has the seven words of the statement */
    CHECK(find_event(ARENA_INDEX, -2)->actionList[0]->sizeOfPcodeStream == 17 + 7);
    find_event(ARENA_INDEX, -2)->processingPuppetShow = 1;      /* as a CALL */
    run(40);
    expect("wait 29\n"
           "music 13\n"
           "post raziel 4000e 0\n");
}

/* a point of an intro's path from `base`, as the game's spline code reads it */
static void check_point(Intro *in, int frame, const short *base, int x, int y, int z)
{
    Spline *path = in->multiSpline->positional;
    SVector point;

    CHECK(SplineSetDef2FrameNumber(path, &spline_def, frame) == 0 && SplineGetData(path, &spline_def, &point) != 0);
    CHECK(abs(point.x - base[0] - x) <= 1 && abs(point.y - base[1] - y) <= 1 && abs(point.z - base[2] - z) <= 1);
}

/* The new intros, as the game's loader reads them. Each place is from the
 * ledge's marker. The four souls start hidden over the open place and end
 * over the ledge. Between them they take the path of nighta4's soul, at 6/10,
 * turned, around another middle. */
static void check_intros(void)
{
    static const struct
    {
        long id;
        int num;
        short at[3];
    } camera[] =
    {
        { LINE_CAMERA_ID, 41, { 749, -292, 427 } }, { LINE_TARGET_ID, 42, { 0, 0, 337 } },
        { HOLE_CAMERA_ID, 43, { -301, 208, 427 } }, { HOLE_TARGET_ID, 44, { 4849, 1758, 1227 } },
        { FALL_CAMERA_ID, 45, { 900, 1700, 900 } }, { FALL_TARGET_ID, 46, { 4400, 1100, 300 } },
        { DEATH_CAMERA_ID, 47, { 6600, -900, 200 } },
        { ORBIT_TARGET_ID, 50, { 3300, 0, 600 } },
    };
    /* the moving cameras: a point at each frame */
    static const struct
    {
        long id;
        int num, frame;
        short at[3];
    } moving[] =
    {
        /* still in the swim, then down with his body, to the end of the sink */
        { DEATH_TARGET_ID, 48, 0, { 2800, -120, -580 } }, { DEATH_TARGET_ID, 48, 115, { 2800, -120, -580 } },
        { DEATH_TARGET_ID, 48, 120, { 2800, -120, -580 } }, { DEATH_TARGET_ID, 48, 190, { 3600, 20, -1000 } },
        /* the camera goes to the ceiling before it breaks */
        { NEAR_CAMERA_ID, 55, 0, { 0, 420, 480 } }, { NEAR_CAMERA_ID, 55, 45, { 1300, 760, 730 } },
        { ORBIT_CAMERA_ID, 49, 0, { 6000, -1200, 250 } }, { ORBIT_CAMERA_ID, 49, 250, { 5900, -1100, 200 } },
        { DASH_CAMERA_ID, 51, 0, { 3300, 500, 1100 } }, { DASH_CAMERA_ID, 51, 35, { 2100, 700, 850 } },
        { DASH_CAMERA_ID, 51, 70, { 1300, 650, 700 } }, { DASH_CAMERA_ID, 51, 150, { 850, 500, 600 } },
        { DASH_CAMERA_ID, 51, 300, { 1050, 600, 600 } }, { DASH_TARGET_ID, 52, 0, { 0, 0, 450 } },
        { DASH_TARGET_ID, 52, 30, { 0, 0, 280 } }, { DASH_TARGET_ID, 52, 70, { 0, 0, 330 } }, { DASH_TARGET_ID, 52, 130, { 0, 0, 470 } },
        { DASH_TARGET_ID, 52, 220, { 0, 0, 470 } }, { DASH_TARGET_ID, 52, 250, { 0, 0, 240 } },
        { WIDE_CAMERA_ID, 53, 0, { 2600, -1000, 500 } }, { WIDE_CAMERA_ID, 53, 150, { 2600, 900, 500 } },
        { HIGH_CAMERA_ID, 54, 0, { 1700, 500, 1400 } }, { HIGH_CAMERA_ID, 54, 120, { 1500, 250, 1000 } },
    };
    static const struct
    {
        long id;
        const char *name;
        int num;
        short at[3];
    } prop[] =
    {
        { OPEN_ID, "marker", 10, { 3599, -442, -1268 } }, { DROWN_ID, "marker", 11, { 4300, -150, -1268 } },
        { TURN_ID, "marker", 12, { 5200, -800, -1268 } }, { BLAST_ID, "comblst", 1, { 3840, 45, -1100 } },
        { FLASH_ID, "comblst", 2, { 0, 0, 54 } }, { POSE_ID, "boshost", 0, { 0, 0, 0 } },
        { SOUL_ID, "walsoul", 1, { 3840, 45, -1150 } }, { SOUL_ID + 1, "walsoul", 2, { 3840, 45, -1150 } },
        { SOUL_ID + 2, "walsoul", 3, { 3840, 45, -1150 } }, { SOUL_ID + 3, "walsoul", 4, { 3840, 45, -1150 } },
    };
    Intro *soul;
    char *names;

    build_and_start("the new intros", NULL);
    CHECK(levels[ARENA_INDEX]->numIntros == images[ARENA_INDEX].introCount + 25);
    CHECK(levels[ARENA_INDEX]->terrain->numIntros == levels[ARENA_INDEX]->numIntros);
    CHECK(levels[ARENA_INDEX]->terrain->introList == levels[ARENA_INDEX]->introList);

    for (int i = 0; i < COUNT(prop); i++)
    {
        Intro *in = find_intro(ARENA_INDEX, prop[i].id);

        scenario = prop[i].name;
        CHECK(in != NULL && strcmp(in->name, prop[i].name) == 0 && in->intronum == prop[i].num);
        CHECK(in->position.x == ledge_place[0] + prop[i].at[0] && in->position.y == ledge_place[1] + prop[i].at[1] &&
              in->position.z == ledge_place[2] + prop[i].at[2] + unit_z);
        CHECK((strcmp(prop[i].name, "walsoul") == 0) ? in->flags == 0x80 : (in->flags & ~0x4000) == 0);
        CHECK(in->rotation.x == 0 && in->rotation.y == 0 && in->rotation.z == (((prop[i].id == OPEN_ID) || (prop[i].id == TURN_ID)) ? -1104 : (prop[i].id == DROWN_ID) ? -1718 : 0));
    }

    for (int i = 0; i < 4; i++)
    {
        soul = find_intro(ARENA_INDEX, SOUL_ID + i);
        CHECK(soul->multiSpline->positional->numkeys == 15);
        check_point(soul, 0, ledge_place, 3840, 45, -1150);
        check_point(soul, 14, ledge_place, 3900 - 60, 60, 10);
        check_point(soul, 14 * 12, ledge_place, 3900 - 720, 720, 120);
        check_point(soul, 200, ledge_place, 3900 - 780, 780, 130);
        check_point(soul, 250, ledge_place, 0, 0, 339);
    }
    for (int i = 0; i < COUNT(moving); i++)
    {
        Intro *in = find_intro(ARENA_INDEX, moving[i].id);

        CHECK(in != NULL && strcmp(in->name, "campath") == 0 && in->intronum == moving[i].num);
        CHECK((in->flags & ~0x4000) == 0x10000);
        check_point(in, moving[i].frame, ledge_place, moving[i].at[0], moving[i].at[1], moving[i].at[2]);
    }

    for (int i = 0; i < COUNT(camera); i++)
    {
        Intro *in = find_intro(ARENA_INDEX, camera[i].id);

        scenario = "a camera";
        CHECK(in != NULL && strcmp(in->name, "campath") == 0 && in->intronum == camera[i].num);
        CHECK((in->flags & ~0x4000) == 0x10000);    /* start_game adds 0x4000 */
        check_point(in, 0, ledge_place, camera[i].at[0], camera[i].at[1], camera[i].at[2]);
        check_point(in, 1, ledge_place, camera[i].at[0], camera[i].at[1], camera[i].at[2]);
    }

    names = levels[ARENA_INDEX]->objectNameList;
    CHECK(strcmp(names, "raziel") == 0 && strcmp(names + 16, "walsoul") == 0 && strcmp(names + 32, "comblst") == 0 &&
          strcmp(names + 48, "boshost") == 0 && (unsigned char)names[64] == 255);
}

/* mrlock6 gets three sound markers: nighta4's at the ledge, and the first
 * ones of skinnr1 and nighta5 at the ceiling's hole. Its bank has nighta4's
 * two headers, and the sfx of the markers that the donors' banks have. */
static void check_sounds(void)
{
    static const struct { long id; const unsigned char *data; long size; short at[3]; } markers[] =
    {
        { SOUND_ID, sound_data, sizeof(sound_data), { 0, 0, 0 } },
        { ROCK_SOUND_ID, rock_data, sizeof(rock_data), { 4849, 1758, 1227 } },
        { RUSH_SOUND_ID, rush_data, sizeof(rush_data), { 4849, 1758, 1227 } }
    };
    const unsigned char *snf, *smf, *dumah = sounds[DUMAH_SMF_FILE - SNF_FILE].data;

    build_and_start("the sounds", NULL);
    CHECK(levels[ARENA_INDEX]->NumberOfSFXMarkers == COUNT(markers));
    for (int i = 0; i < COUNT(markers); i++)
    {
        SFXMkr *marker = &levels[ARENA_INDEX]->SFXMarkerList[i];

        CHECK(marker->uniqueID == markers[i].id && memcmp(marker->soundData, markers[i].data, (size_t)markers[i].size) == 0);
        CHECK(marker->pos.x == ledge_place[0] + markers[i].at[0] && marker->pos.y == ledge_place[1] + markers[i].at[1] &&
              marker->pos.z == ledge_place[2] + markers[i].at[2]);
    }

    snf = built[ARENA_SNF_OUT].data;
    CHECK(built[ARENA_SNF_OUT].size == 32 && memcmp(snf, "FNSa\0\1\x78", 8) == 0 && get16(snf + 0x0A) == 4);
    CHECK(get16(snf + 0x14) == SHARED_SFX && get16(snf + 0x16) == DUMAH_SFX && get16(snf + 0x18) == ROCK_SFX &&
          get16(snf + 0x1A) == RUSH_SFX && get16(snf + 0x1C) == 0);

    smf = built[ARENA_SMF_OUT].data;
    CHECK(built[ARENA_SMF_OUT].size == 16 + SHARED_RECORD_SIZE + DUMAH_RECORD_SIZE + 24 + 8 + 24 + 4);
    CHECK(memcmp(smf, "FMSa\0\1\x78", 8) == 0 && get16(smf + 8) == 4);
    CHECK(memcmp(smf + 16, dumah + SHARED_RECORD, SHARED_RECORD_SIZE) == 0);
    CHECK(memcmp(smf + 16 + SHARED_RECORD_SIZE, dumah + DUMAH_RECORD, DUMAH_RECORD_SIZE) == 0);
    CHECK(memcmp(smf + 16 + SHARED_RECORD_SIZE + DUMAH_RECORD_SIZE, sounds[ROCK_SMF_FILE - SNF_FILE].data + 16, 24 + 8) == 0);
}

/* The chute's faces are all clear, with more light, and sort before the rock.
 * The rock with no light gets light, and the other rock keeps its own. */
static void check_water(void)
{
    Terrain *terrain;

    build_and_start("the water and the rock", NULL);
    terrain = levels[ARENA_INDEX]->terrain;
    for (int t = 0; t < 3; t++)
    {
        static const int ids[] = { CHUTE_TREE, ROCK_TREE, ROCK_TREE + 1 };
        BSPLeaf *leaf = tree(ids[t])->startLeaves;

        for (int i = 0; i < leaf->numFaces; i++)
        {
            TFace *face = &leaf->faceList[i];
            TextureFT3 *texture = (TextureFT3 *)((char *)terrain->StartTextureList + face->textoff);

            CHECK(face->attr == 0x55 && face->sortPush == ((t == 0) ? -30 : 0));
            CHECK(texture->tpage == ((t == 0) ? 0x28 : (i == 0) ? 0x29 : 0x9));
            for (int k = 0; k < 3; k++)
            {
                TVertex *v = &terrain->vertexList[((unsigned short *)&face->face)[k]];

                CHECK(v->code == (((t == 0) || (i == 0)) ? 0x36 : 0x34));
                CHECK((t == 0) ? (v->r0 == 50 && v->g0 == 50 && v->b0 == 50) :
                      (i == 1) ? (v->r0 == 100 && v->g0 == 100 && v->b0 == 100) : (v->r0 == 72 && v->g0 == 78 && v->b0 == 72));
            }
        }
    }
}

/* the water's height over the pit's floor */
static long water_height(void)
{
    return levels[ARENA_INDEX]->waterZLevel - find_intro(ARENA_INDEX, WATER_MARKER_ID)->position.z;
}

/* The flood's height for a unit at `move` in the world, from the height
 * `start`. A script writes the low half of the height only, and the start's
 * high half is not the one of the flood's height. */
static void check_height(int move, int start)
{
    int before = unit_z;

    unit_z = move;
    build_and_start("the flood's height", NULL);
    load_arena();
    break_pillars(0xF);
    run(348);
    levels[ARENA_INDEX]->waterZLevel = start;
    run(1);
    CHECK(water_height() == 1200 / 200);
    run(199);
    CHECK(water_height() == 1200);
    unit_z = before;
}

/* The fight's end: the fourth broken pillar starts it one time, in the
 * fight only. Then the ceiling, the flood with Turel's death, the reward
 * and the two gates, in that order. */
static void check_end(void)
{
    Event *fight, *trigger;

    build_and_start("the fight's end", NULL);
    fight = find_event(ARENA_INDEX, 1);
    trigger = find_event(ARENA_INDEX, 8);
    /* Turel is an instance of mrlock13 in each scene that names him */
    for (int number = -6; number <= -4; number++)
    {
        Event *scene = find_event(ARENA_INDEX, number);
        int found = 0;

        for (int i = 0; i < scene->numInstances; i++)
        {
            EventInstanceObject *ob = (EventInstanceObject *)scene->instanceList[i];

            if (ob->id == EVENT_ID_INSTANCE && ob->introUniqueID == TUREL_ID)
            {
                CHECK(ob->unitID == images[BELOW_INDEX].unit);
                found++;
            }
        }
        CHECK(found == 1);
    }
    /* a gate's new condition is the old one with no key (7 words) */
    CHECK(find_event(ARENA_INDEX, 4)->numActions == 3 && find_event(ARENA_INDEX, 4)->conditionalList[2]->sizeOfPcodeStream == 12);
    CHECK(find_event(ARENA_INDEX, 3)->numActions == 3 && find_event(ARENA_INDEX, 3)->conditionalList[2]->sizeOfPcodeStream == 12);
    /* event 6's statements 7 to 53 one time each, and the port's words */
    CHECK(find_event(ARENA_INDEX, -4)->actionList[0]->sizeOfPcodeStream == 653);
    CHECK(fight->numActions == 2 && fight->conditionalList[0]->sizeOfPcodeStream == 8 + 9 &&
          fight->conditionalList[1]->sizeOfPcodeStream == 8 + 9);
    load_arena();
    expect("camera distance 1250\n"
           "camera smooth 45\n"
           "camera mode 4\n");
    CHECK(fight->eventVariables[0] == 1 && levels[ARENA_INDEX]->waterZLevel == LOW_Z + unit_z);
    CHECK((tree(WATER_TREE)->flags & 0x3) == 0x3 && (tree(CEILING_TREE)->flags & 0x3) == 0x3);

    for (int i = 0; i < 4; i++)
    {
        break_pillars(0xF & ~(1 << i));
        run(40);
        expect("");
    }
    break_pillars(0xF);
    fight->eventVariables[0] = 0;       /* not in the fight */
    run(40);
    expect("");
    CHECK(trigger->eventVariables[4] == 0);
    fight->eventVariables[0] = 1;

    tree(OLD_CEILING_TREE)->flags = 0;
    run(323);       /* to the frame that hides the chunks */
    /* no chunk stays in the air for the last 25 ticks of the ceiling's shot */
    CHECK((tree(CHUNK_TREE)->flags & 0x3) == 0x3 && (tree(LAST_CHUNK_TREE)->flags & 0x3) == 0x3 && (tree(WATER_TREE)->flags & 0x3) == 0x3);
    run(26);        /* to the flood's first frame */
    expect("wait 25\n"
           "broadcast 42 4000e 1\n"
           "post raziel 4000e 1\n"
           "post raziel 40014 0\n"
           "wait 1\n"
           "position raziel -9699 19192 -544\n"
           "rotation raziel 0 0 1223\n"
           "position Morboss#0 -6100 18750 -1812\n"
           "rotation Morboss#0 0 0 -1104\n"
           "camera campath#55 campath#44\n"
           "shake 45 409\n"
           "sound 6509 2 start\n"
           "wait 20\n"
           "sound 6509 2 stop\n"
           "sound 6509 2 start\n"
           "wait 10\n"
           "sound 6509 2 stop\n"
           "sound 6509 2 start\n"
           "wait 15\n"
           "camera campath#41 campath#42\n"
           "voice 304\n"
           "wait 190\n"
           "camera campath#43 campath#44\n"
           "wait 10\n"
           "sound 6509 0 start\n"
           "sound 6509 1 start\n"
           "shake 20 409\n"
           "play spldum#5 to 20\n"
           "wait 20\n"
           "spline spldum#5 frame 0\n"
           "spline spldum#5 frame 0\n"
           "spline spldum#5 frame 0\n"
           "spline spldum#5 frame 0\n"
           "spline spldum#5 frame 0\n"
           "spline spldum#5 frame 0\n"
           "spline spldum#5 frame 0\n"
           "wait 1\n"
           "sound 6509 0 stop\n"
           "sound 6509 1 stop\n"
           "sound 6509 3 start\n"
           "shake 20 4096\n"
           "play spldum#5 to 30\n"
           "wait 30\n"
           "sound 6508 0 start\n"
           "wait 26\n"
           "position Morboss#0 -4499 18392 -1812\n"
           "rotation Morboss#0 0 0 -1104\n"
           "post Morboss#0 1000017 1\n"
           "camera campath#45 campath#46\n"
           "sound 6508 1 start\n");
    CHECK(trigger->eventVariables[4] == 1 && gameTrackerX.wipeType == 11 && gameTrackerX.wipeTime == -15);
    /* the old ceiling is gone, the broken one and the chute show, and no chunk stays in the air */
    CHECK((tree(OLD_CEILING_TREE)->flags & 0x3) == 0x3 && (tree(CEILING_TREE)->flags & 0x3) == 0 &&
          (tree(CHUTE_TREE)->flags & 0x3) == 0 && (tree(CHUNK_TREE)->flags & 0x3) == 0x3 &&
          (tree(LAST_CHUNK_TREE)->flags & 0x3) == 0x3);
    /* the water shows and rises from the pit's floor, and stops under the ledge */
    CHECK((tree(WATER_TREE)->flags & 0x3) == 0 && water_height() == 1200 / 200);

    /* it is at its top in his swim, and stays there */
    run(198);
    CHECK(water_height() < 1200);
    run(1);
    CHECK(water_height() == 1200);
    run(75);
    CHECK(water_height() == 1200 && tree(WATER_TREE)->localOffset.z == 1200 && tree(WATER_TREE)->globalOffset.z == unit_z + 1200);
    CHECK(levels[ARENA_INDEX]->waterZLevel < find_intro(ARENA_INDEX, LEDGE_ID)->position.z);
    CHECK(levels[ARENA_INDEX]->terrain->UnitChangeFlags & 0x1);
    expect("wait 73\n"
           "position Morboss#0 -6100 18750 -1812\n"
           "rotation Morboss#0 0 0 -1104\n"
           "camera campath#3 campath#4\n"
           "animation Morboss#0 2 frames 0 mode 1\n"
           "wait 15\n"
           "animation Morboss#0 0 frames 0 mode 2\n"
           "wait 85\n"
           "position Morboss#0 -5399 19042 -1812\n"
           "rotation Morboss#0 0 0 -1718\n"
           "post Morboss#0 1000017 2\n"
           "camera campath#47 campath#48\n"
           "sound 6508 0 volume -60 100\n"
           "sound 6508 1 volume -60 100\n");
    CHECK(fight->eventVariables[0] == 1);

    /* he dies, and nothing happens to the corpse until the first soul */
    run(1453);
    expect("sound 6508 0 stop\n"
           "sound 6508 1 stop\n"
           "post Morboss#0 1000017 0\n"
           "wait 134\n"
           "shock 1 8192 3 16384\n"
           "effect comblst#1 5 shown\n"
           "sound 6507 2 start\n"
           "sound 6507 3 start\n"
           "wait 7\n"
           "play walsoul#1 to 121\n"
           "play walsoul#2 to 122\n"
           "play walsoul#3 to 123\n"
           "play walsoul#4 to 124\n"
           "wait 20\n"
           "kill Morboss#0 1\n"
           "camera campath#49 campath#50\n"
           "wait 14\n"
           "host animation raziel boshost#0 3 frame 0 mode 1\n"
           "wait 3\n"
           "camera campath#51 campath#52\n"
           "wait 10\n"
           "effect comblst#2 6 shown\n"
           "wait 13\n"
           "animation raziel 9 frames 0 mode 2\n"
           "voice 430\n"
           "wait 14\n"
           "animation raziel 8 frames 0 mode 1\n"
           "wait 21\n"
           "focus raziel\n"
           "camera campath#53 -\n"
           "wait 150\n"
           "focus raziel\n"
           "camera campath#54 -\n"
           "wait 308\n"     /* 120, then the rest of the line */
           "post raziel 40015 256\n"
           "music 13\n"
           "camera restore\n"
           "wait 10\n"
           "broadcast 10 4000e 0\n"
           "post raziel 4000e 0\n"
           "wait 1\n"
           "play spldum#3 to 94\n"
           "wait 94\n"
           "play spldum#1 to 93\n");
    for (int i = SOUL_PROP; i <= SOUL_4_PROP; i++)
    {
        CHECK(props[i].flags & 0x800);      /* each soul is hidden again */
    }
    CHECK((tree(CHUTE_TREE)->flags & 0x3) == 0x3);      /* no more water falls */
    CHECK(gameTrackerX.wipeType == 11 && gameTrackerX.wipeTime == 15);
    CHECK(fight->eventVariables[0] == 4 && trigger->eventVariables[4] == 1);
    CHECK((tree(GATE_A_TREE)->flags & 0x3) == 0x3 && (tree(GATE_B_TREE)->flags & 0x3) == 0x3);

    /* A load after the flood sets the camera only. The water, the ceiling
     * and the fight's variable stay. */
    load_arena();
    expect("camera distance 1250\n"
           "camera smooth 45\n"
           "camera mode 4\n");
    CHECK(fight->eventVariables[0] == 4 && water_height() == 1200);
    CHECK((tree(WATER_TREE)->flags & 0x3) == 0 && (tree(CEILING_TREE)->flags & 0x3) == 0 && (tree(CHUTE_TREE)->flags & 0x3) == 0x3);
    run(300);
    expect("");
}

/* the gates stay shut in the fight, and the debug key's flood stays dead */
static void check_fight(void)
{
    build_and_start("the fight", NULL);
    load_arena();
    break_pillars(0x7);
    run(300);
    expect("camera distance 1250\n"
           "camera smooth 45\n"
           "camera mode 4\n");
    CHECK((tree(GATE_A_TREE)->flags & 0x3) == 0 && (tree(GATE_B_TREE)->flags & 0x3) == 0);
    CHECK(find_event(ARENA_INDEX, 1)->eventVariables[0] == 1);
}

static void check_refusal(const char *name, void (*change)(void), const char *why)
{
    char report[256];

    scenario = name;
    make_images();
    change();
    CHECK(build(report, sizeof(report)) == 0 && added == 0);
    if (strcmp(report, why) != 0)
    {
        fprintf(stderr, "%s %s: \"%s\"\n", VARIANT, name, report);
    }
    CHECK(strcmp(report, why) == 0);
}

static int variant;

static void few_clips(void)
{
    make_object(10);
}

static void no_combat_data(void)
{
    make_monster(&images[OBJECT_INDEX], 14, turel_combat, 1);
}

static void few_turelim_clips(void)
{
    put16(images[TURELIM_INDEX].body + offsetof(Object, numAnims), TURELIM_CLIPS - 1);
}

static void silent_turelim(void)
{
    silent = 14;
    make_turelim();
    silent = -1;
}

static void no_grown_turelim(void)
{
    Image *im = &images[TURELIM_INDEX];

    im->body[get32(im->body + offsetof(Object, data)) + offsetof(MonsterAttributes, numSubAttributes)] = 1;
}

static void stranger_in_scene(void)
{
    make_dumah(0xBE, 1);
}

/* the scene's event has one object less than its script names */
static void short_dumah_list(void)
{
    Image *im = &images[DUMAH_INDEX];

    put16(im->body + im->events[0] + 2, D_OBJECTS - 1);
}

static void lacking_dumah(void)
{
    spoiled = variant;
    make_dumah(0xBE, 0);
    spoiled = 0;
}

static void arena_variant(void)
{
    make_arena(variant);
}

static int changed;

static void other_unit(void)
{
    put32(images[changed].body + offsetof(Level, streamUnitID), 77);
}

static void no_file(void)
{
    missing_file = changed;
}

static void no_pointer_table(void)
{
    cut_file = changed;
}

static void has_music(void)
{
    put32(images[changed].body + offsetof(Level, dynamicMusicName), 0x40);
}

static void empty_file(void)
{
    sounds[changed - SNF_FILE].size = 0;
}

static void no_sound_data(void)
{
    make_dumah(0, 0);
}

static void short_dumah_ids(void)
{
    sounds[DUMAH_SNF_FILE - SNF_FILE].size = 0x10;
}

static void short_dumah_waves(void)
{
    sounds[DUMAH_SMF_FILE - SNF_FILE].size = 0x0C;
}

static void short_soul(void)
{
    soul_keys = 14;
    make_dumah(0xBE, 0);
    soul_keys = 15;
}

static void long_soul(void)
{
    soul_waits = 51;
    make_dumah(0xBE, 0);
    soul_waits = 50;
}

static void still_soul(void)
{
    soul_first = 0;
    make_dumah(0xBE, 0);
    soul_first = 14;
}

static void no_dumah_ledge(void)
{
    Image *im = &images[DUMAH_INDEX];

    put32(im->body + get32(im->body + offsetof(Level, introList)) + offsetof(Intro, intronum), 4);
}

static void no_donor_sound(void)
{
    sounds[((changed == ROCK_INDEX) ? ROCK_SNF_FILE : RUSH_SNF_FILE) - SNF_FILE].data[0x16]++;
}

static void other_chute(void)
{
    chute_page = 0xA;
    make_arena(AS_THE_DISC);
    chute_page = 0x8;
}

int main(void)
{
    static const struct { int lack; const char *name; } scenes[] =
    {
        { FLOOD_NO_CAMERA, "event 6 has no camera at statement 17" },
        { FLOOD_OTHER_CAMERA, "event 6 has another camera for the ceiling" }, { FLOOD_NO_TIMER, "event 6 has no timer at statement 53" },
        { FLOOD_NO_WATER, "event 6 does not move the water at statement 58" }, { FLOOD_TWO_ACTIONS, "event 6 has two actions" },
        { GATE_A_NO_KEY, "event 3 has no debug key" }, { GATE_B_NO_KEY, "event 4 has no debug key" },
        { RESET_NO_CAMERA, "event 1 sets no camera" }, { RESET_NO_LEVEL, "event 1 sets no water level" },
    };
    char why[160];

    check_build();
    check_clip_sounds();
    check_evade();
    check_ways();
    check_intro_music();
    check_intros();
    check_sounds();
    check_water();
    check_end();
    check_height(200, -1464);
    check_fight();

    for (changed = 0; changed < FILE_COUNT; changed++)
    {
        snprintf(why, sizeof(why), (changed < UNIT_COUNT || changed == OBJECT_INDEX) ? "%s isn't in the Lost Levels as expected" : "%s isn't on the disc as expected",
                 read_paths[changed]);
        check_refusal("a file is missing", no_file, why);
        if (changed < UNIT_COUNT)
        {
            check_refusal("a unit names a music", has_music, why);
            check_refusal("a unit has no pointer table", no_pointer_table, why);
        }
        if (changed >= SNF_FILE)
        {
            check_refusal("a sound file is empty", empty_file, why);
        }
    }
    check_refusal("his object lacks a clip", few_clips, OBJECT_REFUSAL);
    check_refusal("his object has no combat data", no_combat_data, OBJECT_REFUSAL);
    check_refusal("the Turelim lacks a clip", few_turelim_clips, OBJECT_REFUSAL);
    check_refusal("a clip of the Turelim lacks a sound", silent_turelim, OBJECT_REFUSAL);
    check_refusal("the Turelim has one kind", no_grown_turelim, OBJECT_REFUSAL);
    snprintf(why, sizeof(why), "%s isn't in the Lost Levels as expected", read_paths[ARENA_INDEX]);
    for (variant = NO_INTRO_END; variant <= HAS_MODIFIER; variant++)
    {
        check_refusal("Turel's scene is not as expected", arena_variant, why);
    }
    for (int i = 0; i < COUNT(scenes); i++)
    {
        variant = scenes[i].lack;
        check_refusal(scenes[i].name, arena_variant, REFUSAL);
    }
    for (changed = ARENA_INDEX; changed <= BELOW_INDEX; changed++)
    {
        check_refusal("a unit has another ID", other_unit, REFUSAL);
    }
    check_refusal("nighta4's scene names an object that its event lacks", short_dumah_list, REFUSAL);
    check_refusal("nighta4's scene has Dumah in a block", stranger_in_scene, REFUSAL);
    for (int i = 0; i < 2 * COUNT(dumah_blocks); i++)
    {
        variant = dumah_blocks[i / 2][i % 2];
        check_refusal("nighta4's scene lacks an end of a block", lacking_dumah, REFUSAL);
    }
    check_refusal("nighta4's marker has no sound data", no_sound_data, REFUSAL);
    check_refusal("nighta4.snf has no header", short_dumah_ids, REFUSAL);
    check_refusal("nighta4.smf has no header", short_dumah_waves, REFUSAL);
    check_refusal("nighta4's souls have 14 keys", short_soul, REFUSAL);
    check_refusal("nighta4's souls end at another frame", long_soul, REFUSAL);
    check_refusal("nighta4's souls have a key with no frames", still_soul, REFUSAL);
    check_refusal("nighta4 has no marker for Raziel", no_dumah_ledge, REFUSAL);
    for (changed = ROCK_INDEX; changed <= RUSH_INDEX; changed++)
    {
        check_refusal("a donor's bank lacks the sound", no_donor_sound, REFUSAL);
    }
    check_refusal("the chute has another texture page", other_chute, "the water of mrlock6 isn't as expected");

    for (int u = 0; u < UNIT_COUNT; u++)
    {
        free(buffers[u]);
        free(old_buffers[u]);
    }
    for (int i = 0; i < OUT_COUNT; i++)
    {
        free(built[i].data);
    }
    return 0;
}

/* --- the game's functions the event code calls --- */

StreamUnit *STREAM_GetStreamUnitWithID(long id)
{
    for (int u = 0; u < UNIT_COUNT; u++)
    {
        if (StreamTracker.StreamList[u].used == 2 && StreamTracker.StreamList[u].StreamUnitID == id)
        {
            return &StreamTracker.StreamList[u];
        }
    }
    return NULL;
}

Level *STREAM_GetLevelWithID(long id)
{
    StreamUnit *unit = STREAM_GetStreamUnitWithID(id);

    return (unit != NULL) ? unit->level : NULL;
}

/* the unit of an intro */
StreamUnit *STREAM_WhichUnitPointerIsIn(void *pointer)
{
    for (int u = 0; u < UNIT_COUNT; u++)
    {
        if ((Intro *)pointer >= levels[u]->introList && (Intro *)pointer < levels[u]->introList + levels[u]->numIntros)
        {
            return &StreamTracker.StreamList[u];
        }
    }
    CHECK(!"an intro of no unit");
    return NULL;
}

Intro *INSTANCE_FindIntro(long areaID, long introUniqueID)
{
    for (int u = 0; u < UNIT_COUNT; u++)
    {
        if (levels[u] != NULL && levels[u]->streamUnitID == areaID)
        {
            return find_intro(u, introUniqueID);
        }
    }
    return NULL;
}

/* Raziel's handler of 0x40015 adds its data to Raziel.Abilities (RAZIEL.c) */
void INSTANCE_Post(Instance *Inst, int Message, intptr_t Data)
{
    if (Message == 0x8000008 || Message == 0x40003)     /* an animation: its stub wrote the line */
    {
        return;
    }
    if (Message == 0x4000A || Message == 0x4000B)
    {
        note("%s %s %d %d %d", (Message == 0x4000A) ? "position" : "rotation", name_of(Inst), place[0], place[1], place[2]);
        return;
    }
    note("post %s %x %ld", name_of(Inst), Message, (long)Data);
}

void INSTANCE_Broadcast(Instance *sender, long whatAmIMask, int Message, intptr_t Data)
{
    CHECK(sender == NULL);
    note("broadcast %ld %x %ld", whatAmIMask, Message, (long)Data);
}

void ScriptKillInstance(Instance *instance, int effect)
{
    note("kill %s %d", name_of(instance), effect);
}

void SOUND_SetMusicModifier(long modifier)
{
    note("music %ld", modifier);
}

void FX_StartInstanceEffect(Instance *instance, ObjectEffect *effect, int InitFlag)
{
    CHECK(InitFlag == 0);
    note("effect %s %d %s", name_of(instance), (int)(effect - effects), (instance->flags & 0x800) ? "hidden" : "shown");
}

void CAMERA_SetMode(Camera *camera, long mode)
{
    CHECK(camera == &theCamera);
    if (mode != 5)
    {
        note("camera mode %ld", mode);
        return;
    }
    note("camera %s %s", path_of(camera->Spline00), path_of(camera->Spline01));
    camera->Spline00 = camera->Spline01 = NULL;
}

void CAMERA_SetSmoothValue(Camera *camera, long smooth)
{
    (void)camera;
    if (smooth != 0)
    {
        note("camera smooth %ld", smooth);
    }
}

void CAMERA_Adjust_distance(Camera *camera, long dist)
{
    (void)camera;
    note("camera distance %ld", dist);
}

void CAMERA_SetInstanceFocus(Camera *camera, Instance *instance)
{
    (void)camera;
    note("focus %s", name_of(instance));
}

void CAMERA_SetShake(Camera *camera, long shake, long scale)
{
    CHECK(camera == &theCamera);
    note("shake %ld %ld", shake, scale);
}

void CAMERA_RestoreMode(Camera *camera)
{
    (void)camera;
    note("camera restore");
}

void LOAD_PlayXA(int number)
{
    note("voice %d", number);
    voice_frames = (number == 430) ? REWARD_FRAMES : VOICE_FRAMES;
}

int LOAD_IsXAInQueue(void)
{
    return voice_frames > 0;
}

int VOICEXA_IsPlaying(void)
{
    return (voice_frames > 0) ? 2 : 0;
}

void GAMEPAD_Shock(int motor0_speed, int motor0_time, int motor1_speed, int motor1_time)
{
    note("shock %d %d %d %d", motor0_speed, motor0_time, motor1_speed, motor1_time);
}

int SOUND_IsInstanceSoundLoaded(unsigned char *sfxFileData, long soundNumber)
{
    (void)sfxFileData;
    (void)soundNumber;
    return 1;
}

void SOUND_StartInstanceSound(SoundInstance *soundInst)
{
    note("sound %s start", sound_of(soundInst));
}

void SOUND_StopInstanceSound(SoundInstance *soundInst)
{
    note("sound %s stop", sound_of(soundInst));
}

void SOUND_SetInstanceSoundVolume(SoundInstance *soundInst, long volumeChangeAmt, long time)
{
    note("sound %s volume %ld %ld", sound_of(soundInst), volumeChangeAmt, time);
}

void SOUND_SetInstanceSoundPitch(SoundInstance *soundInst, long pitchChangeAmt, long time)
{
    note("sound %s pitch %ld %ld", sound_of(soundInst), pitchChangeAmt, time);
}

intptr_t SetAnimationInstanceSwitchData(Instance *instance, int anim, int frame, int frames, int mode)
{
    CHECK(frame == 0);
    note("animation %s %d frames %d mode %d", name_of(instance), anim, frames, mode);
    return 0;
}

intptr_t SetActionPlayHostAnimationData(Instance *instance, Instance *host, int newAnim, int newFrame, int frames, int mode)
{
    CHECK(instance == &raziel && frames == 0);
    note("host animation raziel %s %d frame %d mode %d", name_of(host), newAnim, newFrame, mode);
    return 0;
}

MultiSpline *SCRIPT_GetMultiSpline(Instance *instance, unsigned long *isParent, unsigned long *isClass)
{
    *isParent = *isClass = 0;
    return instance->intro->multiSpline;
}

SplineDef *SCRIPT_GetPosSplineDef(Instance *instance, MultiSpline *multi, unsigned long isParent, unsigned long isClass)
{
    (void)instance;
    (void)multi;
    (void)isParent;
    (void)isClass;
    return &spline_def;
}

void SCRIPT_InstanceSplineSet(Instance *instance, short frameNum, SplineDef *splineDef, SplineDef *rsplineDef, SplineDef *ssplineDef)
{
    (void)splineDef;
    (void)rsplineDef;
    (void)ssplineDef;
    note("spline %s frame %d", name_of(instance), frameNum);
}

int SCRIPT_GetSplineFrameNumber(Instance *instance, SplineDef *splineDef)
{
    (void)instance;
    (void)splineDef;
    return 0;
}

/* the doors have no keys in the test's levels */
short SCRIPTCountFramesInSpline(Instance *instance)
{
    Spline *path = instance->intro->multiSpline->positional;
    short frames = (path != NULL) ? 0 : 100;

    for (int i = 0; path != NULL && i < path->numkeys; i++)
    {
        frames += path->key[i].count;
    }
    return frames;
}

uintptr_t INSTANCE_Query(Instance *Inst, int Query)
{
    (void)Inst;
    (void)Query;
    return 0;
}

intptr_t SetPositionData(int x, int y, int z)
{
    place[0] = x;
    place[1] = y;
    place[2] = z;
    return 0;
}

long port_uncut_forge_voice(long number)
{
    return number;
}

/* not reached by these scripts */
#define UNUSED(signature) signature { CHECK(!"called"); }
#define UNUSED_VALUE(signature) signature { CHECK(!"called"); return 0; }

UNUSED_VALUE(int port_rcos(int a))
UNUSED_VALUE(MATRIX *RotMatrixZYX(SVECTOR *r, MATRIX *m))
UNUSED(void G2Quat_Slerp_VM(long ratio, G2Quat *quatA, G2Quat *quatB, G2Quat *quatOut, int spin))
UNUSED(void G2Quat_ToEuler(G2Quat *quat, G2EulerAngles *euler, int order))
UNUSED(void CAMERA_Adjust_roll(long roll_degrees, int frames))
UNUSED(void CAMERA_Adjust_rotation(Camera *camera, long rotation))
UNUSED(void CAMERA_Adjust_tilt(Camera *camera, long tilt))
UNUSED(void CINE_PlayIngame(int number))
UNUSED(void COLLIDE_HandleSignal(Instance *instance, Signal *signal, long numSignals, int dontForceDoSignal))
UNUSED(void COLLIDE_UpdateAllTransforms(Instance *instance, SVECTOR *offset))
UNUSED(void DisplayHintBox(int len, int y))
UNUSED(void FONT_FontPrintCentered(char *text, long y))
UNUSED_VALUE(int FONT_GetStringWidth(char *str))
UNUSED(void FX_Start_Rain(int percent))
UNUSED(void FX_Start_Snow(int percent))
UNUSED_VALUE(int GAMELOOP_GetTimeOfDay(void))
UNUSED(void GAMELOOP_SetGameTime(long timeOfDay))
UNUSED_VALUE(char *localstr_get(localstr_t id))
UNUSED_VALUE(int PHYSOBS_CheckObjectAxisAlignment(MATRIX *m0, MATRIX *m1, SVector *axis))
UNUSED(void SAVE_DeleteSavedEvent(long areaID, long eventNumber))
UNUSED_VALUE(void *SAVE_GetSavedBlock(long saveType, long extraSize))
UNUSED_VALUE(SavedBasic *SAVE_GetSavedEvent(long areaID, long eventNumber))
UNUSED_VALUE(SavedBasic *SAVE_GetSavedNextEvent(long areaID, SavedBasic *curSave))
UNUSED(void SAVE_SetDeadDeadBit(int uniqueID, long set))
UNUSED(void SAVE_UndestroyInstance(Instance *instance))
UNUSED_VALUE(intptr_t SetMonsterAlarmData(Instance *sender, Position *position, int type))
UNUSED_VALUE(intptr_t SetObjectData(int x, int y, int PathNumber, Instance *Force, int node))
UNUSED_VALUE(MultiSignal *SIGNAL_FindSignal(Level *level, long id))
UNUSED(void SOUND_ResetMusicModifier(long modifier))
UNUSED(void SOUND_SetVoiceVolume(int newVolume))
UNUSED_VALUE(int STREAM_IsMorphInProgress(void))
UNUSED(void VM_ProcessVMObjectSetColor_S(Level *level, VMObject *vmobject))
UNUSED(void VM_VMObjectSetTable(Level *level, VMObject *vmobject, int table))
UNUSED_VALUE(Instance *INSTANCE_FindWithName(long areaID, char *instanceName, Instance *startInstance))
UNUSED_VALUE(Instance *INSTANCE_IntroduceInstance(Intro *intro, short streamUnitID))

/* PsyCross's library also has GUI references. The fixture never opens it. */
void port_osd_note(const char *format, ...) { (void)format; }
void PsyX_PortVideoHotkey(int scancode) { (void)scancode; }
void PsyX_PortCycleDisplay(void) {}
int port_feedback_allowed(int y) { (void)y; return 0; }
void port_save_screenshot(const unsigned char *rgba, int width, int height)
{
    (void)rgba; (void)width; (void)height;
}
