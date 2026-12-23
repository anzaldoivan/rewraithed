/*
 * -uncut: a way between two rooms that their data no longer has (uncut_link.c).
 */
#ifndef REWRAITHED_UNCUT_LINK_H
#define REWRAITHED_UNCUT_LINK_H

#include "uncut_forges.h"   /* Drm */

/* Terrain fields, from the level's first word */
#define T(d)            g32(d, 0)
#define T_NUMVERTICES   0x10
#define T_NUMFACES      0x14
#define T_NUMNORMALS    0x18
#define T_VERTICES      0x1C
#define T_FACES         0x20
#define T_NORMALS       0x24
#define T_PORTALS       0x30
#define T_TEXSTART      0x34
#define T_TEXEND        0x38
#define T_MORPHCOLOR    0x40
#define T_NUMTREES      0x44
#define T_TREES         0x48
#define T_MORPHNORMALS  0x4C
#define T_SIGNALS       0x50
#define PORTAL_SIZE     0x5C
#define FACE_SIZE       12
#define VERTEX_SIZE     12
#define ENTRY_SIZE      12
#define TREE_SIZE       0x24
#define NODE_SIZE       0x2C
#define LEAF_SIZE       0x30
#define SIGNAL_END      15
#define SIGNAL_STREAM   18

/* a unit's textures (.crm): the header, then a block of words */
#define BLOCK_W         512
#define BLOCK_H         256
#define CRM_HEADER      36
#define CRM_SIZE        (CRM_HEADER + BLOCK_W * BLOCK_H * 2)

/* The first face of the trigger with signal number `num`, or 0. Its second
 * face is the next one. */
long signal_face(Drm *d, int num);

/* A new MultiSignal at the end of the unit's signals, for scripts alone or
 * with an empty stream signal. Returns its offset, which the faces name. */
int add_signal(Drm *d, int num, int stream);

/* The doorway with trigger `num` leads to doorway `there` of the unit
 * `target`: 1, or 0 for no such trigger. A missing portal gets the shape of
 * the trigger's faces. Each side needs its own call. */
int link_doorway(Drm *d, int num, const char *target, int there);

/* Doorway `num` leads nowhere any more: it loses its portal, and its trigger
 * loses its signal. The hole in the wall stays. 1, or 0 for no such doorway. */
int close_doorway(Drm *d, int num);

/* A trigger without a signal gets a stream signal with the number `num`. Its
 * first face has the corner `corner`. 1, or 0 for no such trigger. */
int number_trigger(Drm *d, const short corner[3], int num);

/* Doorway `num` becomes doorway `to`, with the shape of the other side. That is
 * doorway `there` of the room `from`, which is at `shift` from it. 1, or 0. */
int fit_doorway(Drm *d, int num, int to, Drm *from, int there, const short shift[3]);

/* The corners of the walls around doorway `num` go to the nearest ones of the
 * room `from`, at most `reach` away. That room is at `shift` from this one. Call
 * it before fit_doorway. 1, or 0 for no such corner. */
int fit_rim(Drm *d, int num, Drm *from, const short shift[3], int reach);

/* --- terrain --- */

/* room for this many more at the ends of the terrain's lists */
void grow_terrain(Drm *d, int vertices, int faces, int trees);

/* the terrain group `id`, or 0 */
long find_tree(Drm *d, int id);

/* the leaf of the unit's signals, or 0 for a unit that has more than one */
long signal_leaf(Drm *d);

/* the leaf's box (low x, y, z, high x, y, z) and its sphere, in both realms */
void put_bounds(Drm *d, long leaf, const int box[6]);

/* tree `index` of the list gets one leaf with the faces from `face` on */
void put_tree(Drm *d, long index, long face, int faces, const int box[6], int flags, int id);

/* A new wall that is seen from +y, of whole tiles. It can have an opening in the
 * middle, from its lower edge up. */
typedef struct
{
    short at[3];                /* the corner with the lowest x and z */
    short columns, rows;
    short openColumns, openRows;
} Wall;

#define TILE            640

/* The wall is a new terrain group `id`. The texture is that of the wall with a
 * corner at `like`, and the light is that of the nearest corners. 1, or 0. */
int add_wall(Drm *d, const Wall *wall, const short like[3], int id);

/* The music that uncut_lost_music.c gives the area. The first file added is
 * the one served, so a room that a builder adds does not get it there. */
void name_music(Drm *d, const char *music);

/* --- a prototype's room in the place of the disc's --- */

/* An object of the disc's room that comes along. x and y are its place here,
 * or 0 for its old place. The floor there is `up` higher than the disc's. */
typedef struct
{
    const char *name;
    short num;
    short x, y;
    short up;
} Content;

typedef struct
{
    const Content *content;
    int contents;
    const char *const *object;  /* the object list */
    int objects;
    int shift[3];               /* from the disc's room to this one */
    long firstId;               /* new UniqueIDs: for the markers, then for the room's own objects */
    int ids;                    /* how many the room needs */
} Contents;

/* The prototype's room `d` takes the place of the disc's room `name`. It gets
 * that room's unit number, daylight and objects. The object list has `more`
 * empty places at its end for the caller. Returns the first of them, or 0 for a
 * room that is not as expected.
 *
 * A save has a room's objects and terrain groups by their places in its lists
 * (INSTANCE_IntroduceSavedInstanceWithIntro, SAVE_UpdateLevelWithSave). So
 * both lists keep the disc's order and length. A marker, which nothing shows,
 * is in the place of an object that does not come along. Empty groups come
 * after the group at place `after`. */
long take_place(Drm *d, Drm *disc, const char *name, const Contents *c, int after, int more);

/* --- textures --- */

/* An image of the texture block that moves, as 16 colours, to a place that is
 * free in each room that shows it */
typedef struct
{
    short x, y;                 /* in words and lines of the block */
    short w, h;                 /* in texels */
    short mode;                 /* 0: 16 colours, 1: 256, 2: the words are colours */
    short clutX, clutY;
    short toX, toY;
    short toClutX, toClutY;
    short rooms;                /* bit k: room k. 0: the place has a picture that looks the same */
    short of;                   /* bit k: room k's entries move. 0: those of each room */
    short lines;                /* the height at the new place, one less than `h`: a line in the middle goes. 0: `h` */
} ImageMove;

typedef struct
{
    Drm *level;                 /* NULL: its texture entries stay */
    unsigned char *image;       /* the .crm */
    short object;               /* 1: `level` is an object's .drm */
    short some;                 /* 1: an image that `move` does not have stays */
    const unsigned char *base;  /* the .crm of the room whose block this one starts as, or NULL. Then `move` has each image */
} LinkRoom;

/* Moves the images of the rooms with a level: 1, or 0 for one that `move`
 * does not have. With `some`, 0 for a move that has no image. */
int move_images(const LinkRoom *room, int rooms, const ImageMove *move, int moves);

/* A picture of the texture block that moves over itself, as the disc's
 * waterfalls do (PIPE3D_AnimateTerrainTextures). It is 64 texels wide, has 16
 * colours, and repeats after PICTURE_LINES lines. */
typedef struct
{
    short x, y;                 /* in words and lines of the block */
    short clutX, clutY;
    short toX, toY;             /* the copy's place */
    short part;                 /* the height of the parts in which it moves */
    short step;                 /* the lines that it moves each time */
    short time;                 /* frames (of 30) between two moves */
} MovingPicture;

#define PICTURE_LINES   63

/* The pictures of `d` move. The game moves them also while the block of a
 * neighbour is loaded. So the copies go into the block of each room that shows
 * `d`. 1, or 0 for a place that is not blank in one of the blocks. */
int move_pictures(Drm *d, unsigned char *const *image, int images, const MovingPicture *picture, int pictures);

/* `d`'s images join the .crm `to` at their places: 1, or 0 for an image that
 * is not in the block */
int copy_images(Drm *d, const unsigned char *from, unsigned char *to);

#endif
