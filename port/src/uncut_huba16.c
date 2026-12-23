/*
 * -uncut: a health upgrade on the ledge of huba16.
 *
 * The room has an EAGGOTS (3290) there. It is not in the room's object list, so
 * it never appears. It becomes huba18's health upgrade (healthu), turned toward
 * the room, and healthu joins the list. Its UniqueID is one that no unit has
 * (lost_levels.c, NEW_UNIQUE_ID). Scripts find instances by it in each loaded
 * unit: 3297, the next one after huba16's own, is a camera path of huba10.
 *
 * Each health upgrade on the disc has an event. When Raziel comes near (640),
 * the first upgrade of the game is shown, and he speaks about it (voice 402). A
 * flag of the event 1 of unit -9233 remembers that. huba16 gets huba18's event
 * with its markers and camera paths. They are around the upgrade as huba18's
 * are, turned by 225 degrees, so the cameras look from over the room. huba18's
 * upgrade is 242 over its floor. The far shot is 4991 away there. That is
 * outside huba16, so it is 2800 away here.
 *
 * Called from add_uncut_huba16 (mod_files.c) at start-up.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "uncut_huba16.h"
#include "uncut_script.h"   /* copy_intro */

#define HUBA16              "huba16"
#define HUBA16_SCENE_FROM   "huba18"
#define HUBA16_UPGRADE_ID   6453
#define HUBA16_SCENE_ID     6462        /* lost_levels.c, NEW_UNIQUE_ID: 6450-6461 are taken */
#define HUBA16_TURN         2560        /* 225 degrees */
#define HUBA16_FAR          2800

/* huba18's scene for its upgrade `own`, as huba16's: the new event's number, or 0 */
static int huba16_scene(Drm *d, Drm *s, long upgrade, long own)
{
    long sIntros = ptr(s, T(s) + 0x0C), sCount = g32(s, T(s) + 0x08), pi = ptr(s, 0xDC), ev, list, i, k;
    long dIntros, dCount = g32(d, T(d) + 0x08), dpi = ptr(d, 0xDC), newEv, newList, events, unit = g32(d, 0xF8);
    /* huba18's upgrade is 242 over its floor, and huba16's is on the ledge */
    Turn turn = { { g16(s, own + 0x20), g16(s, own + 0x22), g16(s, own + 0x24) },
        { g16(d, upgrade + 0x20), g16(d, upgrade + 0x22), g16(d, upgrade + 0x24) + 242 }, HUBA16_TURN, HUBA16_FAR };
    int n, made = 0, number = 0, nact, found = 0;
    long source[8];

    if ((pi == 0) || (g32(s, pi) != 1) || (dpi == 0) || (g32(d, dpi) <= 0))
    {
        return 0;
    }

    ev = ptr(s, pi + 4);
    n = g16(s, ev + 2);
    nact = s->body[ev + 4];
    list = ptr(s, ev + 0x10);

    if (n > (int)(sizeof(source) / sizeof(source[0])))
    {
        return 0;
    }

    /* its instances: the upgrade, and the intros that go with it */
    for (k = 0; k < n; k++)
    {
        long ob = ptr(s, list + k * 4), id;

        if (g16(s, ob) != 1)
        {
            continue;
        }

        id = g32(s, ob + 8);

        for (i = 0; (i < sCount) && (g32(s, sIntros + i * INTRO_SIZE + 0x14) != id); i++)
        {
        }

        if (i == sCount)
        {
            return 0;
        }

        if (sIntros + i * INTRO_SIZE == own)
        {
            source[k] = -1;
            found = 1;
        }
        else if (made < 6)
        {
            source[k] = sIntros + i * INTRO_SIZE;
            made++;
        }
        else
        {
            return 0;
        }
    }

    if (!found)
    {
        return 0;
    }

    /* the intros: copied, placed, with UniqueIDs of their own */
    dIntros = grow_intros(d, made);
    made = 0;

    for (k = 0; (k < n) && !d->bad; k++)
    {
        long ob = ptr(s, list + k * 4);

        if ((g16(s, ob) != 1) || (source[k] < 0))
        {
            continue;
        }

        if ((g32(s, source[k] + 0x30) != 0) || !copy_intro(d, dIntros + (dCount + made) * INTRO_SIZE, s, source[k], &turn))
        {
            return 0;       /* data or a signal: not as expected */
        }

        p32(d, dIntros + (dCount + made) * INTRO_SIZE + 0x14, HUBA16_SCENE_ID + made);
        source[k] = HUBA16_SCENE_ID + made;     /* now its UniqueID */
        made++;
    }

    /* the event: numbered after huba16's own */
    for (i = 0; i < g32(d, dpi); i++)
    {
        int e = g16(d, ptr(d, dpi + 4 + i * 4));

        number = (e >= number) ? e + 1 : number;
    }

    newEv = copy_in(d, s, ev, 0x1C);
    newList = append(d, (long)n * 4);

    if (d->bad)
    {
        return 0;
    }

    p16(d, newEv, number);
    p32(d, newEv + 0x10, newList);
    add_reloc(d, newEv + 0x10);

    for (k = 0; (k < n) && !d->bad; k++)
    {
        long ob = ptr(s, list + k * 4), nob;
        int type = g16(s, ob);

        if ((type != 1) && (type != 3))
        {
            return 0;
        }

        nob = copy_in(d, s, ob, (type == 1) ? 0x14 : 0x0C);

        if (type == 1)
        {
            p32(d, nob + 4, unit);
            p32(d, nob + 8, (source[k] < 0) ? HUBA16_UPGRADE_ID : source[k]);
        }

        p32(d, newList + k * 4, nob);
        add_reloc(d, newList + k * 4);
    }

    /* its conditions and actions, with their code */
    for (i = 0x14; (i <= 0x18) && !d->bad; i += 4)
    {
        long sl = ptr(s, ev + i), nl;

        if (sl == 0)
        {
            continue;
        }

        nl = append(d, (long)nact * 4);
        p32(d, newEv + i, nl);
        add_reloc(d, newEv + i);

        for (k = 0; (k < nact) && !d->bad; k++)
        {
            long sp = ptr(s, sl + k * 4), np, code;

            if (sp == 0)
            {
                continue;
            }

            np = copy_in(d, s, sp, 8);
            code = copy_in(d, s, ptr(s, sp + 4), (long)(g16(s, sp) & 0xFFFF) * 2);
            p32(d, np + 4, code);
            add_reloc(d, np + 4);
            p32(d, nl + k * 4, np);
            add_reloc(d, nl + k * 4);
        }
    }

    /* huba16's events, and the new one */
    events = append(d, 4 + (g32(d, dpi) + 1) * 4);

    if (d->bad)
    {
        return 0;
    }

    p32(d, events, g32(d, dpi) + 1);

    for (i = 0; i < g32(d, dpi); i++)
    {
        p32(d, events + 4 + i * 4, ptr(d, dpi + 4 + i * 4));
        add_reloc(d, events + 4 + i * 4);
    }

    p32(d, events + 4 + i * 4, newEv);
    add_reloc(d, events + 4 + i * 4);
    p32(d, 0xDC, events);

    return d->bad ? 0 : number;
}

int uncut_huba16(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t reportSize)
{
    unsigned char *hd = NULL, *sd = NULL, *out = NULL;
    long hds, sds, outSize = 0, intros, count, i, upgrade = -1, own;
    Drm d, s;
    int ok = 0, number;

    memset(&d, 0, sizeof(d));
    memset(&s, 0, sizeof(s));

    hd = read_unit_file(read, ctx, HUBA16, "drm", &hds);
    sd = read_unit_file(read, ctx, HUBA16_SCENE_FROM, "drm", &sds);

    if ((hd == NULL) || (sd == NULL) || !level_load(&d, hd, hds) || !level_load(&s, sd, sds))
    {
        snprintf(report, reportSize, "%s or %s isn't on the disc as expected", HUBA16, HUBA16_SCENE_FROM);
        goto done;
    }

    intros = ptr(&d, T(&d) + 0x0C);
    count = g32(&d, T(&d) + 0x08);

    for (i = 0; i < count; i++)
    {
        long it = intros + i * INTRO_SIZE;

        if ((memcmp(d.body + it, "EAGGOTS", 8) == 0) && (g32(&d, it + 0x14) == 3290))
        {
            upgrade = it;
        }
    }

    /* not the disc's huba16, or its EAGGOTS has data, a spline or a signal */
    if ((upgrade < 0) || g32(&d, upgrade + 0x30) || g32(&d, upgrade + 0x38) || g32(&d, upgrade + 0x3C) ||
        (ptr(&d, 0x8C) == 0))
    {
        snprintf(report, reportSize, "%s isn't the disc's", HUBA16);
        goto done;
    }

    /* huba18's own upgrade, on the ledge and turned toward the room */
    if ((own = find_intro(&s, "healthu", 1)) != 0)
    {
        Turn turn = { { g16(&s, own + 0x20), g16(&s, own + 0x22), g16(&s, own + 0x24) }, { 11712, -8463, 4800 }, 512, 0 };

        own = copy_intro(&d, upgrade, &s, own, &turn) ? own : 0;
    }

    if (own == 0)
    {
        snprintf(report, reportSize, "%s's health upgrade isn't as expected", HUBA16_SCENE_FROM);
        goto done;
    }

    p32(&d, upgrade + 0x10, 0);
    p32(&d, upgrade + 0x14, HUBA16_UPGRADE_ID);
    add_object_name(&d, "healthu");

    if (d.bad)
    {
        snprintf(report, reportSize, "no memory");
        goto done;
    }

    if ((number = huba16_scene(&d, &s, upgrade, own)) == 0)
    {
        snprintf(report, reportSize, "%s's health upgrade scene isn't as expected", HUBA16_SCENE_FROM);
        goto done;
    }

    out = drm_save(&d, &outSize);

    if (d.bad || (out == NULL))
    {
        snprintf(report, reportSize, "no memory");
        goto done;
    }

    add_unit_file(add, ctx, HUBA16, "drm", out, outSize);
    snprintf(report, reportSize, "EAGGOTS is a health upgrade (healthu), with %s's scene as event %d", HUBA16_SCENE_FROM, number);
    ok = 1;

done:
    drm_free(&d);
    drm_free(&s);
    free(hd);
    free(sd);
    free(out);
    return ok;
}
