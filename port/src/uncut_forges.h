/*
 * -uncut: the Fire Forge as huba12, in huba18's place, and the Sunlight
 * Forge as forge6, in bonus1's place (uncut_forges.c).
 */
#ifndef REWRAITHED_UNCUT_FORGES_H
#define REWRAITHED_UNCUT_FORGES_H

#include "uncut_image.h"   /* UncutReadFile, UncutAddFile */

/* huba12's files and huba11's changed ones, from the disc's: 1, or 0 with
 * why in `report` (on success, what was made) */
int uncut_fire_forge(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t reportSize);

/* forge6's files and conecte1's changed ones, as uncut_fire_forge; the
 * Lost Levels' forge6 is read by its game path too (the caller finds it) */
int uncut_sunlight_forge(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t reportSize);

#endif
