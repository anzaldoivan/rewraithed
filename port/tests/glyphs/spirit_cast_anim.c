/* uncut_spirit_cast.c: Raziel's Spirit Glyph cast appended to the main
 * disc's raziel.drm. The .drm images here are made by the test from counting
 * patterns, in the layout of the discs' raziel.drm: April's keylist 117 has
 * an empty last section, whose pointer is keylist 118. The result goes
 * through the game's loader (LOAD_RelocBinaryData), then the new keylist's
 * events through the game's animation code (G2AnimSection_AdvanceOverInterval). */
#include "uncut_spirit_cast.h"
#include "Game/LOAD3D.h"
#include "Game/G2/ANIMG2.h"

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

_Static_assert(sizeof(void *) == 4, "game object ABI must be 32-bit");

enum
{
    MAX_BODY = 65536,
    MAX_RELOCS = 4096,
    DISC_ANIMS = 230,
    APRIL_ANIMS = 194,
    SEGMENTS = 66,
};

/* a .drm's body and the offsets of its pointers */
typedef struct
{
    unsigned char body[MAX_BODY];
    long size;
    long relocs[MAX_RELOCS];
    int count;
    long keylist;        /* the cast keylist (179 or 117) */
    long sections[3];    /* its sections' data, and the size of each */
    long sectionSize[3];
} Image;

static Image disc;
static Image april;
static int april_present;

static struct
{
    unsigned char *data;
    long size;
    int calls;
} added;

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

static unsigned long get32(const unsigned char *p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

/* `size` bytes at the end of the body, 4-aligned, filled with a pattern */
static long reserve(Image *im, long size, int seed)
{
    long at = (im->size + 3) & ~3L;

    CHECK(at + size <= MAX_BODY);
    for (long i = 0; i < size; i++)
    {
        im->body[at + i] = (unsigned char)(seed + i * 7);
    }
    im->size = at + size;
    return at;
}

static void pointer(Image *im, long at, long target)
{
    CHECK(im->count < MAX_RELOCS);
    put32(im->body + at, (unsigned long)target);
    im->relocs[im->count++] = at;
}

/* fx list entries: G2AnimFxHeader (size and section, type, keyframe), then
 * an effect (number and modifiers) */
static long fx_list(Image *im, const unsigned char (*effects)[3], int count)
{
    long at = reserve(im, 8 * count + 4, 0);

    for (int i = 0; i < count; i++)
    {
        unsigned char *e = im->body + at + 8 * i;
        e[0] = 0x20;
        e[1] = 1;
        put16(e + 2, effects[i][0]);
        e[4] = effects[i][1];
        e[5] = effects[i][2];
        e[6] = e[7] = 0;
    }
    im->body[at + 8 * count] = 0;
    im->body[at + 8 * count + 1] = 0xFF;
    return at;
}

/* A keylist: header, a pointer per section, channel flags, then the data of
 * each section. A section with no data points at the keylist's end. */
static long keylist(Image *im, int s0, int keys, int timePerKey, long fx, const long *sizes, int seed, int cast)
{
    long at = reserve(im, 0x14 + 3 * 4 + 52, seed);
    unsigned char *k = im->body + at;
    long data;

    k[0] = 3;
    k[1] = k[2] = k[3] = (unsigned char)s0;
    put16(k + 4, (unsigned int)keys);
    put16(k + 6, (unsigned int)timePerKey);
    if (fx != 0)
    {
        pointer(im, at + 0x10, fx);
    }
    else
    {
        put32(k + 0x10, 0);
    }

    for (int i = 0; i < 3; i++)
    {
        data = (sizes[i] > 0) ? reserve(im, sizes[i], seed + 31 * i) : im->size;
        pointer(im, at + 0x14 + 4 * i, data);
        if (cast)
        {
            im->sections[i] = data;
            im->sectionSize[i] = sizes[i];
        }
    }
    return at;
}

static int by_place(const void *a, const void *b)
{
    return (*(const long *)a > *(const long *)b) - (*(const long *)a < *(const long *)b);
}

/* An object: numModels 1, numAnims, its model's segments, the cast keylist
 * (with `cast` events), and other keylists before and after it. */
static void make_image(Image *im, int anims, int castID, int segments, int s0, int keys, int timePerKey,
                       const long *sizes, const unsigned char (*cast)[3], int castEvents)
{
    static const long other[3] = {40, 24, 16};
    static const unsigned char other_fx[1][3] = {{1, 5, 9}};
    long object, fx, model, models, before, after, list;

    memset(im, 0, sizeof(*im));
    object = reserve(im, 0x4C, 0);
    memset(im->body, 0, 0x4C);
    fx = fx_list(im, cast, castEvents);
    model = reserve(im, 0x38, 3);
    put32(im->body + model + 0x18, (unsigned long)segments);
    models = reserve(im, 4, 0);
    pointer(im, models, model);
    before = keylist(im, 100, 2, 100, fx_list(im, other_fx, 1), other, 11, 0);
    im->keylist = keylist(im, s0, keys, timePerKey, fx, sizes, 41, 1);
    after = keylist(im, 100, 2, 100, 0, other, 71, 0);
    list = reserve(im, 4 * anims, 0);
    for (int i = 0; i < anims; i++)
    {
        pointer(im, list + 4 * i, (i == castID) ? im->keylist : (i > castID) ? after : before);
    }

    im->body[object + 0x08] = 1;
    put16(im->body + object + 0x0A, (unsigned int)anims);
    pointer(im, object + 0x0C, models);
    pointer(im, object + 0x10, list);
    qsort(im->relocs, (size_t)im->count, sizeof(im->relocs[0]), by_place);      /* as in the discs' files */
}

/* the Sound Glyph's keylist 179: blast rings (15), rumble (20), lightning
 * (14), the ring trigger (8) at keyframe 32 */
static const unsigned char sound_events[5][3] = {{1, 15, 12}, {24, 20, 55}, {30, 14, 12}, {32, 8, 0}, {35, 7, 24}};
/* April's keylist 117: particles (5), a glow (7), the ring trigger at 58 */
static const unsigned char april_events[4][3] = {{1, 5, 107}, {15, 7, 29}, {58, 8, 0}, {59, 5, 108}};

static void make_disc(void)
{
    static const long sizes[3] = {480, 1614, 114};
    make_image(&disc, DISC_ANIMS, 179, SEGMENTS, 120, 50, 120, sizes, sound_events, 5);
}

static void make_april(void)
{
    static const long sizes[3] = {672, 1228, 0};
    make_image(&april, APRIL_ANIMS, 117, SEGMENTS, 100, 43, 204, sizes, april_events, 4);
    april_present = 1;
}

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

static unsigned char *read_main(void *ctx, const char *path, long *size)
{
    CHECK(ctx == &added && strcmp(path, "\\kain2\\object\\raziel\\raziel.drm") == 0);
    return file_of(&disc, size);
}

static unsigned char *read_april(void *ctx, const char *path, long *size)
{
    CHECK(ctx == &added && strcmp(path, "\\kain2\\object\\raziel\\raziel.drm") == 0);
    return april_present ? file_of(&april, size) : NULL;
}

static void add(void *ctx, const char *path, const unsigned char *data, long size)
{
    CHECK(ctx == &added && strcmp(path, UNCUT_RAZIEL_DRM) == 0);
    free(added.data);
    added.data = malloc((size_t)size);
    memcpy(added.data, data, (size_t)size);
    added.size = size;
    added.calls++;
}

static int build(char *report, size_t size)
{
    added.calls = 0;
    return uncut_spirit_cast_anim(read_main, read_april, add, &added, report, size);
}

/* The patched file, loaded as the game loads an object: relocated in place,
 * the body moved to the start. Every pointer the loader resolved must land
 * in the object. */
static Object *load(intptr_t **buffer)
{
    long table;
    long count = (long)get32(added.data);
    intptr_t *data = malloc((size_t)added.size);

    memcpy(data, added.data, (size_t)added.size);
    table = LOAD_RelocBinaryData(data, added.size);
    CHECK(table == ((count + 512) / 512) * 512 * 4);
    for (long i = 0; i < count; i++)
    {
        long at = (long)get32(added.data + 4 + 4 * i);
        uintptr_t target = *(uintptr_t *)((char *)data + at);
        CHECK(target >= (uintptr_t)data && target <= (uintptr_t)data + (uintptr_t)(added.size - table));
    }
    *buffer = data;
    return (Object *)data;
}

/* What the cast keylist plays: its own events, then Retail's cast feedback,
 * at keylist units. The Sunlight Glyph's chimes (sfx 48) and rumble come at
 * the units before the ring trigger they have in its cast (trigger at 4150),
 * rounded to a keyframe. A flash and the Sunlight Glyph's ring sound (alarm
 * 11, canned sound 1, as its keylist 206 has it) come with the trigger. */
typedef struct
{
    int time;
    int section;
    int kind;     /* 0 a sound, 1 an effect, 2 an alarm */
    int number;   /* sfx, effect or alarm command */
    int a, b;     /* volume and pitch, the effect's modifiers, or the alarm's data */
} Expected;

static const Expected april_cast[] = {
    {100, 0, 1, 5, 107, 0}, {1500, 0, 1, 7, 29, 0}, {2400, 1, 0, 48, 100, 600}, {2600, 0, 1, 19, 1, 5},
    {2700, 1, 0, 48, 90, 480}, {3200, 1, 0, 48, 100, 480}, {3300, 0, 1, 20, 80, 35}, {3600, 1, 0, 48, 90, 680},
    {4100, 1, 0, 48, 80, 480}, {4400, 0, 1, 19, 1, 5}, {4500, 1, 0, 48, 70, 680}, {5000, 1, 0, 48, 60, 480},
    {5800, 0, 1, 8, 0, 0}, {5800, 0, 1, 16, 0, 0}, {5800, 0, 2, 11, 1, 0}, {5900, 0, 1, 5, 108, 0},
};

typedef struct
{
    int at;
    int section;
    int kind;
    int number;
    int a, b;
} Heard;

static Heard heard[64];
static int heard_count;
static int now;
static G2Anim anim;

static long cast_callback(G2Anim *a, int section, G2AnimCallbackMsg msg, long kind, const void *data, void *instance)
{
    CHECK(a == &anim && instance == &anim && section >= 0 && section < 3);
    if (msg == G2ANIM_MSG_PLAYEFFECT)
    {
        CHECK(heard_count < 64 && kind >= 0 && kind <= 2);
        Heard *h = &heard[heard_count++];
        h->at = now;
        h->section = section;
        h->kind = (int)kind;
        if (kind == 0)
        {
            const AnimSoundData *sound = data;
            h->number = sound->sfxToneID;
            h->a = sound->volume;
            h->b = sound->pitch;
            CHECK(sound->minVolDistance == 3500);
        }
        else if (kind == 2)
        {
            const AlarmData *alarm = data;
            h->number = alarm->command;
            h->a = alarm->data;
            h->b = 0;
        }
        else
        {
            const ObjectEffect *effect = data;
            h->number = effect->effectNumber;
            h->a = effect->modifierList[0];
            h->b = effect->modifierList[1];
        }
    }
    else
    {
        CHECK(msg == G2ANIM_MSG_DONE);
    }
    return kind;
}

/* the keylist's events, played by the game's animation code at 30 FPS,
 * 60 FPS and in large steps: each once, in the step that reaches its time */
static void check_events(G2AnimKeylist *k, const Expected *expected, int count)
{
    static const int steps[] = {100, 50, 3000};
    int duration = (k->keyCount - 1) * k->timePerKey + k->s0TailTime;

    for (size_t r = 0; r < sizeof(steps) / sizeof(steps[0]); r++)
    {
        memset(&anim, 0, sizeof(anim));
        anim.sectionCount = 3;
        for (int i = 0; i < 3; i++)
        {
            anim.section[i] = (G2AnimSection){
                .sectionID = (unsigned char)i, .keylistID = 230, .keylist = k, .speedAdjustment = 4096,
                .firstSeg = (unsigned char)(1 + i), .callback = (void *)cast_callback, .callbackData = &anim,
            };
        }
        heard_count = 0;
        for (now = steps[r]; now - steps[r] < duration; now += steps[r])
        {
            for (int i = 0; i < 3; i++)
            {
                G2AnimSection_AdvanceOverInterval(&anim.section[i], (short)steps[r]);
            }
        }

        /* each expected event matches one event heard, in the step that
         * reached its time */
        CHECK(heard_count == count);
        for (int i = 0; i < count; i++)
        {
            const Expected *e = &expected[i];
            int at = (e->time + steps[r] - 1) / steps[r] * steps[r];
            int j = 0;

            while (j < heard_count && !(heard[j].section == e->section && heard[j].kind == e->kind &&
                                        heard[j].number == e->number && heard[j].a == e->a && heard[j].b == e->b &&
                                        heard[j].at == at))
            {
                j++;
            }
            CHECK(j < heard_count);
            heard[j].at = -1;
        }
    }
}

/* The patched object: the disc's keylists unchanged, one more, and its
 * sections copied byte for byte from `source`. */
static G2AnimKeylist *check_object(Object *object, intptr_t *buffer, const Image *source, int keys, int timePerKey,
                                   int s0)
{
    G2AnimKeylist *k;
    unsigned char *original = malloc((size_t)disc.size);
    long count = (long)get32(added.data);

    /* the disc's relocations first, then the keylist's 4 and animList's 231 */
    CHECK(count == disc.count + 4 + DISC_ANIMS + 1);
    for (int i = 0; i < disc.count; i++)
    {
        CHECK((long)get32(added.data + 4 + 4 * i) == disc.relocs[i]);
    }

    CHECK(object->numAnims == DISC_ANIMS + 1 && object->numModels == 1);
    memcpy(original, disc.body, (size_t)disc.size);
    for (int i = 0; i < DISC_ANIMS; i++)
    {
        long at = (long)get32(disc.body + get32(disc.body + 0x10) + 4 * i);
        CHECK((char *)object->animList[i] == (char *)buffer + at);
    }
    /* nothing of the disc's body moved or changed but animList and numAnims;
     * its pointers are resolved */
    for (int i = 0; i < disc.count; i++)
    {
        if (disc.relocs[i] != 0x10)
        {
            CHECK(*(uintptr_t *)((char *)buffer + disc.relocs[i]) == (uintptr_t)buffer + get32(original + disc.relocs[i]));
        }
        put32(original + disc.relocs[i], get32((unsigned char *)buffer + disc.relocs[i]));
    }
    for (long i = 0; i < disc.size; i++)
    {
        if ((i < 0x0A || i > 0x0B) && (i < 0x10 || i > 0x13))
        {
            CHECK(((unsigned char *)buffer)[i] == original[i]);
        }
    }
    free(original);
    CHECK((char *)object->animList >= (char *)buffer + disc.size);

    k = object->animList[DISC_ANIMS];
    CHECK((char *)k >= (char *)buffer + disc.size);
    CHECK(k->sectionCount == 3 && k->s0TailTime == s0 && k->keyCount == keys && k->timePerKey == timePerKey);
    CHECK(memcmp((char *)k + 0x14 + 12, source->body + source->keylist + 0x14 + 12, 52) == 0);
    for (int i = 0; i < 3; i++)
    {
        CHECK((char *)k->sectionData[i] - (char *)k == source->sections[i] - source->keylist);
        CHECK(memcmp(k->sectionData[i], source->body + source->sections[i], (size_t)source->sectionSize[i]) == 0);
    }
    CHECK((char *)k->fxList > (char *)k && (char *)k->fxList < (char *)object->animList);
    return k;
}

static void check_april(void)
{
    char report[256];
    intptr_t *buffer;
    Object *object;

    scenario = "April's keylist 117 as keylist 230";
    make_disc();
    make_april();
    CHECK(build(report, sizeof(report)) == 1 && added.calls == 1);
    CHECK(strcmp(report, "keylist 230 from the April prototype's keylist 117 (ring at 5800 units)") == 0);
    object = load(&buffer);
    /* the empty last section points at April's keylist 118, which is not copied */
    CHECK(april.sectionSize[2] == 0 && april.sections[2] == (long)get32(april.body + get32(april.body + 0x10) + 4 * 118));
    check_events(check_object(object, buffer, &april, 43, 204, 100), april_cast,
                 sizeof(april_cast) / sizeof(april_cast[0]));
    free(buffer);
}

/* There is no cast without the April disc: no file from it, or no reader. */
static void check_no_april(void)
{
    char report[256];

    scenario = "no raziel.drm from the April disc";
    make_disc();
    april_present = 0;
    CHECK(build(report, sizeof(report)) == 0 && added.calls == 0);
    CHECK(strcmp(report, "no raziel.drm from the April disc") == 0);

    scenario = "no readApril";
    make_disc();
    make_april();
    added.calls = 0;
    CHECK(uncut_spirit_cast_anim(read_main, NULL, add, &added, report, sizeof(report)) == 0 && added.calls == 0);
    CHECK(strcmp(report, "no raziel.drm from the April disc") == 0);
}

static void check_refusal(const char *name, void (*change)(void), const char *why)
{
    char report[256];

    scenario = name;
    make_disc();
    make_april();
    change();
    CHECK(build(report, sizeof(report)) == 0 && added.calls == 0);
    if (strcmp(report, why) != 0)
    {
        fprintf(stderr, "%s %s: \"%s\"\n", VARIANT, name, report);
    }
    CHECK(strcmp(report, why) == 0);
}

static void no_april_keylist(void)
{
    static const long sizes[3] = {672, 1228, 0};
    make_image(&april, 100, 99, SEGMENTS, 100, 43, 204, sizes, april_events, 4);
}

static void other_segments(void)
{
    static const long sizes[3] = {672, 1228, 0};
    make_image(&april, APRIL_ANIMS, 117, SEGMENTS - 1, 100, 43, 204, sizes, april_events, 4);
}

static void too_many_keylists(void)
{
    static const long sizes[3] = {480, 1614, 114};
    make_image(&disc, 255, 179, SEGMENTS, 120, 50, 120, sizes, sound_events, 5);
}

/* a pointer from elsewhere into the middle of the cast keylist's data */
static void pointer_into_keylist(void)
{
    long at = reserve(&april, 4, 0);
    pointer(&april, at, april.sections[1] + 100);
}

/* a pointer inside the cast keylist's data */
static void pointer_in_keylist(void)
{
    pointer(&april, april.sections[0] + 8, 0);
}

static void no_trigger(void)
{
    april.body[get32(april.body + april.keylist + 0x10) + 2 * 8 + 4] = 9;
}

/* the events' place is outside the file */
static void events_outside(void)
{
    put32(april.body + april.keylist + 0x10, 0x80000000UL);
}

static void bad_table(void)
{
    disc.relocs[3] = disc.size + 64;
}

int main(void)
{
    check_april();
    check_no_april();
    check_refusal("no keylist 117 in April's raziel.drm", no_april_keylist, "the cast keylist is not as expected");
    check_refusal("April's Raziel has another segment count", other_segments,
                  "April's raziel.drm does not fit the disc's Raziel");
    check_refusal("255 keylists on the disc", too_many_keylists,
                  "the disc's raziel.drm has an unexpected keylist count");
    check_refusal("a pointer into April's keylist 117", pointer_into_keylist, "the cast keylist is not as expected");
    check_refusal("a pointer inside April's keylist 117", pointer_in_keylist, "the cast keylist is not as expected");
    check_refusal("no ring trigger in keylist 117", no_trigger, "the cast keylist has no ring trigger");
    check_refusal("the events are outside April's file", events_outside, "the cast keylist has no ring trigger");
    check_refusal("a relocation outside the disc's raziel.drm", bad_table, "the disc's raziel.drm is not as expected");
    free(added.data);
    return 0;
}

/* PsyCross's library also has GUI references. The fixture never opens it. */
void port_osd_note(const char *format, ...) { (void)format; }
void PsyX_PortVideoHotkey(int scancode) { (void)scancode; }
void PsyX_PortCycleDisplay(void) {}
int port_feedback_allowed(int y) { (void)y; return 0; }
void port_save_screenshot(const unsigned char *rgba, int width, int height)
{
    (void)rgba; (void)width; (void)height;
}
