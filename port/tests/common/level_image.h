/* Level files in the game's layout, for the tests of the start-up builders:
 * intros, events with their scripts, sound markers and sound banks. The writer
 * is the tests' own. It does not use the port's writer (uncut_forges.c), so a
 * fault there cannot hide here. Only the unit IDs are the port's (hash_unit), and
 * link.c checks them. */
#ifndef REWRAITHED_TEST_LEVEL_IMAGE_H
#define REWRAITHED_TEST_LEVEL_IMAGE_H

#include "check.h"
#include "Game/EVENT.h"
#include "Game/INSTANCE.h"
#include "Game/STREAM.h"

#include <stddef.h>
#include <string.h>

/* the offsets the builder writes at */
_Static_assert(sizeof(void *) == 4, "game level ABI must be 32-bit");
_Static_assert(offsetof(Level, objectNameList) == 0x8C && offsetof(Level, PuzzleInstances) == 0xDC &&
               offsetof(Level, streamUnitID) == 0xF8 && offsetof(Level, numIntros) == 0x78 &&
               offsetof(Level, NumberOfSFXMarkers) == 0xE8 && offsetof(Level, SFXMarkerList) == 0xEC, "Level");
_Static_assert(offsetof(Terrain, numIntros) == 0x08 && offsetof(Terrain, introList) == 0x0C, "Terrain");
_Static_assert(sizeof(Intro) == 0x4C && offsetof(Intro, flags) == 0x2C && offsetof(Intro, multiSpline) == 0x38, "Intro");
_Static_assert(sizeof(Event) == 0x1C && sizeof(EventInstanceObject) == 0x14 && sizeof(MultiSpline) == 0x50 &&
               sizeof(SplineKey) == 0x20 && sizeof(SFXMkr) == 0x24, "Event");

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
#define CAMERA(a)           GAME, ATTR(ATTR_CAMERA), ATTR(a)
#define RAZIEL(a)           PLAYER, ATTR(ATTR_ANIMATE), ATTR(a)
#define EFFECT(o, n)        OBJ(o), ATTR(ATTR_STARTEFFECT), NUM(n), SET
#define VOICE(n)            GAME, ATTR(ATTR_VOICEPLAY), NUM(n), SET

/* --- level images --- */

enum
{
    MAX_BODY = 65536,
    MAX_RELOCS = 4096,
    MAX_LIST = 32,
};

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

typedef struct
{
    unsigned char data[128];
    long size;
} SoundFile;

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

/* an intro with no path */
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

/* an intro with a MultiSpline of its own */
static void path_intro(Image *im, const char *name, int num, long id)
{
    intro(im, name, num, id, 0, 0, 0);
    pointer(im, im->intros[im->introCount - 1] + offsetof(Intro, multiSpline), reserve(im, sizeof(MultiSpline)));
}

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

/* a .snf: its header, the count of sfx, their IDs and one zero ID */
static void snf(SoundFile *file, int first, int second, int third)
{
    unsigned char *p = file->data;
    int count = (third != 0) ? 3 : 2;

    put16(p + 0x0A, (unsigned int)count);
    put16(p + 0x14, (unsigned int)first);
    put16(p + 0x16, (unsigned int)second);
    put16(p + 0x18, (unsigned int)third);
    file->size = (0x14 + (count + 1) * 2 + 3) & ~3L;
}

/* One more sfx for a .smf: a record of 24 bytes with its ID and the size of
 * its wave, then the wave. `fill` is each other byte. */
static void smf(SoundFile *file, int id, int wave, int fill)
{
    unsigned char *p = file->data;
    long at = (file->size != 0) ? file->size : 16;

    CHECK(at + 24 + wave <= (long)sizeof(file->data));
    put16(p + 8, get16(p + 8) + 1);
    memset(p + at, fill, (size_t)(24 + wave));
    put16(p + at, (unsigned int)id);
    put32(p + at + 0x14, (unsigned long)wave);
    file->size = at + 24 + wave;
}

/* the image as a file: its pointer table, then the body */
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

#endif
