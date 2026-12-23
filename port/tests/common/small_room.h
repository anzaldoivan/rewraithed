/* Small rooms in the layout of the game's, for the tests of the ways between
 * rooms: flat pieces, doorways, objects and one-signal events. They have
 * nothing of the disc's. */
#ifndef REWRAITHED_TEST_SMALL_ROOM_H
#define REWRAITHED_TEST_SMALL_ROOM_H

#include "check.h"
#include "uncut_link.h"
#include "uncut_script.h"
#include "Game/EVENT.h"
#include "Game/STREAM.h"

#include <stddef.h>
#include <string.h>

typedef struct
{
    short at[4][3];             /* from the side that is seen: the bottom left, the bottom right, the top right, the top left */
    short num;                  /* a doorway's trigger. 0: a piece that is drawn */
    const char *to;             /* where the doorway leads: "room,number", or NULL */
} Piece4;

typedef struct
{
    const char *name;
    int num;
    long id;
    short at[3];
    short path;                 /* 1: it has a path, and one that turns it */
} SmallObject;

typedef struct
{
    const char *name;
    long unit;                  /* 0: that of the name */
    const Piece4 *piece;
    int pieces;
    const SmallObject *object;
    int objects;
    int groups;                 /* terrain groups, without the first one and the signals' */
    int snow;                   /* 1: event 1 waits for the room's signal -5 */
} SmallRoom;

static void point_at(Drm *d, long at, long target)
{
    p32(d, at, target);
    add_reloc(d, at);
}

static long small_path(Drm *d, const short at[3])
{
    long multi = append(d, 0x50), spline = append(d, 8), keys = append(d, 2 * 0x20), turn = append(d, 8), turns = append(d, 3 * 10);
    int k;

    point_at(d, multi, spline);
    point_at(d, multi + 4, turn);
    point_at(d, spline, keys);
    p16(d, spline + 4, 2);
    point_at(d, turn, turns);
    p16(d, turn + 4, 3);

    for (k = 0; k < 6; k++)
    {
        p16(d, keys + (k / 3) * 0x20 + 2 + (k % 3) * 2, at[k % 3] + (k / 3) * 100);
    }

    for (k = 0; k < 15; k++)
    {
        p16(d, turns + k * 2, 100 + k);
    }

    return multi;
}

static void small_room(Drm *d, const SmallRoom *r)
{
    static const int half[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
    int doors = 0, i, k, c, n;
    long t, units, signals, vertices, faces, normals, entries, trees, leaf, names, intros, portal = 0;

    memset(d, 0, sizeof(*d));
    append(d, sizeof(Level));
    t = append(d, sizeof(Terrain));
    point_at(d, offsetof(Level, terrain), t);
    p32(d, offsetof(Level, streamUnitID), (r->unit != 0) ? r->unit : hash_unit(r->name));

    for (i = 0; i < r->pieces; i++)
    {
        doors += (r->piece[i].num != 0);
    }

    units = append(d, 4 + doors * PORTAL_SIZE);
    point_at(d, t + T_PORTALS, units);
    signals = append(d, doors * 40);
    point_at(d, t + T_SIGNALS, signals);
    point_at(d, offsetof(Level, SignalListStart), signals);
    point_at(d, offsetof(Level, SignalListEnd), signals + doors * 40);
    vertices = append(d, r->pieces * 4 * VERTEX_SIZE);
    point_at(d, t + T_VERTICES, vertices);
    p32(d, t + T_NUMVERTICES, r->pieces * 4);
    faces = append(d, r->pieces * 2 * FACE_SIZE);
    point_at(d, t + T_FACES, faces);
    p32(d, t + T_NUMFACES, r->pieces * 2);
    normals = append(d, 3 * 6);
    p16(d, normals + 2, 4096);
    p16(d, normals + 2 * 6 + 4, 4096);
    point_at(d, t + T_NORMALS, normals);
    p32(d, t + T_NUMNORMALS, 3);
    entries = append(d, r->pieces * ENTRY_SIZE);
    point_at(d, t + T_TEXSTART, entries);
    point_at(d, t + T_TEXEND, entries + r->pieces * ENTRY_SIZE);

    for (i = 0; i < r->pieces; i++)
    {
        const Piece4 *p = &r->piece[i];
        int level = (p->at[0][2] == p->at[2][2]);

        for (k = 0; k < 12; k++)
        {
            p16(d, vertices + (i * 4 + k / 3) * VERTEX_SIZE + (k % 3) * 2, p->at[k / 3][k % 3]);
        }

        for (k = 0; k < 3; k++)     /* a tile of 64 x 64 */
        {
            d->body[entries + i * ENTRY_SIZE + k * 4] = (k == 0) ? 0 : 63;
            d->body[entries + i * ENTRY_SIZE + k * 4 + 1] = (k == 2) ? 0 : 63;
        }

        for (k = 0; k < 2; k++)
        {
            long f = faces + (i * 2 + k) * FACE_SIZE;

            for (c = 0; c < 3; c++)
            {
                p16(d, f + c * 2, i * 4 + half[k][c]);
            }

            d->body[f + 6] = (p->num != 0) ? 0x44 : 0;
            p16(d, f + 8, level ? 2 : 1);
            p16(d, f + 10, (p->num != 0) ? (int)(portal * 40) : i * ENTRY_SIZE);
        }

        if (p->num != 0)
        {
            long signal = signals + portal * 40, record = units + 4 + portal * PORTAL_SIZE;

            p32(d, signal, 1);
            p16(d, signal + 4, p->num);
            p32(d, signal + 8, SIGNAL_STREAM);
            p32(d, signal + 12, p->num);
            p32(d, signal + 36, SIGNAL_END);
            p32(d, record + 0x10, p->num);
            set_name16(d, record, (p->to != NULL) ? p->to : "nowhere,0");

            for (k = 0; k < 6; k++)     /* its low corner, then its high one */
            {
                int one = p->at[0][k % 3], other = p->at[2][k % 3];

                p16(d, record + 0x18 + (k / 3) * 8 + (k % 3) * 2, ((one < other) == (k < 3)) ? one : other);
            }

            p32(d, units, ++portal);
        }
    }

    n = r->groups + 2;
    trees = append(d, n * TREE_SIZE);
    point_at(d, t + T_TREES, trees);
    p32(d, t + T_NUMTREES, n);
    leaf = append(d, LEAF_SIZE);
    point_at(d, leaf + 8, faces);
    p16(d, leaf + 0xC, r->pieces * 2);
    p16(d, leaf + 0xE, 2);

    for (i = 0; i < n; i++)
    {
        for (k = 0; k < 3; k++)
        {
            point_at(d, trees + i * TREE_SIZE + k * 4, leaf + ((k == 2) ? LEAF_SIZE : 0));
        }

        p16(d, trees + i * TREE_SIZE + 0x1A, (i == n - 1) ? -1 : i);
    }

    names = append(d, 20);
    d->body[names] = 255;
    point_at(d, offsetof(Level, objectNameList), names);
    intros = append(d, r->objects * INTRO_SIZE);
    p32(d, offsetof(Level, numIntros), r->objects);
    p32(d, t + offsetof(Terrain, numIntros), r->objects);

    if (r->objects > 0)
    {
        point_at(d, offsetof(Level, introList), intros);
        point_at(d, t + offsetof(Terrain, introList), intros);
    }

    for (i = 0; i < r->objects; i++)
    {
        const SmallObject *o = &r->object[i];

        put_intro(d, intros + i * INTRO_SIZE, o->name, o->num, o->id, o->at);

        if (o->path)
        {
            point_at(d, intros + i * INTRO_SIZE + 0x38, small_path(d, o->at));
        }
    }

    if (r->snow)
    {
        static const short crossed[] = { IF, OBJ(0), ATTR(ATTR_CROSSED), NUM(1), AND, ENDIF };
        static const short snow[] = { DO, GAME, ATTR(ATTR_TIMER), 5, END, DONE };
        long ev = add_event(d, 1);

        event_object(d, ev, EVENT_ID_SIGNAL, -5, g32(d, L_UNIT_ID), 0);
        add_action(d, ev, crossed, COUNT(crossed), snow, COUNT(snow), NULL);
    }
}

/* The group gets a node over two leaves: its first `faces` faces, and the
 * others. Returns the node. The leaves are after it. */
static long split_group(Drm *d, long tree, int faces)
{
    long node = append(d, NODE_SIZE), leaves = append(d, 2 * LEAF_SIZE);
    int k;

    for (k = 0; k < 2; k++)
    {
        point_at(d, leaves + k * LEAF_SIZE + 8, ptr(d, T(d) + T_FACES) + k * faces * FACE_SIZE);
        p16(d, leaves + k * LEAF_SIZE + 0xC, (k == 0) ? faces : (int)g32(d, T(d) + T_NUMFACES) - faces);
        p16(d, leaves + k * LEAF_SIZE + 0xE, 2);
        point_at(d, node + 0x14 + k * 4, leaves + k * LEAF_SIZE);
    }

    p32(d, tree, node);
    p32(d, tree + 4, leaves);
    p32(d, tree + 8, leaves + 2 * LEAF_SIZE);

    return node;
}

/* the game loads the objects of the room's list only */
static int has_object(Drm *d, const char *name)
{
    long at;

    for (at = ptr(d, offsetof(Level, objectNameList)); (d->body[at] != 255) && (strcmp((const char *)d->body + at, name) != 0); at += 16)
    {
    }

    return d->body[at] != 255;
}

/* the word is no pointer any more, and is 0 */
static void cut_pointer(Drm *d, long off)
{
    long i, kept = 0;

    for (i = 0; i < d->count; i++)
    {
        if (d->relocs[i] != off)
        {
            d->relocs[kept++] = d->relocs[i];
        }
    }

    d->count = kept;
    p32(d, off, 0);
}

/* corner `k` of a face */
static void corner(Drm *d, long face, int k, int at[3])
{
    long v = ptr(d, T(d) + T_VERTICES) + (g16(d, face + k * 2) & 0xFFFF) * VERTEX_SIZE;
    int i;

    for (i = 0; i < 3; i++)
    {
        at[i] = g16(d, v + i * 2);
    }
}

/* the box (low, high) and the sphere of a leaf, in both realms */
static void check_bounds(Drm *d, long leaf, const int box[6], int radius)
{
    int i, k;

    for (i = 0; i < 2; i++)
    {
        for (k = 0; k < 6; k++)
        {
            CHECK(g16(d, leaf + 0x10 + i * 0x0C + k * 2) == box[k]);
        }

        for (k = 0; k < 4; k++)
        {
            CHECK(g16(d, leaf + i * 0x28 + k * 2) == ((k < 3) ? (box[k] + box[3 + k]) / 2 : radius));
        }
    }
}

/* The number of faces from `face` on that a line along y meets at (x, z), of
 * those that are seen from +y. A point must not be on an edge. */
static int walls_at(Drm *d, long face, int x, int z)
{
    int hits = 0, k;

    for (; face < g32(d, T(d) + T_NUMFACES); face++)
    {
        long f = ptr(d, T(d) + T_FACES) + face * FACE_SIZE;
        int left = 0;

        for (k = 0; k < 3; k++)
        {
            long a = ptr(d, T(d) + T_VERTICES) + g16(d, f + k * 2) * VERTEX_SIZE;
            long b = ptr(d, T(d) + T_VERTICES) + g16(d, f + (k + 1) % 3 * 2) * VERTEX_SIZE;

            left += ((long)(g16(d, b) - g16(d, a)) * (z - g16(d, a + 4)) - (long)(g16(d, b + 4) - g16(d, a + 4)) * (x - g16(d, a)) > 0);
        }

        hits += (left == 0);        /* clockwise in (x, z) */
    }

    return hits;
}

/* the event's script words: `field` as in disc_words. 0 for none */
static int words_of(Drm *d, int event, long field, int action, short *w, int room)
{
    long code = ptr(d, ptr(d, find_event(d, event) + field) + action * 4);
    int n = 0, i;
    short *all = (code != 0) ? script_words(d, code, &n) : NULL;

    for (i = 0; (all != NULL) && (i < n) && (i < room); i++)
    {
        w[i] = all[i];
    }

    free(all);

    return n;
}

#endif
