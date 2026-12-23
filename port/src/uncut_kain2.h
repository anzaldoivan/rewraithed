/*
 * -uncut: the game continues after the second Kain fight (uncut_kain2.c).
 */
#ifndef REWRAITHED_UNCUT_KAIN2_H
#define REWRAITHED_UNCUT_KAIN2_H

#include <stddef.h>

#include "uncut_image.h"    /* UncutReadFile, UncutAddFile */

#define UNCUT_KAIN2_CHRONO1     "\\kain2\\area\\chrono\\bin\\chrono1.drm"
#define UNCUT_KAIN2_CHRONO18    "\\kain2\\area\\chrono\\bin\\chrono18.drm"
#define UNCUT_KAIN2_UNDER1      "\\kain2\\area\\under\\bin\\under1.drm"
/* read only: Dumah's reward scene and its sounds */
#define UNCUT_KAIN2_NIGHTA4     "\\kain2\\area\\nighta\\bin\\nighta4.drm"
#define UNCUT_KAIN2_NIGHTA4_SNF "\\kain2\\area\\nighta\\bin\\nighta4.snf"
#define UNCUT_KAIN2_NIGHTA4_SMF "\\kain2\\area\\nighta\\bin\\nighta4.smf"
#define UNCUT_KAIN2_CHRONO1_SNF "\\kain2\\area\\chrono\\bin\\chrono1.snf"
#define UNCUT_KAIN2_CHRONO1_SMF "\\kain2\\area\\chrono\\bin\\chrono1.smf"

/* The disc's chrono1, chrono18 and under1 (read) with the scenes of the
 * fight's aftermath, and chrono1's sounds with those of the reward scene. It
 * gives the five files to `add` and returns 1, and `report` tells what it
 * made. Otherwise it adds no file and returns 0, and `report` tells why. */
int uncut_kain2(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t reportSize);

#endif
