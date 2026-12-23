/*
 * -uncut: a possessed Turelim's arms at a lever, as one more animation of the
 * disc's morlock.drm (uncut_monster_clip.c).
 */
#ifndef REWRAITHED_UNCUT_MONSTER_CLIP_H
#define REWRAITHED_UNCUT_MONSTER_CLIP_H

#include <stddef.h>

#include "uncut_image.h"    /* UncutReadFile, UncutAddFile */

#define UNCUT_MORLOCK_DRM "\\kain2\\object\\morlock\\morlock.drm"

/* The disc's morlock.drm (readMain) with April's clip (readApril) as its
 * animation for a switch. It gives the file to `add` and returns 1. Otherwise
 * it returns 0, and `report` tells why. */
int uncut_monster_clip(UncutReadFile readMain, UncutReadFile readApril, UncutAddFile add, void *ctx,
                       char *report, size_t reportSize);

#endif
