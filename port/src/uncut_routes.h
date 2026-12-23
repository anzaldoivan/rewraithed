/*
 * -uncut: the ways to the Oracle's Cave and to the Smokestack as in the
 * prototypes (uncut_routes.c).
 */
#ifndef REWRAITHED_UNCUT_ROUTES_H
#define REWRAITHED_UNCUT_ROUTES_H

#include <stddef.h>

#include "uncut_link.h"     /* Drm, LinkRoom */
#include "uncut_script.h"   /* Bank */

/* A file by its game path: malloc'd, or NULL. `build` is a prototype's date, or
 * NULL for the disc and the Lost Levels. */
typedef unsigned char *(*RouteRead)(void *ctx, const char *build, const char *path, long *size);

/* Changes the rooms of both ways and gives them to `add`. It gives none when a
 * file is missing or not as expected. 1, or 0, and `report` tells what was made
 * or why not. */
int uncut_routes(RouteRead read, UncutAddFile add, void *ctx, char *report, size_t reportSize);

/* --- the parts of a way, for uncut_routes.c --- */

#define READ_LEVEL      1       /* the .drm */
#define NEW_LEVEL       2       /* the .drm, which the way changes */
#define READ_BLOCK      4       /* the .crm */
#define NEW_BLOCK       8       /* the .crm, which the way changes */
#define READ_SOUNDS     16      /* the .snf and the .smf */
#define NEW_SOUNDS      32      /* the two for a room that has none, which the way makes */

#define FEBRUARY        "1999-02-04"
#define APRIL           "1999-04-14"

typedef struct
{
    const char *name;           /* a room, or an object with a new name */
    const char *newName;
    const char *build;          /* the prototype's date, or NULL for the game's files */
    short parts;
    const char *music;          /* the area's, for a room without its own (name_music) */
} RouteFile;

#define ROUTE_FILES     20

typedef struct
{
    RouteFile file[ROUTE_FILES];
    int files;

    /* changes the files, in the order of the list: NULL, or what is not as
     * expected. In `room`, `level` is NULL for a level that does not change.
     * `sounds` is empty for a file without them. */
    const char *(*change)(Drm *level, LinkRoom *room, Bank *sounds);
} Route;

extern const Route oracle_route;        /* uncut_oracle_route.c */
extern const Route smokestack_route;    /* uncut_smokestack.c */

/* February's rooms get their doorways and contents, and city20 its wall
 * (uncut_morlock_caves.c). The last three are the disc's rooms. 1, or 0. */
int morlock_caves(Drm *mrlock1, Drm *mrlock7, Drm *mrlock8, Drm *city20, Drm *disc1, Drm *disc7, Drm *disc8);

/* mrlock4's puzzle (uncut_morlock_water.c). `sounds` gets those of nighta5
 * (`crank`), whose crank moves water too. `image` has the blocks of mrlock4 and
 * of the two rooms that show it. 1, or 0. */
#define WATER_ROOMS     3
int morlock_water(Drm *d, unsigned char *const image[WATER_ROOMS], Bank *sounds, Drm *crank, const Bank *crankSounds);

#endif
