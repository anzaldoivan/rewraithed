/*
 * -uncut: Raziel's Spirit Glyph cast (uncut_spirit.c). It goes in the main
 * disc's raziel.drm as one more keylist. mod_files.c serves the file as a
 * mods file.
 *
 * April's StateHandlerGlyphs casts the Spirit Glyph with keylist 117. Its
 * ring trigger is at 5800 of 8668 units. July and Retail removed it, but it
 * fits their Raziel. April's keylist 119 equals their keylist 113 (the Stone
 * Glyph's cast). Their particle object has its effects.
 *
 * The copy goes at the end of the .drm body, so nothing else moves. It holds
 * the keylist, its fx list, then a new animList with one more entry.
 * MEMPACK_RelocateObjectType relocates the copy with the object. The fx
 * list adds the Sunlight Glyph's chimes, rumble and ring sound (keylists 111
 * and 206). It also adds the Sound and Stone Glyphs' flash. Each event comes
 * at the same time before the ring trigger as in the Sunlight Glyph's cast.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "uncut_spirit_cast.h"

#define APRIL_CAST      117
#define SOUND_CAST      179     /* the disc's cast with the same sections */
#define MAX_EVENTS      128

#define MODEL_LIST      0x0C    /* Object */
#define ANIM_LIST       0x10
#define NUM_SEGMENTS    0x18    /* Model */
#define KEYLIST_DATA    0x14    /* G2AnimKeylist */
#define MAX_SECTIONS    16
#define RING_TRIGGER    8

/* an fx list entry (G2AnimFxHeader, then its data) */
typedef struct
{
    unsigned int keyframe;
    int size;
    unsigned char bytes[60];
} FxEvent;

/* the Sunlight Glyph's cast feedback, in units before its ring trigger:
 * sounds (AnimSoundData), effects (ObjectEffect) and alarms (AlarmData) */
enum
{
    SOUND = 0,
    EFFECT = 1,
    ALARM = 2,
};

static const struct
{
    int before;
    int section;
    int type;
    int data[4];
} feedback[] = {
    {3400, 1, SOUND, {48, 100, 600, 3500}},
    {3250, 0, EFFECT, {19, 1, 5, 0}},       /* GAMEPAD_Shock0(1, 5 * 4096) */
    {3100, 1, SOUND, {48, 90, 480, 3500}},
    {2650, 1, SOUND, {48, 100, 480, 3500}},
    {2500, 0, EFFECT, {20, 80, 35, 0}},     /* GAMEPAD_Shock1(80, 35 * 4096) */
    {2200, 1, SOUND, {48, 90, 680, 3500}},
    {1750, 1, SOUND, {48, 80, 480, 3500}},
    {1450, 0, EFFECT, {19, 1, 5, 0}},
    {1300, 1, SOUND, {48, 70, 680, 3500}},
    {850, 1, SOUND, {48, 60, 480, 3500}},
    {0, 0, EFFECT, {16, 0, 0, 0}},          /* flash 0 */
    {0, 0, ALARM, {11, 1}},                 /* the Sunlight Glyph's ring sound */
};

#define FEEDBACK ((int)(sizeof(feedback) / sizeof(feedback[0])))

/* the segments of the object's first model, or 0 */
static long segments(Drm *d)
{
    long model = ptr(d, ptr(d, MODEL_LIST));

    return (model != 0) ? g32(d, model + NUM_SEGMENTS) : 0;
}

int same_skeleton(Drm *a, Drm *b)
{
    return (segments(a) > 0) && (segments(a) == segments(b));
}

long copy_keylist(Drm *d, Drm *from, int id)
{
    long list = ptr(from, ANIM_LIST), start = ((id >= 0) && (id < g16(from, NUM_ANIMS))) ? ptr(from, list + id * 4) : 0;
    long data[MAX_SECTIONS], header, end, next = from->size, copy, i;
    int sections = g16(from, start) & 0xFF, s;

    header = end = start + KEYLIST_DATA + sections * 4;

    if ((list == 0) || (start == 0) || (sections == 0) || (sections > MAX_SECTIONS) ||
        ((g32(from, start + KEYLIST_FX) != 0) && (ptr(from, start + KEYLIST_FX) == 0)))
    {
        return 0;
    }

    for (s = 0; s < sections; s++)
    {
        data[s] = ptr(from, start + KEYLIST_DATA + s * 4);
        end = (data[s] > end) ? data[s] : end;

        if ((data[s] < header) || (data[s] > from->size))
        {
            return 0;
        }
    }

    /* The last section ends where the next target of an outside pointer
     * starts. In April's keylist 117, the last section has no data. */
    for (i = 0; i < from->count; i++)
    {
        long at = from->relocs[i], target = g32(from, at);

        if ((target >= end) && (target < next) && ((at < start) || (at >= header)))
        {
            next = target;
        }
    }

    end = next;

    for (i = 0; i < from->count; i++)
    {
        long at = from->relocs[i], target = g32(from, at);
        int ok = (target <= start) || (target >= end);

        for (s = 0; (s < sections) && !ok; s++)
        {
            ok = (target == data[s]);
        }

        if (!ok || ((at >= start) && (at < end) && (at != start + KEYLIST_FX) && ((at < start + KEYLIST_DATA) || (at >= header))))
        {
            return 0;
        }
    }

    copy = copy_in(d, from, start, end - start);

    for (s = 0; s < sections; s++)
    {
        p32(d, copy + KEYLIST_DATA + s * 4, copy + data[s] - start);
        add_reloc(d, copy + KEYLIST_DATA + s * 4);
    }

    return (d->bad || from->bad) ? 0 : copy;
}

int list_keylist(Drm *d, long keylist)
{
    int id = g16(d, NUM_ANIMS), i;
    long list = move_to_end(d, ANIM_LIST, id * 4, id * 4 + 4);

    p32(d, list + id * 4, keylist);
    p16(d, NUM_ANIMS, id + 1);

    for (i = 0; i <= id; i++)
    {
        add_reloc(d, list + i * 4);
    }

    return id;
}

/* The events at `at`, then the feedback, in time order. Returns the count, or
 * -1. `s0` is the time of one keyframe, and `trigger` gets the ring trigger's
 * keyframe. */
static int build_events(const Drm *april, long at, int s0, FxEvent *events, unsigned int *trigger)
{
    int count = 0;
    int found = 0;
    int i;

    while (at != 0)
    {
        int size;

        if (at < 0 || at > april->size - 4 || april->body[at + 1] == 0xFF)
        {
            break;
        }

        size = (april->body[at] & 0xF0) >> 2;

        if (size < 4 || at + size > april->size || count >= MAX_EVENTS - FEEDBACK)
        {
            return -1;
        }

        events[count].keyframe = april->body[at + 2] | (april->body[at + 3] << 8);

        if (april->body[at + 1] == 1 && size >= 5 && april->body[at + 4] == RING_TRIGGER && (april->body[at] & 0xF) == 0 && !found)
        {
            found = 1;
            *trigger = events[count].keyframe;
        }

        events[count].size = size;
        memcpy(events[count].bytes, april->body + at, (size_t)size);
        count++;

        at += size;
    }

    if (!found || s0 == 0)
    {
        return -1;
    }

    for (i = 0; i < FEEDBACK; i++)
    {
        long time = (long)*trigger * s0 - feedback[i].before;
        FxEvent *e = &events[count++];
        int size = (feedback[i].type == SOUND) ? 12 : 8;
        int d;

        e->keyframe = (time <= 0) ? 0 : (unsigned int)((time + s0 / 2) / s0);
        e->size = size;
        e->bytes[0] = (unsigned char)((size << 2) | feedback[i].section);
        e->bytes[1] = (unsigned char)feedback[i].type;
        e->bytes[2] = (unsigned char)e->keyframe;
        e->bytes[3] = (unsigned char)(e->keyframe >> 8);

        /* an effect's data are bytes, a sound's and an alarm's are shorts */
        for (d = 0; d < size - 4; d++)
        {
            int value = feedback[i].data[(feedback[i].type == EFFECT) ? d : d / 2];

            e->bytes[4 + d] = (unsigned char)((feedback[i].type == EFFECT || !(d & 1)) ? value : value >> 8);
        }
    }

    /* stable: the keylist's own events first at the same keyframe */
    for (i = 1; i < count; i++)
    {
        FxEvent e = events[i];
        int j = i;

        while (j > 0 && events[j - 1].keyframe > e.keyframe)
        {
            events[j] = events[j - 1];
            j--;
        }

        events[j] = e;
    }

    return count;
}

int uncut_spirit_cast_anim(UncutReadFile readMain, UncutReadFile readApril, UncutAddFile add, void *ctx,
                           char *report, size_t reportSize)
{
    static FxEvent events[MAX_EVENTS];
    long mainSize = 0, aprilSize = 0, size = 4, keylist = 0, fx;
    unsigned char *mainFile = readMain(ctx, UNCUT_RAZIEL_DRM, &mainSize), *out = NULL;
    unsigned char *aprilFile = (readApril != NULL) ? readApril(ctx, UNCUT_RAZIEL_DRM, &aprilSize) : NULL;
    const char *why = NULL;
    unsigned int trigger = 0;
    Drm d = { 0 }, april = { 0 };
    int count = 0, i;

    if (!drm_load(&d, mainFile, mainSize))
    {
        why = "the disc's raziel.drm is not as expected";
    }
    else if (aprilFile == NULL)
    {
        why = "no raziel.drm from the April disc";
    }
    else if (!drm_load(&april, aprilFile, aprilSize) || !same_skeleton(&d, &april))
    {
        why = "April's raziel.drm does not fit the disc's Raziel";
    }
    else if ((g16(&d, NUM_ANIMS) <= SOUND_CAST) || (g16(&d, NUM_ANIMS) >= 255))
    {
        why = "the disc's raziel.drm has an unexpected keylist count";
    }
    else if (((keylist = copy_keylist(&d, &april, APRIL_CAST)) == 0) ||
        (d.body[keylist] != (g16(&d, ptr(&d, ptr(&d, ANIM_LIST) + SOUND_CAST * 4)) & 0xFF)))
    {
        why = "the cast keylist is not as expected";
    }
    else if ((count = build_events(&april, g32(&d, keylist + KEYLIST_FX), d.body[keylist + 1], events, &trigger)) < 0)
    {
        why = "the cast keylist has no ring trigger";
    }

    for (i = 0; i < count; i++)
    {
        size += events[i].size;
    }

    if (why == NULL)
    {
        fx = append(&d, size);
        p32(&d, keylist + KEYLIST_FX, fx);
        add_reloc(&d, keylist + KEYLIST_FX);

        for (i = 0; (i < count) && !d.bad; fx += events[i++].size)
        {
            memcpy(d.body + fx, events[i].bytes, (size_t)events[i].size);
        }

        p16(&d, fx, 0xFF00);        /* the end */
        trigger *= d.body[keylist + 1];
        snprintf(report, reportSize, "keylist %d from the April prototype's keylist %d (ring at %u units)", list_keylist(&d, keylist),
                 APRIL_CAST, trigger);
        why = (d.bad || ((out = drm_save(&d, &size)) == NULL)) ? "out of memory" : NULL;
    }

    if (why == NULL)
    {
        add(ctx, UNCUT_RAZIEL_DRM, out, size);
    }
    else
    {
        snprintf(report, reportSize, "%s", why);
    }

    free(out);
    drm_free(&d);
    drm_free(&april);
    free(mainFile);
    free(aprilFile);

    return why == NULL;
}
