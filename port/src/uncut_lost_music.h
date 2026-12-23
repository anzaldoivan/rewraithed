/*
 * -uncut: the music of the Lost Levels that name none (uncut_lost_music.c).
 */
#ifndef REWRAITHED_UNCUT_LOST_MUSIC_H
#define REWRAITHED_UNCUT_LOST_MUSIC_H

#include "uncut_image.h"    /* UncutReadFile, UncutAddFile */

/* gives `add` each unit it changes; `ctx` is NULL for both */
void uncut_lost_music(UncutReadFile read, UncutAddFile add);

#endif
