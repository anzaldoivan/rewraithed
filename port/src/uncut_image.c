/*
 * -uncut: a level or an object as the game's file (.drm) has it, for the
 * builders that change one at start-up.
 *
 * It is a relocatable memory image: a table of the body offsets that hold
 * pointers, then the body (a level has its Level at 0). LOAD3D.c relocates it.
 * The helpers keep the table right when a list grows or moves.
 *
 * Called from the builders (uncut_*.c).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "uncut_image.h"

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
        r = g32(d, r);

        if ((r < 0) || (r > d->size))
        {
            return 0;
        }
    }

    d->count = num;
    qsort(d->relocs, d->count, sizeof(long), compare_longs);

    for (i = 1; i < num; i++)
    {
        if (d->relocs[i] == d->relocs[i - 1])
        {
            return 0;       /* insert would move its pointer two times */
        }
    }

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

    if ((at < 0) || (at > d->size) || (at & 3) || (n < 0) || (n & 3) ||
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

/* `n` zero bytes at the end of the body, 4-byte aligned: their offset */
long append(Drm *d, long n)
{
    long at = align4(d->size);
    unsigned char *grown = (n >= 0) ? (unsigned char *)realloc(d->body, at + align4(n) + 4) : NULL;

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

/* --- the lists of a level --- */

#define VMOBJECT_SIZE   0x3C

/* `count` things of `size` bytes from `at` on are in the body */
static int fits(Drm *d, long at, long count, long size)
{
    return (count == 0) || ((at > 0) && (count > 0) && (count <= (d->size - at) / size));
}

/* the list `at` that starts with its count. A level can lack it. */
static int counted_fits(Drm *d, long at, long size)
{
    return (at == 0) || (fits(d, at, 1, 4) && fits(d, at + 4, g32(d, at), size));
}

/* the terrain groups: a node leads to later nodes or to leaves, and a leaf to faces of the list */
static int groups_fit(Drm *d)
{
    long faces = ptr(d, T(d) + T_FACES), nf = g32(d, T(d) + T_NUMFACES), i;

    for (i = 0; i < g32(d, T(d) + T_NUMTREES); i++)
    {
        long tree = ptr(d, T(d) + T_TREES) + i * TREE_SIZE, root = ptr(d, tree), leaves = ptr(d, tree + 4), end = ptr(d, tree + 8), at, k;

        for (at = root; at < leaves; at += NODE_SIZE)
        {
            for (k = 0x14; k <= 0x18; k += 4)
            {
                long next = ptr(d, at + k);

                if ((next != 0) && ((next <= at) || (next >= end) ||
                    ((next < leaves) ? (next - root) % NODE_SIZE : (next - leaves) % LEAF_SIZE)))
                {
                    return 0;
                }
            }
        }

        for (at = leaves; at < end; at += LEAF_SIZE)
        {
            long first = ptr(d, at + 8) - faces, count = g16(d, at + 0xC);

            if ((count != 0) && ((first < 0) || (first % FACE_SIZE) || (count < 0) || (first / FACE_SIZE + count > nf)))
            {
                return 0;
            }
        }
    }

    return 1;
}

/* the pictures that move, with their frames */
static int pictures_fit(Drm *d, long list)
{
    long i;

    if (!counted_fits(d, list, 4))
    {
        return 0;
    }

    for (i = 0; (list != 0) && (i < g32(d, list)); i++)
    {
        long at = ptr(d, list + 4 + i * 4);

        if (!fits(d, at, 1, ANI_SIZE) || !fits(d, at + ANI_SIZE, g32(d, at + ANI_FRAMES), FRAME_SIZE))
        {
            return 0;
        }
    }

    return 1;
}

/* the events with their objects and scripts */
static int events_fit(Drm *d)
{
    long list = ptr(d, L_EVENTS), i, field, k;

    if (!counted_fits(d, list, 4))
    {
        return 0;
    }

    for (i = 0; (list != 0) && (i < g32(d, list)); i++)
    {
        long ev = ptr(d, list + 4 + i * 4);

        if (!fits(d, ev, 1, EVENT_SIZE) || !fits(d, ptr(d, ev + E_OBJECTS), g16(d, ev + 2), 4))
        {
            return 0;
        }

        for (field = E_CONDITIONS; field <= E_ACTIONS; field += 4)
        {
            long scripts = ptr(d, ev + field), count = (scripts != 0) ? d->body[ev + 4] : 0;

            if (!fits(d, scripts, count, 4))
            {
                return 0;
            }

            for (k = 0; k < count; k++)
            {
                long code = ptr(d, scripts + k * 4);

                if ((code != 0) && (!fits(d, code, 1, 8) || !fits(d, ptr(d, code + 4), g16(d, code) & 0xFFFF, 2)))
                {
                    return 0;
                }
            }
        }
    }

    return 1;
}

int level_load(Drm *d, const unsigned char *data, long size)
{
    static const struct
    {
        short level;            /* 1: a list of the level, 0: of its terrain */
        short count, list;      /* the places of the count and of the pointer */
        short size;
        short optional;
    } lists[] =
    {
        { 0, 0x08, 0x0C, INTRO_SIZE, 0 },
        { 0, T_NUMVERTICES, T_VERTICES, VERTEX_SIZE, 0 },
        { 0, T_NUMVERTICES, T_MORPHCOLOR, 2, 1 },
        { 0, T_NUMFACES, T_FACES, FACE_SIZE, 0 },
        { 0, T_NUMFACES, T_MORPHNORMALS, 2, 1 },
        { 0, T_NUMNORMALS, T_NORMALS, 6, 0 },
        { 0, T_NUMTREES, T_TREES, TREE_SIZE, 0 },
        { 1, 0x08, 0x0C, VMOBJECT_SIZE, 0 },
        { 1, L_PLAN_MARKERS, L_PLAN_MARKERS + 4, 8, 0 },
        { 1, L_SOUNDS, L_SOUNDS + 4, SFXMKR_SIZE, 0 },
    };
    int i;

    if (!drm_load(d, data, size) || (ptr(d, 0) == 0))
    {
        return 0;
    }

    for (i = 0; i < (int)(sizeof(lists) / sizeof(lists[0])); i++)
    {
        long base = lists[i].level ? 0 : T(d), list = ptr(d, base + lists[i].list);

        if (!(lists[i].optional && (list == 0)) && !fits(d, list, g32(d, base + lists[i].count), lists[i].size))
        {
            return 0;
        }
    }

    return (ptr(d, T(d) + T_TEXSTART) <= ptr(d, T(d) + T_TEXEND)) && (ptr(d, 0xD0) <= ptr(d, 0xD4)) &&
        counted_fits(d, ptr(d, T(d) + T_PORTALS), PORTAL_SIZE) && pictures_fit(d, ptr(d, T(d) + T_ANIMATED)) &&
        pictures_fit(d, ptr(d, 0x80)) && groups_fit(d) && events_fit(d) && !d->bad;
}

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

void copy_rect(unsigned short *to, int tx, int ty, const unsigned short *from, int fx, int fy, int w, int h)
{
    int j;

    for (j = 0; j < h; j++)
    {
        memcpy(to + (ty + j) * BLOCK_W + tx, from + (fy + j) * BLOCK_W + fx, (size_t)w * 2);
    }
}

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

unsigned char *read_unit_file(UncutReadFile read, void *ctx, const char *unit, const char *ext, long *size)
{
    char path[64];

    area_path(unit, ext, path, sizeof(path));
    *size = 0;
    return read(ctx, path, size);
}

void add_unit_file(UncutAddFile add, void *ctx, const char *unit, const char *ext, const unsigned char *data, long size)
{
    char path[64];

    area_path(unit, ext, path, sizeof(path));
    add(ctx, path, data, size);
}
