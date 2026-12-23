/*
 * -uncut: Raziel's Spirit Glyph cast, as one more keylist of the main
 * disc's raziel.drm (uncut_spirit_cast.c).
 */
#ifndef REWRAITHED_UNCUT_SPIRIT_CAST_H
#define REWRAITHED_UNCUT_SPIRIT_CAST_H

#include <stddef.h>

#include "uncut_image.h"    /* UncutReadFile, UncutAddFile */

#define UNCUT_RAZIEL_DRM "\\kain2\\object\\raziel\\raziel.drm"

/* The main disc's raziel.drm (readMain) with one more keylist: April's
 * Spirit Glyph cast (its keylist 117), from the April disc's raziel.drm
 * (readApril). Its ID is the main disc's keylist count (230 in Retail and
 * July 14). It gives the patched file to `add` and returns 1, and `report`
 * tells what it made. Otherwise it returns 0 and `report` tells why. */
int uncut_spirit_cast_anim(UncutReadFile readMain, UncutReadFile readApril, UncutAddFile add, void *ctx,
                           char *report, size_t reportSize);

/* --- a keylist of another build (uncut_monster_clip.c) --- */

#define NUM_ANIMS       0x0A    /* Object */
#define KEYLIST_FX      0x10    /* G2AnimKeylist */

/* 1 if the first models of the two objects have the same number of segments */
int same_skeleton(Drm *a, Drm *b);

/* Keylist `id` of the object `from` goes to the end of `d`. Returns its place, or
 * 0 if a section is outside it or a pointer from elsewhere points into it. Its
 * events stay behind. KEYLIST_FX has their place in `from`, or 0. */
long copy_keylist(Drm *d, Drm *from, int id);

/* the keylist at `keylist` joins the object's list: its ID */
int list_keylist(Drm *d, long keylist);

#endif
