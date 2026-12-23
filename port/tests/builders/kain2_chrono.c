/* uncut_kain2.c: the aftermath of the second Kain fight. The test makes small
 * levels in the layout of the disc's chrono1, chrono18, under1, pillars1 and
 * nighta4, and small sound files for chrono1 and nighta4. They hold only the
 * intros, objects, statements and sounds the builder looks for.
 * The built files go through the game's loader (LOAD_RelocBinaryData) and
 * its level relocation (EVENT_UpdatePuzzlePointers). Their scripts run in the
 * game's event code (EVENT.c). The stubs write what the scripts do into a
 * trace. */
#include "uncut_kain2.h"
#include "Game/CAMERA.h"
#include "Game/EVENT.h"
#include "Game/GAMELOOP.h"
#include "Game/INSTANCE.h"
#include "Game/LOAD3D.h"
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

extern Camera theCamera;
short gEndGameNow;                  /* GAMELOOP.c */
GlobalSaveTracker *GlobalSave;      /* SAVEINFO.c */
void EVENT_Init(void);
void EVENT_DoProcess(void);
void EVENT_ProcessEvents(EventPointers *eventPointers, Level *level);
void EVENT_AddStreamToInstanceList(StreamUnit *stream);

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
#define VOICE(n)        GAME, ATTR(ATTR_VOICEPLAY), NUM(n), SET
#define VARIABLE(o, v)  OBJ(o), ATTR(ATTR_VARIABLE), (v)
#define CALL(o)         OBJ(o), ATTR(ATTR_CALL), END
#define COUNT(w)        ((int)(sizeof(w) / sizeof((w)[0])))
#define CAMERA(a)       GAME, ATTR(ATTR_CAMERA), ATTR(a)
#define RAZIEL(a)       PLAYER, ATTR(ATTR_ANIMATE), ATTR(a)
#define EFFECT(o, n)    OBJ(o), ATTR(ATTR_STARTEFFECT), NUM(n), SET

/* --- level images --- */

enum
{
    MAX_BODY = 65536,
    MAX_RELOCS = 4096,
    MAX_LIST = 32,
};

/* the game loads the first four. nighta4 is only a file of the builder */
enum { FIGHT_INDEX, DOOR_INDEX, ELDER_INDEX, ARIEL_INDEX, UNIT_COUNT, DUMAH_INDEX = UNIT_COUNT, IMAGE_COUNT };

/* the builder's files: the first three are the levels of the same index */
enum { DUMAH_FILE = 3, SNF_FILE, SMF_FILE, DUMAH_SNF_FILE, DUMAH_SMF_FILE, FILE_COUNT };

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
static const char *const unit_name[IMAGE_COUNT] = { "chrono1", "chrono18", "under1", "pillars1", "nighta4" };
static int missing_file = -1;

/* chrono1's .snf and .smf, then nighta4's */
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

enum
{
    KAIN_ID = 50, HOST_ID, ENTRANCE_ID, RAZIEL_ID, PATH_ID, OLD_SOUND_ID = PATH_ID + 2, SILENT_ID,  /* chrono1, with 2 camera paths */
    DOOR_A_ID = 1475, DOOR_B_ID, DOOR_SOUND_ID = 1474, START_ID = 1473,                    /* chrono18 */
    HINT_ID = 200, BRIEF_ID, ELDER_PATH_ID,                 /* under1 */
    HINT_CAMERA_ID = 210, HINT_TARGET_ID,
    DUMAH_OTHER_ID = 300, DUMAH_SOUND_ID, DUMAH_ID,         /* nighta4 */
    /* the builder's */
    SOUL_ID = 6468, FLASH_ID, STAND_ID, BLAST_ID, POSE_ID, CAMERA_ID, SOUND_ID = CAMERA_ID + 6, SPOT_ID, SPOT_CAMERA_ID,
};

/* the sfx of nighta4's marker: in both banks, only in nighta4's, in no bank */
enum { SHARED_SFX = 702, DUMAH_SFX = 701, NO_SFX = 703 };

static const short entrance_place[3] = { -9020, 410, -16100 };
static const short raziel_place[3] = { -5836, -320, -16348 };
static const short stand_place[3] = { -5836 + 546, -320 - 1380, -16348 };
static const short start_place[3] = { 1200, -3400, 500 };
static const short hint_place[3] = { 100, 200, 300 };

/* The sound data of nighta4's marker (SOUND.c): 0xBE 0xEF and the count,
 * then per sound a header of 14 bytes (type 1, the count of its sfx) and its
 * sfx IDs. */
static const unsigned char sound_data[] =
{
    0xBE, 0xEF, 2, 0,
    1, 1, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, SHARED_SFX & 255, SHARED_SFX >> 8,
    1, 2, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, NO_SFX & 255, NO_SFX >> 8, DUMAH_SFX & 255, DUMAH_SFX >> 8,
};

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

/* --- a long scene, by the numbers of its statements (0 is the DO) --- */

static short long_words[2000];
static int long_count, long_statement;
static int spoiled;             /* the scene has a voice line in place of this statement (0: none) */

static void next_statement(const short *w, int n)
{
    static const short line[] = { VOICE(999) };

    if (long_statement == spoiled && spoiled != 0)
    {
        w = line;
        n = COUNT(line);
    }
    CHECK(long_count + n <= COUNT(long_words));
    memcpy(long_words + long_count, w, (size_t)n * sizeof(short));
    long_count += n;
    long_statement++;
}

/* Statement `k`. A statement before it is a timer of 1 in a block that the
 * builder takes, and a voice line outside. No scene here may have the line. */
static void statement(const short (*block)[2], int blocks, int k, const short *w, int n)
{
    static const short timer[] = { TIMER(1) }, line[] = { VOICE(999) };

    while (long_statement < k)
    {
        int inside = 0;

        for (int i = 0; i < blocks; i++)
        {
            inside |= long_statement >= block[i][0] && long_statement <= block[i][1];
        }
        next_statement(inside ? timer : line, inside ? COUNT(timer) : COUNT(line));
    }
    CHECK(long_statement == k);
    next_statement(w, n);
}

#define AT(k, ...) do { static const short w_[] = { __VA_ARGS__ }; statement(BLOCKS, k, w_, COUNT(w_)); } while (0)

/* the first and the last statement of each block */
static const short dumah_blocks[][2] =
{
    { 145, 149 }, { 151, 152 }, { 182, 183 }, { 185, 188 }, { 190, 195 }, { 200, 206 }, { 208, 214 }, { 218, 239 }, { 243, 252 }
};
static const short hint_blocks[][2] = { { 1, 10 }, { 22, 27 } };

/* chrono1. Event -1 has the statements the meeting's cut looks for, with a
 * timer of its own length in each part. Event -4 opens the portal, marks
 * the fight as over and calls the ending. Event 4 calls the ending when its
 * variable 4 is set (the debug key on the disc). The level has two
 * sound markers of its own, one with no sound data. */
static void make_fight(int entrance)
{
    static const short meeting[] =
    {
        DO, TIMER(2), VOICE(393), TIMER(61),
        PLAYER, ATTR(ATTR_ANIMATE), ATTR(ATTR_HOSTINSTANCE), OBJ(1), SET,
        PLAYER, ATTR(ATTR_ANIMATE), ATTR(ATTR_ANIMATION), NUM(2), SET,
        PLAYER, ATTR(ATTR_ANIMATE), ATTR(ATTR_PLAYLOOP), END,
        GAME, ATTR(ATTR_CAMERA), ATTR(ATTR_SMOOTH), NUM(0), SET, TIMER(70),
        OBJ(0), ATTR(ATTR_LOOKAT), PLAYER, ATTR(ATTR_POSITION), SET, TIMER(25),
        VOICE(215), GAME, ATTR(ATTR_WAITFORVOICEDONE), END,
        TIMER(3), VOICE(477), DONE
    };
    static const short defeat[] =
    {
        DO, OBJ(0), ATTR(ATTR_HIDE), END, VARIABLE(1, 3), NUM(2), SET, CALL(2), DONE
    };
    static const short ending[] = { DO, GAME, ATTR(ATTR_ENDGAMENOW), NUM(1), SET, DONE };
    static const short key_if[] = { IF, VARIABLE(0, 4), NUM(1), AND, ENDIF };
    static const short key_do[] = { DO, VARIABLE(0, 4), NUM(0), SET, CALL(1), DONE };
    static const int paths[2] = { 17, 35 };
    Image *im = &images[FIGHT_INDEX];
    long objects[3], codes[2], markers;

    level(im, unit_name[FIGHT_INDEX], 6);
    intro(im, "Kain", 0, KAIN_ID, 0, 0, 0);
    intro(im, "cronhstr", 0, HOST_ID, 0, 0, 0);
    intro(im, "marker", entrance, ENTRANCE_ID, entrance_place[0], entrance_place[1], entrance_place[2]);
    intro(im, "marker", 101, RAZIEL_ID, raziel_place[0], raziel_place[1], raziel_place[2]);
    for (int i = 0; i < 2; i++)
    {
        intro(im, "campath", paths[i], PATH_ID + i, 0, 0, 0);
        pointer(im, im->intros[im->introCount - 1] + offsetof(Intro, multiSpline), reserve(im, sizeof(MultiSpline)));
    }
    markers = sound_markers(im, 2);
    sound_marker(im, markers, 0, OLD_SOUND_ID, sound_data, 4);
    sound_marker(im, markers, 1, SILENT_ID, NULL, 0);

    objects[0] = object(im, EVENT_ID_INSTANCE, 0, im->unit, KAIN_ID);
    objects[1] = object(im, EVENT_ID_INSTANCE, 0, im->unit, HOST_ID);
    scene(im, -1, objects, 2, meeting, COUNT(meeting));
    objects[0] = object(im, EVENT_ID_TGROUP, 5, im->unit, 0);
    objects[1] = object(im, EVENT_ID_EVENT, 4, im->unit, 0);
    objects[2] = object(im, EVENT_ID_EVENT, -5, im->unit, 0);
    scene(im, -4, objects, 3, defeat, COUNT(defeat));
    scene(im, -5, NULL, 0, ending, COUNT(ending));
    objects[0] = object(im, EVENT_ID_EVENT, 4, im->unit, 0);
    objects[1] = object(im, EVENT_ID_EVENT, -5, im->unit, 0);
    codes[0] = script(im, key_if, COUNT(key_if));
    codes[1] = script(im, key_do, COUNT(key_do));
    event(im, 4, objects, 2, codes, 1);
    finish(im);
}

/* chrono18: the door's two halves, its sound marker and terrain group 1 as
 * objects of event 1. Raziel's start intro is in the corridor. */
static void make_door(int start)
{
    static const short open_if[] = { IF, VARIABLE(0, 1), NUM(1), AND, ENDIF };
    static const short open_do[] = { DO, OBJ(1), ATTR(ATTR_NOCOLLIDE), NUM(1), SET, VARIABLE(0, 1), NUM(0), SET, DONE };
    Image *im = &images[DOOR_INDEX];
    long objects[6], codes[2];

    level(im, unit_name[DOOR_INDEX], 2);
    intro(im, "raziel", start, START_ID, start_place[0], start_place[1], start_place[2]);
    intro(im, "nodoora", 0, DOOR_A_ID, 0, 0, 0);
    pointer(im, im->intros[1] + offsetof(Intro, multiSpline), reserve(im, sizeof(MultiSpline)));
    intro(im, "nodoorb", 0, DOOR_B_ID, 0, 0, 0);
    pointer(im, im->intros[2] + offsetof(Intro, multiSpline), reserve(im, sizeof(MultiSpline)));
    sound_marker(im, sound_markers(im, 1), 0, DOOR_SOUND_ID, NULL, 0);

    objects[0] = object(im, EVENT_ID_EVENT, 1, im->unit, 0);
    objects[1] = object(im, EVENT_ID_TGROUP, 1, im->unit, 0);
    objects[2] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DOOR_SOUND_ID);
    objects[3] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DOOR_A_ID);
    objects[4] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DOOR_B_ID);
    objects[5] = object(im, EVENT_ID_EVENT, 4, hash_unit(unit_name[FIGHT_INDEX]), 0);
    codes[0] = script(im, open_if, COUNT(open_if));
    codes[1] = script(im, open_do, COUNT(open_do));
    event(im, 1, objects, 6, codes, 1);
    finish(im);
}

/* the words of under1's event -16. The citadel scene takes the two blocks. */
static void make_hint(void)
{
#define BLOCKS hint_blocks, COUNT(hint_blocks)
    long_count = long_statement = 0;
    AT(0, DO);
    AT(1, PLAYER, ATTR(ATTR_STOPCONTROL), END);
    AT(3, PLAYER, ATTR(ATTR_SETPOSITION), OBJ(0), ATTR(ATTR_POSITION), SET);
    AT(5, PLAYER, ATTR(ATTR_SETROTATION), OBJ(0), ATTR(ATTR_ROTATION), SET);
    AT(8, CAMERA(ATTR_SPLINE1), OBJ(2), SET);
    AT(9, CAMERA(ATTR_SPLINE0), OBJ(1), SET);
    AT(10, CAMERA(ATTR_MODE), NUM(5), SET);
    AT(11, VOICE(403));
    AT(12, TIMER(120));
    AT(13, PLAYER, ATTR(ATTR_LOOKAT), OBJ(0), ATTR(ATTR_POSITION), SET);
    for (int k = 14; k < 22; k++)
    {
        AT(k, TIMER(3));
    }
    AT(22, TIMER(17));
    AT(24, GAME, ATTR(ATTR_SCREENWIPE), 7, 9, END);
    AT(27, PLAYER, ATTR(ATTR_STARTCONTROL), END);
    AT(28, DONE);
#undef BLOCKS
}

/* under1: event 2 with the briefing and the hint of count 5, and their
 * scenes (events -7 and -16, voice 403). `briefing_count` is the count of the
 * briefing. */
static void make_elder(int briefing_count)
{
    const short brief_if[] = { IF, VARIABLE(0, 1), NUM(1), AND, VARIABLE(0, 0), NUM(briefing_count), AND, ENDIF };
    static const short brief_do[] = { DO, TIMER(7), VARIABLE(0, 1), NUM(0), SET, CALL(1), DONE };
    static const short hint_if[] =
    {
        IF, PLAYER, ATTR(ATTR_POSITION), OBJ(2), ATTR(ATTR_POSITION), AND,
        VARIABLE(0, 0), NUM(5), AND, VARIABLE(0, 3), NUM(0), AND, ENDIF
    };
    static const short hint_do[] = { DO, TIMER(4), VARIABLE(0, 3), NUM(1), SET, CALL(3), DONE };
    static const short briefing[] =
    {
        DO, PLAYER, ATTR(ATTR_STOPCONTROL), END,
        CAMERA(ATTR_SPLINE0), OBJ(1), SET, TIMER(3), CAMERA(ATTR_MODE), NUM(5), SET, TIMER(2),
        VOICE(403), TIMER(33), PLAYER, ATTR(ATTR_LOOKAT), OBJ(0), ATTR(ATTR_POSITION), SET, TIMER(210),
        PLAYER, ATTR(ATTR_STARTCONTROL), END, DONE
    };
    Image *im = &images[ELDER_INDEX];
    long objects[4], codes[4];

    level(im, unit_name[ELDER_INDEX], 1);
    intro(im, "marker", 15, HINT_ID, hint_place[0], hint_place[1], hint_place[2]);
    intro(im, "marker", 9, BRIEF_ID, 0, 0, 0);
    intro(im, "campath", 21, ELDER_PATH_ID, 0, 0, 0);
    intro(im, "campath", 41, HINT_CAMERA_ID, 0, 0, 0);
    intro(im, "campath", 42, HINT_TARGET_ID, 0, 0, 0);
    for (int i = 2; i < 5; i++)
    {
        pointer(im, im->intros[i] + offsetof(Intro, multiSpline), reserve(im, sizeof(MultiSpline)));
    }

    objects[0] = object(im, EVENT_ID_EVENT, 2, im->unit, 0);
    objects[1] = object(im, EVENT_ID_EVENT, -7, im->unit, 0);
    objects[2] = object(im, EVENT_ID_INSTANCE, 0, im->unit, HINT_ID);
    objects[3] = object(im, EVENT_ID_EVENT, -16, im->unit, 0);
    codes[0] = script(im, brief_if, COUNT(brief_if));
    codes[1] = script(im, brief_do, COUNT(brief_do));
    codes[2] = script(im, hint_if, COUNT(hint_if));
    codes[3] = script(im, hint_do, COUNT(hint_do));
    event(im, 2, objects, 4, codes, 2);
    objects[0] = object(im, EVENT_ID_INSTANCE, 0, im->unit, BRIEF_ID);
    objects[1] = object(im, EVENT_ID_INSTANCE, 0, im->unit, ELDER_PATH_ID);
    scene(im, -7, objects, 2, briefing, COUNT(briefing));
    objects[0] = object(im, EVENT_ID_INSTANCE, 0, im->unit, HINT_ID);
    objects[1] = object(im, EVENT_ID_INSTANCE, 0, im->unit, HINT_CAMERA_ID);
    objects[2] = object(im, EVENT_ID_INSTANCE, 0, im->unit, HINT_TARGET_ID);
    make_hint();
    scene(im, -16, objects, 3, long_words, long_count);
    finish(im);
}

/* pillars1: Ariel's counter is variable 2 of event 3 */
static void make_ariel(void)
{
    static const short nothing[] = { DO, DONE };
    Image *im = &images[ARIEL_INDEX];

    level(im, unit_name[ARIEL_INDEX], 1);
    scene(im, 3, NULL, 0, nothing, COUNT(nothing));
    finish(im);
}

/* The words of nighta4's event -1. The reward scene takes the nine blocks,
 * which have each object one time. Object 8 is Dumah. */
static void make_dumah_scene(int stranger)
{
#define BLOCKS dumah_blocks, COUNT(dumah_blocks)
    long_count = long_statement = 0;
    AT(0, DO);
    /* the data words have the values of script words (END and an object) */
    AT(2, CAMERA(ATTR_SHAKE), 5, 1, END);
    AT(145, GAME, ATTR(ATTR_PAD_SHOCK), 1, 2, 3, 4, END);
    AT(146, EFFECT(3, 5));
    AT(147, OBJ(2), ATTR(ATTR_UNHIDE), END);
    AT(149, EFFECT(2, 6));
    AT(151, OBJ(1), ATTR(ATTR_SOUND), 2, ATTR(ATTR_START), END);
    AT(152, OBJ(1), ATTR(ATTR_SOUND), 3, ATTR(ATTR_START), END);
    AT(182, CAMERA(ATTR_SMOOTH), NUM(0), SET);
    AT(183, CAMERA(ATTR_SPLINE0), OBJ(6), SET);
    AT(185, CAMERA(ATTR_MODE), NUM(5), SET);
    AT(188, OBJ(1), ATTR(ATTR_SOUND), 1, ATTR(ATTR_SET_PITCH), 6, 7, END);
    AT(190, EFFECT(3, 7));
    if (stranger)
    {
        AT(191, OBJ(8), ATTR(ATTR_HIDE), END);
    }
    AT(195, EFFECT(3, 8));
    AT(200, RAZIEL(ATTR_HOSTINSTANCE), OBJ(5), SET);
    AT(201, RAZIEL(ATTR_ANIMATION), NUM(3), SET);
    AT(202, RAZIEL(ATTR_START), END);
    AT(206, CAMERA(ATTR_SPLINE0), OBJ(7), SET);
    AT(208, CAMERA(ATTR_MODE), NUM(5), SET);
    AT(214, TIMER(9));
    AT(218, OBJ(2), ATTR(ATTR_HIDE), END);
    AT(221, EFFECT(4, 2));
    AT(239, TIMER(12));
    AT(243, RAZIEL(ATTR_ANIMATION), NUM(8), SET);
    AT(252, RAZIEL(ATTR_PLAYLOOP), END);
    AT(255, OBJ(8), ATTR(ATTR_HIDE), END);
    AT(256, DONE);
#undef BLOCKS
}

/* nighta4: event -1 starts sound 3 of its second sound marker. `magic` is
 * the first byte of that marker's sound data. With `stranger` a block of the
 * scene has Dumah in it. */
static void make_dumah(int magic, int stranger)
{
    static const struct { const char *name; short num; } prop[] =
    {
        { "walsoul", 4 }, { "comblst", 1 }, { "comblst", 2 }, { "boshost", 0 }, { "campath", 36 }, { "campath", 38 }, { "dumah", 0 }
    };
    Image *im = &images[DUMAH_INDEX];
    long objects[2 + COUNT(prop)], list;

    level(im, unit_name[DUMAH_INDEX], 1);
    list = sound_markers(im, 2);
    sound_marker(im, list, 0, DUMAH_OTHER_ID, NULL, 0);
    sound_marker(im, list, 1, DUMAH_SOUND_ID, sound_data, sizeof(sound_data));
    im->body[get32(im->body + list + sizeof(SFXMkr))] = (unsigned char)magic;
    objects[0] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DUMAH_OTHER_ID);
    objects[1] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DUMAH_SOUND_ID);
    for (int i = 0; i < COUNT(prop); i++)
    {
        intro(im, prop[i].name, prop[i].num, DUMAH_ID + i, 0, 0, 0);
        objects[2 + i] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DUMAH_ID + i);
    }
    make_dumah_scene(stranger);
    scene(im, -1, objects, COUNT(objects), long_words, long_count);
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

enum { DUMAH_RECORD = 16 + 24 + 8, DUMAH_RECORD_SIZE = 24 + 12 };   /* nighta4's record of DUMAH_SFX */

static void make_images(void)
{
    make_fight(1);
    make_door(0);
    make_elder(5);
    make_ariel();
    make_dumah(0xBE, 0);
    memset(sounds, 0, sizeof(sounds));
    snf(SNF_FILE, 800, SHARED_SFX, 0);
    smf(SMF_FILE, 800, 4, 0x11);
    smf(SMF_FILE, SHARED_SFX, 8, 0x22);
    snf(DUMAH_SNF_FILE, 900, DUMAH_SFX, SHARED_SFX);
    smf(DUMAH_SMF_FILE, 900, 8, 0x33);
    smf(DUMAH_SMF_FILE, DUMAH_SFX, 12, 0x44);
    smf(DUMAH_SMF_FILE, SHARED_SFX, 4, 0x55);
    missing_file = -1;
}

/* --- the builder's files --- */

static struct
{
    unsigned char *data;
    long size;
} built[FILE_COUNT];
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

static int file_number(const char *path)
{
    static const char *const paths[FILE_COUNT] =
    {
        UNCUT_KAIN2_CHRONO1, UNCUT_KAIN2_CHRONO18, UNCUT_KAIN2_UNDER1, UNCUT_KAIN2_NIGHTA4,
        UNCUT_KAIN2_CHRONO1_SNF, UNCUT_KAIN2_CHRONO1_SMF, UNCUT_KAIN2_NIGHTA4_SNF, UNCUT_KAIN2_NIGHTA4_SMF
    };
    int i = 0;

    while (i < FILE_COUNT && strcmp(path, paths[i]) != 0)
    {
        i++;
    }
    CHECK(i < FILE_COUNT);
    return i;
}

static unsigned char *read_file(void *ctx, const char *path, long *size)
{
    int i = file_number(path);
    unsigned char *file;

    CHECK(ctx == built);
    if (i == missing_file)
    {
        return NULL;
    }
    if (i < SNF_FILE)
    {
        return file_of(&images[(i == DUMAH_FILE) ? DUMAH_INDEX : i], size);
    }
    *size = sounds[i - SNF_FILE].size;
    file = malloc((size_t)*size);
    memcpy(file, sounds[i - SNF_FILE].data, (size_t)*size);
    return file;
}

static void add_file(void *ctx, const char *path, const unsigned char *data, long size)
{
    int i = file_number(path);

    CHECK(ctx == built && i != DUMAH_FILE && i <= SMF_FILE);
    free(built[i].data);
    built[i].data = malloc((size_t)size);
    memcpy(built[i].data, data, (size_t)size);
    built[i].size = size;
    added++;
}

static int build(char *report, size_t size)
{
    added = 0;
    return uncut_kain2(read_file, add_file, built, report, size);
}

/* --- the game around the event code --- */

enum { INSTANCES = 8, SOUL_PROP = 2, EFFECTS = 16, VOICE_FRAMES = 120 };

static Level *levels[UNIT_COUNT];
static void *buffers[UNIT_COUNT];
static void *old_buffers[UNIT_COUNT];
static Instance raziel;
static Instance props[INSTANCES];
static Object prop_object;
static ObjectEffect effects[EFFECTS];
static G2AnimKeylist *no_keylist;
static int asleep = -1;         /* a unit whose events do not run */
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
 * the level. pillars1 is the test's own file, because the builder does not
 * change that unit. */
static void load_unit(int unit)
{
    long size = built[unit].size, table, count, offset;
    unsigned char *file = built[unit].data;
    intptr_t *data, *moved;

    if (unit == ARIEL_INDEX)
    {
        file = file_of(&images[unit], &size);
    }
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
    if (unit == ARIEL_INDEX)
    {
        free(file);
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
 * the scripts. Raziel is in chrono1. */
static void start_game(void)
{
    static const struct { int unit; long id; } prop[INSTANCES] =
    {
        { FIGHT_INDEX, KAIN_ID }, { FIGHT_INDEX, HOST_ID }, { FIGHT_INDEX, SOUL_ID }, { FIGHT_INDEX, FLASH_ID },
        { FIGHT_INDEX, BLAST_ID }, { FIGHT_INDEX, POSE_ID }, { DOOR_INDEX, DOOR_A_ID }, { DOOR_INDEX, DOOR_B_ID },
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
    asleep = -1;
    gEndGameNow = 0;
    prop_object.numberOfEffects = EFFECTS;
    prop_object.effectList = effects;
    prop_object.animList = &no_keylist;     /* an object with animations */
    gameTrackerX.playerInstance = &raziel;
    gameTrackerX.instanceList = &instance_list;
    gameTrackerX.timeMult = 4096;
    gameTrackerX.debugFlags = 0x80000;      /* voices on */
    raziel.currentStreamUnitID = images[FIGHT_INDEX].unit;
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
}

/* `frames` of the game's event processing, as GAMELOOP_Process runs it */
static void run(int frames)
{
    for (int f = 0; f < frames; f++)
    {
        for (int u = 0; u < UNIT_COUNT; u++)
        {
            if (u != asleep)
            {
                EVENT_ProcessEvents(levels[u]->PuzzleInstances, levels[u]);
            }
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

/* the builder's files from fresh images, loaded */
static void build_and_start(const char *name)
{
    scenario = name;
    make_images();
    CHECK(build(NULL, 0) == 1);
    start_game();
}

/* --- what the builder made --- */

#define REFUSAL "the scripts or sounds of chrono1, chrono18, under1 or nighta4 aren't as expected"

static void check_build(void)
{
    char report[256];

    scenario = "the five files";
    make_images();
    CHECK(build(report, sizeof(report)) == 1 && added == 5);
    CHECK(strcmp(report, "the Shift at Will scene as chrono1's event -7 with its sounds, the citadel scene in chrono18, "
                         "the line in under1") == 0);
}

/* a point of an intro's path from `base`, as the game's spline code reads it */
static void check_point(Intro *in, int frame, const short *base, int x, int y, int z)
{
    Spline *path = in->multiSpline->positional;
    SVector point;

    CHECK(SplineSetDef2FrameNumber(path, &spline_def, frame) == 0 && SplineGetData(path, &spline_def, &point) != 0);
    CHECK(abs(point.x - base[0] - x) <= 1 && abs(point.y - base[1] - y) <= 1 && abs(point.z - base[2] - z) <= 1);
}

/* The new intros, as the game's loader reads them. The soul starts hidden
 * in the portal and ends over the place where Raziel stands. Each camera
 * path is a line of constant speed, so a quarter of its frames is a quarter
 * of its length. */
static void check_intros(void)
{
    static const struct
    {
        int unit;
        long id;
        const short *base;
        short from[3], to[3];
        int frames;
    } camera[] =
    {
        { FIGHT_INDEX, CAMERA_ID, raziel_place, { 5694, 905, 2500 }, { 5694, 905, 2500 }, 1 },
        { FIGHT_INDEX, CAMERA_ID + 1, raziel_place, { 4072, 68, 1300 }, { 1738, -839, 600 }, 150 },
        { FIGHT_INDEX, CAMERA_ID + 2, raziel_place, { 2403, 687, 700 }, { 3259, -1979, 700 }, 400 },
        { FIGHT_INDEX, CAMERA_ID + 3, raziel_place, { 1913, -731, 1000 }, { 1784, -982, 900 }, 120 },
        { FIGHT_INDEX, CAMERA_ID + 4, entrance_place, { -1015, -391, 551 }, { -1015, -391, 551 }, 1 },
        { FIGHT_INDEX, CAMERA_ID + 5, entrance_place, { 1854, 521, 751 }, { 1854, 521, 751 }, 1 },
        { DOOR_INDEX, SPOT_CAMERA_ID, start_place, { 747, 1454, 908 }, { 747, 1454, 908 }, 1 },
        { DOOR_INDEX, SPOT_CAMERA_ID + 1, start_place, { 0, 0, 352 }, { 0, 0, 352 }, 1 },
    };
    Intro *soul, *flash, *blast;
    char *names;

    build_and_start("the new intros");
    soul = find_intro(FIGHT_INDEX, SOUL_ID);
    flash = find_intro(FIGHT_INDEX, FLASH_ID);
    blast = find_intro(FIGHT_INDEX, BLAST_ID);
    CHECK(levels[FIGHT_INDEX]->numIntros == images[FIGHT_INDEX].introCount + 11);
    CHECK(levels[DOOR_INDEX]->numIntros == images[DOOR_INDEX].introCount + 3);
    CHECK(levels[FIGHT_INDEX]->terrain->numIntros == levels[FIGHT_INDEX]->numIntros);
    CHECK(levels[FIGHT_INDEX]->terrain->introList == levels[FIGHT_INDEX]->introList);
    CHECK(soul->flags == 0x80);
    CHECK(flash->position.x == stand_place[0] && flash->position.y == stand_place[1] &&
          flash->position.z == stand_place[2] + 54);
    CHECK(blast->position.x == raziel_place[0] + 3402 && blast->position.y == raziel_place[1] - 462 &&
          blast->position.z == raziel_place[2] + 1650);

    CHECK(soul->position.x == raziel_place[0] - 664 && soul->position.y == raziel_place[1] - 2380 &&
          soul->position.z == raziel_place[2] + 548);
    check_point(soul, 0, raziel_place, -664, -2380, 548);
    check_point(soul, 50, raziel_place, 2069, -890, 1400);      /* the first key of the circles */
    check_point(soul, 204, raziel_place, 3107, -1831, 1895);    /* the last */
    check_point(soul, 254, stand_place, 0, 0, 339);

    for (int i = 0; i < COUNT(camera); i++)
    {
        Intro *in = find_intro(camera[i].unit, camera[i].id);
        const short *from = camera[i].from, *to = camera[i].to;
        int frames = camera[i].frames;

        scenario = in->name;
        CHECK((in->flags & ~0x4000) == 0x10000);    /* start_game adds 0x4000 */
        for (int quarter = 0; quarter <= 4; quarter++)
        {
            int frame = frames * quarter / 4;

            check_point(in, frame, camera[i].base, from[0] + (to[0] - from[0]) * frame / frames,
                        from[1] + (to[1] - from[1]) * frame / frames, from[2] + (to[2] - from[2]) * frame / frames);
        }
    }

    names = levels[FIGHT_INDEX]->objectNameList;
    CHECK(strcmp(names, "raziel") == 0 && strcmp(names + 16, "walsoul") == 0 && strcmp(names + 32, "boshost") == 0 &&
          (unsigned char)names[48] == 255);
}

/* chrono1's sound marker for the scene has the sound data of nighta4's. The
 * sound files get the one sfx of that marker that only nighta4's files have. */
static void check_sounds(void)
{
    const unsigned char *snf, *smf;
    SFXMkr *marker;
    long size;

    build_and_start("the sounds");
    marker = levels[FIGHT_INDEX]->SFXMarkerList;
    CHECK(levels[FIGHT_INDEX]->NumberOfSFXMarkers == 3);
    CHECK(marker[0].uniqueID == OLD_SOUND_ID && memcmp(marker[0].soundData, sound_data, 4) == 0);
    CHECK(marker[1].uniqueID == SILENT_ID && marker[1].soundData == NULL);
    CHECK(marker[2].uniqueID == SOUND_ID && memcmp(marker[2].soundData, sound_data, sizeof(sound_data)) == 0);
    CHECK(marker[2].pos.x == stand_place[0] && marker[2].pos.y == stand_place[1] && marker[2].pos.z == stand_place[2]);

    snf = built[SNF_FILE].data;
    CHECK(built[SNF_FILE].size == 28 && get16(snf + 0x0A) == 3);
    CHECK(get16(snf + 0x14) == 800 && get16(snf + 0x16) == SHARED_SFX && get16(snf + 0x18) == DUMAH_SFX &&
          get16(snf + 0x1A) == 0);

    smf = built[SMF_FILE].data;
    size = sounds[SMF_FILE - SNF_FILE].size;
    CHECK(built[SMF_FILE].size == size + DUMAH_RECORD_SIZE && get16(smf + 8) == 3);
    CHECK(memcmp(smf + size, sounds[DUMAH_SMF_FILE - SNF_FILE].data + DUMAH_RECORD, DUMAH_RECORD_SIZE) == 0);
}

/* The fight's end, from Kain's exit (event -4): the reward scene in place
 * of the ending. Its blocks are those of the scene in nighta4. */
/* the reward's trace up to its first timer */
#define REWARD_START \
    "position raziel -5290 -1700 -16348\n" \
    "camera campath#17 campath#35\n" \
    "shock 1 8192 3 16384\n" \
    "effect comblst#3 5 shown\n" \
    "effect walsoul#1 6 shown\n" \
    "spline walsoul#1 frame 0\n" \
    "sound 6479 2 start\n" \
    "sound 6479 3 start\n" \
    "play walsoul#1 to 204\n"

static void check_reward(void)
{
    Event *elder, *ariel;
    BSPTree *portal, *door;

    build_and_start("the reward scene");
    elder = find_event(ELDER_INDEX, 2);
    ariel = find_event(ARIEL_INDEX, 3);
    portal = &levels[FIGHT_INDEX]->terrain->BSPTreeArray[5];
    door = &levels[DOOR_INDEX]->terrain->BSPTreeArray[1];
    elder->eventVariables[0] = 5;
    ariel->eventVariables[2] = 4;
    asleep = ELDER_INDEX;       /* its briefing is check_elder's */
    find_event(FIGHT_INDEX, -4)->processingPuppetShow = 1;      /* as a CALL */
    portal->flags = 0x1;        /* the disc's: a wall that is not drawn */
    run(950);       /* event -4 opens the portal (0x3), and the reward makes it solid in the same frame */
    expect(REWARD_START
           "wait 40\n"
           "rotation raziel 0 0 1227\n"
           "focus walsoul#1\n"
           "camera campath#210 -\n"
           "wait 2\n"
           "sound 6479 1 pitch 6 7\n"
           "wait 124\n"
           "effect comblst#3 7 shown\n"
           "wait 4\n"
           "effect comblst#3 8 shown\n"
           "host animation raziel boshost#0 3 frame 0 mode 1\n"
           "play walsoul#1 to 254\n"
           "wait 3\n"
           "focus raziel\n"
           "camera campath#211 -\n"
           "wait 16\n"
           "effect comblst#2 2 shown\n"
           "wait 29\n"
           "voice 430\n"
           "wait 101\n"
           "focus raziel\n"
           "camera campath#212 -\n"
           "wait 19\n"
           "focus raziel\n"
           "camera campath#213 -\n"
           "wait 8\n"
           "animation raziel 8 frames 0 mode 2\n"
           "wait 84\n"
           "camera campath#214 campath#215\n"
           "wait 50\n"
           "sound 1474 1 start\n"
           "sound 1474 0 start\n"
           "play nodoora#0 to 85\n"
           "play nodoorb#0 to 85\n"
           "wait 100\n"
           "post raziel 40015 64\n"
           "camera restore\n"
           "wait 10\n"
           "post raziel 40010 0\n"
           "post raziel 4000e 0\n");
    CHECK(gEndGameNow == 0);
    CHECK((portal->flags & 0x3) == 0x1 && (door->flags & 0x2) == 0x2);
    CHECK(props[SOUL_PROP].flags & 0x800);      /* the soul is hidden again */
    CHECK(elder->eventVariables[0] == 6 && elder->eventVariables[1] == 1 && ariel->eventVariables[2] == 5);
    CHECK(gameTrackerX.wipeType == 11 && gameTrackerX.wipeTime == 15);

    scenario = "the debug key of event 4";
    start_game();
    find_event(FIGHT_INDEX, 4)->eventVariables[4] = 1;
    run(30);
    expect(REWARD_START);
    CHECK(gEndGameNow == 0);
}

/* The meeting: the Retreat lines and their timers are gone. Raziel's pose
 * and Kain's look stay. */
static void check_meeting(void)
{
    build_and_start("the meeting");
    find_event(FIGHT_INDEX, -1)->processingPuppetShow = 1;
    run(60);
    expect("wait 1\n"
           "host animation raziel cronhstr#0 2 frame 0 mode 2\n"
           "post Kain#0 4000f\n"
           "wait 3\n"
           "voice 477\n");
}

/* chrono18: the citadel scene one time, after the fight, with Raziel in the
 * box at the corridor's marker */
static void check_citadel(void)
{
    Event *fight, *door;

    build_and_start("the citadel scene in the corridor");
    fight = find_event(FIGHT_INDEX, 4);
    door = find_event(DOOR_INDEX, 1);
    CHECK(door->numActions == 2);

    /* in a corner of the box (900, 900, 600) */
    raziel.currentStreamUnitID = images[DOOR_INDEX].unit;
    raziel.position.x = start_place[0] + 850;
    raziel.position.y = start_place[1] - 850;
    raziel.position.z = start_place[2] + 550;
    fight->eventVariables[3] = 1;       /* the fight is not over */
    run(20);
    fight->eventVariables[3] = 2;
    raziel.position.x += 100;           /* out of the box */
    run(20);
    expect("");
    raziel.position.x -= 100;
    run(200);
    expect("wait 1\n"
           "post raziel 4000e 1\n"
           "wait 1\n"
           "position raziel 1200 -3400 500\n"
           "wait 1\n"
           "rotation raziel 0 0 1739\n"
           "wait 2\n"
           "camera campath#1 campath#2\n"
           "voice 397\n"
           "wait 140\n"         /* the line, then the hint's second block */
           "post raziel 4000e 0\n");
    run(20);
    expect("");
    CHECK(door->eventVariables[0] == 1);
    CHECK(gameTrackerX.wipeType == 7 && gameTrackerX.wipeTime == 9);

    /* the disc's action is as it was */
    door->eventVariables[1] = 1;
    run(1);
    CHECK(door->eventVariables[1] == 0 && (levels[DOOR_INDEX]->terrain->BSPTreeArray[1].flags & 0x2));
}

/* under1: the briefing one time for count 6, the hint at marker 15 on each
 * visit, both with the citadel line. Count 5 has the disc's scenes. */
static void check_elder(void)
{
    static const char briefing[] =
        "wait 7\n"
        "post raziel 4000e 1\n"
        "wait 3\n"
        "camera campath#21 -\n"
        "wait 2\n"
        "voice %d\n"
        "wait 34\n"
        "post raziel 4000f\n"
        "wait 210\n"
        "post raziel 4000e 0\n";
    static const char hint[] =
        "wait 4\n"
        "post raziel 4000e 1\n"
        "wait 1\n"
        "position raziel 100 200 300\n"
        "wait 1\n"
        "rotation raziel 0 0 0\n"
        "wait 2\n"
        "camera campath#41 campath#42\n"
        "voice %d\n"
        "wait 121\n"
        "post raziel 4000f\n"
        "wait 44\n"
        "post raziel 4000e 0\n";
    char expected[256];
    Event *elder;

    for (int count = 5; count <= 6; count++)
    {
        int voice = (count == 6) ? 397 : 403;

        build_and_start((count == 6) ? "the Elder God, count 6" : "the Elder God, count 5");
        elder = find_event(ELDER_INDEX, 2);
        CHECK(elder->numActions == 4);
        elder->eventVariables[0] = (short)count;
        run(20);
        expect("");                     /* no new briefing waits */
        elder->eventVariables[1] = 1;
        run(500);
        snprintf(expected, sizeof(expected), briefing, voice);
        expect(expected);
        CHECK(elder->eventVariables[1] == 0 && elder->eventVariables[3] == 0);
        run(20);
        expect("");

        raziel.currentStreamUnitID = images[ELDER_INDEX].unit;
        run(20);
        expect("");                     /* Raziel is not on the marker */
        raziel.position.x = hint_place[0];
        raziel.position.y = hint_place[1];
        raziel.position.z = hint_place[2];
        run(300);
        snprintf(expected, sizeof(expected), hint, voice);
        expect(expected);
        CHECK(elder->eventVariables[3] == 1);
        run(20);
        expect("");                     /* Raziel stays on the marker */
        elder->eventVariables[3] = 0;   /* a new visit (the disc's action 14) */
        run(300);
        expect(expected);
    }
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

static void no_door_unit(void)
{
    missing_file = DOOR_INDEX;
}

static void no_dumah_waves(void)
{
    missing_file = DUMAH_SMF_FILE;
}

static void no_entrance_marker(void)
{
    make_fight(2);
}

static void no_start_intro(void)
{
    make_door(1);
}

static void no_sound_data(void)
{
    make_dumah(0, 0);
}

static void stranger_in_scene(void)
{
    make_dumah(0xBE, 1);
}

static int first_lacking;       /* a statement that the scene lacks */

static void lacking_dumah(void)
{
    spoiled = first_lacking;
    make_dumah(0xBE, 0);
    spoiled = 0;
}

static void lacking_hint(void)
{
    spoiled = first_lacking;
    make_elder(5);
    spoiled = 0;
}

/* the briefing is for another count */
static void other_count(void)
{
    make_elder(4);
}

static void negative_markers(void)
{
    put32(images[FIGHT_INDEX].body + offsetof(Level, NumberOfSFXMarkers), (unsigned long)-1);
}

static void too_many_markers(void)
{
    put32(images[FIGHT_INDEX].body + offsetof(Level, NumberOfSFXMarkers), 100000);
}

static void short_dumah_ids(void)
{
    sounds[DUMAH_SNF_FILE - SNF_FILE].size = 0x10;
}

/* the wave of DUMAH_SFX is larger than nighta4.smf (negative as a signed size) */
static void wave_outside(void)
{
    put32(sounds[DUMAH_SMF_FILE - SNF_FILE].data + DUMAH_RECORD + 0x14, 0xFFFFFFFF);
}

/* the builder's own chrono1 as the disc's: it has event -7 */
static void built_twice(void)
{
    static const short nothing[] = { DO, DONE };
    Image *im = &images[FIGHT_INDEX];
    long list = (long)get32(im->body + offsetof(Level, PuzzleInstances));

    scene(im, -7, NULL, 0, nothing, COUNT(nothing));
    pointer(im, list + 4 + 2 * 4, im->events[im->eventCount - 1]);     /* in event -5's place, which the builder does not read */
}

/* the briefing's event has one object less than its script names */
static void short_briefing_list(void)
{
    Image *im = &images[ELDER_INDEX];

    put16(im->body + im->events[1] + 2, 1);
}

static void no_hint_scene(void)
{
    Image *im = &images[ELDER_INDEX];

    put16(im->body + im->events[2], (unsigned int)-15);
}

int main(void)
{
    check_build();
    check_intros();
    check_sounds();
    check_reward();
    check_meeting();
    check_citadel();
    check_elder();
    check_refusal("no chrono18 on the disc", no_door_unit,
                  "\\kain2\\area\\chrono\\bin\\chrono18.drm isn't on the disc as expected");
    check_refusal("no nighta4.smf on the disc", no_dumah_waves,
                  "\\kain2\\area\\nighta\\bin\\nighta4.smf isn't on the disc as expected");
    check_refusal("no marker 1 in chrono1", no_entrance_marker, REFUSAL);
    check_refusal("chrono1 has an event -7", built_twice, REFUSAL);
    check_refusal("no raziel 0 in chrono18", no_start_intro, REFUSAL);
    check_refusal("under1's briefing names an object that its event lacks", short_briefing_list, REFUSAL);
    check_refusal("under1 has no event -16", no_hint_scene, REFUSAL);
    check_refusal("under1 has no briefing of count 5", other_count, REFUSAL);
    check_refusal("nighta4's scene has Dumah in a block", stranger_in_scene, REFUSAL);
    for (int i = 0; i < 2 * COUNT(dumah_blocks); i++)
    {
        first_lacking = dumah_blocks[i / 2][i % 2];
        check_refusal("nighta4's scene lacks an end of a block", lacking_dumah, REFUSAL);
    }
    for (int i = 0; i < 2 * COUNT(hint_blocks); i++)
    {
        first_lacking = hint_blocks[i / 2][i % 2];
        check_refusal("under1's hint lacks an end of a block", lacking_hint, REFUSAL);
    }
    check_refusal("nighta4's marker has no sound data", no_sound_data, REFUSAL);
    check_refusal("chrono1 has -1 sound markers", negative_markers, REFUSAL);
    check_refusal("chrono1 has more sound markers than bytes", too_many_markers, REFUSAL);
    check_refusal("nighta4.snf has no header", short_dumah_ids, REFUSAL);
    check_refusal("a wave is larger than nighta4.smf", wave_outside, REFUSAL);
    for (int u = 0; u < UNIT_COUNT; u++)
    {
        free(buffers[u]);
        free(old_buffers[u]);
    }
    for (int i = 0; i < FILE_COUNT; i++)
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
    if (Message == 0x4000F)                             /* a look: Data is SetPositionData's */
    {
        note("post %s %x", name_of(Inst), Message);
        return;
    }
    if (Message == 0x4000A || Message == 0x4000B)
    {
        note("%s %s %d %d %d", (Message == 0x4000A) ? "position" : "rotation", name_of(Inst), place[0], place[1], place[2]);
        return;
    }
    note("post %s %x %ld", name_of(Inst), Message, (long)Data);
}

void FX_StartInstanceEffect(Instance *instance, ObjectEffect *effect, int InitFlag)
{
    CHECK(InitFlag == 0);
    note("effect %s %d %s", name_of(instance), (int)(effect - effects), (instance->flags & 0x800) ? "hidden" : "shown");
}

void CAMERA_SetMode(Camera *camera, long mode)
{
    CHECK(camera == &theCamera && mode == 5);
    note("camera %s %s", path_of(camera->Spline00), path_of(camera->Spline01));
    camera->Spline00 = camera->Spline01 = NULL;
}

void CAMERA_SetInstanceFocus(Camera *camera, Instance *instance)
{
    (void)camera;
    note("focus %s", name_of(instance));
}

void CAMERA_RestoreMode(Camera *camera)
{
    (void)camera;
    note("camera restore");
}

void LOAD_PlayXA(int number)
{
    note("voice %d", number);
    voice_frames = VOICE_FRAMES;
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
UNUSED(void CAMERA_Adjust_distance(Camera *camera, long dist))
UNUSED(void CAMERA_Adjust_roll(long roll_degrees, int frames))
UNUSED(void CAMERA_Adjust_rotation(Camera *camera, long rotation))
UNUSED(void CAMERA_Adjust_tilt(Camera *camera, long tilt))
UNUSED(void CAMERA_SetShake(Camera *camera, long shake, long scale))
void CAMERA_SetSmoothValue(Camera *camera, long smooth) { (void)camera; CHECK(smooth == 0); }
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
UNUSED(void ScriptKillInstance(Instance *instance, int effect))
UNUSED_VALUE(intptr_t SetMonsterAlarmData(Instance *sender, Position *position, int type))
UNUSED_VALUE(intptr_t SetObjectData(int x, int y, int PathNumber, Instance *Force, int node))
UNUSED_VALUE(MultiSignal *SIGNAL_FindSignal(Level *level, long id))
UNUSED(void SOUND_ResetMusicModifier(long modifier))
UNUSED(void SOUND_SetMusicModifier(long modifier))
UNUSED(void SOUND_SetVoiceVolume(int newVolume))
UNUSED_VALUE(int STREAM_IsMorphInProgress(void))
UNUSED(void VM_ProcessVMObjectSetColor_S(Level *level, VMObject *vmobject))
UNUSED(void VM_VMObjectSetTable(Level *level, VMObject *vmobject, int table))
UNUSED(void INSTANCE_Broadcast(Instance *sender, long whatAmIMask, int Message, intptr_t Data))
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
