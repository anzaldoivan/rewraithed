/*
 * The sheet of the world map (port/src/world_map_pictures.c), from invented pictures in an
 * invented installation. Each cell of 128 x 128 pixels has a colour of its own.
 */
#include "common.h"
#include "lost_levels.h"
#include "port/textures.h"
#include "world_map.h"
#include "../common/check.h"

#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { HEADER = 148, CELL = 128 };

typedef struct
{
    const char *name;
    int width, height, first;       /* the colour of its first cell */
} File;

static const File files[] =
{
    { "PIX/MAP_EMPTY_HD.DDS", 1920, 1080, 0 }, { "TEX/34006.DDS", 512, 512, 20 }, { "TEX/34007.DDS", 512, 512, 40 },
    { "TEX/34008.DDS", 512, 512, 60 }, { "TEX/34046.DDS", 512, 512, 80 }, { "TEX/34002.DDS", 512, 512, 100 },
    { "TEX/BANNER_3_D.DDS", 512, 512, 0 }
};

static char folder[] = "/tmp/world_map.XXXXXX";
static int installed, uncut, emblem;
static unsigned char *sheet;

int port_has_flag(const char *name) { return uncut && (strcmp(name, "-uncut") == 0); }

int lost_levels_find_remaster(char *out, size_t size)
{
    snprintf(out, size, "%s", folder);
    return installed;
}

/* the gate's sign: 16 words of 4 pixels each in 63 rows, all in colour 1 */
const uint16_t *port_warpgate_emblem(int which, int width, int height)
{
    static uint16_t words[16 * 63], colors[16] = { 0, 0x7FFF };

    CHECK((which < 4) && (width == 16) && (height == ((which % 2) ? 1 : 63)));
    memset(words, 0x11, sizeof(words));
    return !emblem ? NULL : (which % 2) ? colors : words;
}

void PsyX_PortSetExtTexture(int slot, const unsigned char *rgba, int width, int height)
{
    CHECK((slot == PORT_MAP_SLOT) && (width == PORT_SHEET_WIDTH) && (height == PORT_SHEET_TILE * PORT_SHEET_MOST_ROWS));
    CHECK((sheet = (unsigned char *)malloc((size_t)width * height * 4)) != NULL);
    memcpy(sheet, rgba, (size_t)width * height * 4);
}

/* One colour, of 0 to 127 for red. The block is of mode 5, with both ends the same. It has
 * 8 bits of mode and rotation, 7 for each end and channel, and 8 for each alpha. */
static void make_block(unsigned char block[16], int red, int rest, int alpha)
{
    const int values[8] = { red, red, rest, rest, rest, rest, alpha, alpha };
    int at = 8, i, k;

    memset(block, 0, 16);
    block[0] = 0x20;

    for (i = 0; i < 8; i++)
    {
        for (k = 0; k < ((i < 6) ? 7 : 8); k++, at++)
        {
            block[at / 8] |= ((values[i] >> k) & 1) << (at % 8);
        }
    }
}

/* `light`: all of it in this colour, or -1 for a colour of each cell */
static void write_file(const File *file, int light, int missing)
{
    static unsigned char data[HEADER + (1920 * 1080)];
    int size = HEADER + (file->width * file->height), i;
    char path[100];
    FILE *f;

    memset(data, 0, HEADER);
    memcpy(data, "DDS ", 4);
    memcpy(&data[84], "DX10", 4);
    data[12] = (unsigned char)file->height;
    data[13] = (unsigned char)(file->height >> 8);
    data[16] = (unsigned char)file->width;
    data[17] = (unsigned char)(file->width >> 8);
    data[128] = 98;

    for (i = 0; i < file->width * file->height / 16; i++)
    {
        int x = (i % (file->width / 4)) * 4 / CELL, y = (i / (file->width / 4)) * 4 / CELL;

        if ((light >= 0) && (i > 0))
        {
            memcpy(&data[HEADER + (i * 16)], &data[HEADER], 16);
        }
        else
        {
            make_block(&data[HEADER + (i * 16)], (light >= 0) ? light : file->first + (y * 4) + x, (light >= 0) ? light : 0, 200);
        }
    }

    snprintf(path, sizeof(path), "%s/%s", folder, file->name);
    CHECK(((f = fopen(path, "wb")) != NULL) && (fwrite(data, 1, (size_t)(size - missing), f) == (size_t)(size - missing)));
    fclose(f);
}

static int read_pictures(void)
{
    free(sheet);
    sheet = NULL;
    return port_world_map_read_pictures();
}

static const unsigned char *at(int x, int y) { return &sheet[((y * PORT_SHEET_WIDTH) + x) * 4]; }

/* the 7 bits of red that the pictures have: its cell */
static int cell(int x, int y) { return at(x, y)[0] >> 1; }

static const unsigned char *icon(int place, int x, int y)
{
    MapPiece piece = port_world_map_icon(place);

    return at(piece.x + x, piece.y + y);
}

/* a piece that comes from one place of a picture: its corners */
static void check_piece(const MapPiece *piece, int first, int x, int y)
{
    int i;

    for (i = 0; i < 4; i++)
    {
        int right = (i & 1) * (piece->w - 1), down = (i >> 1) * (piece->h - 1);

        CHECK(cell(piece->x + right, piece->y + down) == first + (((y + down) / CELL) * 4) + ((x + right) / CELL));
        CHECK(at(piece->x + right, piece->y + down)[3] == 200);
    }
}

static void test_sheet(void)
{
    int used[128] = { 0 };
    int i;

    scenario = "the pieces of retail";
    CHECK(read_pictures());

    for (i = 0; i < PLACES_OF_RETAIL; i++)
    {
        MapPiece piece = port_world_map_icon(i);
        int from = cell(piece.x, piece.y);

        check_piece(&piece, from, 0, 0);        /* one whole cell */
        CHECK((from >= 60) && (from < 100) && (used[from]++ == 0));
    }

    /* the picture of the places (60) has a spider and two empty cells, that of the glyphs (80) starts with Water */
    CHECK(!used[60 + 5] && !used[60 + 11] && !used[60 + 15]);
    CHECK((cell(port_world_map_icon(PLACE_WATER).x, port_world_map_icon(PLACE_WATER).y) == 80) &&
        (cell(port_world_map_icon(PLACE_FIRE).x, port_world_map_icon(PLACE_FIRE).y) == 82) &&
        (cell(port_world_map_icon(PLACE_LAKE).x, port_world_map_icon(PLACE_LAKE).y) == 60));

    check_piece(&port_world_map_glow, 20, 0, 0);
    check_piece(&port_world_map_ray, 20, 256, 0);
    check_piece(&port_world_map_arrow, 20, 0, 432);
    check_piece(&port_world_map_panel[0], 40, 4, 2);
    check_piece(&port_world_map_panel[1], 40, 256, 2);
    check_piece(&port_world_map_line[0], 40, 0, 150);
    check_piece(&port_world_map_line[1], 40, 256, 150);
    CHECK(icon(PLACE_SPIRIT, 64, 64)[3] == 0);

    scenario = "the painting is darker below the words and at the edges";
    CHECK((at(700, 500)[0] > 190) && (at(700, 500)[3] == 255));
    CHECK((at(60, 500)[0] < 60) && (at(700, 0)[0] < 110) && (at(700, 1023)[0] < 120) && (at(1023, 500)[0] < 130));

    for (i = 1; i < 460; i++)
    {
        CHECK(at(i, 500)[0] >= at(i - 1, 500)[0]);
    }
}

static void test_signs(void)
{
    static const int dark[] = { 0, 127 };
    int i;

    uncut = 1;

    for (emblem = 0; emblem < 2; emblem++)
    {
        scenario = emblem ? "the Undercity's sign" : "without the Undercity's sign the map stays";
        CHECK(read_pictures());
        CHECK((icon(PLACE_UNDERCITY, 64, 64)[0] == (emblem ? 255 : 0)) && (icon(PLACE_UNDERCITY, 64, 64)[3] == 255));
    }

    scenario = "a round disc with a ring";

    for (i = PLACES_OF_RETAIL; i < PLACES; i++)
    {
        CHECK((icon(i, 0, 0)[3] == 0) && (icon(i, 64, (i == PLACE_SPIRIT) ? 40 : 33)[1] > 200) && (icon(i, 64, 20)[3] == 0));
    }

    for (i = 0; i < 2; i++)
    {
        scenario = i ? "a banner without cloth" : "a banner without a sign";
        write_file(&files[6], dark[i], 0);
        CHECK(read_pictures());
        CHECK(icon(PLACE_SMOKESTACK, 64, 64)[0] == (i ? 255 : 0));
    }
}

static void test_missing(void)
{
    int i;

    for (i = 0; i < COUNT(files); i += COUNT(files) - 1)
    {
        scenario = files[i].name;
        write_file(&files[i], 100, 1);
        CHECK(!read_pictures() && (sheet == NULL));
        write_file(&files[i], 100, 0);
    }

    scenario = "no installation";
    installed = 0;
    CHECK(!read_pictures() && (sheet == NULL));
}

int main(void)
{
    char path[100];
    int i;

    scenario = "the files";
    CHECK(mkdtemp(folder) != NULL);
    snprintf(path, sizeof(path), "%s/PIX", folder);
    CHECK(mkdir(path, 0700) == 0);
    snprintf(path, sizeof(path), "%s/TEX", folder);
    CHECK(mkdir(path, 0700) == 0);
    installed = 1;

    for (i = 0; i < COUNT(files); i++)
    {
        write_file(&files[i], (i == 0) ? 100 : -1, 0);
    }

    test_sheet();
    test_signs();
    test_missing();
    free(sheet);

    for (i = 0; i < COUNT(files); i++)
    {
        snprintf(path, sizeof(path), "%s/%s", folder, files[i].name);
        remove(path);
    }

    for (i = 0; i < 2; i++)
    {
        snprintf(path, sizeof(path), "%s/%s", folder, i ? "TEX" : "PIX");
        rmdir(path);
    }

    rmdir(folder);
    return 0;
}
