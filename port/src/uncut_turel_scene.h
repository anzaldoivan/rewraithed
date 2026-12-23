/*
 * -uncut: the level files of Turel's fight (uncut_turel_scene.c).
 */
#ifndef REWRAITHED_UNCUT_TUREL_SCENE_H
#define REWRAITHED_UNCUT_TUREL_SCENE_H

#include <stddef.h>

#include "uncut_image.h"    /* UncutReadFile, UncutAddFile */

/* the arena, the room below it and the two ways in and out */
#define UNCUT_TUREL_MRLOCK6     "\\kain2\\area\\mrlock\\bin\\mrlock6.drm"
#define UNCUT_TUREL_MRLOCK13    "\\kain2\\area\\mrlock\\bin\\mrlock13.drm"
#define UNCUT_TUREL_MRLOCK5     "\\kain2\\area\\mrlock\\bin\\mrlock5.drm"
#define UNCUT_TUREL_MRLOCK11    "\\kain2\\area\\mrlock\\bin\\mrlock11.drm"

/* Turel's object has no sounds and no evade weights. It gets those of the
 * disc's Turelim. The game loads the bank of an object's name, so the
 * Turelim's bank of the disc is given under his. */
#define UNCUT_TUREL_MORBOSS     "\\kain2\\object\\morboss\\morboss.drm"
#define UNCUT_TUREL_TURELIM     "\\kain2\\object\\morlock\\morlock.drm"
#define UNCUT_TUREL_TURELIM_SNF "\\kain2\\sfx\\object\\morlock\\morlock.snf"
#define UNCUT_TUREL_TURELIM_SMF "\\kain2\\sfx\\object\\morlock\\morlock.smf"
#define UNCUT_TUREL_SNF         "\\kain2\\sfx\\object\\morboss\\morboss.snf"
#define UNCUT_TUREL_SMF         "\\kain2\\sfx\\object\\morboss\\morboss.smf"

/* The fight's end (mrlock6) takes from the disc Dumah's reward scene, with
 * its souls and its sounds (nighta4). The sounds of a stone block come from
 * skinnr1, and those of running water from nighta5. mrlock6 has no sound
 * bank, so it gets one. */
#define UNCUT_TUREL_NIGHTA4     "\\kain2\\area\\nighta\\bin\\nighta4.drm"
#define UNCUT_TUREL_NIGHTA4_SNF "\\kain2\\area\\nighta\\bin\\nighta4.snf"
#define UNCUT_TUREL_NIGHTA4_SMF "\\kain2\\area\\nighta\\bin\\nighta4.smf"
#define UNCUT_TUREL_SKINNR1     "\\kain2\\area\\skinnr\\bin\\skinnr1.drm"
#define UNCUT_TUREL_SKINNR1_SNF "\\kain2\\area\\skinnr\\bin\\skinnr1.snf"
#define UNCUT_TUREL_SKINNR1_SMF "\\kain2\\area\\skinnr\\bin\\skinnr1.smf"
#define UNCUT_TUREL_NIGHTA5     "\\kain2\\area\\nighta\\bin\\nighta5.drm"
#define UNCUT_TUREL_NIGHTA5_SNF "\\kain2\\area\\nighta\\bin\\nighta5.snf"
#define UNCUT_TUREL_NIGHTA5_SMF "\\kain2\\area\\nighta\\bin\\nighta5.smf"
#define UNCUT_TUREL_MRLOCK6_SNF "\\kain2\\area\\mrlock\\bin\\mrlock6.snf"
#define UNCUT_TUREL_MRLOCK6_SMF "\\kain2\\area\\mrlock\\bin\\mrlock6.smf"

/* Makes the nine files of the fight from the Lost Levels' files and the
 * disc's, and gives them to `add`. Returns 1, and `report` tells what it made.
 * When a check fails it adds none and returns 0, and `report` tells why. */
int uncut_turel_scene(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t reportSize);

#endif
