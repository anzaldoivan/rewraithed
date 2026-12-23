/*
 * -uncut: the forges this file makes, at start-up, for mod_files.c to serve:
 * the Fire Forge as huba12 (below) and the Sunlight Forge as forge6 in
 * bonus1's place (further down, "the Sunlight Forge").
 *
 * The Fire Forge as huba12, in huba18's place.
 *
 * With -uncut, aluka47 is the Water Forge (lost_levels.c). The disc's own
 * aluka47, the Fire Forge, comes back as a new unit, huba12, behind
 * huba11's doorway to huba18 (huba18, a dead end, is no longer reached).
 * Everything is made from the disc at start-up (mod_files.c serves it):
 *
 *  huba12.drm  aluka47's, turned a quarter turn (its doorway faces huba11's)
 *              and named huba12: its unit ID, its monsters' valid units and
 *              its scripts' objects follow. Its portal and its doorway's
 *              stream signal lead to huba11; the portal is the size of
 *              huba11's, placed so that the game's lining up of the two
 *              (portal box minimum on portal box minimum) puts the forge's
 *              doorway in the middle of huba11's and its floor on huba11's.
 *              huba11's doorway is a little wider and higher than the
 *              forge's: the forge's wall around its doorway is copied facing
 *              huba11, cut to huba11's doorway, in a BSP tree of its own (one
 *              leaf), so that the gap shows wall, not the inside of the forge.
 *  huba12.crm  a unit next to the main one is drawn with the main one's
 *  huba11.crm  textures, so the two share one block: huba11's (which also
 *              holds huba10's textures, huba11 being drawn from huba10),
 *              with the forge's textures added where they are free, the
 *              others moved to free places (their texture entries follow).
 *  huba11.drm  its portal and stream signal to huba18 lead to huba12.
 *  huba12.snf/.smf  aluka47's sounds.
 *
 * huba12 borrows aluka47's bigfile directory (its objects' files).
 *
 * A level is a relocatable memory image: a table of the body offsets that
 * hold pointers, then the body (Level at 0). Growing a list moves what
 * follows it, and every pointer to the moved data follows (grow()).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "uncut_forges.h"
#include "uncut_script.h"   /* copy_intro */

#define FORGE           "aluka47"
#define FORGE_HOST      "aluka14"
#define NEW_UNIT        "huba12"
#define HOST            "huba11"
#define HOST_NEXT       "huba10"
#define OLD_UNIT        "huba18"

#define BLOCK_W         512
#define BLOCK_H         256
#define CRM_HEADER      36
#define CRM_SIZE        (CRM_HEADER + BLOCK_W * BLOCK_H * 2)

#define PORTAL_SIZE     0x5C
#define TREE_SIZE       0x24
#define NODE_SIZE       0x2C
#define LEAF_SIZE       0x30
#define FACE_SIZE       12
#define VERTEX_SIZE     12
#define ENTRY_SIZE      12

#define SIGNAL_END      15
#define SIGNAL_STREAM   18

/* payload length in words per signal number (signalInfoList in SIGNAL.c) */
static const int signal_length[27] = { 1, 1, 1, 1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 2, 1, 0, 0, 0, 6, 2, 1, 1, 1, 1, 0, 1, 1 };

/* --- the memory image --- */

static long le32(const unsigned char *p)
{
    return (long)((unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24));
}

long g32(Drm *d, long off)
{
    if ((off < 0) || (off > d->size - 4))
    {
        d->bad = 1;
        return 0;
    }

    return le32(d->body + off);
}

void p32(Drm *d, long off, long v)
{
    if ((off < 0) || (off > d->size - 4))
    {
        d->bad = 1;
        return;
    }

    d->body[off] = (unsigned char)v;
    d->body[off + 1] = (unsigned char)(v >> 8);
    d->body[off + 2] = (unsigned char)(v >> 16);
    d->body[off + 3] = (unsigned char)(v >> 24);
}

int g16(Drm *d, long off)
{
    if ((off < 0) || (off > d->size - 2))
    {
        d->bad = 1;
        return 0;
    }

    return (short)(d->body[off] | (d->body[off + 1] << 8));
}

void p16(Drm *d, long off, int v)
{
    if ((off < 0) || (off > d->size - 2))
    {
        d->bad = 1;
        return;
    }

    d->body[off] = (unsigned char)v;
    d->body[off + 1] = (unsigned char)(v >> 8);
}

static int compare_longs(const void *a, const void *b)
{
    long x = *(const long *)a;
    long y = *(const long *)b;

    return (x < y) ? -1 : (x > y);
}

static int is_reloc(Drm *d, long off)
{
    return bsearch(&off, d->relocs, d->count, sizeof(long), compare_longs) != NULL;
}

/* a pointer, or 0 where the word isn't one */
long ptr(Drm *d, long off)
{
    return is_reloc(d, off) ? g32(d, off) : 0;
}

int drm_load(Drm *d, const unsigned char *data, long size)
{
    long num, header, i;

    memset(d, 0, sizeof(*d));

    if (size < 4)
    {
        return 0;
    }

    num = le32(data);
    header = ((num + 512) / 512) * 512 * 4;

    if ((num <= 0) || (num > size / 4) || (header > size) || (4 + num * 4 > size))
    {
        return 0;
    }

    d->size = size - header;
    d->body = (unsigned char *)malloc(d->size + 4);
    d->relocs = (long *)malloc((num + 16) * sizeof(long));

    if ((d->body == NULL) || (d->relocs == NULL))
    {
        return 0;
    }

    memcpy(d->body, data + header, d->size);

    for (i = 0; i < num; i++)
    {
        long r = le32(data + 4 + i * 4);

        if ((r < 0) || (r + 4 > d->size) || (r & 3))
        {
            return 0;
        }

        d->relocs[i] = r;
    }

    d->count = num;
    qsort(d->relocs, d->count, sizeof(long), compare_longs);

    return 1;
}

void drm_free(Drm *d)
{
    free(d->body);
    free(d->relocs);
    memset(d, 0, sizeof(*d));
}

unsigned char *drm_save(Drm *d, long *outSize)
{
    long words = ((d->count + 512) / 512) * 512;
    long total = words * 4 + d->size;
    unsigned char *out = (unsigned char *)calloc(1, total);
    long i;

    if (out == NULL)
    {
        return NULL;
    }

    out[0] = (unsigned char)d->count;
    out[1] = (unsigned char)(d->count >> 8);
    out[2] = (unsigned char)(d->count >> 16);
    out[3] = (unsigned char)(d->count >> 24);

    for (i = 0; i < d->count; i++)
    {
        unsigned char *p = out + 4 + i * 4;

        p[0] = (unsigned char)d->relocs[i];
        p[1] = (unsigned char)(d->relocs[i] >> 8);
        p[2] = (unsigned char)(d->relocs[i] >> 16);
        p[3] = (unsigned char)(d->relocs[i] >> 24);
    }

    memcpy(out + words * 4, d->body, d->size);
    *outSize = total;

    return out;
}

void add_reloc(Drm *d, long off)
{
    long *grown;

    if (is_reloc(d, off))
    {
        return;
    }

    if ((grown = (long *)realloc(d->relocs, (d->count + 1) * sizeof(long))) == NULL)
    {
        d->bad = 1;
        return;
    }

    d->relocs = grown;
    d->relocs[d->count++] = off;
    qsort(d->relocs, d->count, sizeof(long), compare_longs);
}

/* `n` zero bytes at `at` (a multiple of 4); pointers to `at` or after follow */
void insert(Drm *d, long at, long n)
{
    unsigned char *grown;
    long i;

    if ((at < 0) || (at > d->size) || (at & 3) || (n & 3) ||
        ((grown = (unsigned char *)realloc(d->body, d->size + n + 4)) == NULL))
    {
        d->bad = 1;
        return;
    }

    d->body = grown;

    for (i = 0; i < d->count; i++)
    {
        long v = g32(d, d->relocs[i]);

        if (v >= at)
        {
            p32(d, d->relocs[i], v + n);
        }
    }

    memmove(d->body + at + n, d->body + at, d->size - at);
    memset(d->body + at, 0, n);
    d->size += n;

    for (i = 0; i < d->count; i++)
    {
        if (d->relocs[i] >= at)
        {
            d->relocs[i] += n;
        }
    }
}

static long align4(long v)
{
    return (v + 3) & ~3L;
}

/* a list at `start` (4-byte aligned) of `oldBytes` grows to `newBytes`;
 * what follows it moves */
static void grow(Drm *d, long start, long oldBytes, long newBytes)
{
    if (start & 3)
    {
        d->bad = 1;
    }
    else if (align4(newBytes) > align4(oldBytes))
    {
        insert(d, start + align4(oldBytes), align4(newBytes) - align4(oldBytes));
    }
}

/* `n` zero bytes at the end of the body, 4-byte aligned: their offset */
long append(Drm *d, long n)
{
    long at = align4(d->size);
    unsigned char *grown = (unsigned char *)realloc(d->body, at + align4(n) + 4);

    if (grown == NULL)
    {
        d->bad = 1;
        return 0;
    }

    d->body = grown;
    memset(d->body + d->size, 0, at + align4(n) - d->size);
    d->size = at + align4(n);

    return at;
}

/* a list of 2-byte entries (packed against what follows, so it can't grow
 * where it is) pointed to by the pointer at `field`, from `oldBytes` to
 * `newBytes`: moved to the end of the body; its new place */
long move_to_end(Drm *d, long field, long oldBytes, long newBytes)
{
    long from = ptr(d, field), at;

    if (from == 0)
    {
        d->bad = 1;
        return 0;
    }

    at = append(d, newBytes);

    if (!d->bad)
    {
        memcpy(d->body + at, d->body + from, (size_t)oldBytes);
        p32(d, field, at);
    }

    return at;
}

/* --- level fields --- */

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
#define T_MORPHDIFF     0x3C
#define T_MORPHCOLOR    0x40
#define T_NUMTREES      0x44
#define T_TREES         0x48
#define T_MORPHNORMALS  0x4C
#define T_SIGNALS       0x50

/* LOAD_HashUnit */
long hash_unit(const char *name)
{
    int last = 0, hash = 0, num = 0, flag = 0;
    const char *c;

    for (c = name; *c != 0; c++)
    {
        int val = *c;

        if ((val >= '0') && (val <= '9'))
        {
            num = num * 10 + (val - '0');
        }
        else
        {
            val -= ((val >= 'A') && (val <= 'Z')) ? 'A' : 'a';
            hash <<= 2;
            hash += (flag != 0) ? (val - last) << 5 : val - last;
            flag ^= 1;
            last = val;
        }
    }

    return (short)(hash + num);
}

void area_path(const char *unit, const char *ext, char *out, size_t size)
{
    snprintf(out, size, "\\kain2\\area\\%.*s\\bin\\%s.%s", (int)strcspn(unit, "0123456789"), unit, unit, ext);
}

/* the stream unit portal to `unit` ("<unit>,<n>"), or -1 */
static long find_portal(Drm *d, const char *unit)
{
    long su = ptr(d, T(d) + T_PORTALS), i, n;
    size_t len = strlen(unit);

    if (su == 0)
    {
        return -1;
    }

    n = g32(d, su);

    for (i = 0; (i < n) && !d->bad; i++)
    {
        long o = su + 4 + i * PORTAL_SIZE;

        if ((o + PORTAL_SIZE <= d->size) && (_strnicmp((const char *)d->body + o, unit, len) == 0) && (d->body[o + len] == ','))
        {
            return o;
        }
    }

    return -1;
}

void set_name16(Drm *d, long off, const char *name)
{
    if ((off < 0) || (off + 16 > d->size))
    {
        d->bad = 1;
        return;
    }

    memset(d->body + off, 0, 16);
    memcpy(d->body + off, name, strlen(name) < 15 ? strlen(name) : 15);
}

/* every stream signal of the signal list that leads to `old` leads to
 * `name` ("<unit>,<n>"), stream ID `id`: how many */
static int retarget_signals(Drm *d, const char *old, const char *name, long id)
{
    long m = ptr(d, 0xD0), end = ptr(d, 0xD4);
    size_t len = strlen(old);
    int n = 0;

    while ((m != 0) && (m + 8 <= end) && !d->bad)
    {
        long count = g32(d, m), k, p = m + 8;

        for (k = 0; k < count; k++)
        {
            long sid = g32(d, p) & 0x7FFFFFFF;

            if ((sid >= (long)(sizeof(signal_length) / sizeof(signal_length[0]))) || d->bad)
            {
                return -1;
            }

            if ((sid == SIGNAL_STREAM) && (p + 28 <= d->size) && (_strnicmp((const char *)d->body + p + 12, old, len) == 0) &&
                ((d->body[p + 12 + len] == ',') || (d->body[p + 12 + len] == 0)))
            {
                p32(d, p + 8, id);
                set_name16(d, p + 12, name);
                n++;
            }

            p += 4 + 4 * signal_length[sid];
        }

        if ((g32(d, p) & 0x7FFFFFFF) != SIGNAL_END)
        {
            return -1;
        }

        m = p + 4;
    }

    return n;
}

/* --- huba12: renaming --- */

/* the unit `oldName` (ID oldID) becomes `newName` (newID; no longer than
 * oldName) */
static void rename_unit(Drm *d, const char *oldName, const char *newName, long oldID, long newID)
{
    long t = T(d), intros = ptr(d, t + 0x0C), wn = ptr(d, 0x98), pi = ptr(d, 0xDC);
    long i, n = g32(d, t + 0x08);

    if ((wn == 0) || (wn + (long)strlen(oldName) + 1 > d->size) || (strcmp((const char *)d->body + wn, oldName) != 0) ||
        (strlen(newName) > strlen(oldName)))
    {
        d->bad = 1;
        return;
    }

    memset(d->body + wn, 0, strlen(oldName) + 1);
    memcpy(d->body + wn, newName, strlen(newName));
    p32(d, 0xF8, newID);

    /* monsters' valid units (intro data, command 14) */
    for (i = 0; (i < n) && !d->bad; i++)
    {
        long p = ptr(d, intros + i * INTRO_SIZE + 0x30);

        while ((p != 0) && !d->bad)
        {
            int cmd = g16(d, p), count = g16(d, p + 2), k;

            if (cmd == 0)
            {
                break;
            }

            for (k = 0; (cmd == 14) && (k < count); k++)
            {
                if ((g32(d, p + 4 + 4 * k) & 0xFFFF) == (oldID & 0xFFFF))
                {
                    p32(d, p + 4 + 4 * k, newID);
                }
            }

            p += 4 + 4 * count;
        }
    }

    /* its scripts' objects name their unit too (unitID, after id and a
     * short, in every kind) */
    if (pi != 0)
    {
        long e, count = g32(d, pi);

        for (e = 0; (e < count) && !d->bad; e++)
        {
            long ev = ptr(d, pi + 4 + e * 4), list, k, objects;

            if (ev == 0)
            {
                continue;
            }

            objects = g16(d, ev + 2);
            list = ptr(d, ev + 16);

            for (k = 0; (list != 0) && (k < objects); k++)
            {
                long o = ptr(d, list + k * 4);

                if ((o != 0) && (g32(d, o + 4) == oldID))
                {
                    p32(d, o + 4, newID);
                }
            }
        }
    }
}

/* --- huba12: a quarter turn, (x, y) -> (-y, x), about the origin --- */

static void turn(Drm *d, long off)
{
    int x = g16(d, off), y = g16(d, off + 2);

    p16(d, off, -y);
    p16(d, off + 2, x);
}

static void turn32(Drm *d, long off)
{
    long x = g32(d, off), y = g32(d, off + 4);

    p32(d, off, -y);
    p32(d, off + 4, x);
}

/* a box: min x y z at `lo`, max x y z at `hi` */
static void turn_box(Drm *d, long lo, long hi)
{
    int x0 = g16(d, lo), y0 = g16(d, lo + 2), x1 = g16(d, hi), y1 = g16(d, hi + 2);

    p16(d, lo, -y1);
    p16(d, lo + 2, x0);
    p16(d, hi, -y0);
    p16(d, hi + 2, x1);
}

static void turn_light_list(Drm *d, long list)
{
    long groups, i, r;

    if (list == 0)
    {
        return;
    }

    groups = ptr(d, list + 8);

    for (i = 0; (groups != 0) && (i < g32(d, list + 4)) && !d->bad; i++)
    {
        for (r = 0; r < 3; r++)
        {
            turn(d, groups + i * 0x40 + r * 6);      /* lightMatrix: a light's direction per row */
        }
    }
}

static int turn_level(Drm *d, char *error, size_t errorSize)
{
    long t = T(d), i, k, o, n;

    /* what aluka47 doesn't have isn't turned */
    static const struct { long off; const char *what; } none[] = {
        { 0x10, "spot lights" }, { 0x18, "point lights" }, { 0x20, "spectral spot lights" },
        { 0x28, "spectral point lights" }, { 0x30, "background objects" }, { 0x58, "cameras" },
        { 0x64, "vertex groups" }, { 0x84, "hot spots" }, { 0xE0, "planning markers" }, { 0xE8, "sound markers" },
    };

    for (i = 0; i < (long)(sizeof(none) / sizeof(none[0])); i++)
    {
        if (g32(d, none[i].off) != 0)
        {
            snprintf(error, errorSize, "%s on the disc has %s", FORGE, none[i].what);
            return 0;
        }
    }

    /* terrain vertices, morph data, normals */
    o = ptr(d, t + T_VERTICES);
    for (i = 0; i < g32(d, t + T_NUMVERTICES); i++)
    {
        turn(d, o + i * VERTEX_SIZE);
    }

    o = ptr(d, t + T_MORPHDIFF);
    while ((o != 0) && (g16(d, o + 6) >= 0) && !d->bad)
    {
        turn(d, o);             /* spectral delta */
        turn(d, o + 8);         /* material position */
        o += 14;
    }

    /* normals: stored with x >= 0 (read as x & 0x1FFF) and the dominant
     * axis in x's top 3 bits (0 x, 1 y, 2 z); the other half is reached by
     * a negative index. Turned, x and y swap axes, and a normal whose x
     * turns negative is stored the other way round, the faces (and their
     * spectral normals) using it taking it negated */
    n = g32(d, t + T_NUMNORMALS);
    o = ptr(d, t + T_NORMALS);
    {
        unsigned char *flipped = (unsigned char *)calloc((size_t)(n > 0 ? n : 1), 1);
        long faces = ptr(d, t + T_FACES), morph = ptr(d, t + T_MORPHNORMALS), nf = g32(d, t + T_NUMFACES);

        if ((flipped == NULL) || (o == 0) || (faces == 0))
        {
            free(flipped);
            snprintf(error, errorSize, "no memory");
            return 0;
        }

        for (i = 1; i < n; i++)
        {
            int sx = g16(d, o + i * 6), x = sx & 0x1FFF, axis = (sx >> 13) & 7;
            int nx = -g16(d, o + i * 6 + 2), ny = x, nz = g16(d, o + i * 6 + 4);

            axis = (axis == 0) ? 1 : ((axis == 1) ? 0 : axis);

            if (nx < 0)
            {
                nx = -nx;
                ny = -ny;
                nz = -nz;
                flipped[i] = 1;
            }

            p16(d, o + i * 6, nx | (axis << 13));
            p16(d, o + i * 6 + 2, ny);
            p16(d, o + i * 6 + 4, nz);
        }

        for (i = 0; i < nf; i++)
        {
            int f = g16(d, faces + i * FACE_SIZE + 8);

            if ((f != 0) && (abs(f) < n) && flipped[abs(f)])
            {
                p16(d, faces + i * FACE_SIZE + 8, -f);
            }

            if (morph != 0)
            {
                f = g16(d, morph + i * 2);

                if ((f != 0) && (abs(f) < n) && flipped[abs(f)])
                {
                    p16(d, morph + i * 2, -f);
                }
            }
        }

        free(flipped);
    }

    /* intros (position, spectral position, facing) and their positional
     * splines (aluka47 has no other kind) */
    o = ptr(d, t + 0x0C);
    for (i = 0; i < g32(d, t + 0x08); i++)
    {
        long it = o + i * INTRO_SIZE, ms, rz;

        turn(d, it + 0x20);
        turn(d, it + 0x44);
        rz = (g16(d, it + 0x1C) + 1024) & 4095;
        p16(d, it + 0x1C, (rz >= 2048) ? rz - 4096 : rz);

        if ((ms = ptr(d, it + 0x38)) != 0)
        {
            long spl = ptr(d, ms), keys = (spl != 0) ? ptr(d, spl) : 0;

            for (k = 0; (keys != 0) && (k < g16(d, spl + 4)); k++)
            {
                turn(d, keys + 0x20 * k + 2);
                turn32(d, keys + 0x20 * k + 8);
                turn32(d, keys + 0x20 * k + 0x14);
            }
        }
    }

    /* portals: triangles and box */
    o = ptr(d, t + T_PORTALS);
    for (i = 0; (o != 0) && (i < g32(d, o)); i++)
    {
        long p = o + 4 + i * PORTAL_SIZE;

        for (k = 0; k < 3; k++)
        {
            turn(d, p + 0x2C + 8 * k);
            turn(d, p + 0x44 + 8 * k);
        }

        turn_box(d, p + 0x18, p + 0x20);
    }

    /* VM objects (position, and the offsets of moving ones) */
    n = g32(d, 0x08);
    o = ptr(d, 0x0C);
    for (i = 0; (o != 0) && (i < n); i++)
    {
        long vm = o + 0x3C * i, tl;

        turn(d, vm + 0x10);

        if ((g16(d, vm) & 0x8) && ((tl = ptr(d, vm + 0x20)) != 0))
        {
            for (k = 0; k < g32(d, vm + 0x1C); k++)
            {
                long tab = ptr(d, tl + 4 * k), m;

                for (m = 0; (tab != 0) && (m < g32(d, tab)); m++)
                {
                    turn(d, tab + 4 + 6 * m);
                }
            }
        }
    }

    /* BSP trees: offsets, nodes (spheres and planes) and leaves (spheres
     * and boxes); a plane (a, b, c) . p = d turns with its normal, d stays */
    o = ptr(d, t + T_TREES);
    for (i = 0; i < g32(d, t + T_NUMTREES); i++)
    {
        long tree = o + i * TREE_SIZE;
        long root = ptr(d, tree), leaves = ptr(d, tree + 4), end = ptr(d, tree + 8);

        turn(d, tree + 0x0C);
        turn(d, tree + 0x14);

        for (k = root; (k != 0) && (k < leaves) && !d->bad; k += NODE_SIZE)
        {
            turn(d, k);
            turn(d, k + 8);
            turn(d, k + 0x1C);
        }

        for (k = leaves; (k != 0) && (k < end) && !d->bad; k += LEAF_SIZE)
        {
            turn(d, k);
            turn_box(d, k + 0x10, k + 0x16);
            turn_box(d, k + 0x1C, k + 0x22);
            turn(d, k + 0x28);
        }
    }

    turn_light_list(d, ptr(d, 0x04));
    turn_light_list(d, ptr(d, 0x54));

    if (d->bad)
    {
        snprintf(error, errorSize, "%s on the disc isn't laid out as expected", FORGE);
        return 0;
    }

    return 1;
}

/* --- huba12: the portal --- */

/* huba11's doorway (its portal's box), and its floor there: the forge's
 * portal gets the same size, its doorway centred and its floor on huba11's */
typedef struct
{
    int x0, x1, z0, z1;     /* the doorway in the plane of the portal */
    int y;                  /* the plane */
    int floorZ;
    int ox0, ox1, oz1;      /* the opening (huba11's walls end there) */
} Doorway;

static int set_portal(Drm *d, long portal, const Doorway *host, int hostSignal, long hostID, int *planeY)
{
    int w = host->x1 - host->x0, h = host->z1 - host->z0;
    int fx0 = g16(d, portal + 0x18), fx1 = g16(d, portal + 0x20), fy = g16(d, portal + 0x1A);
    int x0, x1, z0, z1, y, k;
    char name[16];

    if (g16(d, portal + 0x22) != fy)
    {
        return 0;
    }

    /* the forge's doorway faces -y now; its floor (from the walls around
     * it) is set by the caller in planeY's place */
    x0 = (fx0 + fx1) / 2 - w / 2;
    x1 = x0 + w;
    z0 = *planeY - (host->floorZ - host->z0);
    z1 = z0 + h;
    y = fy;

    /* as huba18's portal to huba11: the far corners one unit nearer */
    {
        int t1[3][3] = { { x1, y, z0 }, { x0, y - 1, z0 }, { x0 + 1, y - 1, z1 } };
        int t2[3][3] = { { x1, y, z1 }, { x1, y, z0 }, { x0 + 1, y - 1, z1 } };

        for (k = 0; k < 3; k++)
        {
            p16(d, portal + 0x2C + 8 * k, t1[k][0]);
            p16(d, portal + 0x2E + 8 * k, t1[k][1]);
            p16(d, portal + 0x30 + 8 * k, t1[k][2]);
            p16(d, portal + 0x44 + 8 * k, t2[k][0]);
            p16(d, portal + 0x46 + 8 * k, t2[k][1]);
            p16(d, portal + 0x48 + 8 * k, t2[k][2]);
        }
    }

    p16(d, portal + 0x18, x0);
    p16(d, portal + 0x1A, y - 1);
    p16(d, portal + 0x1C, z0);
    p16(d, portal + 0x20, x1);
    p16(d, portal + 0x22, y);
    p16(d, portal + 0x24, z1);

    snprintf(name, sizeof(name), "%s,%d", HOST, hostSignal);
    set_name16(d, portal, name);
    p32(d, portal + 0x14, hostID);
    *planeY = y;

    return 1;
}

/* --- huba12: the wall around its doorway, facing huba11 --- */

typedef struct
{
    unsigned char vertex[VERTEX_SIZE];
    int morphColour;
} NewVertex;

/* the faces in the doorway's plane facing into the forge (not the portal's
 * trigger faces), copied the other way round with their vertices kept to
 * huba11's doorway, in a new tree of one leaf */
static int add_wall(Drm *d, int planeY, int x0, int x1, int z0, int z1, int *facesOut)
{
    long t = T(d), faces = ptr(d, t + T_FACES), verts = ptr(d, t + T_VERTICES), tex = ptr(d, t + T_TEXSTART);
    long morphNormals = ptr(d, t + T_MORPHNORMALS), morphColours = ptr(d, t + T_MORPHCOLOR);
    long nf = g32(d, t + T_NUMFACES), nv = g32(d, t + T_NUMVERTICES), ntex = (ptr(d, t + T_TEXEND) - tex) / ENTRY_SIZE;
    long i, k, at;
    int count = 0, vcount = 0, leafFlags = -1;
    long firstFace = -1;
    unsigned char (*newFaces)[FACE_SIZE] = (unsigned char (*)[FACE_SIZE])calloc((size_t)nf, FACE_SIZE);
    unsigned char (*newTex)[ENTRY_SIZE] = (unsigned char (*)[ENTRY_SIZE])calloc((size_t)nf, ENTRY_SIZE);
    int *newMorphNormals = (int *)calloc((size_t)nf, sizeof(int));
    NewVertex *newVerts = (NewVertex *)calloc((size_t)nf * 3, sizeof(NewVertex));
    int box[6] = { 0x7FFF, 0x7FFF, 0x7FFF, -0x8000, -0x8000, -0x8000 };

    if ((newFaces == NULL) || (newTex == NULL) || (newMorphNormals == NULL) || (newVerts == NULL) || (faces == 0) || (verts == 0) || (tex == 0))
    {
        free(newFaces);
        free(newTex);
        free(newMorphNormals);
        free(newVerts);
        return 0;
    }

    for (i = 0; (i < nf) && !d->bad; i++)
    {
        long f = faces + i * FACE_SIZE;
        int v[3], p[3][3], m, area, normal = g16(d, f + 8);
        unsigned textoff = (unsigned)g16(d, f + 10) & 0xFFFF;
        long n = ptr(d, t + T_NORMALS) + (long)(normal < 0 ? -normal : normal) * 6;

        if ((d->body[f + 6] & 0xC0) || (textoff == 0xFFFF) || (textoff % ENTRY_SIZE) || ((long)(textoff / ENTRY_SIZE) >= ntex))
        {
            continue;
        }

        for (k = 0; k < 3; k++)
        {
            v[k] = g16(d, f + 2 * k) & 0xFFFF;

            if (v[k] >= nv)
            {
                break;
            }

            p[k][0] = g16(d, verts + v[k] * VERTEX_SIZE);
            p[k][1] = g16(d, verts + v[k] * VERTEX_SIZE + 2);
            p[k][2] = g16(d, verts + v[k] * VERTEX_SIZE + 4);
        }

        if ((k < 3) || (p[0][1] != planeY) || (p[1][1] != planeY) || (p[2][1] != planeY) ||
            ((normal < 0 ? -g16(d, n + 2) : g16(d, n + 2)) <= 0))
        {
            continue;
        }

        /* kept to huba11's doorway; what is left of it */
        for (k = 0; k < 3; k++)
        {
            p[k][0] = (p[k][0] < x0) ? x0 : ((p[k][0] > x1) ? x1 : p[k][0]);
            p[k][2] = (p[k][2] < z0) ? z0 : ((p[k][2] > z1) ? z1 : p[k][2]);
        }

        area = (p[1][0] - p[0][0]) * (p[2][2] - p[0][2]) - (p[2][0] - p[0][0]) * (p[1][2] - p[0][2]);

        if (area == 0)
        {
            continue;
        }

        /* v0 v2 v1: the other way round; its texture corners too */
        for (k = 0; k < 3; k++)
        {
            static const int order[3] = { 0, 2, 1 };
            int from = order[k];
            NewVertex *nvx = &newVerts[vcount];

            memcpy(nvx->vertex, d->body + verts + v[from] * VERTEX_SIZE, VERTEX_SIZE);
            nvx->vertex[0] = (unsigned char)p[from][0];
            nvx->vertex[1] = (unsigned char)(p[from][0] >> 8);
            nvx->vertex[4] = (unsigned char)p[from][2];
            nvx->vertex[5] = (unsigned char)(p[from][2] >> 8);
            nvx->morphColour = (morphColours != 0) ? g16(d, morphColours + v[from] * 2) : 0;

            for (m = 0; m < 3; m++)
            {
                box[m] = (p[from][m] < box[m]) ? p[from][m] : box[m];
                box[3 + m] = (p[from][m] > box[3 + m]) ? p[from][m] : box[3 + m];
            }

            newFaces[count][2 * k] = (unsigned char)(nv + vcount);
            newFaces[count][2 * k + 1] = (unsigned char)((nv + vcount) >> 8);
            vcount++;
        }

        newFaces[count][6] = d->body[f + 6];
        newFaces[count][7] = d->body[f + 7];
        newFaces[count][8] = (unsigned char)(-normal);
        newFaces[count][9] = (unsigned char)((-normal) >> 8);

        {
            const unsigned char *e = d->body + tex + textoff;

            memcpy(newTex[count], e, ENTRY_SIZE);
            newTex[count][4] = e[8];        /* corner 1 <- 2 */
            newTex[count][5] = e[9];
            newTex[count][8] = e[4];        /* corner 2 <- 1 */
            newTex[count][9] = e[5];
        }

        newMorphNormals[count] = (morphNormals != 0) ? -g16(d, morphNormals + i * 2) : 0;
        firstFace = (firstFace < 0) ? i : firstFace;
        count++;
    }

    /* the leaf's flags: those of the leaf the first face was in */
    {
        long trees = ptr(d, t + T_TREES), at0 = faces + firstFace * FACE_SIZE, leaf, tr;

        for (tr = 0; (firstFace >= 0) && (tr < g32(d, t + T_NUMTREES)); tr++)
        {
            for (leaf = ptr(d, trees + tr * TREE_SIZE + 4); (leaf != 0) && (leaf < ptr(d, trees + tr * TREE_SIZE + 8)); leaf += LEAF_SIZE)
            {
                long lf = ptr(d, leaf + 8);

                if ((lf != 0) && (at0 >= lf) && (at0 < lf + g16(d, leaf + 0xC) * FACE_SIZE))
                {
                    leafFlags = g16(d, leaf + 0xE);
                }
            }
        }
    }

    if ((count == 0) || (leafFlags < 0) || !(leafFlags & 2) || (nv + vcount > 0x7FFF))
    {
        free(newFaces);
        free(newTex);
        free(newMorphNormals);
        free(newVerts);
        return 0;
    }

    /* the vertices and their spectral colours */
    grow(d, verts, nv * VERTEX_SIZE, (nv + vcount) * VERTEX_SIZE);
    t = T(d);
    verts = ptr(d, t + T_VERTICES);
    for (k = 0; k < vcount; k++)
    {
        memcpy(d->body + verts + (nv + k) * VERTEX_SIZE, newVerts[k].vertex, VERTEX_SIZE);
    }
    p32(d, t + T_NUMVERTICES, nv + vcount);

    if (ptr(d, t + T_MORPHCOLOR) != 0)
    {
        morphColours = move_to_end(d, t + T_MORPHCOLOR, nv * 2, (nv + vcount) * 2);
        for (k = 0; k < vcount; k++)
        {
            p16(d, morphColours + (nv + k) * 2, newVerts[k].morphColour);
        }
    }

    /* the texture entries */
    tex = ptr(d, t + T_TEXSTART);
    grow(d, tex, ntex * ENTRY_SIZE, (ntex + count) * ENTRY_SIZE);
    t = T(d);
    tex = ptr(d, t + T_TEXSTART);
    for (k = 0; k < count; k++)
    {
        long off = (ntex + k) * ENTRY_SIZE;

        memcpy(d->body + tex + off, newTex[k], ENTRY_SIZE);
        newFaces[k][10] = (unsigned char)off;
        newFaces[k][11] = (unsigned char)(off >> 8);
    }

    if (g32(d, t + T_TEXEND) != tex + (ntex + count) * ENTRY_SIZE)
    {
        d->bad = 1;
    }

    /* the faces and their spectral normals */
    faces = ptr(d, t + T_FACES);
    grow(d, faces, nf * FACE_SIZE, (nf + count) * FACE_SIZE);
    t = T(d);
    faces = ptr(d, t + T_FACES);
    for (k = 0; k < count; k++)
    {
        memcpy(d->body + faces + (nf + k) * FACE_SIZE, newFaces[k], FACE_SIZE);
    }
    p32(d, t + T_NUMFACES, nf + count);

    if (ptr(d, t + T_MORPHNORMALS) != 0)
    {
        morphNormals = move_to_end(d, t + T_MORPHNORMALS, nf * 2, (nf + count) * 2);
        for (k = 0; k < count; k++)
        {
            p16(d, morphNormals + (nf + k) * 2, newMorphNormals[k]);
        }
    }

    /* the leaf: its box and sphere in both realms (the copies don't morph) */
    at = append(d, LEAF_SIZE);
    t = T(d);
    {
        int cx = (box[0] + box[3]) / 2, cy = (box[1] + box[4]) / 2, cz = (box[2] + box[5]) / 2;
        double dx = box[3] - cx + 1, dy = box[4] - cy + 1, dz = box[5] - cz + 1;
        int r = 0;

        while ((double)r * r < dx * dx + dy * dy + dz * dz)
        {
            r++;
        }

        for (k = 0; k < 2; k++)
        {
            long s = at + ((k == 0) ? 0 : 0x28);

            p16(d, s, cx);
            p16(d, s + 2, cy);
            p16(d, s + 4, cz);
            p16(d, s + 6, r);
        }

        for (k = 0; k < 6; k++)
        {
            p16(d, at + 0x10 + 2 * k, box[k]);
            p16(d, at + 0x1C + 2 * k, box[k]);
        }
    }
    p32(d, at + 8, ptr(d, t + T_FACES) + nf * FACE_SIZE);
    add_reloc(d, at + 8);
    p16(d, at + 0xC, count);
    p16(d, at + 0xE, leafFlags);

    /* the tree: the leaf is its root; ID 1 (aluka47 has 0 and -1) */
    {
        long trees = ptr(d, t + T_TREES), numTrees = g32(d, t + T_NUMTREES), tree;

        grow(d, trees, numTrees * TREE_SIZE, (numTrees + 1) * TREE_SIZE);
        t = T(d);
        trees = ptr(d, t + T_TREES);
        at += TREE_SIZE;        /* the leaf, at the end, moved with the rest */

        for (k = 0; k < numTrees; k++)
        {
            if (g16(d, trees + k * TREE_SIZE + 0x1A) >= 1)
            {
                d->bad = 1;
            }
        }

        tree = trees + numTrees * TREE_SIZE;
        p32(d, tree, at);
        p32(d, tree + 4, at);
        p32(d, tree + 8, at + LEAF_SIZE);
        add_reloc(d, tree);
        add_reloc(d, tree + 4);
        add_reloc(d, tree + 8);
        p16(d, tree + 0x12, g16(d, trees + 0x12));
        p16(d, tree + 0x1A, 1);
        p32(d, t + T_NUMTREES, numTrees + 1);
    }

    free(newFaces);
    free(newTex);
    free(newMorphNormals);
    free(newVerts);
    *facesOut = count;

    return !d->bad;
}

/* --- the shared texture block --- */

static void mark(unsigned char *map, int x, int y, int w, int h)
{
    int i, j;

    for (j = y; j < y + h; j++)
    {
        for (i = x; i < x + w; i++)
        {
            if ((i >= 0) && (i < BLOCK_W) && (j >= 0) && (j < BLOCK_H))
            {
                map[j * BLOCK_W + i] = 1;
            }
        }
    }
}

/* a texture entry's texels and colour table, in the block (x - 512) */
void read_tex(const unsigned char *e, Tex *x)
{
    int clut = e[2] | (e[3] << 8), tpage = e[6] | (e[7] << 8);
    int mode = (tpage >> 7) & 3, per = (mode == 0) ? 4 : ((mode == 1) ? 2 : 1);
    int px = (tpage & 15) * 64 - BLOCK_W, py = ((tpage >> 4) & 1) * 256;
    int umin = e[0], umax = e[0], vmin = e[1], vmax = e[1], k;

    for (k = 1; k < 3; k++)
    {
        umin = (e[4 * k] < umin) ? e[4 * k] : umin;
        umax = (e[4 * k] > umax) ? e[4 * k] : umax;
        vmin = (e[4 * k + 1] < vmin) ? e[4 * k + 1] : vmin;
        vmax = (e[4 * k + 1] > vmax) ? e[4 * k + 1] : vmax;
    }

    x->x0 = px + umin / per;
    x->x1 = px + umax / per;
    x->y0 = py + vmin;
    x->y1 = py + vmax;
    x->clutX = (clut & 63) * 16 - BLOCK_W;
    x->clutY = clut >> 6;
    x->clutW = (mode == 0) ? 16 : 256;
}

/* the places a unit's textures take in the block */
static void mark_unit(Drm *d, unsigned char *map)
{
    long t = T(d), s = ptr(d, t + T_TEXSTART), e = ptr(d, t + T_TEXEND), o;
    long anis[2], a, i;

    for (o = s; (s != 0) && (o + ENTRY_SIZE <= e) && (o + ENTRY_SIZE <= d->size); o += ENTRY_SIZE)
    {
        Tex x;

        read_tex(d->body + o, &x);
        mark(map, x.x0, x.y0, x.x1 - x.x0 + 1, x.y1 - x.y0 + 1);
        mark(map, x.clutX, x.clutY, x.clutW, 1);
    }

    /* animated textures: the place, the colour table and every frame's */
    anis[0] = ptr(d, t + 0x28);
    anis[1] = ptr(d, 0x80);

    for (a = 0; a < 2; a++)
    {
        for (i = 0; (anis[a] != 0) && (i < g32(d, anis[a])); i++)
        {
            long ani = ptr(d, anis[a] + 4 + 4 * i), f;
            int w, h, cw, ch;

            if (ani == 0)
            {
                continue;
            }

            w = g16(d, ani + 4);
            h = g16(d, ani + 6);
            cw = g16(d, ani + 12);
            ch = g16(d, ani + 14);
            mark(map, g16(d, ani) - BLOCK_W, g16(d, ani + 2), w, h);
            mark(map, g16(d, ani + 8) - BLOCK_W, g16(d, ani + 10), cw, ch);

            for (f = 0; f < g32(d, ani + 0x18); f++)
            {
                mark(map, g16(d, ani + 0x20 + 8 * f) - BLOCK_W, g16(d, ani + 0x22 + 8 * f), w, h);
                mark(map, g16(d, ani + 0x24 + 8 * f) - BLOCK_W, g16(d, ani + 0x26 + 8 * f), cw, ch);
            }
        }
    }
}

/* places of `forge`'s image that differ from `block` where `taken` */
static int clashes(const unsigned char *taken, const unsigned short *block, const unsigned short *forge, int x0, int y0, int x1, int y1)
{
    int i, j;

    for (j = y0; j <= y1; j++)
    {
        for (i = x0; i <= x1; i++)
        {
            if ((i < 0) || (i >= BLOCK_W) || (j < 0) || (j >= BLOCK_H))
            {
                return 1;
            }

            if (taken[j * BLOCK_W + i] && (block[j * BLOCK_W + i] != forge[j * BLOCK_W + i]))
            {
                return 1;
            }
        }
    }

    return 0;
}

static int is_free(const unsigned char *taken, int x, int y, int w, int h)
{
    int i, j;

    for (j = y; j < y + h; j++)
    {
        for (i = x; i < x + w; i++)
        {
            if (taken[j * BLOCK_W + i])
            {
                return 0;
            }
        }
    }

    return 1;
}

void copy_rect(unsigned short *to, int tx, int ty, const unsigned short *from, int fx, int fy, int w, int h)
{
    int j;

    for (j = 0; j < h; j++)
    {
        memcpy(to + (ty + j) * BLOCK_W + tx, from + (fy + j) * BLOCK_W + fx, (size_t)w * 2);
    }
}

static int find_root(int *parent, int i)
{
    while (parent[i] != i)
    {
        i = parent[i] = parent[parent[i]];
    }

    return i;
}

/* the forge's textures into `block` (huba11's, holding huba10's too):
 * where they are free or the same, as they are; else moved, with their
 * entries */
static int share_block(Drm *forge, const unsigned short *forgeImage, unsigned short *block, unsigned char *taken, int *movedOut, int *tablesOut)
{
    long t = T(forge), s = ptr(forge, t + T_TEXSTART), e = ptr(forge, t + T_TEXEND);
    int n = (int)((e - s) / ENTRY_SIZE), i, j, moved = 0, tables = 0, ok = 1;
    Tex *tex = (Tex *)calloc((size_t)(n > 0 ? n : 1), sizeof(Tex));
    int *parent = (int *)calloc((size_t)(n > 0 ? n : 1), sizeof(int));
    int *box = (int *)calloc((size_t)(n > 0 ? n : 1) * 4, sizeof(int));
    unsigned char *clash = (unsigned char *)calloc((size_t)(n > 0 ? n : 1), 1);
    unsigned char *placed = (unsigned char *)malloc(BLOCK_W * BLOCK_H);

    if ((tex == NULL) || (parent == NULL) || (box == NULL) || (clash == NULL) || (placed == NULL) || (s == 0))
    {
        ok = 0;
        goto done;
    }

    memcpy(placed, taken, BLOCK_W * BLOCK_H);

    for (i = 0; i < n; i++)
    {
        tex[i].off = s + (long)i * ENTRY_SIZE;
        read_tex(forge->body + tex[i].off, &tex[i]);
        parent[i] = i;

        if ((tex[i].x0 < 0) || (tex[i].clutX < 0) ||
            ((((forge->body[tex[i].off + 6] | (forge->body[tex[i].off + 7] << 8)) >> 7) & 3) != 0))
        {
            ok = 0;         /* 4-bit textures in the block only, as aluka47's */
            goto done;
        }
    }

    /* regions: entries whose texels overlap on one page */
    for (i = 0; i < n; i++)
    {
        for (j = i + 1; j < n; j++)
        {
            if ((tex[i].x0 / 64 == tex[j].x0 / 64) && (tex[i].x0 <= tex[j].x1) && (tex[j].x0 <= tex[i].x1) &&
                (tex[i].y0 <= tex[j].y1) && (tex[j].y0 <= tex[i].y1))
            {
                parent[find_root(parent, i)] = find_root(parent, j);
            }
        }
    }

    for (i = 0; i < n; i++)
    {
        box[i * 4] = box[i * 4 + 1] = 0x7FFF;
        box[i * 4 + 2] = box[i * 4 + 3] = -1;
    }

    for (i = 0; i < n; i++)
    {
        int r = tex[i].region = find_root(parent, i);

        box[r * 4] = (tex[i].x0 < box[r * 4]) ? tex[i].x0 : box[r * 4];
        box[r * 4 + 1] = (tex[i].y0 < box[r * 4 + 1]) ? tex[i].y0 : box[r * 4 + 1];
        box[r * 4 + 2] = (tex[i].x1 > box[r * 4 + 2]) ? tex[i].x1 : box[r * 4 + 2];
        box[r * 4 + 3] = (tex[i].y1 > box[r * 4 + 3]) ? tex[i].y1 : box[r * 4 + 3];
    }

    for (i = 0; i < n; i++)
    {
        int r = tex[i].region;

        if ((r == i) && clashes(taken, block, forgeImage, box[r * 4], box[r * 4 + 1], box[r * 4 + 2], box[r * 4 + 3]))
        {
            clash[r] = 1;
        }
    }

    /* the ones that stay: copied, and taken */
    for (i = 0; i < n; i++)
    {
        int r = tex[i].region;

        if ((r == i) && !clash[r])
        {
            int w = box[r * 4 + 2] - box[r * 4] + 1, h = box[r * 4 + 3] - box[r * 4 + 1] + 1;

            copy_rect(block, box[r * 4], box[r * 4 + 1], forgeImage, box[r * 4], box[r * 4 + 1], w, h);
            mark(placed, box[r * 4], box[r * 4 + 1], w, h);
        }
    }

    for (i = 0; i < n; i++)
    {
        int seen = 0;

        for (j = 0; j < i; j++)
        {
            seen |= (tex[j].clutX == tex[i].clutX) && (tex[j].clutY == tex[i].clutY);
        }

        if (!seen && !clashes(taken, block, forgeImage, tex[i].clutX, tex[i].clutY, tex[i].clutX + 15, tex[i].clutY))
        {
            copy_rect(block, tex[i].clutX, tex[i].clutY, forgeImage, tex[i].clutX, tex[i].clutY, 16, 1);
            mark(placed, tex[i].clutX, tex[i].clutY, 16, 1);
        }
    }

    /* the others: to a free place inside one texture page, their entries
     * following (u by 4 texels a halfword) */
    for (i = 0; i < n; i++)
    {
        int r = tex[i].region, w, h, x = 0, y, found = 0;

        if ((r != i) || !clash[r])
        {
            continue;
        }

        w = box[r * 4 + 2] - box[r * 4] + 1;
        h = box[r * 4 + 3] - box[r * 4 + 1] + 1;

        for (y = 0; (y + h <= BLOCK_H) && !found; y++)
        {
            for (x = 0; (x + w <= BLOCK_W) && !found; x++)
            {
                if ((x / 64 == (x + w - 1) / 64) && is_free(placed, x, y, w, h))
                {
                    found = 1;
                    break;
                }
            }

            if (found)
            {
                break;
            }
        }

        if (!found)
        {
            ok = 0;
            goto done;
        }

        copy_rect(block, x, y, forgeImage, box[r * 4], box[r * 4 + 1], w, h);
        mark(placed, x, y, w, h);
        moved++;

        for (j = 0; j < n; j++)
        {
            unsigned char *b = forge->body + tex[j].off;
            int du = ((x % 64) - (box[r * 4] % 64)) * 4, dv = y - box[r * 4 + 1], k, tpage;

            if (tex[j].region != r)
            {
                continue;
            }

            for (k = 0; k < 3; k++)
            {
                b[4 * k] = (unsigned char)(b[4 * k] + du);
                b[4 * k + 1] = (unsigned char)(b[4 * k + 1] + dv);
            }

            tpage = (b[6] | (b[7] << 8)) & ~0x1F;
            tpage |= (x + BLOCK_W) / 64;
            b[6] = (unsigned char)tpage;
            b[7] = (unsigned char)(tpage >> 8);
        }
    }

    /* the colour tables that clash: to a free place, x a multiple of 16 */
    for (i = 0; i < n; i++)
    {
        int seen = 0, x = 0, y = 0, found = 0, cx = tex[i].clutX, cy = tex[i].clutY, clut;

        for (j = 0; j < i; j++)
        {
            seen |= (tex[j].clutX == cx) && (tex[j].clutY == cy);
        }

        if (seen || !clashes(taken, block, forgeImage, cx, cy, cx + 15, cy))
        {
            continue;
        }

        for (y = 0; (y < BLOCK_H) && !found; y++)
        {
            for (x = 0; x + 16 <= BLOCK_W; x += 16)
            {
                if (is_free(placed, x, y, 16, 1))
                {
                    found = 1;
                    break;
                }
            }

            if (found)
            {
                break;
            }
        }

        if (!found)
        {
            ok = 0;
            goto done;
        }

        copy_rect(block, x, y, forgeImage, cx, cy, 16, 1);
        mark(placed, x, y, 16, 1);
        tables++;
        clut = ((x + BLOCK_W) / 16) | (y << 6);

        for (j = 0; j < n; j++)
        {
            if ((tex[j].clutX == cx) && (tex[j].clutY == cy))
            {
                forge->body[tex[j].off + 2] = (unsigned char)clut;
                forge->body[tex[j].off + 3] = (unsigned char)(clut >> 8);
            }
        }
    }

done:
    free(tex);
    free(parent);
    free(box);
    free(clash);
    free(placed);
    *movedOut = moved;
    *tablesOut = tables;
    return ok;
}

/* --- all of it --- */

static unsigned char *read_unit(UncutReadFile read, void *ctx, const char *unit, const char *ext, long *size)
{
    char path[64];

    area_path(unit, ext, path, sizeof(path));
    *size = 0;
    return read(ctx, path, size);
}

static void add_unit(UncutAddFile add, void *ctx, const char *unit, const char *ext, const unsigned char *data, long size)
{
    char path[64];

    area_path(unit, ext, path, sizeof(path));
    add(ctx, path, data, size);
}

int uncut_fire_forge(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t reportSize)
{
    unsigned char *fd = NULL, *fc = NULL, *hd = NULL, *hc = NULL, *nd = NULL, *snf = NULL, *smf = NULL;
    unsigned char *outForge = NULL, *outHost = NULL, *outCrm = NULL;
    long fds, fcs, hds, hcs, nds, snfs, smfs, outForgeSize = 0, outHostSize = 0;
    Drm forge, host, next;
    long portal, hostPortal, hostID, forgeID, newID;
    int hostSignal, forgeSignal, planeY, wallFaces = 0, moved = 0, tables = 0, ok = 0, k;
    Doorway door;
    unsigned char *taken = NULL;
    unsigned short *block = NULL, *forgeImage = NULL;
    char name[16];

    memset(&forge, 0, sizeof(forge));
    memset(&host, 0, sizeof(host));
    memset(&next, 0, sizeof(next));

    fd = read_unit(read, ctx, FORGE, "drm", &fds);
    fc = read_unit(read, ctx, FORGE, "crm", &fcs);
    hd = read_unit(read, ctx, HOST, "drm", &hds);
    hc = read_unit(read, ctx, HOST, "crm", &hcs);
    nd = read_unit(read, ctx, HOST_NEXT, "drm", &nds);
    snf = read_unit(read, ctx, FORGE, "snf", &snfs);
    smf = read_unit(read, ctx, FORGE, "smf", &smfs);

    if ((fd == NULL) || (fc == NULL) || (hd == NULL) || (hc == NULL) || (nd == NULL) || (fcs != CRM_SIZE) || (hcs != CRM_SIZE) ||
        !drm_load(&forge, fd, fds) || !drm_load(&host, hd, hds) || !drm_load(&next, nd, nds))
    {
        snprintf(report, reportSize, "%s, %s or %s isn't on the disc as expected", FORGE, HOST, HOST_NEXT);
        goto done;
    }

    /* huba11's doorway to huba18 and its floor there (the lowest point of
     * the faces touching it from inside) */
    hostPortal = find_portal(&host, OLD_UNIT);
    portal = find_portal(&forge, FORGE_HOST);

    if ((hostPortal < 0) || (portal < 0) || (g16(&host, hostPortal + 0x1A) + 1 != g16(&host, hostPortal + 0x22)))
    {
        snprintf(report, reportSize, "%s has no doorway to %s, or %s none to %s", HOST, OLD_UNIT, FORGE, FORGE_HOST);
        goto done;
    }

    hostSignal = (int)g32(&host, hostPortal + 0x10);
    forgeSignal = (int)g32(&forge, portal + 0x10);
    hostID = g32(&host, 0xF8);
    forgeID = g32(&forge, 0xF8);
    newID = hash_unit(NEW_UNIT);
    door.x0 = g16(&host, hostPortal + 0x18);
    door.x1 = g16(&host, hostPortal + 0x20);
    door.z0 = g16(&host, hostPortal + 0x1C);
    door.z1 = g16(&host, hostPortal + 0x24);
    door.y = g16(&host, hostPortal + 0x22);
    door.floorZ = 0x7FFF;
    door.ox0 = 0x7FFF;
    door.ox1 = -0x8000;
    door.oz1 = -0x8000;

    {
        long t = T(&host), v = ptr(&host, t + T_VERTICES), f = ptr(&host, t + T_FACES), i;

        for (i = 0; (v != 0) && (f != 0) && (i < g32(&host, t + T_NUMFACES)); i++)
        {
            int z[3], inside = 0, j;

            if (host.body[f + i * FACE_SIZE + 6] & 0x40)
            {
                continue;
            }

            for (j = 0; j < 3; j++)
            {
                long vx = v + (long)(g16(&host, f + i * FACE_SIZE + 2 * j) & 0xFFFF) * VERTEX_SIZE;
                int x = g16(&host, vx), y = g16(&host, vx + 2);

                z[j] = g16(&host, vx + 4);
                inside += (x >= door.x0) && (x <= door.x1) && (y >= door.y - 640) && (y <= door.y);

                /* the walls' corners in the doorway's plane */
                if ((y == door.y) && (x >= door.x0) && (x <= door.x1) && (z[j] >= door.z0) && (z[j] <= door.z1))
                {
                    door.ox0 = (x < door.ox0) ? x : door.ox0;
                    door.ox1 = (x > door.ox1) ? x : door.ox1;
                    door.oz1 = (z[j] > door.oz1) ? z[j] : door.oz1;
                }
            }

            /* a floor: level */
            if ((inside == 3) && (abs(z[0] - z[1]) <= 1) && (abs(z[0] - z[2]) <= 1) && (z[0] >= door.z0) && (z[0] < door.floorZ))
            {
                door.floorZ = z[0];
            }
        }
    }

    if ((door.floorZ == 0x7FFF) || (door.ox0 >= door.ox1) || (door.oz1 <= door.floorZ))
    {
        snprintf(report, reportSize, "%s has no floor at its doorway to %s", HOST, OLD_UNIT);
        goto done;
    }

    /* huba12 */
    rename_unit(&forge, FORGE, NEW_UNIT, forgeID, newID);

    if (forge.bad || !turn_level(&forge, report, reportSize))
    {
        if (forge.bad)
        {
            snprintf(report, reportSize, "%s on the disc isn't laid out as expected", FORGE);
        }

        goto done;
    }

    /* the forge's floor at its doorway: the lowest level face in the
     * doorway's plane band, as huba11's */
    {
        long t = T(&forge), v = ptr(&forge, t + T_VERTICES), f = ptr(&forge, t + T_FACES), i;
        int fx0 = g16(&forge, portal + 0x18), fx1 = g16(&forge, portal + 0x20), fy = g16(&forge, portal + 0x1A);

        planeY = 0x7FFF;

        for (i = 0; (v != 0) && (f != 0) && (i < g32(&forge, t + T_NUMFACES)); i++)
        {
            int z[3], inside, j, cx = 0, cy = 0;

            if (forge.body[f + i * FACE_SIZE + 6] & 0x40)
            {
                continue;
            }

            for (j = 0; j < 3; j++)
            {
                long vx = v + (long)(g16(&forge, f + i * FACE_SIZE + 2 * j) & 0xFFFF) * VERTEX_SIZE;

                cx += g16(&forge, vx);
                cy += g16(&forge, vx + 2);
                z[j] = g16(&forge, vx + 4);
            }

            /* its floor's triangles are wider than the doorway: their middles */
            cx /= 3;
            cy /= 3;
            inside = (cx >= fx0) && (cx <= fx1) && (cy >= fy) && (cy <= fy + 1500);

            if (inside && (abs(z[0] - z[1]) <= 1) && (abs(z[0] - z[2]) <= 1) && (z[0] < planeY))
            {
                planeY = z[0];
            }
        }

        if (planeY == 0x7FFF)
        {
            snprintf(report, reportSize, "%s has no floor at its doorway", FORGE);
            goto done;
        }

        /* set_portal takes the floor in, gives the plane back */
        if (!set_portal(&forge, portal, &door, hostSignal, hostID, &planeY))
        {
            snprintf(report, reportSize, "%s's doorway isn't upright", FORGE);
            goto done;
        }

        snprintf(name, sizeof(name), "%s,%d", HOST, hostSignal);

        if (retarget_signals(&forge, FORGE_HOST, name, hostID) != 1)
        {
            snprintf(report, reportSize, "%s's doorway has no stream signal to %s", FORGE, FORGE_HOST);
            goto done;
        }

        /* huba11's opening where the game puts it, lining the portals'
         * boxes up: forge = huba11 - (huba11's minimum - the forge's) */
        {
            int dx = door.x0 - g16(&forge, portal + 0x18), dz = door.z0 - g16(&forge, portal + 0x1C);

            if (!add_wall(&forge, planeY, door.ox0 - dx, door.ox1 - dx, door.floorZ - dz, door.oz1 - dz, &wallFaces))
            {
                snprintf(report, reportSize, "%s's wall around its doorway couldn't be copied", FORGE);
                goto done;
            }
        }
    }

    /* huba11 leads to huba12 */
    snprintf(name, sizeof(name), "%s,%d", NEW_UNIT, forgeSignal);
    set_name16(&host, hostPortal, name);
    p32(&host, hostPortal + 0x14, newID);

    if (retarget_signals(&host, OLD_UNIT, name, newID) != 1)
    {
        snprintf(report, reportSize, "%s's doorway has no stream signal to %s", HOST, OLD_UNIT);
        goto done;
    }

    /* the shared block */
    taken = (unsigned char *)calloc(BLOCK_W * BLOCK_H, 1);
    block = (unsigned short *)malloc(BLOCK_W * BLOCK_H * 2);
    forgeImage = (unsigned short *)malloc(BLOCK_W * BLOCK_H * 2);

    if ((taken == NULL) || (block == NULL) || (forgeImage == NULL))
    {
        snprintf(report, reportSize, "no memory");
        goto done;
    }

    for (k = 0; k < BLOCK_W * BLOCK_H; k++)
    {
        block[k] = (unsigned short)(hc[CRM_HEADER + 2 * k] | (hc[CRM_HEADER + 2 * k + 1] << 8));
        forgeImage[k] = (unsigned short)(fc[CRM_HEADER + 2 * k] | (fc[CRM_HEADER + 2 * k + 1] << 8));
    }

    mark_unit(&host, taken);
    mark_unit(&next, taken);

    if ((g16(&forge, 0x9C) != g16(&host, 0x9C)) || (g16(&forge, 0x9E) != g16(&host, 0x9E)) ||
        !share_block(&forge, forgeImage, block, taken, &moved, &tables))
    {
        snprintf(report, reportSize, "%s's textures don't fit beside %s's", FORGE, HOST);
        goto done;
    }

    if (forge.bad || host.bad)
    {
        snprintf(report, reportSize, "%s or %s isn't laid out as expected", FORGE, HOST);
        goto done;
    }

    outForge = drm_save(&forge, &outForgeSize);
    outHost = drm_save(&host, &outHostSize);
    outCrm = (unsigned char *)malloc(CRM_SIZE);

    if ((outForge == NULL) || (outHost == NULL) || (outCrm == NULL))
    {
        snprintf(report, reportSize, "no memory");
        goto done;
    }

    for (k = 0; k < BLOCK_W * BLOCK_H; k++)
    {
        outCrm[CRM_HEADER + 2 * k] = (unsigned char)block[k];
        outCrm[CRM_HEADER + 2 * k + 1] = (unsigned char)(block[k] >> 8);
    }

    add_unit(add, ctx, NEW_UNIT, "drm", outForge, outForgeSize);
    memcpy(outCrm, fc, CRM_HEADER);
    add_unit(add, ctx, NEW_UNIT, "crm", outCrm, CRM_SIZE);
    add_unit(add, ctx, HOST, "drm", outHost, outHostSize);
    memcpy(outCrm, hc, CRM_HEADER);
    add_unit(add, ctx, HOST, "crm", outCrm, CRM_SIZE);

    if (snf != NULL)
    {
        add_unit(add, ctx, NEW_UNIT, "snf", snf, snfs);
    }

    if (smf != NULL)
    {
        add_unit(add, ctx, NEW_UNIT, "smf", smf, smfs);
    }

    snprintf(report, reportSize, "%s (%s turned, %d wall faces at its doorway, %d texture regions and %d colour tables moved)",
        NEW_UNIT, FORGE, wallFaces, moved, tables);
    ok = 1;

done:
    drm_free(&forge);
    drm_free(&host);
    drm_free(&next);
    free(fd);
    free(fc);
    free(hd);
    free(hc);
    free(nd);
    free(snf);
    free(smf);
    free(outForge);
    free(outHost);
    free(outCrm);
    free(taken);
    free(block);
    free(forgeImage);
    return ok;
}

/* --- the Sunlight Forge as forge6, in bonus1's place ---
 *
 * With -uncut, the Remaster's Sunlight Forge (forge6, as Load Lost Levels
 * converts it into lost\) takes the place of bonus1, behind conecte1's far
 * doorway: the April 14, 1999 prototype has the forge there (its conecte1,
 * shorter, ends at the forge's doorway; the release lengthened the corridor
 * and put bonus1 behind it), the same way round, its doorway on the
 * corridor's middle line.
 *
 *  forge6.drm   forge6's, with its own name and unit ID as the April 14
 *               prototype's (bonus1 is no longer reached), its intros with
 *               UniqueIDs no unit uses (scripts find instances by them in
 *               every loaded unit, and saved games keep their states by
 *               them: forge6's 1312-1317 are out1's and add7's). The
 *               Remaster took its doorway's portal and signal away: they
 *               come back as the disc's bonus1 has them (to conecte1).
 *               conecte1's doorway is narrower than the forge's tunnel and
 *               higher than its roof: the tunnel's last stretch narrows and
 *               rises to end on conecte1's doorway exactly (its mouth's
 *               vertices moved; the faces' normals and the BSP bounds over
 *               them follow, as editor/leveldump/edit.py rebuilds them).
 *  conecte1.drm its doorway to bonus1 (portal and stream signal) leads to
 *               forge6 instead.
 *  forge6.crm   a unit next to the main one is drawn with the main one's
 *  conecte1.crm textures, so the two share one block: conecte1's (holding
 *               conectc1's too) with the forge's textures laid out beside
 *               them, at fewer colours where they don't fit. Load Lost
 *               Levels does that (lost_levels.c, prepare_sunlight): the
 *               forge6 read here is that one, its .crm the block.
 */

#define SUN_FORGE       "forge6"
#define SUN_AS          "bonus1"      /* the unit it stands in for */
#define SUN_HOST        "conecte1"
#define SUN_FIRST_ID    6454        /* lost_levels.c, NEW_UNIQUE_ID: 6450-6453 are taken; its recharger and portal are 6460, 6461 (SUNLIGHT_IDS) */
#define MORPH_SIZE      14

/* the tunnel's mouth, forge6's (y, z) in the doorway's plane, to its place on
 * conecte1's doorway (moved to the forge): the bottom corners, the walls' tops
 * on its sides, the top corners; the floor's middle stays */
static const int sun_mouth[8][4] = {
    { 191, 0, 257, 0 }, { 1471, 0, 1405, 0 }, { 831, 0, 831, 0 },
    { 191, 639, 292, 640 }, { 1471, 639, 1370, 640 },
    { 364, 1177, 328, 1280 }, { 1298, 1177, 1334, 1280 }, { 831, 1188, 831, 1280 },
};
#define SUN_MIDDLE      831         /* the tunnel floor's middle (y) */

typedef struct
{
    double x, y, z;
} Vec;

static double dist3(const Vec *a, const Vec *b)
{
    double dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;

    return sqrt(dx * dx + dy * dy + dz * dz);
}

/* a sphere around points (Ritter's, then tight around its rounded centre),
 * as edit.py's bounding_sphere: x, y, z, radius at `at` */
static void put_sphere(Drm *d, long at, const Vec *p, int n)
{
    Vec c, ci;
    double r, worst = 0;
    int a = 0, b = 0, i;

    for (i = 0; i < n; i++)
    {
        a = (dist3(&p[0], &p[i]) > dist3(&p[0], &p[a])) ? i : a;
    }

    for (i = 0; i < n; i++)
    {
        b = (dist3(&p[a], &p[i]) > dist3(&p[a], &p[b])) ? i : b;
    }

    c.x = (p[a].x + p[b].x) / 2;
    c.y = (p[a].y + p[b].y) / 2;
    c.z = (p[a].z + p[b].z) / 2;
    r = dist3(&p[a], &p[b]) / 2;

    for (i = 0; i < n; i++)
    {
        double dd = dist3(&c, &p[i]);

        if (dd > r)
        {
            double nr = (r + dd) / 2;

            c.x += (p[i].x - c.x) * (nr - r) / dd;
            c.y += (p[i].y - c.y) * (nr - r) / dd;
            c.z += (p[i].z - c.z) * (nr - r) / dd;
            r = nr;
        }
    }

    ci.x = rint(c.x);
    ci.y = rint(c.y);
    ci.z = rint(c.z);

    for (i = 0; i < n; i++)
    {
        worst = (dist3(&ci, &p[i]) > worst) ? dist3(&ci, &p[i]) : worst;
    }

    p16(d, at, (int)ci.x);
    p16(d, at + 2, (int)ci.y);
    p16(d, at + 4, (int)ci.z);
    p16(d, at + 6, (int)((ceil(worst) > 0xFFFF) ? 0xFFFF : ceil(worst)));
}

static void put_box(Drm *d, long at, const Vec *p, int n)
{
    int lo[3] = { 0x7FFF, 0x7FFF, 0x7FFF }, hi[3] = { -0x8000, -0x8000, -0x8000 }, i, k;

    for (i = 0; i < n; i++)
    {
        int v[3] = { (int)p[i].x, (int)p[i].y, (int)p[i].z };

        for (k = 0; k < 3; k++)
        {
            lo[k] = (v[k] < lo[k]) ? v[k] : lo[k];
            hi[k] = (v[k] > hi[k]) ? v[k] : hi[k];
        }
    }

    for (k = 0; k < 3; k++)
    {
        p16(d, at + 2 * k, lo[k]);
        p16(d, at + 6 + 2 * k, hi[k]);
    }
}

/* the normal list, with lookup and appending (edit.py's NormalPool): kept
 * with x >= 0 (read as x & 0x1FFF), the dominant axis in x's top 3 bits; the
 * other half is reached by a negative index. Index 0 is never handed out */
typedef struct
{
    int (*n)[4];            /* x, y, z, axis */
    int count, first, room;
} NormalPool;

/* the index of unit normal `unit`, facing as `old` (a face's index) did;
 * 0 when the pool is full */
static int pool_index(NormalPool *pool, const Vec *unit, int old)
{
    double v[3];
    int comp[3], axis = 0, sign = 1, k, i;

    v[0] = unit->x;
    v[1] = unit->y;
    v[2] = unit->z;

    if ((old != 0) && (abs(old) < pool->count))
    {
        int s = (old < 0) ? -1 : 1;
        const int *o = pool->n[abs(old)];

        if (v[0] * o[0] * s + v[1] * o[1] * s + v[2] * o[2] * s < 0)
        {
            v[0] = -v[0];
            v[1] = -v[1];
            v[2] = -v[2];
        }
    }

    for (k = 0; k < 3; k++)
    {
        comp[k] = (int)rint(v[k] * 4096);
        axis = (fabs(v[k]) > fabs(v[axis])) ? k : axis;
    }

    if (comp[0] < 0)
    {
        comp[0] = -comp[0];
        comp[1] = -comp[1];
        comp[2] = -comp[2];
        sign = -1;
    }

    for (i = 1; i < pool->count; i++)
    {
        if ((pool->n[i][0] == comp[0]) && (pool->n[i][1] == comp[1]) && (pool->n[i][2] == comp[2]) && (pool->n[i][3] == axis))
        {
            return sign * i;
        }
    }

    if (comp[0] == 0)
    {
        for (i = 1; i < pool->count; i++)
        {
            if ((pool->n[i][0] == 0) && (pool->n[i][1] == -comp[1]) && (pool->n[i][2] == -comp[2]) && (pool->n[i][3] == axis))
            {
                return -sign * i;
            }
        }
    }

    if (pool->count >= pool->room)
    {
        return 0;
    }

    pool->n[pool->count][0] = comp[0];
    pool->n[pool->count][1] = comp[1];
    pool->n[pool->count][2] = comp[2];
    pool->n[pool->count][3] = axis;

    return sign * pool->count++;
}

static int face_normal(const Vec *pos, const int v[3], Vec *out)
{
    Vec u, w;
    double len;

    u.x = pos[v[1]].x - pos[v[0]].x;
    u.y = pos[v[1]].y - pos[v[0]].y;
    u.z = pos[v[1]].z - pos[v[0]].z;
    w.x = pos[v[2]].x - pos[v[0]].x;
    w.y = pos[v[2]].y - pos[v[0]].y;
    w.z = pos[v[2]].z - pos[v[0]].z;
    out->x = u.y * w.z - u.z * w.y;
    out->y = u.z * w.x - u.x * w.z;
    out->z = u.x * w.y - u.y * w.x;
    len = sqrt(out->x * out->x + out->y * out->y + out->z * out->z);

    if (len == 0)
    {
        return 0;
    }

    out->x /= len;
    out->y /= len;
    out->z /= len;
    return 1;
}

/* the faces under a BSP tree's node or leaf `off`, appended to `list` */
static void tree_faces(Drm *d, long tree, long off, long faces, int *list, int *count, int room)
{
    long leaves = ptr(d, tree + 4), end = ptr(d, tree + 8);

    if ((off == 0) || d->bad)
    {
        return;
    }

    if ((off >= leaves) && (off < end))
    {
        long lf = ptr(d, off + 8), k, n = g16(d, off + 0xC);

        for (k = 0; (lf != 0) && (k < n) && (*count < room); k++)
        {
            list[(*count)++] = (int)((lf - faces) / FACE_SIZE + k);
        }

        return;
    }

    tree_faces(d, tree, ptr(d, off + 0x14), faces, list, count, room);
    tree_faces(d, tree, ptr(d, off + 0x18), faces, list, count, room);
}

/* the vertices of faces `list` (each once), in `realm` */
static int face_points(Drm *d, long faces, const int *list, int n, const Vec *realm, unsigned char *seen, long nv, Vec *out)
{
    int i, k, count = 0;

    memset(seen, 0, (size_t)nv);

    for (i = 0; i < n; i++)
    {
        for (k = 0; k < 3; k++)
        {
            int v = g16(d, faces + (long)list[i] * FACE_SIZE + 2 * k) & 0xFFFF;

            if ((v < nv) && !seen[v])
            {
                seen[v] = 1;
                out[count++] = realm[v];
            }
        }
    }

    return count;
}

/* how far points reach in front of a node's plane (the most; 0 if none
 * does) when `ahead`, else behind it (the least) */
static double plane_reach(Drm *d, long node, const Vec *p, int n, int ahead)
{
    double a = g16(d, node + 8), b = g16(d, node + 0xA), c = g16(d, node + 0xC), dd = g32(d, node + 0x10), best = 0;
    int k;

    for (k = 0; k < n; k++)
    {
        double dist = (a * p[k].x + b * p[k].y + c * p[k].z) / 4096.0 - dd;

        best = ahead ? ((dist > best) ? dist : best) : ((dist < best) ? dist : best);
    }

    return best;
}

/* the tunnel's mouth onto conecte1's doorway: the vertices in the plane x =
 * planeX (but the doorway's signal faces') moved as sun_mouth says, then the
 * faces' normals and the BSP leaves' and nodes' bounds that depend on them
 * (as edit.py's LevelEditor.build) */
static int sun_taper(Drm *d, int planeX, const unsigned char *signalVertex, int *movedOut, char *error, size_t errorSize)
{
    long t = T(d), nv = g32(d, t + T_NUMVERTICES), nf = g32(d, t + T_NUMFACES), nn = g32(d, t + T_NUMNORMALS);
    long verts = ptr(d, t + T_VERTICES), faces = ptr(d, t + T_FACES), normals = ptr(d, t + T_NORMALS), o;
    Vec *mat = (Vec *)calloc((size_t)nv, sizeof(Vec)), *spec = (Vec *)calloc((size_t)nv, sizeof(Vec));
    Vec *pts = (Vec *)calloc((size_t)nv, sizeof(Vec));
    unsigned char *moved = (unsigned char *)calloc((size_t)nv, 1), *changed = (unsigned char *)calloc((size_t)nf, 1);
    unsigned char *morphs = (unsigned char *)calloc((size_t)nv, 1), *seen = (unsigned char *)calloc((size_t)nv, 1);
    int *newNormal = (int *)calloc((size_t)nf, sizeof(int)), *newMorphNormal = (int *)calloc((size_t)nf, sizeof(int));
    int *list = (int *)calloc((size_t)nf, sizeof(int)), *front = (int *)calloc((size_t)nf, sizeof(int));
    int *back = (int *)calloc((size_t)nf, sizeof(int));
    int found[8] = { 0 };
    NormalPool pool;
    long i, k, tr, numTrees, morphNormals;
    int ok = 0, movedCount = 0;

    pool.n = (int (*)[4])calloc((size_t)(nn + 2 * nf + 1), sizeof(*pool.n));
    pool.count = (int)nn;
    pool.first = (int)nn;
    pool.room = (int)(nn + 2 * nf + 1);

    if ((mat == NULL) || (spec == NULL) || (pts == NULL) || (moved == NULL) || (changed == NULL) || (morphs == NULL) ||
        (seen == NULL) || (newNormal == NULL) || (newMorphNormal == NULL) || (list == NULL) || (front == NULL) ||
        (back == NULL) || (pool.n == NULL) || (verts == 0) || (faces == 0) || (normals == 0))
    {
        snprintf(error, errorSize, "%s isn't laid out as expected", SUN_FORGE);
        goto done;
    }

    for (i = 0; i < nv; i++)
    {
        mat[i].x = g16(d, verts + i * VERTEX_SIZE);
        mat[i].y = g16(d, verts + i * VERTEX_SIZE + 2);
        mat[i].z = g16(d, verts + i * VERTEX_SIZE + 4);
        spec[i] = mat[i];
    }

    /* spectral = material + the morph delta (delta x y z, vertex, material
     * x y z; a negative vertex ends the list) */
    for (o = ptr(d, t + T_MORPHDIFF); (o != 0) && (o + MORPH_SIZE <= d->size) && (g16(d, o + 6) >= 0); o += MORPH_SIZE)
    {
        int v = g16(d, o + 6);

        if (v < nv)
        {
            spec[v].x = g16(d, o + 8) + g16(d, o);
            spec[v].y = g16(d, o + 10) + g16(d, o + 2);
            spec[v].z = g16(d, o + 12) + g16(d, o + 4);
            morphs[v] = 1;
        }
    }

    for (i = 1; i < nn; i++)
    {
        int sx = g16(d, normals + i * 6);

        pool.n[i][0] = sx & 0x1FFF;
        pool.n[i][1] = g16(d, normals + i * 6 + 2);
        pool.n[i][2] = g16(d, normals + i * 6 + 4);
        pool.n[i][3] = (sx >> 13) & 7;
    }

    /* the mouth (its vertices don't change shape in the spectral realm) */
    for (i = 0; i < nv; i++)
    {
        if (((int)mat[i].x != planeX) || signalVertex[i])
        {
            continue;
        }

        for (k = 0; k < 8; k++)
        {
            if (((int)mat[i].y == sun_mouth[k][0]) && ((int)mat[i].z == sun_mouth[k][1]))
            {
                break;
            }
        }

        if ((k == 8) || morphs[i])
        {
            snprintf(error, errorSize, "%s's doorway isn't as expected (vertex %ld)", SUN_FORGE, i);
            goto done;
        }

        found[k] = 1;
        mat[i].y = spec[i].y = sun_mouth[k][2];
        mat[i].z = spec[i].z = sun_mouth[k][3];
        moved[i] = (sun_mouth[k][0] != sun_mouth[k][2]) || (sun_mouth[k][1] != sun_mouth[k][3]);
        movedCount += moved[i];
    }

    for (k = 0; k < 8; k++)
    {
        if (!found[k])
        {
            snprintf(error, errorSize, "%s's doorway isn't as expected", SUN_FORGE);
            goto done;
        }
    }

    /* the faces' normals, material and spectral */
    morphNormals = ptr(d, t + T_MORPHNORMALS);

    for (i = 0; i < nf; i++)
    {
        int v[3];
        Vec n;

        for (k = 0; k < 3; k++)
        {
            v[k] = g16(d, faces + i * FACE_SIZE + 2 * k) & 0xFFFF;
        }

        if ((v[0] >= nv) || (v[1] >= nv) || (v[2] >= nv) || !(moved[v[0]] || moved[v[1]] || moved[v[2]]))
        {
            continue;
        }

        changed[i] = 1;
        newNormal[i] = newMorphNormal[i] = 0x7FFFFFFF;

        if (face_normal(mat, v, &n))
        {
            newNormal[i] = pool_index(&pool, &n, g16(d, faces + i * FACE_SIZE + 8));
        }

        if ((morphNormals != 0) && face_normal(spec, v, &n))
        {
            newMorphNormal[i] = pool_index(&pool, &n, g16(d, morphNormals + i * 2));
        }

        if ((newNormal[i] == 0) || (newMorphNormal[i] == 0) || (pool.count > 0x7FFF))
        {
            snprintf(error, errorSize, "%s has too many normals", SUN_FORGE);
            goto done;
        }
    }

    /* the new normals at the list's end (what follows it moves) */
    if (pool.count > pool.first)
    {
        grow(d, normals, nn * 6, (long)pool.count * 6);
        t = T(d);
        normals = ptr(d, t + T_NORMALS);

        for (i = pool.first; i < pool.count; i++)
        {
            p16(d, normals + i * 6, pool.n[i][0] | (pool.n[i][3] << 13));
            p16(d, normals + i * 6 + 2, pool.n[i][1]);
            p16(d, normals + i * 6 + 4, pool.n[i][2]);
        }

        p32(d, t + T_NUMNORMALS, pool.count);
    }

    verts = ptr(d, t + T_VERTICES);
    faces = ptr(d, t + T_FACES);
    morphNormals = ptr(d, t + T_MORPHNORMALS);

    for (i = 0; i < nv; i++)
    {
        if (moved[i])
        {
            p16(d, verts + i * VERTEX_SIZE + 2, (int)mat[i].y);
            p16(d, verts + i * VERTEX_SIZE + 4, (int)mat[i].z);
        }
    }

    for (i = 0; i < nf; i++)
    {
        if (changed[i] && (newNormal[i] != 0x7FFFFFFF))
        {
            p16(d, faces + i * FACE_SIZE + 8, newNormal[i]);
        }

        if (changed[i] && (morphNormals != 0) && (newMorphNormal[i] != 0x7FFFFFFF))
        {
            p16(d, morphNormals + i * 2, newMorphNormal[i]);
        }
    }

    /* the BSP trees: the leaves with a changed face (spheres, boxes), the
     * nodes above one (spheres, and how far the geometry on each side of
     * the plane reaches across it); the planes stay */
    numTrees = g32(d, t + T_NUMTREES);

    for (tr = 0; (tr < numTrees) && !d->bad; tr++)
    {
        long tree = ptr(d, t + T_TREES) + tr * TREE_SIZE;
        long root = ptr(d, tree), leaves = ptr(d, tree + 4), end = ptr(d, tree + 8), off;

        for (off = leaves; (off != 0) && (off < end); off += LEAF_SIZE)
        {
            int n = 0, any = 0, c;

            tree_faces(d, tree, off, faces, list, &n, (int)nf);

            for (k = 0; k < n; k++)
            {
                any |= changed[list[k]];
            }

            if (any)
            {
                c = face_points(d, faces, list, n, mat, seen, nv, pts);
                put_sphere(d, off, pts, c);
                put_box(d, off + 0x10, pts, c);
                c = face_points(d, faces, list, n, spec, seen, nv, pts);
                put_sphere(d, off + 0x28, pts, c);
                put_box(d, off + 0x1C, pts, c);
            }
        }

        for (off = root; (off != 0) && (off < leaves); off += NODE_SIZE)
        {
            int n = 0, nfr = 0, nbk = 0, any = 0, c, realm;

            tree_faces(d, tree, off, faces, list, &n, (int)nf);

            for (k = 0; k < n; k++)
            {
                any |= changed[list[k]];
            }

            if (!any)
            {
                continue;
            }

            tree_faces(d, tree, ptr(d, off + 0x14), faces, front, &nfr, (int)nf);
            tree_faces(d, tree, ptr(d, off + 0x18), faces, back, &nbk, (int)nf);

            /* material: sphere at 0, errors at 0x28; spectral: 0x1C, 0x24 */
            for (realm = 0; realm < 2; realm++)
            {
                const Vec *pos = (realm == 0) ? mat : spec;
                double fErr, bErr;

                c = face_points(d, faces, list, n, pos, seen, nv, pts);
                put_sphere(d, off + ((realm == 0) ? 0 : 0x1C), pts, c);
                c = face_points(d, faces, back, nbk, pos, seen, nv, pts);
                fErr = ceil(plane_reach(d, off, pts, c, 1));
                c = face_points(d, faces, front, nfr, pos, seen, nv, pts);
                bErr = floor(plane_reach(d, off, pts, c, 0));
                p16(d, off + ((realm == 0) ? 0x28 : 0x24), (int)((fErr > 32767) ? 32767 : fErr));
                p16(d, off + ((realm == 0) ? 0x2A : 0x26), (int)((bErr < -32768) ? -32768 : bErr));
            }
        }
    }

    *movedOut = movedCount;
    ok = !d->bad;

    if (!ok)
    {
        snprintf(error, errorSize, "%s isn't laid out as expected", SUN_FORGE);
    }

done:
    free(mat);
    free(spec);
    free(pts);
    free(moved);
    free(changed);
    free(morphs);
    free(seen);
    free(newNormal);
    free(newMorphNormal);
    free(list);
    free(front);
    free(back);
    free(pool.n);
    return ok;
}

/* its intros' UniqueIDs from SUN_FIRST_ID, and its scripts' instance
 * objects (kind 1: id, flags, unitID, introUniqueID) with them */
static int sun_renumber(Drm *d)
{
    long t = T(d), intros = ptr(d, t + 0x0C), n = g32(d, t + 0x08), pi = ptr(d, 0xDC), i;
    long *old = (long *)calloc((size_t)(n > 0 ? n : 1), sizeof(long));

    if ((old == NULL) || (intros == 0))
    {
        free(old);
        return 0;
    }

    for (i = 0; i < n; i++)
    {
        old[i] = g32(d, intros + i * INTRO_SIZE + 0x14);
        p32(d, intros + i * INTRO_SIZE + 0x14, SUN_FIRST_ID + i);
    }

    if (pi != 0)
    {
        long e, count = g32(d, pi);

        for (e = 0; (e < count) && !d->bad; e++)
        {
            long ev = ptr(d, pi + 4 + e * 4), list, k, objects;

            if (ev == 0)
            {
                continue;
            }

            objects = g16(d, ev + 2);
            list = ptr(d, ev + 16);

            for (k = 0; (list != 0) && (k < objects); k++)
            {
                long ob = ptr(d, list + k * 4), m;

                if ((ob == 0) || (g16(d, ob) != 1))
                {
                    continue;
                }

                for (m = 0; m < n; m++)
                {
                    if (g32(d, ob + 8) == old[m])
                    {
                        p32(d, ob + 8, SUN_FIRST_ID + m);
                        break;
                    }
                }
            }
        }
    }

    free(old);
    return !d->bad;
}

/* the doorway's signal: the signal list copied to the body's end with
 * `msig` (40 bytes: one stream signal) after it, every pointer into the list
 * following; the doorway's signal faces the size of the April 14 forge's
 * portal (in the plane x = planeX, from the tunnel's floor up; the other
 * pair there had no signal then either) point at it: how many */
static int sun_signal(Drm *d, const unsigned char *msig, int planeX)
{
    long start = ptr(d, 0xD0), end = ptr(d, 0xD4), at, i, t, faces, signals, nf, verts;
    int n = 0;

    if ((start == 0) || (end < start) || !is_reloc(d, 0xD4))
    {
        return 0;
    }

    at = append(d, end - start + 40);

    if (d->bad)
    {
        return 0;
    }

    memcpy(d->body + at, d->body + start, (size_t)(end - start));
    memcpy(d->body + at + (end - start), msig, 40);

    for (i = 0; i < d->count; i++)
    {
        long v = g32(d, d->relocs[i]);

        if ((v >= start) && (v < end))
        {
            p32(d, d->relocs[i], v - start + at);
        }
    }

    p32(d, 0xD4, at + (end - start) + 40);

    t = T(d);
    faces = ptr(d, t + T_FACES);
    verts = ptr(d, t + T_VERTICES);
    signals = ptr(d, t + T_SIGNALS);
    nf = g32(d, t + T_NUMFACES);

    if ((signals < at) || (signals >= at + (end - start)) || (verts == 0))
    {
        return 0;
    }

    for (i = 0; i < nf; i++)
    {
        long f = faces + i * FACE_SIZE;
        int k, inPlane = 1, lowest = 0x7FFF;

        if (!(d->body[f + 6] & 0x40) || ((g16(d, f + 10) & 0xFFFF) != 0xFFFF))
        {
            continue;
        }

        for (k = 0; k < 3; k++)
        {
            long v = verts + (long)(g16(d, f + 2 * k) & 0xFFFF) * VERTEX_SIZE;

            inPlane &= (g16(d, v) == planeX);
            lowest = (g16(d, v + 4) < lowest) ? g16(d, v + 4) : lowest;
        }

        if (inPlane && (lowest == 0))
        {
            p16(d, f + 10, (int)(at + (end - start) - signals));
            n++;
        }
    }

    return n;
}

/* the doorway's portal: `portal` (the disc's bonus1's, to conecte1) moved by
 * (dx, dy, dz), as the only one */
static int sun_portal(Drm *d, const unsigned char *portal, int dx, int dy, int dz)
{
    long t = T(d), at, e, k;

    if ((ptr(d, t + T_PORTALS) == 0) || (g32(d, ptr(d, t + T_PORTALS)) != 0))
    {
        return 0;
    }

    at = append(d, 4 + PORTAL_SIZE);

    if (d->bad)
    {
        return 0;
    }

    e = at + 4;
    p32(d, at, 1);
    memcpy(d->body + e, portal, PORTAL_SIZE);
    p32(d, e + 0x28, 0);                    /* toStreamUnit */

    for (k = 0; k < 2; k++)                 /* min, max */
    {
        p16(d, e + 0x18 + 8 * k, g16(d, e + 0x18 + 8 * k) + dx);
        p16(d, e + 0x1A + 8 * k, g16(d, e + 0x1A + 8 * k) + dy);
        p16(d, e + 0x1C + 8 * k, g16(d, e + 0x1C + 8 * k) + dz);
    }

    for (k = 0; k < 6; k++)                 /* t1, t2 */
    {
        long v = e + 0x2C + 8 * k;

        p16(d, v, g16(d, v) + dx);
        p16(d, v + 2, g16(d, v + 2) + dy);
        p16(d, v + 4, g16(d, v + 4) + dz);
    }

    p32(d, T(d) + T_PORTALS, at);
    return !d->bad;
}

/* conecte1's doorway to bonus1 (its portal and that portal's stream signal)
 * to the forge, by name and unit ID: how many places changed */
static int sun_host_doorway(Drm *host)
{
    long portal = find_portal(host, SUN_AS), start = ptr(host, 0xD0), end = ptr(host, 0xD4), r;
    long id = hash_unit(SUN_FORGE);
    char name[17];
    int n = 0;

    if (portal < 0)
    {
        return 0;
    }

    snprintf(name, sizeof(name), "%s%.*s", SUN_FORGE, (int)(16 - strlen(SUN_AS)), (const char *)host->body + portal + strlen(SUN_AS));
    set_name16(host, portal, name);
    p32(host, portal + 0x14, id);
    n++;

    for (r = start; (r != 0) && (r + 40 <= end); r += 4)
    {
        if ((g32(host, r) == 1) && (g32(host, r + 4) == g32(host, portal + 0x10)) &&
            ((g32(host, r + 8) & 0x7FFFFFFF) == SIGNAL_STREAM) && ((g32(host, r + 36) & 0x7FFFFFFF) == SIGNAL_END) &&
            (g32(host, r + 16) == hash_unit(SUN_AS)))
        {
            p32(host, r + 16, id);
            set_name16(host, r + 20, name);
            n++;
            break;
        }
    }

    return n;
}

int uncut_sunlight_forge(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t reportSize)
{
    unsigned char *fd = NULL, *fc = NULL, *od = NULL, *hc = NULL, *hd = NULL;
    unsigned char *outForge = NULL, *outCrm = NULL, *outHost = NULL, *signalVertex = NULL;
    long fds, fcs, ods, hcs, hds, outForgeSize = 0, outHostSize = 0;
    Drm forge, old, host;
    long oldPortal, start, end, r;
    const unsigned char *msig = NULL;
    int planeX = 0x7FFF, doorway = 0, signalFaces = 0, movedVerts = 0, ok = 0, k;
    int dx = 0, dy = 0, dz = 0;

    memset(&forge, 0, sizeof(forge));
    memset(&old, 0, sizeof(old));
    memset(&host, 0, sizeof(host));

    fd = read_unit(read, ctx, SUN_FORGE, "drm", &fds);
    fc = read_unit(read, ctx, SUN_FORGE, "crm", &fcs);
    od = read_unit(read, ctx, SUN_AS, "drm", &ods);
    hd = read_unit(read, ctx, SUN_HOST, "drm", &hds);
    hc = read_unit(read, ctx, SUN_HOST, "crm", &hcs);

    if ((fd == NULL) || (fc == NULL) || (fcs != CRM_SIZE) || !drm_load(&forge, fd, fds))
    {
        snprintf(report, reportSize, "the Lost Levels' %s for it isn't there (Load Lost Levels makes it)", SUN_FORGE);
        goto done;
    }

    if ((od == NULL) || (hd == NULL) || (hc == NULL) || (hcs != CRM_SIZE) || !drm_load(&old, od, ods) ||
        !drm_load(&host, hd, hds))
    {
        snprintf(report, reportSize, "%s or %s isn't on the disc as expected", SUN_AS, SUN_HOST);
        goto done;
    }

    /* the disc's bonus1: its doorway to conecte1 and that doorway's signal
     * (one signal, the portal's signal number, a stream signal, the end) */
    oldPortal = find_portal(&old, SUN_HOST);
    start = ptr(&old, 0xD0);
    end = ptr(&old, 0xD4);

    for (r = start; (oldPortal >= 0) && (r != 0) && (r + 40 <= end); r += 4)
    {
        if ((g32(&old, r) == 1) && (g32(&old, r + 4) == g32(&old, oldPortal + 0x10)) &&
            ((g32(&old, r + 8) & 0x7FFFFFFF) == SIGNAL_STREAM) && ((g32(&old, r + 36) & 0x7FFFFFFF) == SIGNAL_END))
        {
            msig = old.body + r;
            break;
        }
    }

    if ((oldPortal < 0) || (msig == NULL))
    {
        snprintf(report, reportSize, "%s on the disc has no doorway to %s", SUN_AS, SUN_HOST);
        goto done;
    }

    /* the forge's doorway: at its far end (the plane x = planeX, its
     * greatest x), its signal faces that point at no signal (two pairs) */
    {
        long t = T(&forge), f = ptr(&forge, t + T_FACES), v = ptr(&forge, t + T_VERTICES), i;
        long nv = g32(&forge, t + T_NUMVERTICES), nf = g32(&forge, t + T_NUMFACES);

        signalVertex = (unsigned char *)calloc((size_t)(nv > 0 ? nv : 1), 1);
        planeX = -0x8000;

        for (i = 0; (v != 0) && (i < nv); i++)
        {
            planeX = (g16(&forge, v + i * VERTEX_SIZE) > planeX) ? g16(&forge, v + i * VERTEX_SIZE) : planeX;
        }

        for (i = 0; (signalVertex != NULL) && (f != 0) && (v != 0) && (i < nf); i++)
        {
            int vi[3], inPlane = 1;

            if (!(forge.body[f + i * FACE_SIZE + 6] & 0x40) || ((g16(&forge, f + i * FACE_SIZE + 10) & 0xFFFF) != 0xFFFF))
            {
                continue;
            }

            for (k = 0; k < 3; k++)
            {
                vi[k] = g16(&forge, f + i * FACE_SIZE + 2 * k) & 0xFFFF;
                inPlane &= (vi[k] < nv) && (g16(&forge, v + (long)vi[k] * VERTEX_SIZE) == planeX);
            }

            if (inPlane)
            {
                signalVertex[vi[0]] = signalVertex[vi[1]] = signalVertex[vi[2]] = 1;
                doorway++;
            }
        }

        if ((signalVertex == NULL) || (doorway == 0))
        {
            snprintf(report, reportSize, "%s's doorway wasn't found", SUN_FORGE);
            goto done;
        }
    }

    /* the game lines the two portals' boxes up (minimum on minimum): the
     * disc's doorway moved onto the forge's plane, its middle on the
     * tunnel's, its floor on the tunnel's (0); its corners must be where
     * sun_mouth takes the tunnel's */
    {
        long p = oldPortal;
        int y0 = g16(&old, p + 0x1A), y1 = g16(&old, p + 0x22), z0 = g16(&old, p + 0x1C), z1 = g16(&old, p + 0x24);
        int top0 = 0x7FFF, top1 = -0x8000;

        dx = planeX - g16(&old, p + 0x18);
        dy = SUN_MIDDLE - (y0 + y1) / 2;
        dz = -z0;

        for (k = 0; k < 6; k++)
        {
            if (g16(&old, p + 0x2C + 8 * k + 4) == z1)
            {
                int y = g16(&old, p + 0x2C + 8 * k + 2);

                top0 = (y < top0) ? y : top0;
                top1 = (y > top1) ? y : top1;
            }
        }

        if ((g16(&old, p + 0x18) != g16(&old, p + 0x20)) || (y0 + dy != sun_mouth[0][2]) || (y1 + dy != sun_mouth[1][2]) ||
            (top0 + dy != sun_mouth[5][2]) || (top1 + dy != sun_mouth[6][2]) || (z1 + dz != sun_mouth[5][3]))
        {
            snprintf(report, reportSize, "%s's doorway to %s isn't as expected", SUN_AS, SUN_HOST);
            goto done;
        }
    }

    if (!sun_taper(&forge, planeX, signalVertex, &movedVerts, report, reportSize))
    {
        goto done;
    }

    /* it keeps its own name and unit ID, as the April 14 prototype's */
    if (forge.bad || (hash_unit(SUN_FORGE) != g32(&forge, 0xF8)) || !sun_renumber(&forge) ||
        ((signalFaces = sun_signal(&forge, msig, planeX)) != 2) || !sun_portal(&forge, old.body + oldPortal, dx, dy, dz))
    {
        snprintf(report, reportSize, "%s isn't laid out as expected", SUN_FORGE);
        goto done;
    }

    if ((sun_host_doorway(&host) != 2) || host.bad)
    {
        snprintf(report, reportSize, "%s's doorway to %s isn't as expected", SUN_HOST, SUN_AS);
        goto done;
    }

    /* the block both share: the forge's, conecte1's with its header */
    outForge = drm_save(&forge, &outForgeSize);
    outHost = drm_save(&host, &outHostSize);
    outCrm = (unsigned char *)malloc(CRM_SIZE);

    if (forge.bad || host.bad || (outForge == NULL) || (outHost == NULL) || (outCrm == NULL))
    {
        snprintf(report, reportSize, "no memory");
        goto done;
    }

    memcpy(outCrm, hc, CRM_HEADER);
    memcpy(outCrm + CRM_HEADER, fc + CRM_HEADER, CRM_SIZE - CRM_HEADER);
    add_unit(add, ctx, SUN_FORGE, "drm", outForge, outForgeSize);
    add_unit(add, ctx, SUN_FORGE, "crm", fc, CRM_SIZE);
    add_unit(add, ctx, SUN_HOST, "drm", outHost, outHostSize);
    add_unit(add, ctx, SUN_HOST, "crm", outCrm, CRM_SIZE);

    snprintf(report, reportSize, "%s in %s's place (its tunnel ending on %s's doorway: %d vertices moved; %d signal faces)",
        SUN_FORGE, SUN_AS, SUN_HOST, movedVerts, signalFaces);
    ok = 1;

done:
    drm_free(&forge);
    drm_free(&old);
    drm_free(&host);
    free(fd);
    free(fc);
    free(od);
    free(hd);
    free(hc);
    free(outForge);
    free(outHost);
    free(outCrm);
    free(signalVertex);
    return ok;
}

/* --- huba16's health upgrade ---
 *
 * With -uncut, huba16's EAGGOTS (3290, on its ledge; never in the unit's
 * object list, so it never appeared) becomes a health upgrade, healthu,
 * turned toward the room, and healthu joins the object list. Its UniqueID
 * is one no unit uses (lost_levels.c, NEW_UNIQUE_ID): scripts find
 * instances by it in every loaded unit, and huba16's highest + 1, 3297, is
 * the camera path of huba10's lever, which then found the upgrade.
 *
 * Every health upgrade on the disc comes with an event of its unit's: as
 * Raziel nears it (640), the first of the whole game (a flag of unit
 * -9233's event 1, every one's) shows it, Raziel looking at it and saying
 * so (voice 402). huba16 gets huba18's, with its markers and camera paths:
 * placed about the upgrade as huba18's are about its own, the floor (242
 * under huba18's upgrade) on the ledge's (4800), turned 225 so the cameras
 * look from over the room (the ledge's open side) and Raziel along the
 * ledge, the far shot (huba18's 4991 away, outside huba16) 2800 away, over
 * the room's floor. They take UniqueIDs 6462 on, the event number after
 * huba16's own. */

#define HUBA16              "huba16"
#define HUBA16_SCENE_FROM   "huba18"
#define HUBA16_UPGRADE_ID   6453
#define HUBA16_SCENE_ID     6462        /* lost_levels.c, NEW_UNIQUE_ID: 6450-6461 are taken */
#define HUBA16_TURN         2560        /* 225 degrees */
#define HUBA16_FAR          2800

static const unsigned char huba16_healthu[INTRO_SIZE] =
{
    'h', 'e', 'a', 'l', 't', 'h', 'u', 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0,                         /* intronum */
    0x35, 0x19, 0, 0,                   /* UniqueID 6453 */
    0, 0, 0, 0, 0x00, 0x02, 0, 0,       /* rotation z 512 */
    0xC0, 0x2D, 0xF1, 0xDE, 0xC0, 0x12, /* position 11712, -8463, 4800 */
    0xBD, 0x00,                         /* maxRad 189 */
    0xFC, 0x8C, 0, 0,                   /* maxRadSq */
};

/* the intro list grown by `more` at the body's end: its new place (the old
 * one's pointers and the pointers into it follow) */
long grow_intros(Drm *d, int more)
{
    long t = T(d), list = ptr(d, t + 0x0C), count = g32(d, t + 0x08), at, i, bytes = count * INTRO_SIZE;

    at = append(d, (count + more) * INTRO_SIZE);

    if (d->bad)
    {
        return 0;
    }

    memcpy(d->body + at, d->body + list, (size_t)bytes);

    for (i = 0; i < d->count; i++)
    {
        long v = g32(d, d->relocs[i]);

        if ((v >= list) && (v < list + bytes))
        {
            p32(d, d->relocs[i], v - list + at);
        }
    }

    for (i = 0; i < d->count; i++)
    {
        if ((d->relocs[i] >= list) && (d->relocs[i] < list + bytes))
        {
            d->relocs[i] += at - list;
        }
    }

    qsort(d->relocs, d->count, sizeof(long), compare_longs);

    p32(d, t + 0x08, count + more);

    if (list == 0)      /* the unit had no intros: its two pointers */
    {
        p32(d, t + 0x0C, at);
        add_reloc(d, t + 0x0C);
        p32(d, 0x7C, at);
        add_reloc(d, 0x7C);
    }

    if ((g32(d, 0x78) == count) && (g32(d, 0x7C) == at))
    {
        p32(d, 0x78, count + more);
    }

    return at;
}

/* `name` joins the object list (16-byte names, then 255): a longer copy at
 * the body's end */
void add_object_name(Drm *d, const char *name)
{
    long names = ptr(d, 0x8C), end, newNames;

    if (names == 0)
    {
        d->bad = 1;
        return;
    }

    for (end = names; (end + 16 <= d->size) && (d->body[end] != 255); end += 16)
    {
    }

    newNames = append(d, end - names + 16 + 4);

    if (d->bad)
    {
        return;
    }

    memcpy(d->body + newNames, d->body + names, (size_t)(end - names));
    strncpy((char *)d->body + newNames + (end - names), name, 15);
    d->body[newNames + (end - names) + 16] = 255;
    p32(d, 0x8C, newNames);
}

/* `n` bytes of `s` at `from` copied to the end of `d`: their offset */
long copy_in(Drm *d, Drm *s, long from, long n)
{
    long at;

    if ((from <= 0) || (from + n > s->size))
    {
        d->bad = 1;
        return 0;
    }

    at = append(d, n);

    if (!d->bad)
    {
        memcpy(d->body + at, s->body + from, (size_t)n);
    }

    return at;
}

/* huba18's upgrade scene, as huba16's: the new event's number, or 0 */
static int huba16_scene(Drm *d, Drm *s, long upgrade)
{
    long sIntros = ptr(s, T(s) + 0x0C), sCount = g32(s, T(s) + 0x08), pi = ptr(s, 0xDC), ev, list, i, k;
    long dIntros, dCount = g32(d, T(d) + 0x08), dpi = ptr(d, 0xDC), newEv, newList, events, unit = g32(d, 0xF8);
    Turn turn = { { 0, 0, 0 }, { 0, 0, 0 }, HUBA16_TURN, HUBA16_FAR };
    int n, made = 0, number = 0, nact;
    long source[8];

    turn.to[0] = g16(d, upgrade + 0x20);
    turn.to[1] = g16(d, upgrade + 0x22);
    turn.to[2] = g16(d, upgrade + 0x24) + 242;      /* huba18's upgrade, over its floor */

    if ((pi == 0) || (g32(s, pi) != 1) || (dpi == 0) || (g32(d, dpi) <= 0))
    {
        return 0;
    }

    ev = ptr(s, pi + 4);
    n = g16(s, ev + 2);
    nact = s->body[ev + 4];
    list = ptr(s, ev + 0x10);

    /* its instances: the upgrade, and the intros that go with it */
    for (k = 0; k < n; k++)
    {
        long ob = ptr(s, list + k * 4), id;

        if (g16(s, ob) != 1)
        {
            continue;
        }

        id = g32(s, ob + 8);

        for (i = 0; (i < sCount) && (g32(s, sIntros + i * INTRO_SIZE + 0x14) != id); i++)
        {
        }

        if (i == sCount)
        {
            return 0;
        }

        if (memcmp(s->body + sIntros + i * INTRO_SIZE, "healthu", 8) == 0)
        {
            turn.from[0] = g16(s, sIntros + i * INTRO_SIZE + 0x20);
            turn.from[1] = g16(s, sIntros + i * INTRO_SIZE + 0x22);
            turn.from[2] = g16(s, sIntros + i * INTRO_SIZE + 0x24);
            source[k] = -1;
        }
        else if (made < 6)
        {
            source[k] = sIntros + i * INTRO_SIZE;
            made++;
        }
        else
        {
            return 0;
        }
    }

    if ((turn.from[0] == 0) && (turn.from[1] == 0) && (turn.from[2] == 0))
    {
        return 0;
    }

    /* the intros: copied, placed, with UniqueIDs of their own */
    dIntros = grow_intros(d, made);
    made = 0;

    for (k = 0; (k < n) && !d->bad; k++)
    {
        long ob = ptr(s, list + k * 4);

        if ((g16(s, ob) != 1) || (source[k] < 0))
        {
            continue;
        }

        if ((g32(s, source[k] + 0x30) != 0) || !copy_intro(d, dIntros + (dCount + made) * INTRO_SIZE, s, source[k], &turn))
        {
            return 0;       /* data or a signal: not as expected */
        }

        p32(d, dIntros + (dCount + made) * INTRO_SIZE + 0x14, HUBA16_SCENE_ID + made);
        source[k] = HUBA16_SCENE_ID + made;     /* now its UniqueID */
        made++;
    }

    /* the event: numbered after huba16's own */
    for (i = 0; i < g32(d, dpi); i++)
    {
        int e = g16(d, ptr(d, dpi + 4 + i * 4));

        number = (e >= number) ? e + 1 : number;
    }

    newEv = copy_in(d, s, ev, 0x1C);
    newList = append(d, (long)n * 4);

    if (d->bad)
    {
        return 0;
    }

    p16(d, newEv, number);
    p32(d, newEv + 0x10, newList);
    add_reloc(d, newEv + 0x10);

    for (k = 0; (k < n) && !d->bad; k++)
    {
        long ob = ptr(s, list + k * 4), nob;
        int type = g16(s, ob);

        if ((type != 1) && (type != 3))
        {
            return 0;
        }

        nob = copy_in(d, s, ob, (type == 1) ? 0x14 : 0x0C);

        if (type == 1)
        {
            p32(d, nob + 4, unit);
            p32(d, nob + 8, (source[k] < 0) ? HUBA16_UPGRADE_ID : source[k]);
        }

        p32(d, newList + k * 4, nob);
        add_reloc(d, newList + k * 4);
    }

    /* its conditions and actions, with their code */
    for (i = 0x14; (i <= 0x18) && !d->bad; i += 4)
    {
        long sl = ptr(s, ev + i), nl;

        if (sl == 0)
        {
            continue;
        }

        nl = append(d, (long)nact * 4);
        p32(d, newEv + i, nl);
        add_reloc(d, newEv + i);

        for (k = 0; (k < nact) && !d->bad; k++)
        {
            long sp = ptr(s, sl + k * 4), np, code;

            if (sp == 0)
            {
                continue;
            }

            np = copy_in(d, s, sp, 8);
            code = copy_in(d, s, ptr(s, sp + 4), (long)(g16(s, sp) & 0xFFFF) * 2);
            p32(d, np + 4, code);
            add_reloc(d, np + 4);
            p32(d, nl + k * 4, np);
            add_reloc(d, nl + k * 4);
        }
    }

    /* huba16's events, and the new one */
    events = append(d, 4 + (g32(d, dpi) + 1) * 4);

    if (d->bad)
    {
        return 0;
    }

    p32(d, events, g32(d, dpi) + 1);

    for (i = 0; i < g32(d, dpi); i++)
    {
        p32(d, events + 4 + i * 4, ptr(d, dpi + 4 + i * 4));
        add_reloc(d, events + 4 + i * 4);
    }

    p32(d, events + 4 + i * 4, newEv);
    add_reloc(d, events + 4 + i * 4);
    p32(d, 0xDC, events);

    return d->bad ? 0 : number;
}

int uncut_huba16(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t reportSize)
{
    unsigned char *hd = NULL, *sd = NULL, *out = NULL;
    long hds, sds, outSize = 0, intros, count, i, upgrade = -1;
    Drm d, s;
    int ok = 0, number;

    memset(&d, 0, sizeof(d));
    memset(&s, 0, sizeof(s));

    hd = read_unit(read, ctx, HUBA16, "drm", &hds);
    sd = read_unit(read, ctx, HUBA16_SCENE_FROM, "drm", &sds);

    if ((hd == NULL) || (sd == NULL) || !drm_load(&d, hd, hds) || !drm_load(&s, sd, sds))
    {
        snprintf(report, reportSize, "%s or %s isn't on the disc as expected", HUBA16, HUBA16_SCENE_FROM);
        goto done;
    }

    intros = ptr(&d, T(&d) + 0x0C);
    count = g32(&d, T(&d) + 0x08);

    for (i = 0; i < count; i++)
    {
        long it = intros + i * INTRO_SIZE;

        if ((memcmp(d.body + it, "EAGGOTS", 8) == 0) && (g32(&d, it + 0x14) == 3290))
        {
            upgrade = it;
        }
    }

    /* not the disc's huba16, or its EAGGOTS has data, a spline or a signal */
    if ((upgrade < 0) || g32(&d, upgrade + 0x30) || g32(&d, upgrade + 0x38) || g32(&d, upgrade + 0x3C) ||
        (ptr(&d, 0x8C) == 0))
    {
        snprintf(report, reportSize, "%s isn't the disc's", HUBA16);
        goto done;
    }

    memcpy(d.body + upgrade, huba16_healthu, INTRO_SIZE);
    add_object_name(&d, "healthu");

    if (d.bad)
    {
        snprintf(report, reportSize, "no memory");
        goto done;
    }

    /* the upgrade's intro, found again: the scene moves the intro list */
    if ((number = huba16_scene(&d, &s, upgrade)) == 0)
    {
        snprintf(report, reportSize, "%s's health upgrade scene isn't as expected", HUBA16_SCENE_FROM);
        goto done;
    }

    out = drm_save(&d, &outSize);

    if (d.bad || (out == NULL))
    {
        snprintf(report, reportSize, "no memory");
        goto done;
    }

    add_unit(add, ctx, HUBA16, "drm", out, outSize);
    snprintf(report, reportSize, "EAGGOTS is a health upgrade (healthu), with %s's scene as event %d", HUBA16_SCENE_FROM, number);
    ok = 1;

done:
    drm_free(&d);
    drm_free(&s);
    free(hd);
    free(sd);
    free(out);
    return ok;
}
