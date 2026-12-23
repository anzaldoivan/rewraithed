/*
 * -uncut: a possessed Turelim moves his arms when he works a lever
 * (uncut_possession.c).
 *
 * The February prototype has an animation for a possessed monster at a switch,
 * MONSTER_ANIM_FLIPSWITCH (MON_DoEntry). The disc's monsters have none. April's
 * Turelim has the disc's skeleton and a clip with both arms, for
 * MONSTER_ANIM_SHOVE. The clip goes to the end of the disc's morlock.drm. Its
 * row of the animation table goes to a row that the disc leaves empty.
 *
 * Called from add_uncut_april_clips (mod_files.c) at start-up.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common.h"
#include "Game/MONSTER/MONSTER.h"

#include "uncut_monster_clip.h"
#include "uncut_spirit_cast.h"  /* copy_keylist */

#define O_DATA          0x1C    /* Object */
#define NO_ANIM         -1

/* April's MonsterAttributes: a number more in front of these */
#define APRIL_SUB       0x34
#define APRIL_ROWS      0x44

static int number(Drm *d, long at)
{
    if ((at < 0) || (at >= d->size))
    {
        d->bad = 1;
        return NO_ANIM;
    }

    return (signed char)d->body[at];
}

/* the monster's animation rows, and the list that names one for each role */
static long rows_of(Drm *d, long subField, long rowField, long *roles)
{
    long attributes = ptr(d, O_DATA);

    *roles = ptr(d, ptr(d, ptr(d, attributes + subField)) + offsetof(MonsterSubAttributes, animList));

    return ptr(d, attributes + rowField);
}

/* the clip of April's row at the end of the disc's object, and its row: 1, or 0 */
static int add_clip(Drm *d, Drm *april)
{
    long roles, aprilRoles, rows = rows_of(d, offsetof(MonsterAttributes, subAttributesList), offsetof(MonsterAttributes, animList), &roles);
    long aprilRow = rows_of(april, APRIL_SUB, APRIL_ROWS, &aprilRoles), row = 0, clip;
    int count = number(d, ptr(d, O_DATA) + offsetof(MonsterAttributes, numAnims)), clips = g16(d, NUM_ANIMS), i;

    aprilRow += number(april, aprilRoles + MONSTER_ANIM_SHOVE) * (long)sizeof(MonsterAnim);

    for (i = 0; (i < count) && (row == 0); i++)
    {
        if (number(d, rows + i * (long)sizeof(MonsterAnim) + offsetof(MonsterAnim, index)) == NO_ANIM)
        {
            row = rows + i * (long)sizeof(MonsterAnim);
        }
    }

    if (d->bad || (rows == 0) || (roles == 0) || (aprilRoles == 0) || (row == 0) || (clips < 0) || (clips >= 127) ||
        (number(d, roles + MONSTER_ANIM_FLIPSWITCH) != NO_ANIM) || (number(april, aprilRoles + MONSTER_ANIM_SHOVE) == NO_ANIM) ||
        ((clip = copy_keylist(d, april, number(april, aprilRow + offsetof(MonsterAnim, index)))) == 0) || (g32(d, clip + KEYLIST_FX) != 0))
    {
        return 0;
    }

    list_keylist(d, clip);
    memcpy(d->body + row, april->body + aprilRow, sizeof(MonsterAnim));
    d->body[row + offsetof(MonsterAnim, index)] = (unsigned char)clips;
    d->body[roles + MONSTER_ANIM_FLIPSWITCH] = (unsigned char)((row - rows) / (long)sizeof(MonsterAnim));

    return !d->bad;
}

int uncut_monster_clip(UncutReadFile readMain, UncutReadFile readApril, UncutAddFile add, void *ctx,
                       char *report, size_t reportSize)
{
    long mainSize = 0, aprilSize = 0, size;
    unsigned char *mainFile = readMain(ctx, UNCUT_MORLOCK_DRM, &mainSize), *aprilFile = readApril(ctx, UNCUT_MORLOCK_DRM, &aprilSize), *out = NULL;
    Drm d = { 0 }, april = { 0 };

    if (drm_load(&d, mainFile, mainSize) && drm_load(&april, aprilFile, aprilSize) &&
        same_skeleton(&d, &april) && add_clip(&d, &april) && ((out = drm_save(&d, &size)) != NULL))
    {
        add(ctx, UNCUT_MORLOCK_DRM, out, size);
    }

    snprintf(report, reportSize, "%s", (out != NULL) ? "a possessed Turelim's arms at a lever" : "the Turelim of the disc or of the April disc is not as expected");
    free(out);
    drm_free(&d);
    drm_free(&april);
    free(mainFile);
    free(aprilFile);

    return out != NULL;
}
