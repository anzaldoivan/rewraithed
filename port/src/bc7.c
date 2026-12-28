/*
 * Pictures in the format BC7 (BPTC), from its public description (the Khronos Data Format
 * Specification, "BPTC Compressed Texture Image Formats").
 *
 * A block of 16 bytes is 4 x 4 pixels. The number of zero bits before the first one is its
 * mode, which says how the rest is laid out. The pixels are in up to three groups (a
 * partition), and each group has two end colours. Each pixel has an index for how far it is
 * from one to the other.
 */
#include "bc7.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
    HEADER = 148,               /* of the file: "DDS ", 124 bytes, and 20 more with "DX10" */
    FORMAT_BC7 = 98
};

typedef struct
{
    unsigned char groups, partitionBits, rotationBits, swapBits;
    unsigned char colorBits, alphaBits;
    unsigned char lowBits;      /* one more low bit: 1 for each end colour, 2 for both of a group */
    unsigned char indexBits, secondBits;
} Mode;

static const Mode modes[8] = {
    { 3, 4, 0, 0, 4, 0, 1, 3, 0 },
    { 2, 6, 0, 0, 6, 0, 2, 3, 0 },
    { 3, 6, 0, 0, 5, 0, 0, 2, 0 },
    { 2, 6, 0, 0, 7, 0, 1, 2, 0 },
    { 1, 0, 2, 1, 5, 6, 0, 2, 3 },
    { 1, 0, 2, 0, 7, 8, 0, 2, 2 },
    { 1, 0, 0, 0, 7, 7, 1, 4, 0 },
    { 2, 6, 0, 0, 5, 5, 1, 2, 0 },
};

/* the group of each pixel, 1 bit for each */
static const unsigned short two_groups[64] = {
    0xCCCC, 0x8888, 0xEEEE, 0xECC8, 0xC880, 0xFEEC, 0xFEC8, 0xEC80,
    0xC800, 0xFFEC, 0xFE80, 0xE800, 0xFFE8, 0xFF00, 0xFFF0, 0xF000,
    0xF710, 0x008E, 0x7100, 0x08CE, 0x008C, 0x7310, 0x3100, 0x8CCE,
    0x088C, 0x3110, 0x6666, 0x366C, 0x17E8, 0x0FF0, 0x718E, 0x399C,
    0xAAAA, 0xF0F0, 0x5A5A, 0x33CC, 0x3C3C, 0x55AA, 0x9696, 0xA55A,
    0x73CE, 0x13C8, 0x324C, 0x3BDC, 0x6996, 0xC33C, 0x9966, 0x0660,
    0x0272, 0x04E4, 0x4E40, 0x2720, 0xC936, 0x936C, 0x39C6, 0x639C,
    0x9336, 0x9CC6, 0x817E, 0xE718, 0xCCF0, 0x0FCC, 0x7744, 0xEE22,
};

/* 2 bits for each pixel */
static const unsigned int three_groups[64] = {
    0xAA685050, 0x6A5A5040, 0x5A5A4200, 0x5450A0A8, 0xA5A50000, 0xA0A05050, 0x5555A0A0, 0x5A5A5050,
    0xAA550000, 0xAA555500, 0xAAAA5500, 0x90909090, 0x94949494, 0xA4A4A4A4, 0xA9A59450, 0x2A0A4250,
    0xA5945040, 0x0A425054, 0xA5A5A500, 0x55A0A0A0, 0xA8A85454, 0x6A6A4040, 0xA4A45000, 0x1A1A0500,
    0x0050A4A4, 0xAAA59090, 0x14696914, 0x69691400, 0xA08585A0, 0xAA821414, 0x50A4A450, 0x6A5A0200,
    0xA9A58000, 0x5090A0A8, 0xA8A09050, 0x24242424, 0x00AA5500, 0x24924924, 0x24499224, 0x50A50A50,
    0x500AA550, 0xAAAA4444, 0x66660000, 0xA5A0A5A0, 0x50A050A0, 0x69286928, 0x44AAAA44, 0x66666600,
    0xAA444444, 0x54A854A8, 0x95809580, 0x96969600, 0xA85454A8, 0x80959580, 0xAA141414, 0x96960000,
    0xAAAA1414, 0xA05050A0, 0xA0A5A5A0, 0x96000000, 0x40804080, 0xA9A8A9A8, 0xAAAAAA44, 0x2A4A5254,
};

/* The first index of each group has one bit less. Group 0 has it at pixel 0. */
static const unsigned char first_of_two[64] = {
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
    15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2,
    15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6,
    6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15,
};

static const unsigned char first_of_three[2][64] = {
    {
        3, 3, 15, 15, 8, 3, 15, 15, 8, 8, 6, 6, 6, 5, 3, 3,
        3, 3, 8, 15, 3, 3, 6, 10, 5, 8, 8, 6, 8, 5, 15, 15,
        8, 15, 3, 5, 6, 10, 8, 15, 15, 3, 15, 5, 15, 15, 15, 15,
        3, 15, 5, 5, 5, 8, 5, 10, 5, 10, 8, 13, 15, 12, 3, 3,
    },
    {
        15, 8, 8, 3, 15, 15, 3, 8, 15, 15, 15, 15, 15, 15, 15, 8,
        15, 8, 15, 3, 15, 8, 15, 8, 3, 15, 6, 10, 15, 15, 10, 8,
        15, 3, 15, 10, 10, 8, 9, 10, 6, 15, 8, 15, 3, 6, 6, 8,
        15, 3, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3, 15, 15, 8,
    },
};

/* how much of the second end colour, of 64 */
static const unsigned char shares[5][16] = {
    { 0 },
    { 0 },
    { 0, 21, 43, 64 },
    { 0, 9, 18, 27, 37, 46, 55, 64 },
    { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 },
};

typedef struct
{
    unsigned char bytes[17];    /* the block, and one more to read two at a time */
    int at;
} Bits;

/* up to 8 bits */
static int take(Bits *b, int count)
{
    const unsigned char *p = &b->bytes[b->at >> 3];
    int value = ((p[0] | (p[1] << 8)) >> (b->at & 7)) & ((1 << count) - 1);

    b->at += count;
    return value;
}

static int group_of(const Mode *m, int partition, int pixel)
{
    if (m->groups == 1)
    {
        return 0;
    }

    return (m->groups == 2) ? (two_groups[partition] >> pixel) & 1 : (three_groups[partition] >> (pixel * 2)) & 3;
}

static int is_first(const Mode *m, int partition, int pixel)
{
    return (pixel == 0) || ((m->groups == 2) && (pixel == first_of_two[partition])) ||
           ((m->groups == 3) && ((pixel == first_of_three[0][partition]) || (pixel == first_of_three[1][partition])));
}

static unsigned char mix(int from, int to, int share)
{
    return (unsigned char)((((64 - share) * from) + (share * to) + 32) >> 6);
}

void port_bc7_block(const unsigned char *in, unsigned char out[16][4])
{
    Bits b = { { 0 }, 0 };
    const Mode *m;
    int ends[6][4];             /* two for each group */
    int index[2][16];
    int mode, partition, rotation, swap, count, i, k;

    memcpy(b.bytes, in, 16);

    for (mode = 0; (mode < 8) && (take(&b, 1) == 0); mode++)
    {
    }

    if (mode == 8)
    {
        memset(out, 0, 16 * 4);
        return;
    }

    m = &modes[mode];
    partition = take(&b, m->partitionBits);
    rotation = take(&b, m->rotationBits);
    swap = take(&b, m->swapBits);
    count = m->groups * 2;

    for (k = 0; k < 4; k++)
    {
        for (i = 0; i < count; i++)
        {
            ends[i][k] = take(&b, (k < 3) ? m->colorBits : m->alphaBits);
        }
    }

    for (i = 0; (m->lowBits != 0) && (i < count); i += m->lowBits)
    {
        int bit = take(&b, 1);
        int j;

        for (j = i; j < i + m->lowBits; j++)
        {
            for (k = 0; k < 4; k++)
            {
                ends[j][k] = (ends[j][k] << 1) | bit;
            }
        }
    }

    /* to 8 bits, the low ones filled with the high ones */
    for (i = 0; i < count; i++)
    {
        for (k = 0; k < 4; k++)
        {
            int bits = ((k < 3) ? m->colorBits : m->alphaBits) + (m->lowBits != 0);

            ends[i][k] = ((k == 3) && (m->alphaBits == 0)) ? 255 : (ends[i][k] << (8 - bits)) | (ends[i][k] >> ((2 * bits) - 8));
        }
    }

    for (i = 0; i < 16; i++)
    {
        index[0][i] = take(&b, m->indexBits - is_first(m, partition, i));
    }

    for (i = 0; (m->secondBits != 0) && (i < 16); i++)
    {
        index[1][i] = take(&b, m->secondBits - (i == 0));
    }

    for (i = 0; i < 16; i++)
    {
        const int *from = ends[group_of(m, partition, i) * 2];
        const int *to = from + 4;
        int color = shares[m->indexBits][index[0][i]];
        int alpha = (m->secondBits != 0) ? shares[m->secondBits][index[1][i]] : color;

        if (swap)
        {
            int other = color;

            color = alpha;
            alpha = other;
        }

        for (k = 0; k < 4; k++)
        {
            out[i][k] = mix(from[k], to[k], (k < 3) ? color : alpha);
        }

        if (rotation != 0)
        {
            unsigned char other = out[i][3];

            out[i][3] = out[i][rotation - 1];
            out[i][rotation - 1] = other;
        }
    }
}

static unsigned int word(const unsigned char *p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned int)p[3] << 24);
}

unsigned char *port_bc7_read(const char *path, int width, int height)
{
    FILE *f = fopen(path, "rb");
    size_t size = (size_t)width * height;       /* a byte for each pixel */
    unsigned char head[HEADER];
    unsigned char *blocks, *rgba;
    int ok, i;

    if (f == NULL)
    {
        return NULL;
    }

    blocks = (unsigned char *)malloc(size);
    rgba = (unsigned char *)malloc(size * 4);
    ok = (blocks != NULL) && (rgba != NULL) && (fread(head, 1, HEADER, f) == HEADER) && (memcmp(head, "DDS ", 4) == 0) &&
         (word(head + 12) == (unsigned int)height) && (word(head + 16) == (unsigned int)width) &&
         (memcmp(head + 84, "DX10", 4) == 0) && (word(head + 128) == FORMAT_BC7) && (fread(blocks, 1, size, f) == size);
    fclose(f);

    for (i = 0; ok && (i < (int)(size / 16)); i++)
    {
        unsigned char pixels[16][4];
        unsigned char *at = rgba + (((((size_t)i / (width / 4)) * width * 4) + ((i % (width / 4)) * 4)) * 4);
        int y;

        port_bc7_block(blocks + ((size_t)i * 16), pixels);

        for (y = 0; y < 4; y++)
        {
            memcpy(at + ((size_t)y * width * 4), pixels[y * 4], 4 * 4);
        }
    }

    free(blocks);

    if (!ok)
    {
        free(rgba);
        return NULL;
    }

    return rgba;
}
