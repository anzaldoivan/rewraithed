/*
 * -uncut: the health upgrade of huba16 (uncut_huba16.c).
 */
#ifndef REWRAITHED_UNCUT_HUBA16_H
#define REWRAITHED_UNCUT_HUBA16_H

#include "uncut_image.h"    /* UncutReadFile, UncutAddFile */

/* huba16's file with the health upgrade (healthu, on its ledge) and its scene,
 * from the disc's: 1, or 0 with why in `report` */
int uncut_huba16(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t reportSize);

#endif
