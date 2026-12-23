/*
 * -uncut: the way from the Smokestack up to Kain's Retreat
 * (uncut_lair_retreat.c).
 */
#ifndef REWRAITHED_UNCUT_LAIR_RETREAT_H
#define REWRAITHED_UNCUT_LAIR_RETREAT_H

#include <stddef.h>

#include "uncut_image.h"    /* UncutReadFile, UncutAddFile */

/* The Lost Levels' lair2, lair33, retreat6 and retreat7 with the link and its
 * scenes, and the textures of the rooms at the link. The scenes come from the
 * disc's cathy15 and cathy8, which `read` gives too. It gives the files to
 * `add` and returns 1, and `report` tells what it made. Otherwise it adds no
 * file and returns 0, and `report` tells why. */
int uncut_lair_retreat(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t reportSize);

#endif
