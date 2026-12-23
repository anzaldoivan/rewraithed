/*
 * -uncut: the falling water and the rock of Turel's arena (mrlock6).
 *
 * The Lost Levels' water chute has the picture of a retail waterfall, and it
 * looks like grey stone. Each of its clear faces has an opaque twin at the
 * same place, and its vertices have no light. It gets clear faces only, and
 * more light. uncut_turel.c moves its picture.
 * Two pieces of the ceiling's rock have no light either, and they get the
 * light of the rock around them.
 *
 * Called from uncut_turel_scene.c.
 */
#include <string.h>

#include "uncut_link.h"
#include "uncut_turel_water.h"

/* BSPLeaf, TFace, TVertex and TextureFT3 fields */
#define LEAF_FACES      0x08
#define LEAF_COUNT      0x0C
#define FACE_SORT       0x07
#define FACE_TEXTURE    0x0A
#define VERTEX_COLOR    0x08    /* r, g, b, then the code of the draw command */
#define TEXTURE_PAGE    0x06

#define CHUTE           9       /* the terrain groups */
#define ROCK            16      /* and 17 */
#define CLEAR           2       /* a vertex code's bit for a clear face */
#define PAGE            0x08    /* the page of the water's picture, and the same page with additive colour */
#define PAGE_CLEAR      0x28
#define NO_LIGHT        39
#define CHUTE_LIGHT     50
#define CHUTE_SORT      (-30)   /* as the retail waterfalls (-25 to -40) */

/* The faces of the group `id`: the chute's faces turn clear, and a group of
 * rock gets light where it has none. Their count, or 0. */
static int light_group(Drm *d, int id, int isChute)
{
    static const unsigned char rock[3] = { 72, 78, 72 };    /* the ceiling around them */
    long vertices = ptr(d, T(d) + T_VERTICES), textures = ptr(d, T(d) + T_TEXSTART), tree = find_tree(d, id);
    long leaf = (tree != 0) ? ptr(d, tree + 4) : 0, end = (tree != 0) ? ptr(d, tree + 8) : 0;
    int faces = 0, i, k, c;

    if ((vertices == 0) || (textures == 0) || (leaf == 0) || (end > d->size))
    {
        return 0;
    }

    for (; (leaf < end) && !d->bad; leaf += LEAF_SIZE)
    {
        long face = ptr(d, leaf + LEAF_FACES);
        int count = g16(d, leaf + LEAF_COUNT);

        for (i = 0; (i < count) && (face != 0) && !d->bad; i++, face += FACE_SIZE)
        {
            if (isChute)
            {
                long page = textures + (unsigned short)g16(d, face + FACE_TEXTURE) + TEXTURE_PAGE;

                if ((g16(d, page) & ~(PAGE ^ PAGE_CLEAR)) != PAGE)
                {
                    return 0;
                }

                p16(d, page, PAGE_CLEAR);
                p16(d, face + FACE_SORT - 1, (g16(d, face + FACE_SORT - 1) & 0xFF) | (CHUTE_SORT * 256));
            }

            for (k = 0; (k < 3) && !d->bad; k++)
            {
                long color = vertices + (unsigned short)g16(d, face + k * 2) * VERTEX_SIZE + VERTEX_COLOR;

                g32(d, color);      /* in the body, or `bad` */

                if (d->bad)
                {
                    return 0;
                }

                if (isChute)
                {
                    memset(d->body + color, CHUTE_LIGHT, 3);
                    d->body[color + 3] |= CLEAR;
                }
                else
                {
                    for (c = 0; (c < 3) && (d->body[color + c] == NO_LIGHT); c++)
                    {
                    }

                    if (c == 3)
                    {
                        memcpy(d->body + color, rock, sizeof(rock));
                    }
                }
            }

            faces++;
        }
    }

    return d->bad ? 0 : faces;
}

int uncut_turel_water(Drm *arena)
{
    return light_group(arena, CHUTE, 1) && light_group(arena, ROCK, 0) && light_group(arena, ROCK + 1, 0);
}
