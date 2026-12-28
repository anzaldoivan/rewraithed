/*
 * The pictures of the world map, from the player's installation of Soul Reaver 1 & 2
 * Remastered. The painted map, the icons of the places, the glow and the frame make
 * one sheet of the port's own textures (port/textures.h). Called from port_world_map_ready
 * (world_map.c), one time.
 *
 * The four places that only -uncut has get icons of the same kind, a white sign on a black
 * disc. The Smokestack has the sign of Turel's banner, and Kain's Retreat that of the
 * Sanctuary. The Undercity has the one on its warp gate (warpgate_hooks.c), and the Spirit
 * Glyph its own.
 */
#include "common.h"
#include "bc7.h"
#include "lost_levels.h"
#include "port/textures.h"
#include "world_map.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

int port_has_flag(const char *name);
const uint16_t *port_warpgate_emblem(int which, int width, int height);    /* warpgate_hooks.c */

/* port/psycross/psyx_port.cpp */
void PsyX_PortSetExtTexture(int slot, const unsigned char *rgba, int width, int height);

#define SHEET_HEIGHT    (PORT_SHEET_TILE * PORT_SHEET_MOST_ROWS)
#define GATE_SIDE       126     /* the sign on the Undercity's gate: two halves of 63 rows */
#define SPIRIT_SIDE     256
#define BANNER_X        40      /* the part of the banner with the sign */
#define BANNER_Y        130
#define BANNER_WIDTH    160
#define BANNER_HEIGHT   310

enum { PAINTING, EFFECTS, FRAME, AREAS, GLYPHS, LARGE_GLYPHS, BANNER, PICTURES };

static const struct
{
    const char *path;
    int width, height;
} files[PICTURES] = {
    { "PIX\\MAP_EMPTY_HD.DDS", 1920, 1080 },
    { "TEX\\34006.DDS", 512, 512 },
    { "TEX\\34007.DDS", 512, 512 },
    { "TEX\\34008.DDS", 512, 512 },
    { "TEX\\34046.DDS", 512, 512 },
    { "TEX\\34002.DDS", 512, 512 },
    { "TEX\\BANNER_3_D.DDS", 512, 512 },
};

/* where the icons of retail's places are, in 4 x 4 cells */
static const struct
{
    unsigned char picture, cell;
} icons[PLACES_OF_RETAIL] = {
    { GLYPHS, 3 }, { AREAS, 7 }, { AREAS, 0 }, { AREAS, 1 }, { GLYPHS, 2 }, { AREAS, 12 },
    { GLYPHS, 1 }, { AREAS, 14 }, { AREAS, 4 }, { GLYPHS, 4 }, { AREAS, 2 }, { AREAS, 6 },
    { AREAS, 3 }, { GLYPHS, 0 }, { AREAS, 13 }, { AREAS, 10 }, { AREAS, 9 }, { AREAS, 8 },
};

const MapPiece port_world_map_glow = { 0, 1536, 256, 256 };
const MapPiece port_world_map_ray = { 256, 1536, 256, 256 };
const MapPiece port_world_map_panel[2] = { { 512, 1536, 252, 140 }, { 768, 1536, 252, 140 } };
const MapPiece port_world_map_arrow = { 0, 1792, 128, 64 };
const MapPiece port_world_map_line[2] = { { 256, 1792, 256, 20 }, { 512, 1792, 256, 20 } };

/* the pieces that are copied as they are: the corner in the picture */
static const struct
{
    const MapPiece *piece;
    unsigned char picture;
    short x, y;
} pieces[] = {
    { &port_world_map_glow, EFFECTS, 0, 0 },
    { &port_world_map_ray, EFFECTS, 256, 0 },
    { &port_world_map_arrow, EFFECTS, 0, 432 },
    { &port_world_map_panel[0], FRAME, 4, 2 },
    { &port_world_map_panel[1], FRAME, 256, 2 },
    { &port_world_map_line[0], FRAME, 0, 150 },
    { &port_world_map_line[1], FRAME, 256, 150 },
};

static unsigned char *pixel(unsigned char *rgba, int width, int x, int y)
{
    return rgba + ((((size_t)y * width) + x) * 4);
}

static void copy(unsigned char *sheet, const MapPiece *to, unsigned char *picture, int width, int x, int y)
{
    int row;

    for (row = 0; row < to->h; row++)
    {
        memcpy(pixel(sheet, PORT_SHEET_WIDTH, to->x, to->y + row), pixel(picture, width, x, y + row), (size_t)to->w * 4);
    }
}

static float clamp(float value)
{
    return (value < 0.0f) ? 0.0f : ((value > 1.0f) ? 1.0f : value);
}

/* The mean of the pixels of `in` below one of the smaller picture. `step`: bytes from a
 * pixel to the next. A pixel of `in` is newWidth x newHeight units, one of the smaller
 * picture is width x height. */
static int shrunk(const unsigned char *in, int width, int height, int step, int x, int y, int newWidth, int newHeight)
{
    int left = x * width, right = left + width, top = y * height, bottom = top + height;
    unsigned int sum = 0;
    int i, j;

    for (j = top / newHeight; j * newHeight < bottom; j++)
    {
        const unsigned char *row = in + ((size_t)j * width * step);
        unsigned int line = 0;

        for (i = left / newWidth; i * newWidth < right; i++)
        {
            line += row[i * step] * (MIN((i + 1) * newWidth, right) - MAX(i * newWidth, left));
        }

        sum += line * (MIN((j + 1) * newHeight, bottom) - MAX(j * newHeight, top));
    }

    return sum / (width * height);
}

/* The painting fills the screen, and is darker at the edges and below the list, so that
 * the words can be read. */
static void put_background(unsigned char *sheet, const unsigned char *painting)
{
    int light[MAP_BACKGROUND_SIZE];         /* of each column, of 4096 */
    int x, y, k;

    for (x = 0; x < MAP_BACKGROUND_SIZE; x++)
    {
        float across = (float)x * SCREEN_WIDTH / MAP_BACKGROUND_SIZE;

        light[x] = (int)(4096.0f * (1.0f - (0.86f * clamp(1.15f * (1.0f - clamp(across / 230.0f))))) *
            (0.6f + (0.4f * clamp((SCREEN_WIDTH - across) / 60.0f))));
    }

    for (y = 0; y < MAP_BACKGROUND_SIZE; y++)
    {
        float down = (float)y * SCREEN_HEIGHT / MAP_BACKGROUND_SIZE;
        int row = (int)(256.0f * (0.45f + (0.55f * clamp(down / 45.0f))) * (0.5f + (0.5f * clamp((SCREEN_HEIGHT - down) / 45.0f))));

        for (x = 0; x < MAP_BACKGROUND_SIZE; x++)
        {
            unsigned char *to = pixel(sheet, PORT_SHEET_WIDTH, x, y);

            for (k = 0; k < 3; k++)
            {
                to[k] = (unsigned char)((shrunk(painting + k, files[PAINTING].width, files[PAINTING].height, 4,
                    x, y, MAP_BACKGROUND_SIZE, MAP_BACKGROUND_SIZE) * light[x] * row) >> 20);
            }

            to[3] = 255;
        }
    }
}

/* An icon: a white sign (0 to 255, square) on a black disc with a white ring, `size`
 * wide. With `green` it has the look of the glyphs' icons. */
static void put_disc(unsigned char *sheet, int place, const unsigned char *sign, int side, int size, int green)
{
    static const float light[3] = { 214.0f, 255.0f, 200.0f }, dark[3] = { 40.0f, 170.0f, 60.0f };
    MapPiece at = port_world_map_icon(place);
    float middle = MAP_ICON_SIZE / 2.0f, radius = size / 2.0f, inner = radius * 0.94f;
    int across = (int)(2.0f * inner), first = (MAP_ICON_SIZE - across) / 2;
    int x, y, k;

    for (y = 0; y < MAP_ICON_SIZE; y++)
    {
        for (x = 0; x < MAP_ICON_SIZE; x++)
        {
            float distance = hypotf(x + 0.5f - middle, y + 0.5f - middle);
            float white = 1.0f - clamp(inner - distance + 0.5f), low = (float)y / (MAP_ICON_SIZE - 1);
            unsigned char *to = pixel(sheet, PORT_SHEET_WIDTH, at.x + x, at.y + y);

            if ((x >= first) && (x < first + across) && (y >= first) && (y < first + across))
            {
                white += (1.0f - white) * shrunk(sign, side, side, 1, x - first, y - first, across, across) / 255.0f;
            }

            for (k = 0; k < 3; k++)
            {
                to[k] = (unsigned char)(white * (green ? light[k] + ((dark[k] - light[k]) * low) : 255.0f));
            }

            to[3] = (unsigned char)(255.0f * clamp(radius - distance + 0.5f));
        }
    }
}

static int gray(const unsigned char *p)
{
    return (p[0] + p[1] + p[2]) / 3;
}

/* the sign is lighter than the round stone that it is on */
static void put_spirit(unsigned char *sheet, unsigned char *glyphs)
{
    static unsigned char sign[SPIRIT_SIDE * SPIRIT_SIDE];
    int i;

    for (i = 0; i < SPIRIT_SIDE * SPIRIT_SIDE; i++)
    {
        int x = i % SPIRIT_SIDE, y = i / SPIRIT_SIDE;
        float value = (gray(pixel(glyphs, 512, SPIRIT_SIDE + x, SPIRIT_SIDE + y)) / 255.0f) - 0.45f;
        float distance = hypotf(x - 127.5f, y - 127.5f) / 127.5f;

        sign[i] = (distance > 0.92f) ? 0 : (unsigned char)(255.0f * clamp(2.0f * value));
    }

    put_disc(sheet, PLACE_SPIRIT, sign, SPIRIT_SIDE, 48, 1);
}

static void put_retreat(unsigned char *sheet)
{
    static unsigned char sign[MAP_ICON_SIZE * MAP_ICON_SIZE];
    MapPiece from = port_world_map_icon(PLACE_SANCTUARY);
    int i;

    for (i = 0; i < MAP_ICON_SIZE * MAP_ICON_SIZE; i++)
    {
        const unsigned char *p = pixel(sheet, PORT_SHEET_WIDTH, from.x + (i % MAP_ICON_SIZE), from.y + (i / MAP_ICON_SIZE));

        sign[i] = (unsigned char)(gray(p) * p[3] / 255);
    }

    put_disc(sheet, PLACE_RETREAT, sign, MAP_ICON_SIZE, 64, 0);
}

/* The banner's sign is light on dark cloth. A pixel counts when most of those around it
 * are light, as some threads are light too. */
static int on_banner_sign(unsigned char *banner, int x, int y)
{
    int light = 0;
    int i;

    if ((x < 2) || (y < 2) || (x >= BANNER_WIDTH - 2) || (y >= BANNER_HEIGHT - 2))
    {
        return 0;
    }

    for (i = 0; i < 25; i++)
    {
        const unsigned char *p = pixel(banner, 512, BANNER_X + x - 2 + (i % 5), BANNER_Y + y - 2 + (i / 5));

        light += (p[0] > 58) && (p[1] > 58) && (p[2] > 58);
    }

    return light > 12;
}

static void put_smokestack(unsigned char *sheet, unsigned char *banner)
{
    static unsigned char sign[BANNER_HEIGHT * BANNER_HEIGHT];
    int left = BANNER_WIDTH, right = 0, top = BANNER_HEIGHT, bottom = 0;
    int side, i;

    for (i = 0; i < BANNER_WIDTH * BANNER_HEIGHT; i++)
    {
        int x = i % BANNER_WIDTH, y = i / BANNER_WIDTH;

        if (on_banner_sign(banner, x, y))
        {
            left = MIN(left, x);
            right = MAX(right, x);
            top = MIN(top, y);
            bottom = MAX(bottom, y);
        }
    }

    /* in the middle of a square that is a little higher than the sign */
    side = MAX(1, MIN(((bottom - top) * 100) / 92, BANNER_HEIGHT));

    for (i = 0; i < side * side; i++)
    {
        sign[i] = on_banner_sign(banner, (i % side) + ((left + right - side) / 2), (i / side) + ((top + bottom - side) / 2)) ? 255 : 0;
    }

    put_disc(sheet, PLACE_SMOKESTACK, sign, side, 64, 0);
}

/* The gate's sign is made of two pictures of 16 colours, the lower half and the upper one.
 * Each is drawn a second time mirrored. Without them the disc has no sign. */
static void put_undercity(unsigned char *sheet)
{
    static unsigned char sign[GATE_SIDE * GATE_SIDE];
    int half, x, y;

    for (half = 0; half < 2; half++)
    {
        const uint16_t *words = port_warpgate_emblem(half * 2, 16, GATE_SIDE / 2);
        const uint16_t *colors = port_warpgate_emblem((half * 2) + 1, 16, 1);

        for (y = 0; (words != NULL) && (colors != NULL) && (y < GATE_SIDE / 2); y++)
        {
            for (x = 0; x < GATE_SIDE / 2; x++)
            {
                int color = colors[(words[(y * 16) + (x / 4)] >> ((x & 3) * 4)) & 15];
                int light = (((color & 31) + ((color >> 5) & 31) + ((color >> 10) & 31)) * 8) / 3;
                unsigned char *row = sign + ((y + ((half == 0) ? GATE_SIDE / 2 : 0)) * GATE_SIDE);
                float distance = hypotf(x - 62.5f, y - ((half == 0) ? 0.0f : 62.0f)) / 63.0f;

                row[x] = row[GATE_SIDE - 1 - x] = ((light > 40) && (distance <= 0.9f)) ? 255 : 0;
            }
        }
    }

    put_disc(sheet, PLACE_UNDERCITY, sign, GATE_SIDE, 64, 0);
}

int port_world_map_read_pictures(void)
{
    char folder[260], path[300];
    unsigned char *picture[PICTURES] = { NULL };
    unsigned char *sheet = NULL;
    const char *missing = NULL;
    int i, made;

    if (!lost_levels_find_remaster(folder, sizeof(folder)))
    {
        printf("[rewraithed] world map: Soul Reaver 1 & 2 Remastered is not installed\n");
        return 0;
    }

    for (i = 0; (i < PICTURES) && (missing == NULL); i++)
    {
        snprintf(path, sizeof(path), "%s\\%s", folder, files[i].path);
        picture[i] = port_bc7_read(path, files[i].width, files[i].height);
        missing = (picture[i] == NULL) ? path : NULL;
    }

    if (missing == NULL)
    {
        sheet = (unsigned char *)calloc(PORT_SHEET_WIDTH * SHEET_HEIGHT, 4);
    }

    made = sheet != NULL;

    if (made)
    {
        put_background(sheet, picture[PAINTING]);

        for (i = 0; i < (int)ARRAY_COUNT(pieces); i++)
        {
            copy(sheet, pieces[i].piece, picture[pieces[i].picture], 512, pieces[i].x, pieces[i].y);
        }

        for (i = 0; i < PLACES_OF_RETAIL; i++)
        {
            MapPiece at = port_world_map_icon(i);

            copy(sheet, &at, picture[icons[i].picture], 512, (icons[i].cell % 4) * MAP_ICON_SIZE, (icons[i].cell / 4) * MAP_ICON_SIZE);
        }

        if (port_has_flag("-uncut"))
        {
            put_spirit(sheet, picture[LARGE_GLYPHS]);
            put_smokestack(sheet, picture[BANNER]);
            put_retreat(sheet);
            put_undercity(sheet);
        }

        PsyX_PortSetExtTexture(PORT_MAP_SLOT, sheet, PORT_SHEET_WIDTH, SHEET_HEIGHT);
    }
    else if (missing != NULL)
    {
        printf("[rewraithed] world map: %s is missing or not as expected\n", missing);
    }

    for (i = 0; i < PICTURES; i++)
    {
        free(picture[i]);
    }

    free(sheet);
    return made;
}
