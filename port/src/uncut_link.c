/*
 * -uncut: a way between two rooms that their data no longer has. The doorways
 * get their stream portals and signals. Both rooms show the right textures
 * through them.
 *
 * Video memory holds the textures of one room (the .crm of the room that
 * Raziel is in). The rooms next to it are drawn from the same block, so it
 * must have their images where their texture entries look. Rooms that were
 * not converted as neighbours (lost_levels.c) do not have this.
 *
 * Called from uncut_lair_retreat.c, uncut_oracle_route.c, uncut_smokestack.c,
 * uncut_morlock_caves.c, uncut_morlock_water.c, uncut_routes.c and
 * uncut_turel_water.c, which change copies of the rooms at start-up.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lost_levels.h"
#include "uncut_link.h"
#include "uncut_script.h"

#define L_MUSIC         0xF4    /* Level.dynamicMusicName */

static int normal_index(Drm *d, const double n[3]);

/* --- doorways --- */

long signal_face(Drm *d, int num)
{
    long faces = ptr(d, T(d) + T_FACES), signals = ptr(d, T(d) + T_SIGNALS), i;

    for (i = 0; (i < g32(d, T(d) + T_NUMFACES) - 1) && !d->bad; i++)
    {
        long f = faces + i * FACE_SIZE;
        long off = g16(d, f + 10) & 0xFFFF;

        if ((g16(d, f + 6) & 0xC0) && (off != 0xFFFF) && (g16(d, signals + off + 4) == num))
        {
            return f;
        }
    }

    return 0;
}

int add_signal(Drm *d, int num, int stream)
{
    long end = ptr(d, 0xD4);

    insert(d, end, stream ? 40 : 12);
    p16(d, end + 4, num);

    if (stream)
    {
        p32(d, end, 1);
        p32(d, end + 8, SIGNAL_STREAM);
        p32(d, end + 12, num);
    }

    p32(d, end + (stream ? 36 : 8), SIGNAL_END);

    return (int)(end - ptr(d, T(d) + T_SIGNALS));
}

/* the portal of doorway `num`, or 0 */
static long find_portal(Drm *d, int num)
{
    long units = ptr(d, T(d) + T_PORTALS), i;

    for (i = 0; (i < g32(d, units)) && !d->bad; i++)
    {
        if (g32(d, units + 4 + i * PORTAL_SIZE + 0x10) == num)
        {
            return units + 4 + i * PORTAL_SIZE;
        }
    }

    return 0;
}

/* the portal gets the number and the shape of the trigger `num` */
static void shape_portal(Drm *d, long portal, int num)
{
    long face = signal_face(d, num), vertices = ptr(d, T(d) + T_VERTICES);
    int low[3] = { 0x7FFF, 0x7FFF, 0x7FFF }, high[3] = { -0x8000, -0x8000, -0x8000 }, i, k;

    p32(d, portal + 0x10, num);

    /* the two triangles at 0x2C and 0x44, three corners of 8 bytes each */
    for (i = 0; i < 6; i++)
    {
        long v = vertices + (g16(d, face + (i / 3) * FACE_SIZE + (i % 3) * 2) & 0xFFFF) * VERTEX_SIZE;

        for (k = 0; k < 3; k++)
        {
            int c = g16(d, v + k * 2);

            p16(d, portal + 0x2C + i * 8 + k * 2, c);
            low[k] = (c < low[k]) ? c : low[k];
            high[k] = (c > high[k]) ? c : high[k];
        }
    }

    for (k = 0; k < 3; k++)
    {
        p16(d, portal + 0x18 + k * 2, low[k]);
        p16(d, portal + 0x20 + k * 2, high[k]);
    }
}

/* a new portal with the shape of the trigger's two faces */
static long add_portal(Drm *d, int num)
{
    long units = ptr(d, T(d) + T_PORTALS), count = g32(d, units), portal = units + 4 + count * PORTAL_SIZE;

    insert(d, portal, PORTAL_SIZE);
    p32(d, units, count + 1);
    shape_portal(d, portal, num);

    return portal;
}

int link_doorway(Drm *d, int num, const char *target, int there)
{
    long face = signal_face(d, num), portal, signal;
    char name[16];
    int off;

    if ((ptr(d, T(d) + T_PORTALS) == 0) || (face == 0) || (g16(d, face + 10) != g16(d, face + FACE_SIZE + 10)))
    {
        return 0;
    }

    snprintf(name, sizeof(name), "%s,%d", target, there);

    if ((portal = find_portal(d, num)) == 0)
    {
        portal = add_portal(d, num);
    }

    set_name16(d, portal, name);
    p32(d, portal + 0x14, hash_unit(target));
    face = signal_face(d, num);
    signal = ptr(d, T(d) + T_SIGNALS) + (g16(d, face + 10) & 0xFFFF);

    if (g32(d, signal + 8) != SIGNAL_STREAM)
    {
        off = add_signal(d, num, 1);
        face = signal_face(d, num);
        p16(d, face + 10, off);
        p16(d, face + FACE_SIZE + 10, off);
        signal = ptr(d, T(d) + T_SIGNALS) + off;
    }

    p32(d, signal + 16, hash_unit(target));
    set_name16(d, signal + 20, name);

    return !d->bad;
}

int close_doorway(Drm *d, int num)
{
    long units = ptr(d, T(d) + T_PORTALS), portal = find_portal(d, num), face, last;

    if ((portal == 0) || (signal_face(d, num) == 0))
    {
        return 0;
    }

    while (((face = signal_face(d, num)) != 0) && !d->bad)
    {
        p16(d, face + 10, -1);
        p16(d, face + FACE_SIZE + 10, -1);
    }

    last = units + 4 + (g32(d, units) - 1) * PORTAL_SIZE;
    memmove(d->body + portal, d->body + portal + PORTAL_SIZE, (size_t)(last - portal));
    memset(d->body + last, 0, PORTAL_SIZE);
    p32(d, units, g32(d, units) - 1);

    return !d->bad;
}

int number_trigger(Drm *d, const short corner[3], int num)
{
    long i;
    int k, off;

    for (i = 0; (i < g32(d, T(d) + T_NUMFACES) - 1) && !d->bad; i++)
    {
        long f = ptr(d, T(d) + T_FACES) + i * FACE_SIZE;

        for (k = 0; (k < 3) && (g16(d, f + 6) & 0xC0) && (g16(d, f + 10) == -1) && (g16(d, f + FACE_SIZE + 10) == -1); k++)
        {
            long v = ptr(d, T(d) + T_VERTICES) + (g16(d, f + k * 2) & 0xFFFF) * VERTEX_SIZE;

            if ((g16(d, v) == corner[0]) && (g16(d, v + 2) == corner[1]) && (g16(d, v + 4) == corner[2]))
            {
                off = add_signal(d, num, 1);
                f = ptr(d, T(d) + T_FACES) + i * FACE_SIZE;
                p16(d, f + 10, off);
                p16(d, f + FACE_SIZE + 10, off);

                return !d->bad;
            }
        }
    }

    return 0;
}

/* the place of corner `k` of a face */
static void face_corner(Drm *d, long face, int k, int at[3])
{
    long v = ptr(d, T(d) + T_VERTICES) + (g16(d, face + k * 2) & 0xFFFF) * VERTEX_SIZE;
    int i;

    for (i = 0; i < 3; i++)
    {
        at[i] = g16(d, v + i * 2);
    }
}

/* the direction that a face with these corners looks to, of any length */
static void face_normal(int at[3][3], double n[3])
{
    int k;

    for (k = 0; k < 3; k++)
    {
        int a = (k + 1) % 3, b = (k + 2) % 3;

        n[k] = (double)(at[1][a] - at[0][a]) * (at[2][b] - at[0][b]) - (double)(at[1][b] - at[0][b]) * (at[2][a] - at[0][a]);
    }
}

/* the face's normal, from its corners */
static void set_normal(Drm *d, long index)
{
    long face = ptr(d, T(d) + T_FACES) + index * FACE_SIZE;
    int at[3][3], k, normal;
    double n[3];

    for (k = 0; k < 3; k++)
    {
        face_corner(d, face, k, at[k]);
    }

    face_normal(at, n);
    normal = normal_index(d, n);
    p16(d, ptr(d, T(d) + T_FACES) + index * FACE_SIZE + 8, normal);

    if (ptr(d, T(d) + T_MORPHNORMALS) != 0)
    {
        p16(d, ptr(d, T(d) + T_MORPHNORMALS) + index * 2, normal);
    }
}

int fit_doorway(Drm *d, int num, int to, Drm *from, int there, const short shift[3])
{
    long face = signal_face(d, num), other = signal_face(from, there), portal = find_portal(d, num), leaf = signal_leaf(d);
    long nv = g32(d, T(d) + T_NUMVERTICES), index, signal;
    int box[6], at[3], i, k;

    if ((face == 0) || (other == 0) || (portal == 0) || (leaf == 0))
    {
        return 0;
    }

    index = (face - ptr(d, T(d) + T_FACES)) / FACE_SIZE;
    signal = ptr(d, T(d) + T_SIGNALS) + (g16(d, face + 10) & 0xFFFF);
    p16(d, signal + 4, to);

    if (g32(d, signal + 8) == SIGNAL_STREAM)
    {
        p32(d, signal + 12, to);
    }

    grow_terrain(d, 6, 0, 0);
    leaf = signal_leaf(d);

    for (k = 0; k < 6; k++)
    {
        box[k] = g16(d, leaf + 0x10 + k * 2);
    }

    /* the trigger is seen from this side, so its corners go the other way round */
    for (i = 0; i < 6; i++)
    {
        face_corner(from, other + (i / 3) * FACE_SIZE, (3 - i % 3) % 3, at);
        p16(d, ptr(d, T(d) + T_FACES) + (index + i / 3) * FACE_SIZE + (i % 3) * 2, (int)nv + i);

        for (k = 0; k < 3; k++)
        {
            at[k] += shift[k];
            p16(d, ptr(d, T(d) + T_VERTICES) + (nv + i) * VERTEX_SIZE + k * 2, at[k]);
            box[k] = (at[k] < box[k]) ? at[k] : box[k];
            box[3 + k] = (at[k] > box[3 + k]) ? at[k] : box[3 + k];
        }
    }

    set_normal(d, index);
    set_normal(d, index + 1);
    put_bounds(d, signal_leaf(d), box);
    shape_portal(d, find_portal(d, num), to);

    return !d->bad;
}

/* 1 for a face that is drawn */
static int is_drawn(Drm *d, long face)
{
    return !(g16(d, face + 6) & 0xC0) && (g16(d, face + 10) != -1);
}

/* The corner of the first `faces` faces that is nearest to `at`: its vertex, or -1. `far` gets its distance. */
static long nearest_corner(Drm *d, long faces, const int at[3], double *far)
{
    long i, best = -1;

    *far = 1e9;

    for (i = 0; (i < faces * 3) && !d->bad; i++)
    {
        long face = ptr(d, T(d) + T_FACES) + (i / 3) * FACE_SIZE;
        int c[3];
        double r;

        if (!is_drawn(d, face))
        {
            continue;
        }

        face_corner(d, face, (int)(i % 3), c);
        r = sqrt((double)(c[0] - at[0]) * (c[0] - at[0]) + (double)(c[1] - at[1]) * (c[1] - at[1]) + (double)(c[2] - at[2]) * (c[2] - at[2]));

        if (r < *far)
        {
            *far = r;
            best = g16(d, face + (i % 3) * 2) & 0xFFFF;
        }
    }

    return best;
}

/* Corners of the room moved by at most `by`. Each sphere and box grows by
 * it, and each plane's sides reach that much further across the plane. */
static void loosen(Drm *d, int by)
{
    long t, off;
    int k;

    for (t = 0; (t < g32(d, T(d) + T_NUMTREES)) && !d->bad; t++)
    {
        long tree = ptr(d, T(d) + T_TREES) + t * TREE_SIZE, leaves = ptr(d, tree + 4), end = ptr(d, tree + 8);

        for (off = ptr(d, tree); (off < leaves) && !d->bad; off += NODE_SIZE)
        {
            p16(d, off + 6, g16(d, off + 6) + by);
            p16(d, off + 0x22, g16(d, off + 0x22) + by);

            for (k = 0; k < 4; k++)
            {
                p16(d, off + 0x24 + k * 2, g16(d, off + 0x24 + k * 2) + ((k & 1) ? -by : by));
            }
        }

        for (off = leaves; (off < end) && !d->bad; off += LEAF_SIZE)
        {
            p16(d, off + 6, g16(d, off + 6) + by);
            p16(d, off + 0x2E, g16(d, off + 0x2E) + by);

            for (k = 0; k < 12; k++)
            {
                p16(d, off + 0x10 + k * 2, g16(d, off + 0x10 + k * 2) + ((k % 6 < 3) ? -by : by));
            }
        }
    }
}

int fit_rim(Drm *d, int num, Drm *from, const short shift[3], int reach)
{
    long portal = find_portal(d, num), nf = g32(d, T(d) + T_NUMFACES), nv = g32(d, T(d) + T_NUMVERTICES), i;
    unsigned char *moved = (unsigned char *)calloc((size_t)nv + 1, 1);
    double by = 0;
    int k, c, moves = 0;

    for (i = 0; (i < nf * 3) && (portal != 0) && (moved != NULL) && !d->bad; i++)
    {
        long face = ptr(d, T(d) + T_FACES) + (i / 3) * FACE_SIZE, v = g16(d, face + (i % 3) * 2) & 0xFFFF, to;
        int at[3], on = 1;
        double r;

        face_corner(d, face, (int)(i % 3), at);

        for (k = 0; k < 3; k++)
        {
            on &= (at[k] >= g16(d, portal + 0x18 + k * 2) - 2) && (at[k] <= g16(d, portal + 0x20 + k * 2) + 2);
            at[k] -= shift[k];
        }

        if (!on || !is_drawn(d, face) || (v >= nv) || moved[v] || ((to = nearest_corner(from, g32(from, T(from) + T_NUMFACES), at, &r)) < 0) || (r > reach))
        {
            continue;
        }

        for (k = 0; k < 3; k++)
        {
            p16(d, ptr(d, T(d) + T_VERTICES) + v * VERTEX_SIZE + k * 2,
                g16(from, ptr(from, T(from) + T_VERTICES) + to * VERTEX_SIZE + k * 2) + shift[k]);
        }

        moved[v] = 1;
        moves++;
        by = (r > by) ? r : by;
    }

    for (i = 0; (i < nf) && (moves > 0) && !d->bad; i++)
    {
        long face = ptr(d, T(d) + T_FACES) + i * FACE_SIZE;

        for (k = 0, c = 0; k < 3; k++)
        {
            long v = g16(d, face + k * 2) & 0xFFFF;

            c |= (v < nv) && moved[v];
        }

        if (c && is_drawn(d, face))
        {
            set_normal(d, i);
        }
    }

    free(moved);
    loosen(d, (int)ceil(by));

    return (moves > 0) && !d->bad;
}

/* --- terrain --- */

void grow_terrain(Drm *d, int vertices, int faces, int trees)
{
    long nv = g32(d, T(d) + T_NUMVERTICES), nf = g32(d, T(d) + T_NUMFACES), nt = g32(d, T(d) + T_NUMTREES);

    insert(d, ptr(d, T(d) + T_VERTICES) + nv * VERTEX_SIZE, vertices * VERTEX_SIZE);
    insert(d, ptr(d, T(d) + T_FACES) + nf * FACE_SIZE, faces * FACE_SIZE);
    insert(d, ptr(d, T(d) + T_TREES) + nt * TREE_SIZE, trees * TREE_SIZE);

    if ((vertices > 0) && (ptr(d, T(d) + T_MORPHCOLOR) != 0))
    {
        move_to_end(d, T(d) + T_MORPHCOLOR, nv * 2, (nv + vertices) * 2);
    }

    if ((faces > 0) && (ptr(d, T(d) + T_MORPHNORMALS) != 0))
    {
        move_to_end(d, T(d) + T_MORPHNORMALS, nf * 2, (nf + faces) * 2);
    }

    p32(d, T(d) + T_NUMVERTICES, nv + vertices);
    p32(d, T(d) + T_NUMFACES, nf + faces);
    p32(d, T(d) + T_NUMTREES, nt + trees);
}

long find_tree(Drm *d, int id)
{
    long tree = ptr(d, T(d) + T_TREES), i;

    for (i = 0; (i < g32(d, T(d) + T_NUMTREES)) && !d->bad; i++, tree += TREE_SIZE)
    {
        if (g16(d, tree + 0x1A) == id)
        {
            return tree;
        }
    }

    return 0;
}

long signal_leaf(Drm *d)
{
    long tree = find_tree(d, -1), leaf = (tree != 0) ? ptr(d, tree) : 0;

    return ((leaf != 0) && (g16(d, leaf + 0xE) & 2)) ? leaf : 0;
}

void put_bounds(Drm *d, long leaf, const int box[6])
{
    int middle[3], r = 0, i, k;
    double square = 0;

    for (k = 0; k < 3; k++)
    {
        middle[k] = (box[k] + box[3 + k]) / 2;
        square += (double)(box[3 + k] - middle[k] + 1) * (box[3 + k] - middle[k] + 1);
    }

    while ((double)r * r < square)
    {
        r++;
    }

    for (i = 0; i < 2; i++)
    {
        for (k = 0; k < 6; k++)
        {
            p16(d, leaf + 0x10 + i * 0x0C + k * 2, box[k]);
        }

        for (k = 0; k < 4; k++)
        {
            p16(d, leaf + i * 0x28 + k * 2, (k < 3) ? middle[k] : r);
        }
    }
}

void put_tree(Drm *d, long index, long face, int faces, const int box[6], int flags, int id)
{
    long leaf = append(d, LEAF_SIZE), tree = ptr(d, T(d) + T_TREES) + index * TREE_SIZE;
    int k;

    p32(d, leaf + 8, ptr(d, T(d) + T_FACES) + face * FACE_SIZE);
    add_reloc(d, leaf + 8);
    p16(d, leaf + 0xC, faces);
    p16(d, leaf + 0xE, 2);
    put_bounds(d, leaf, box);

    for (k = 0; k < 3; k++)
    {
        p32(d, tree + k * 4, leaf + ((k == 2) ? LEAF_SIZE : 0));
        add_reloc(d, tree + k * 4);
    }

    p16(d, tree + 0x12, flags);
    p16(d, tree + 0x1A, id);
}

/* `n` groups with no faces, after the one at place `after` of the list */
static void add_empty_groups(Drm *d, int after, int n)
{
    long groups = ptr(d, T(d) + T_TREES) + (after + 1) * TREE_SIZE, leaf;
    int i, k;

    insert(d, groups, n * TREE_SIZE);
    leaf = append(d, LEAF_SIZE);
    p16(d, leaf + 0xE, 2);          /* a leaf */

    for (i = 0; i < n * 3; i++)
    {
        k = i % 3;
        p32(d, groups + (i / 3) * TREE_SIZE + k * 4, leaf + ((k == 2) ? LEAF_SIZE : 0));
        add_reloc(d, groups + (i / 3) * TREE_SIZE + k * 4);
        p16(d, groups + (i / 3) * TREE_SIZE + 0x1A, after + i / 3 + 1);
    }

    p32(d, T(d) + T_NUMTREES, g32(d, T(d) + T_NUMTREES) + n);
}

/* The normal as the lists have it: with x >= 0, and its main axis in the top
 * bits of x. -1 for one that is in the list in the other direction, or 1. */
static int pack_normal(const double n[3], int c[3])
{
    double length = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    int axis = 0, sign, k;

    for (k = 0; k < 3; k++)
    {
        c[k] = (length > 0) ? (int)rint(n[k] / length * 4096) : 0;
        axis = (abs(c[k]) > abs(c[axis])) ? k : axis;
    }

    sign = ((c[0] < 0) || ((c[0] == 0) && ((c[1] < 0) || ((c[1] == 0) && (c[2] < 0))))) ? -1 : 1;

    for (k = 0; k < 3; k++)
    {
        c[k] *= sign;
    }

    c[0] |= axis << 13;

    return sign;
}

/* the index of a normal, which joins the list if it is new. The vector need not have a length of one. */
static int normal_index(Drm *d, const double n[3])
{
    long count = g32(d, T(d) + T_NUMNORMALS), i;
    int c[3], sign = pack_normal(n, c);

    /* index 0 has no other direction */
    for (i = 1; (i < count) && !d->bad; i++)
    {
        long at = ptr(d, T(d) + T_NORMALS) + i * 6;

        if (((g16(d, at) & 0x1FFF) == (c[0] & 0x1FFF)) && (g16(d, at + 2) == c[1]) && (g16(d, at + 4) == c[2]))
        {
            return (int)i * sign;
        }
    }

    /* a list that is the last thing in the body grows where it is */
    i = ptr(d, T(d) + T_NORMALS);

    if (i + ((count * 6 + 3) & ~3L) == d->size)
    {
        append(d, (((count + 1) * 6 + 3) & ~3L) - ((count * 6 + 3) & ~3L));
    }
    else
    {
        i = move_to_end(d, T(d) + T_NORMALS, count * 6, (count + 1) * 6);
    }

    i += count * 6;
    p16(d, i, c[0]);
    p16(d, i + 2, c[1]);
    p16(d, i + 4, c[2]);
    p32(d, T(d) + T_NUMNORMALS, count + 1);

    return (int)count * sign;
}

/* the texture entry of a wall with a corner at `like`: its offset, or -1 */
static long wall_entry(Drm *d, const short like[3])
{
    long i;
    int k;

    for (i = 0; (i < g32(d, T(d) + T_NUMFACES)) && !d->bad; i++)
    {
        long face = ptr(d, T(d) + T_FACES) + i * FACE_SIZE;
        int at[3], normal = abs(g16(d, face + 8));

        for (k = 0; (k < 3) && is_drawn(d, face); k++)
        {
            face_corner(d, face, k, at);

            if ((at[0] == like[0]) && (at[1] == like[1]) && (at[2] == like[2]) &&
                (abs(g16(d, ptr(d, T(d) + T_NORMALS) + normal * 6 + 4)) < 1024))
            {
                return g16(d, face + 10) & 0xFFFF;
            }
        }
    }

    return -1;
}

int add_wall(Drm *d, const Wall *wall, const short like[3], int id)
{
    static const int half[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
    int tiles = wall->columns * wall->rows - wall->openColumns * wall->openRows, uv[4], i, k, c;
    int box[6] = { wall->at[0], wall->at[1], wall->at[2], wall->at[0] + wall->columns * TILE, wall->at[1], wall->at[2] + wall->rows * TILE };
    long nv = g32(d, T(d) + T_NUMVERTICES), nf = g32(d, T(d) + T_NUMFACES), nt = g32(d, T(d) + T_NUMTREES), old = nf;
    long entry = wall_entry(d, like), end = ptr(d, T(d) + T_TEXEND), entries = end - ptr(d, T(d) + T_TEXSTART);
    unsigned char image[ENTRY_SIZE];

    if ((entry < 0) || (entry + ENTRY_SIZE > entries) || (entries + tiles * 2 * ENTRY_SIZE > 0xFFFF))
    {
        return 0;
    }

    memcpy(image, d->body + ptr(d, T(d) + T_TEXSTART) + entry, ENTRY_SIZE);

    for (k = 0; k < 2; k++)         /* the tile: its lowest u and v, then its highest */
    {
        uv[k] = (image[k] < image[4 + k]) ? image[k] : image[4 + k];
        uv[k] = (image[8 + k] < uv[k]) ? image[8 + k] : uv[k];
        uv[2 + k] = (image[k] > image[4 + k]) ? image[k] : image[4 + k];
        uv[2 + k] = (image[8 + k] > uv[2 + k]) ? image[8 + k] : uv[2 + k];
    }

    grow_terrain(d, tiles * 4, tiles * 2, 1);
    insert(d, ptr(d, T(d) + T_TEXEND), tiles * 2 * ENTRY_SIZE);

    for (i = 0; (i < wall->columns * wall->rows) && !d->bad; i++)
    {
        int x = i % wall->columns, z = i / wall->columns;

        if ((z < wall->openRows) && (abs(2 * x + 1 - wall->columns) < wall->openColumns))
        {
            continue;
        }

        /* the corners from the bottom left on, and left is +x */
        for (c = 0; c < 4; c++)
        {
            int at[3] = { wall->at[0] + (x + ((c == 0) || (c == 3))) * TILE, wall->at[1], wall->at[2] + (z + (c > 1)) * TILE };
            long v = ptr(d, T(d) + T_VERTICES) + (nv + c) * VERTEX_SIZE, from;
            double far;

            if ((from = nearest_corner(d, old, at, &far)) < 0)
            {
                return 0;
            }

            memcpy(d->body + v, d->body + ptr(d, T(d) + T_VERTICES) + from * VERTEX_SIZE, VERTEX_SIZE);

            for (k = 0; k < 3; k++)
            {
                p16(d, v + k * 2, at[k]);
            }

            if (ptr(d, T(d) + T_MORPHCOLOR) != 0)
            {
                p16(d, ptr(d, T(d) + T_MORPHCOLOR) + (nv + c) * 2, g16(d, ptr(d, T(d) + T_MORPHCOLOR) + from * 2));
            }
        }

        for (k = 0; k < 6; k++)
        {
            long face = ptr(d, T(d) + T_FACES) + (nf + k / 3) * FACE_SIZE, e = ptr(d, T(d) + T_TEXSTART) + entries;

            c = half[k / 3][k % 3];
            memcpy(d->body + e + k * 4, image + k % 3 * 4, 4);
            d->body[e + k * 4] = (unsigned char)uv[((c == 1) || (c == 2)) ? 2 : 0];
            d->body[e + k * 4 + 1] = (unsigned char)uv[(c > 1) ? 1 : 3];
            p16(d, face + k % 3 * 2, (int)nv + c);
            p16(d, face + 10, (int)entries + k / 3 * ENTRY_SIZE);
        }

        set_normal(d, nf);
        set_normal(d, nf + 1);
        nv += 4;
        nf += 2;
        entries += 2 * ENTRY_SIZE;
    }

    put_tree(d, nt, old, tiles * 2, box, 0, id);

    return !d->bad;
}

void name_music(Drm *d, const char *music)
{
    long at;

    if (g32(d, L_MUSIC) == 0)
    {
        at = append(d, 4);
        p16(d, at, music[0] | (music[1] << 8));
        p32(d, L_MUSIC, at);
        add_reloc(d, L_MUSIC);
    }
}

/* --- a prototype's room in the place of the disc's --- */

#define L_UNIT_FLAGS    0xCC    /* Level.unitFlags: outdoors, and its music */
#define L_DAYLIGHT      0x13C   /* Level.TODLighting and the times' other colours and fogs */
#define DAYLIGHT_SIZE   0x44

/* the unit flags and the colours of the times of day are the disc's */
static void take_daylight(Drm *d, Drm *disc)
{
    if (disc->size < L_DAYLIGHT + DAYLIGHT_SIZE)
    {
        disc->bad = 1;
        return;
    }

    p32(d, L_UNIT_FLAGS, g32(disc, L_UNIT_FLAGS));
    memcpy(d->body + L_DAYLIGHT, disc->body + L_DAYLIGHT, DAYLIGHT_SIZE);
}

/* The room gets the disc's unit number for `name`. Its events wait for its own
 * signals, so they get it too. 1, or 0 for no events or other ones. */
static int name_unit(Drm *d, const char *name)
{
    long unit = g32(d, L_UNIT_ID);
    int others;

    p32(d, L_UNIT_ID, hash_unit(name));

    return (move_event_objects(d, EVENT_ID_SIGNAL, unit, hash_unit(name), &others) > 0) && (others == 0) && !d->bad;
}

#define MAX_OWN         4       /* objects of the prototype's room */

/* The room's objects are the disc's, then its own, then `more` empty ones: the
 * place of the first empty one, or 0. A marker, which nothing shows, has the
 * place of each object that does not come along. */
static long add_contents(Drm *d, Drm *disc, const Contents *c, int more)
{
    long start = find_intro(d, "raziel", 0), intro = ptr(disc, T(disc) + 0x0C), id = c->firstId, it, names;
    int count = (int)g32(disc, T(disc) + 0x08), had = (int)g32(d, T(d) + 0x08), kept = 0, found = 0, i, k;
    unsigned char raziel[INTRO_SIZE], mine[MAX_OWN][INTRO_SIZE];

    if ((start == 0) || (find_intro(disc, "raziel", 0) == 0) || (had - 1 > MAX_OWN) || (count <= 0) || (count > 100) || (count - 1 - c->contents + had - 1 != c->ids))
    {
        return 0;
    }

    for (i = 0; i < had; i++)
    {
        it = ptr(d, T(d) + 0x0C) + i * INTRO_SIZE;

        if ((ptr(d, it + 0x30) != 0) || (ptr(d, it + 0x38) != 0) || (g32(d, it + 0x3C) != 0) || (it + INTRO_SIZE > d->size))
        {
            return 0;
        }

        memcpy((it == start) ? raziel : mine[kept], d->body + it, INTRO_SIZE);
        kept += (it != start);
    }

    it = grow_intros(d, count + kept + more - had);

    for (i = 0; (i < count) && !d->bad && !disc->bad; i++, it += INTRO_SIZE, intro += INTRO_SIZE)
    {
        const Content *content = NULL;
        Turn turn = { { 0, 0, 0 }, { 0, 0, 0 }, 0, 0 };
        short at[3];

        for (k = 0; k < c->contents; k++)
        {
            content = (find_intro(disc, c->content[k].name, c->content[k].num) == intro) ? &c->content[k] : content;
        }

        memset(d->body + it, 0, INTRO_SIZE);

        if (find_intro(disc, "raziel", 0) == intro)     /* the prototype's start, with the disc's number */
        {
            memcpy(d->body + it, raziel, INTRO_SIZE);
            p32(d, it + 0x14, g32(disc, intro + 0x14));
            continue;
        }

        if (content == NULL)
        {
            memcpy(at, raziel + 0x20, sizeof(at));
            put_intro(d, it, "marker", 1, id++, at);
            continue;
        }

        for (k = 0; k < 3; k++)
        {
            turn.from[k] = g16(disc, intro + 0x20 + k * 2);
            turn.to[k] = turn.from[k] + c->shift[k];
        }

        turn.to[0] = (content->x != 0) ? content->x : turn.to[0];
        turn.to[1] = (content->y != 0) ? content->y : turn.to[1];
        turn.to[2] += content->up;

        if (!copy_intro(d, it, disc, intro, &turn))
        {
            return 0;
        }

        found++;
    }

    for (i = 0; (i < kept) && !d->bad; i++, it += INTRO_SIZE)
    {
        memcpy(d->body + it, mine[i], INTRO_SIZE);
        p32(d, it + 0x14, id++);
    }

    /* the prototype's list has objects that the disc lacks */
    names = append(d, 4);
    p16(d, names, 255);
    p32(d, 0x8C, names);
    add_reloc(d, 0x8C);

    for (i = 0; i < c->objects; i++)
    {
        add_object_name(d, c->object[i]);
    }

    return ((found == c->contents) && !d->bad && !disc->bad) ? it : 0;
}

long take_place(Drm *d, Drm *disc, const char *name, const Contents *c, int after, int more)
{
    long groups = g32(disc, T(disc) + T_NUMTREES) - g32(d, T(d) + T_NUMTREES);

    if ((groups < 0) || (groups > 16) || !name_unit(d, name))
    {
        return 0;
    }

    take_daylight(d, disc);
    add_empty_groups(d, after, (int)groups);

    return add_contents(d, disc, c, more);
}

/* --- textures --- */

static unsigned short *block_of(unsigned char *image)
{
    return (unsigned short *)(image + CRM_HEADER);
}

static int page_of(const unsigned char *entry)
{
    return entry[6] | (entry[7] << 8);
}

/* the move that has the image of a texture entry of room `r`, or NULL */
static const ImageMove *find_move(const unsigned char *entry, int r, const ImageMove *move, int moves)
{
    int mode = (page_of(entry) >> 7) & 3, i;
    Tex x;

    read_tex(entry, &x);

    for (i = 0; i < moves; i++, move++)
    {
        if ((mode == move->mode) && ((move->of == 0) || (move->of & (1 << r))) && (x.x0 >= move->x) && (x.x1 <= move->x + (move->w - 1) / (4 >> mode)) &&
            (x.y0 >= move->y) && (x.y1 < move->y + move->h) &&
            ((mode == 2) || ((x.clutX == move->clutX) && (x.clutY == move->clutY))))
        {
            return move;
        }
    }

    return NULL;
}

/* the image's colours: malloc'd, or NULL */
static unsigned short *read_image(const unsigned short *block, const ImageMove *m)
{
    int per = 4 >> m->mode, bits = 4 << m->mode, i;
    const unsigned short *clut = block + m->clutY * BLOCK_W + m->clutX;
    unsigned short *texel = (unsigned short *)malloc((size_t)(m->w * m->h) * sizeof(*texel));

    for (i = 0; (texel != NULL) && (i < m->w * m->h); i++)
    {
        int x = i % m->w, word = block[(m->y + i / m->w) * BLOCK_W + m->x + x / per];

        texel[i] = (unsigned short)((m->mode == 2) ? word : clut[(word >> ((x % per) * bits)) & ((1 << bits) - 1)]);
    }

    return texel;
}

static int new_lines(const ImageMove *m)
{
    return (m->lines != 0) ? m->lines : m->h;
}

/* the entry reads the image at its new place */
static void move_entry(unsigned char *entry, const ImageMove *m)
{
    int page = page_of(entry), clut = ((m->toClutX + BLOCK_W) >> 4) | (m->toClutY << 6), k;
    int u = ((page & 15) * 64 - BLOCK_W - m->x) * (4 >> m->mode) + (m->toX & 63) * 4;

    for (k = 0; k < 3; k++)
    {
        entry[k * 4] = (unsigned char)(entry[k * 4] + u);
        entry[k * 4 + 1] = (unsigned char)(entry[k * 4 + 1] - m->y + m->toY -
            ((entry[k * 4 + 1] - m->y > m->h / 2) ? m->h - new_lines(m) : 0));
    }

    page = (page & 0x60) | ((m->toX + BLOCK_W) >> 6);
    entry[2] = (unsigned char)clut;
    entry[3] = (unsigned char)(clut >> 8);
    entry[6] = (unsigned char)page;
    entry[7] = (unsigned char)(page >> 8);
}

/* the image and its 16 colours, into the block of each room that shows it */
static void write_image(const LinkRoom *room, int rooms, const ImageMove *m, unsigned short *texel)
{
    unsigned short colours[16] = { 0 };
    int gone = m->h - new_lines(m), r, i, k;

    if (gone > 0)
    {
        memmove(texel + (m->h / 2) * m->w, texel + (m->h / 2 + gone) * m->w, (size_t)((m->h - m->h / 2 - gone) * m->w) * sizeof(*texel));
    }

    lost_levels_sixteen_colours(texel, m->w, new_lines(m), colours);

    for (r = 0; r < rooms; r++)
    {
        unsigned short *block = block_of(room[r].image);

        if (!(m->rooms & (1 << r)))
        {
            continue;
        }

        for (i = 0; i < m->w * new_lines(m); i++)
        {
            unsigned short *word = &block[(m->toY + i / m->w) * BLOCK_W + m->toX + (i % m->w) / 4];
            int shift = (i % m->w % 4) * 4;

            for (k = 0; colours[k] != texel[i]; k++)
            {
            }

            *word = (unsigned short)((*word & ~(15 << shift)) | (k << shift));
        }

        memcpy(block + m->toClutY * BLOCK_W + m->toClutX, colours, sizeof(colours));
    }
}

/* the room's texture entries, or those of an object's first model: the first,
 * and the size of one */
static long first_entry(const LinkRoom *room, long *end, int *size)
{
    Drm *d = room->level;
    long list = room->object ? ptr(d, ptr(d, 0x0C)) + 0x30 : T(d) + T_TEXSTART;

    *end = ptr(d, list + 4);
    *size = room->object ? 16 : ENTRY_SIZE;

    return (*end <= d->size) ? ptr(d, list) : 0;
}

int move_images(const LinkRoom *room, int rooms, const ImageMove *move, int moves)
{
    unsigned short **texel = (unsigned short **)calloc((size_t)moves, sizeof(*texel));
    int ok = (texel != NULL), all = 0, r, i, size;

    /* all images first: a new place can be another image's old one */
    for (r = 0; r < rooms; r++)
    {
        long end = 0, o = (room[r].level != NULL) ? first_entry(&room[r], &end, &size) : 0;

        all |= room[r].some;

        for (; ok && (o != 0) && (o + ENTRY_SIZE <= end); o += size)
        {
            unsigned char *entry = room[r].level->body + o;
            const ImageMove *m = find_move(entry, r, move, moves);

            if (m == NULL)
            {
                ok = room[r].some && (room[r].base == NULL);
                continue;
            }

            if (texel[m - move] == NULL)
            {
                texel[m - move] = read_image(block_of(room[r].image), m);
                ok = (texel[m - move] != NULL);
            }

            move_entry(entry, m);
        }
    }

    for (i = 0; ok && all && (i < moves); i++)
    {
        ok = (texel[i] != NULL);
    }

    for (r = 0; ok && (r < rooms); r++)
    {
        if (room[r].base != NULL)
        {
            memcpy(room[r].image + CRM_HEADER, room[r].base + CRM_HEADER, CRM_SIZE - CRM_HEADER);
        }
    }

    for (i = 0; (texel != NULL) && (i < moves); i++)
    {
        if (ok && (texel[i] != NULL))
        {
            write_image(room, rooms, &move[i], texel[i]);
        }

        free(texel[i]);
    }

    free(texel);

    return ok;
}

/* --- moving pictures --- */

/* DrMoveAniTexDestInfo, then a frame for each place of the copy */
#define ANI_SIZE        0x20
#define ANI_FRAMES      0x18
#define ANI_TIME        0x1C
#define FRAME_SIZE      8
#define PICTURE_W       16
#define T_ANIMATED      0x28

/* The lines of a copy. A part that starts inside the picture can end after its
 * last line, unless each place is a multiple of the part's height. */
static int copy_lines(const MovingPicture *p)
{
    return (p->step % p->part == 0) ? PICTURE_LINES : PICTURE_LINES + p->part - 1;
}

static int copy_picture(unsigned char *image, const MovingPicture *p)
{
    unsigned short *block = block_of(image);
    int y, x;

    for (y = 0; y < copy_lines(p); y++)
    {
        for (x = 0; x < PICTURE_W; x++)
        {
            unsigned short *to = &block[(p->toY + y) * BLOCK_W + p->toX + x];

            if (*to != 0)
            {
                return 0;
            }

            *to = block[(p->y + y % PICTURE_LINES) * BLOCK_W + p->x + x];
        }
    }

    return 1;
}

int move_pictures(Drm *d, unsigned char *const *image, int images, const MovingPicture *picture, int pictures)
{
    int parts = 0, n = 0, i, k, f;
    long list;

    for (i = 0; i < pictures; i++)
    {
        parts += PICTURE_LINES / picture[i].part;

        for (k = 0; k < images; k++)
        {
            if (!copy_picture(image[k], &picture[i]))
            {
                return 0;
            }
        }
    }

    if (((list = ptr(d, T(d) + T_ANIMATED)) != 0) && (g32(d, list) != 0))
    {
        return 0;       /* it has moving pictures */
    }

    list = append(d, 4 + parts * 4);
    p32(d, list, parts);
    p32(d, T(d) + T_ANIMATED, list);
    add_reloc(d, T(d) + T_ANIMATED);

    for (i = 0; i < pictures; i++)
    {
        const MovingPicture *p = &picture[i];
        int line, frames = PICTURE_LINES / ((PICTURE_LINES % p->step == 0) ? p->step : 1);

        for (line = 0; line < PICTURE_LINES; line += p->part)
        {
            long to = append(d, ANI_SIZE + frames * FRAME_SIZE);
            const short place[8] = { p->x + BLOCK_W, p->y + line, PICTURE_W, p->part, p->clutX + BLOCK_W, p->clutY, PICTURE_W, 1 };

            for (k = 0; k < 8; k++)
            {
                p16(d, to + k * 2, place[k]);
            }

            p32(d, to + ANI_FRAMES, frames);
            p32(d, to + ANI_TIME, p->time);

            for (f = 0; f < frames; f++)
            {
                p16(d, to + ANI_SIZE + f * FRAME_SIZE, p->toX + BLOCK_W);
                p16(d, to + ANI_SIZE + f * FRAME_SIZE + 2, p->toY + (line + f * p->step) % PICTURE_LINES);
                p16(d, to + ANI_SIZE + f * FRAME_SIZE + 4, place[4]);
                p16(d, to + ANI_SIZE + f * FRAME_SIZE + 6, place[5]);
            }

            n++;
            p32(d, list + n * 4, to);
            add_reloc(d, list + n * 4);
        }
    }

    return !d->bad;
}

int copy_images(Drm *d, const unsigned char *from, unsigned char *to)
{
    const unsigned short *old = (const unsigned short *)(from + CRM_HEADER);
    long o = ptr(d, T(d) + T_TEXSTART), end = ptr(d, T(d) + T_TEXEND);

    for (; o + ENTRY_SIZE <= end; o += ENTRY_SIZE)
    {
        Tex x;

        if (end > d->size)
        {
            return 0;
        }

        read_tex(d->body + o, &x);

        if ((x.x0 < 0) || (x.x1 >= BLOCK_W) || (x.y1 >= BLOCK_H) || (x.clutX < 0) || (x.clutX + x.clutW > BLOCK_W) ||
            (x.clutY >= BLOCK_H))
        {
            return 0;
        }

        copy_rect(block_of(to), x.x0, x.y0, old, x.x0, x.y0, x.x1 - x.x0 + 1, x.y1 - x.y0 + 1);
        copy_rect(block_of(to), x.clutX, x.clutY, old, x.clutX, x.clutY, x.clutW, 1);
    }

    return 1;
}
