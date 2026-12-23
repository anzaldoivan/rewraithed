/*
 * -uncut: a health upgrade in huba16. Its EAGGOTS (3290, on its ledge; never
 * in the unit's object list, so it never appeared) becomes a health upgrade, healthu,
 * turned toward the room, and healthu joins the object list. Its UniqueID
 * is one no unit uses (lost_levels.c, NEW_UNIQUE_ID): scripts find
 * instances by it in every loaded unit, and huba16's highest + 1, 3297, is
 * the camera path of huba10's lever, which then found the upgrade.
 *
 * Every health upgrade on the disc comes with an event of its unit's: as
 * Raziel nears it (640), the first of the whole game (a flag of unit
 * -9233's event 1, every one's) shows it, Raziel looking at it and saying
 * so (voice 402). huba16 gets huba18's, with its markers and camera paths:
 * placed about the upgrade as huba18's are about its own, the floor (242
 * under huba18's upgrade) on the ledge's (4800), turned 225 so the cameras
 * look from over the room (the ledge's open side) and Raziel along the
 * ledge, the far shot (huba18's 4991 away, outside huba16) 2800 away, over
 * the room's floor. They take UniqueIDs 6462 on, the event number after
 * huba16's own.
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

static const unsigned char huba16_healthu[INTRO_SIZE] =
{
    'h', 'e', 'a', 'l', 't', 'h', 'u', 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0,                         /* intronum */
    0x35, 0x19, 0, 0,                   /* UniqueID 6453 */
    0, 0, 0, 0, 0x00, 0x02, 0, 0,       /* rotation z 512 */
    0xC0, 0x2D, 0xF1, 0xDE, 0xC0, 0x12, /* position 11712, -8463, 4800 */
    0xBD, 0x00,                         /* maxRad 189 */
    0xFC, 0x8C, 0, 0,                   /* maxRadSq */
};

/* huba18's upgrade scene, as huba16's: the new event's number, or 0 */
static int huba16_scene(Drm *d, Drm *s, long upgrade)
{
    long sIntros = ptr(s, T(s) + 0x0C), sCount = g32(s, T(s) + 0x08), pi = ptr(s, 0xDC), ev, list, i, k;
    long dIntros, dCount = g32(d, T(d) + 0x08), dpi = ptr(d, 0xDC), newEv, newList, events, unit = g32(d, 0xF8);
    Turn turn = { { 0, 0, 0 }, { 0, 0, 0 }, HUBA16_TURN, HUBA16_FAR };
    int n, made = 0, number = 0, nact;
    long source[8];

    turn.to[0] = g16(d, upgrade + 0x20);
    turn.to[1] = g16(d, upgrade + 0x22);
    turn.to[2] = g16(d, upgrade + 0x24) + 242;      /* huba18's upgrade, over its floor */

    if ((pi == 0) || (g32(s, pi) != 1) || (dpi == 0) || (g32(d, dpi) <= 0))
    {
        return 0;
    }

    ev = ptr(s, pi + 4);
    n = g16(s, ev + 2);
    nact = s->body[ev + 4];
    list = ptr(s, ev + 0x10);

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

        if (memcmp(s->body + sIntros + i * INTRO_SIZE, "healthu", 8) == 0)
        {
            turn.from[0] = g16(s, sIntros + i * INTRO_SIZE + 0x20);
            turn.from[1] = g16(s, sIntros + i * INTRO_SIZE + 0x22);
            turn.from[2] = g16(s, sIntros + i * INTRO_SIZE + 0x24);
            source[k] = -1;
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

    if ((turn.from[0] == 0) && (turn.from[1] == 0) && (turn.from[2] == 0))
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
    long hds, sds, outSize = 0, intros, count, i, upgrade = -1;
    Drm d, s;
    int ok = 0, number;

    memset(&d, 0, sizeof(d));
    memset(&s, 0, sizeof(s));

    hd = read_unit_file(read, ctx, HUBA16, "drm", &hds);
    sd = read_unit_file(read, ctx, HUBA16_SCENE_FROM, "drm", &sds);

    if ((hd == NULL) || (sd == NULL) || !drm_load(&d, hd, hds) || !drm_load(&s, sd, sds))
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

    memcpy(d.body + upgrade, huba16_healthu, INTRO_SIZE);
    add_object_name(&d, "healthu");

    if (d.bad)
    {
        snprintf(report, reportSize, "no memory");
        goto done;
    }

    /* the upgrade's intro, found again: the scene moves the intro list */
    if ((number = huba16_scene(&d, &s, upgrade)) == 0)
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
