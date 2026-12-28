/* The decoder of BC7 pictures (bc7.c): invented blocks of each mode, and files that are not
 * what the caller expects. */
#include "bc7.h"
#include "../common/check.h"

#include <string.h>

enum { HEADER = 148, SIDE = 8, SIZE = HEADER + (SIDE * SIDE) };

/* 256 blocks of a mode. All partitions are in them */
static void make_block(unsigned int *random, int mode, unsigned char block[16])
{
    int k;

    for (k = 0; k < 16; k++)
    {
        *random = (*random * 1103515245u) + 12345u;
        block[k] = (unsigned char)(*random >> 16);
    }

    block[0] = (unsigned char)(((block[0] >> mode) | 1) << mode);
}

static void test_modes(void)
{
    /* FNV-1a of what Pillow makes of the same blocks */
    static const unsigned int expected[8] = {
        0xE82F5B87, 0xD2E901F5, 0x4592F803, 0x97415423,
        0xC9C32D26, 0xC3AAFAEF, 0x8B2F49FC, 0x8AC1C93D,
    };
    int mode, i, k;

    for (mode = 0; mode < 8; mode++)
    {
        static const char *const names[8] = { "mode 0", "mode 1", "mode 2", "mode 3", "mode 4", "mode 5", "mode 6", "mode 7" };
        unsigned int random = mode + 1, hash = 2166136261u;

        scenario = names[mode];

        for (i = 0; i < 256; i++)
        {
            unsigned char block[16], out[16][4];

            make_block(&random, mode, block);
            port_bc7_block(block, out);

            for (k = 0; k < 64; k++)
            {
                hash = (hash ^ out[k / 4][k % 4]) * 16777619u;
            }
        }

        CHECK(hash == expected[mode]);
    }
}

static void test_no_mode(void)
{
    static const unsigned char block[16] = { 0, 255 }, clear[64];
    unsigned char out[16][4];

    scenario = "a block without a mode";
    memset(out, 1, sizeof(out));
    port_bc7_block(block, out);
    CHECK(memcmp(out, clear, sizeof(out)) == 0);
}

static const char path[] = "test_bc7.dds";

static void write_file(const unsigned char *data, int size)
{
    FILE *f = fopen(path, "wb");

    CHECK((f != NULL) && (fwrite(data, 1, size, f) == (size_t)size));
    fclose(f);
}

static void test_files(void)
{
    static const struct
    {
        const char *name;
        int at, value, size;
    } bad[] = {
        { "one byte short", 0, 'D', SIZE - 1 },
        { "only the header", 0, 'D', HEADER },
        { "not a .dds", 0, 'X', SIZE },
        { "another height", 12, 4, SIZE },
        { "another width", 16, 16, SIZE },
        { "no DX10 header", 84, 'E', SIZE },
        { "BC3", 128, 77, SIZE },
    };
    unsigned char file[SIZE] = "DDS ", out[16][4], *rgba;
    unsigned int random = 7;
    int i, k;

    file[12] = file[16] = SIDE;
    memcpy(&file[84], "DX10", 4);
    file[128] = 98;

    for (i = 0; i < 4; i++)
    {
        make_block(&random, 6, &file[HEADER + (i * 16)]);
    }

    scenario = "a picture of four blocks";
    write_file(file, SIZE);
    CHECK((rgba = port_bc7_read(path, SIDE, SIDE)) != NULL);

    for (i = 0; i < 4; i++)
    {
        port_bc7_block(&file[HEADER + (i * 16)], out);

        for (k = 0; k < 16; k++)
        {
            int x = ((i % 2) * 4) + (k % 4), y = ((i / 2) * 4) + (k / 4);

            CHECK(memcmp(&rgba[((y * SIDE) + x) * 4], out[k], 4) == 0);
        }
    }

    free(rgba);

    for (i = 0; i < COUNT(bad); i++)
    {
        unsigned char old = file[bad[i].at];

        scenario = bad[i].name;
        file[bad[i].at] = (unsigned char)bad[i].value;
        write_file(file, bad[i].size);
        CHECK(port_bc7_read(path, SIDE, SIDE) == NULL);
        file[bad[i].at] = old;
    }

    scenario = "no file";
    remove(path);
    CHECK(port_bc7_read(path, SIDE, SIDE) == NULL);
}

int main(void)
{
    test_modes();
    test_no_mode();
    test_files();
    return 0;
}
