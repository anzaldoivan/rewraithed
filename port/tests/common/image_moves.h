/* The pictures of a texture block: a colour of one, and the check of a table of
 * ImageMove. In no block is an image on a part of another one. Two images that
 * look the same can share a whole place. This does not compare the pictures:
 * they are on the player's discs. */
#ifndef REWRAITHED_TEST_IMAGE_MOVES_H
#define REWRAITHED_TEST_IMAGE_MOVES_H

#include "uncut_link.h"

#include <stdlib.h>
#include <string.h>

/* the colour that an entry shows at (u, v) of its image, with a room's block */
static int colour_at(const unsigned char *e, const unsigned short *block, int u, int v)
{
    int page = e[6] | (e[7] << 8), clut = e[2] | (e[3] << 8), mode = (page >> 7) & 3, per = 4 >> mode;
    int x = e[0] + u, word = block[(e[1] + v) * BLOCK_W + (page & 15) * 64 - BLOCK_W + x / per];

    if (mode == 2)
    {
        return word;
    }
    word = (word >> ((x % per) * (4 << mode))) & ((1 << (4 << mode)) - 1);
    return block[(clut >> 6) * BLOCK_W + (clut & 63) * 16 - BLOCK_W + word];
}

/* 1 if an earlier move puts its image and its colours at the same places */
static int is_twin(const ImageMove *move, int i, int r)
{
    int k;

    for (k = 0; k < i; k++)
    {
        if ((move[k].rooms & (1 << r)) && (move[k].toX == move[i].toX) && (move[k].toY == move[i].toY) && (move[k].w == move[i].w) &&
            (move[k].h == move[i].h) && (move[k].toClutX == move[i].toClutX) && (move[k].toClutY == move[i].toClutY))
        {
            return 1;
        }
    }

    return 0;
}

/* the first move whose image is on a part of another one in the block of room `r`, or -1 */
static int first_clash(const ImageMove *move, int moves, int r)
{
    unsigned char *used = (unsigned char *)calloc(BLOCK_W, BLOCK_H);
    int i, k, clash = -1;

    for (i = 0; (i < moves) && (clash < 0); i++)
    {
        const ImageMove *m = &move[i];
        int w = (m->w + 3) / 4, h = (m->lines != 0) ? m->lines : m->h;

        for (k = 0; (m->rooms & (1 << r)) && !is_twin(move, i, r) && (k < w * h + 16); k++)     /* the image, then its 16 colours */
        {
            int x = (k < w * h) ? m->toX + k % w : m->toClutX + k - w * h, y = (k < w * h) ? m->toY + k / w : m->toClutY;

            if ((x < 0) || (x >= BLOCK_W) || (y < 0) || (y >= BLOCK_H) || used[y * BLOCK_W + x]++)
            {
                clash = i;
                break;
            }
        }
    }

    free(used);

    return clash;
}

#endif
