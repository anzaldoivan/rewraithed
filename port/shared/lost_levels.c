/*
 * The Lost Levels (lost_levels.h): finding the Remaster, converting its
 * areas, and the list of levels.
 *
 * The converter is tools/lost_levels/ll_area.py in C, step for step:
 *   - each unit's texture entries point into the Remaster's pages (the clut
 *     field is the page number); the boxes they cover on a page are merged
 *     per unit into regions, and regions with the same pixels are kept once;
 *   - a region is 4-bit if it has up to 16 colours, 8-bit up to 256, else
 *     16-bit; one that doesn't fit gets fewer colours (median cut);
 *   - one layout is made for a group of units: a region goes where it is
 *     free in the block of every unit that uses it (and, where there is
 *     room, of their neighbours, which draw it through a doorway); colour
 *     tables are shared where their colours fit;
 *   - each unit's .drm gets its entries pointing there, its .crm the block.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "defiance_level.h"
#include "game_folders.h"
#include "lost_levels.h"

#define INDEX_NAME      "index.txt"
#define INDEX_VERSION   22      /* 2: the Undercity's warp gate room, 3: its pads, 6: the Water Forge (-uncut), 7: its unit ID, 8: objects drawing from their unit's textures, 9: the forge's script objects' unit, 10: its music and trigger, 11: aluka14's music part, 12: its trigger's ability bit, 13: Raziel's light there, 14: aluka47's music part, voice 395, 15: the forge's health recharger and portal, 16: in its object list, 17: new intros' UniqueIDs from NEW_UNIQUE_ID, 18: the Sunlight Forge's textures in conecte1's block (-uncut), 19: its light, music, recharger and portal, 20: its voice and condition, the recharger off the step, 21: its scene's camera, 22: the Retreat's warp gate room, the gate rooms' stones and what is next to them */

/* UniqueIDs are the whole game's: a script finds an instance by it in every
 * loaded unit, so an intro this conversion adds takes one no unit uses. The
 * disc's go up to 6445, the prototypes' units' to 1433, and the instances
 * born in play start at 8192 (GlobalSave->CurrentBirthID). 6450 on (mod_files.c's
 * -uncut huba16 recharger has 6453, the Sunlight Forge's intros 6454 to 6461:
 * SUNLIGHT_IDS, uncut_forges.c). A save remembers the dead only up to 6655
 * (SAVE_SetDeadDeadBit). */
#define NEW_UNIQUE_ID   6450    /* undrct23's far gate pad; the Water Forge's recharger and portal 6451, 6452 */

const LostLevel lost_levels[LOST_LEVEL_COUNT] = {
    { "Undercity", "Main Chamber", "undrct1" },
    { "Undercity", "Warp Gate", "undrct23" },
    { "Undercity", "Priestess' Boss Room", "undrct17" },
    { "Smokestack", "Entrance", "mrlock6" },
    { "Smokestack", "Interior", "lair2" },
    { "Smokestack", "Turel's Audience Chamber", "lair9" },
    { "Retreat", "Entrance", "treat14" },
    { "Retreat", "Throne Room", "retreat2" },
    { "Retreat", "Pinnacle", "retreat6" },
    { "Forges", "Water Forge", "aluka13" },
    { "Forges", "Sound Forge", "cathy44" },
    { "Forges", "Sunlight Forge", "forge6" },
    { "Forges", "Fire Forge", "huba12" },
    { "Forges", "Spirit Forge", "city4" },
    { "Defiance", "Cathedral Pinnacle", DEFIANCE_UNIT },     /* from Defiance Remastered (defiance_level.h) */
};

const LostLevel *lost_level_by_unit(const char *unit)
{
    int i;

    for (i = 0; i < LOST_LEVEL_COUNT; i++)
    {
        if (_stricmp(lost_levels[i].unit, unit) == 0)
        {
            return &lost_levels[i];
        }
    }

    return NULL;
}

/* The units converted together (one layout each), as the Remaster's AREA
 * folder has them. The Remaster's city4 is the Spirit Forge's, not the
 * disc's (which it replaces while the Lost Levels are on); its Stone Forge
 * (nightb7) has no unit in the AREA folder. */
static const char *const group_undercity[] = { "UNDRCT\\BIN\\*.PCM", NULL };
static const char *const group_smokestack[] = { "LAIR\\BIN\\*.PCM", "MRLOCK\\BIN\\*.PCM", NULL };
static const char *const group_retreat[] = { "RETREAT\\BIN\\*.PCM", "TREAT\\BIN\\*.PCM", NULL };
static const char *const group_forges[] = { "ALUKA\\BIN\\ALUKA13.PCM", "CATHY\\BIN\\CATHY44.PCM",
    "FORGE\\BIN\\FORGE6.PCM", "HUBA\\BIN\\HUBA12.PCM", "CITY\\BIN\\CITY4.PCM", NULL };

static const struct { const char *name; const char *const *files; } groups[] = {
    { "Undercity", group_undercity },
    { "Smokestack", group_smokestack },
    { "Retreat", group_retreat },
    { "Forges", group_forges },
};

/* a new unit borrows this unit's bigfile directory (units.txt) */
#define BORROWED_UNIT "city4"

/* --- small helpers --- */

static void say(LostLevelsProgress progress, void *ctx, const char *format, ...)
{
    char text[512];
    va_list args;

    if (progress == NULL)
    {
        return;
    }

    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    progress(ctx, text);
}

static void append(char *report, size_t size, const char *format, ...)
{
    size_t used;
    va_list args;

    if ((report == NULL) || (size == 0))
    {
        return;
    }

    used = strlen(report);

    if (used + 1 >= size)
    {
        return;
    }

    va_start(args, format);
    vsnprintf(report + used, size - used, format, args);
    va_end(args);
}

static unsigned char *read_whole(const char *path, long *size)
{
    FILE *f = fopen(path, "rb");
    unsigned char *data;
    long n;

    if (f == NULL)
    {
        return NULL;
    }

    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    data = (unsigned char *)malloc((size_t)(n > 0 ? n : 1));

    if ((data != NULL) && (fread(data, 1, (size_t)n, f) != (size_t)n))
    {
        free(data);
        data = NULL;
    }

    fclose(f);
    *size = n;

    return data;
}

static void make_folders(const char *path)
{
    char p[MAX_PATH];
    char *s;

    snprintf(p, sizeof(p), "%s", path);

    for (s = p + 3; *s != '\0'; s++)
    {
        if (*s == '\\')
        {
            *s = '\0';
            CreateDirectoryA(p, NULL);
            *s = '\\';
        }
    }
}

static int write_file(const char *path, const void *a, size_t aSize, const void *b, size_t bSize)
{
    FILE *f;
    int ok;

    make_folders(path);
    f = fopen(path, "wb");

    if (f == NULL)
    {
        return 0;
    }

    ok = (fwrite(a, 1, aSize, f) == aSize) && ((bSize == 0) || (fwrite(b, 1, bSize, f) == bSize));
    ok = (fclose(f) == 0) && ok;

    return ok;
}

static uint32_t le32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int popcount64(uint64_t v)
{
    int n = 0;

    while (v != 0)
    {
        v &= v - 1;
        n++;
    }

    return n;
}

/* --- folders --- */

void lost_levels_folder(char *out, size_t size)
{
    char exe[MAX_PATH];
    char *slash;
    DWORD n = GetModuleFileNameA(NULL, exe, sizeof(exe));

    if ((n == 0) || (n >= sizeof(exe)))
    {
        snprintf(out, size, "lost");
        return;
    }

    slash = strrchr(exe, '\\');

    if (slash != NULL)
    {
        *slash = '\0';
    }

    snprintf(out, size, "%s\\lost", exe);
}

/* the version the Lost Levels were converted with, 0 if they weren't */
static int lost_levels_version(void)
{
    char path[MAX_PATH];
    char line[64];
    int version = 0;
    FILE *f;

    lost_levels_folder(path, sizeof(path));
    strncat(path, "\\" INDEX_NAME, sizeof(path) - strlen(path) - 1);
    f = fopen(path, "r");

    if (f == NULL)
    {
        return 0;
    }

    while (fgets(line, sizeof(line), f) != NULL)
    {
        sscanf(line, "version %d", &version);
    }

    fclose(f);

    return version;
}

int lost_levels_ready(void)
{
    return lost_levels_version() == INDEX_VERSION;
}

static int has_file(const char *folder, const char *name)
{
    char path[MAX_PATH];

    snprintf(path, sizeof(path), "%s\\%s", folder, name);

    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

int lost_levels_check_remaster(const char *folder, char *out, size_t size)
{
    char sub[MAX_PATH];

    if (has_file(folder, "TEXTURES.BIG") && has_file(folder, "AREA"))
    {
        snprintf(out, size, "%s", folder);
        return 1;
    }

    snprintf(sub, sizeof(sub), "%s\\1", folder);

    if (has_file(sub, "TEXTURES.BIG") && has_file(sub, "AREA"))
    {
        snprintf(out, size, "%s", sub);
        return 1;
    }

    return 0;
}

/* a Steam library: "<library>\steamapps\common\Soul Reaver I-II\1" */
static int check_library(const char *library, char *out, size_t size)
{
    char folder[MAX_PATH];

    snprintf(folder, sizeof(folder), "%s\\steamapps\\common\\Soul Reaver I-II", library);

    return lost_levels_check_remaster(folder, out, size);
}

/* calls `check` with Steam's libraries (its own folder, then the others in
 * libraryfolders.vdf) until one says 1 */
typedef int (*LibraryCheck)(const char *library, const void *ctx, char *out, size_t size);

static int steam_search(LibraryCheck check, const void *ctx, char *out, size_t size)
{
    static const struct { HKEY root; const char *key; const char *value; } places[] = {
        { HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath" },
        { HKEY_LOCAL_MACHINE, "SOFTWARE\\WOW6432Node\\Valve\\Steam", "InstallPath" },
        { HKEY_LOCAL_MACHINE, "SOFTWARE\\Valve\\Steam", "InstallPath" },
    };
    int p;

    for (p = 0; p < (int)(sizeof(places) / sizeof(places[0])); p++)
    {
        char steam[MAX_PATH];
        char vdf[MAX_PATH];
        char line[1024];
        DWORD n = sizeof(steam);
        FILE *f;
        char *c;

        if (RegGetValueA(places[p].root, places[p].key, places[p].value, RRF_RT_REG_SZ, NULL, steam, &n) != ERROR_SUCCESS)
        {
            continue;
        }

        for (c = steam; *c != '\0'; c++)
        {
            if (*c == '/')
            {
                *c = '\\';
            }
        }

        if (check(steam, ctx, out, size))
        {
            return 1;
        }

        /* the other libraries: "path"		"D:\\SteamLibrary" */
        snprintf(vdf, sizeof(vdf), "%s\\steamapps\\libraryfolders.vdf", steam);
        f = fopen(vdf, "r");

        while ((f != NULL) && (fgets(line, sizeof(line), f) != NULL))
        {
            char library[MAX_PATH];
            char *q = strstr(line, "\"path\"");
            size_t k = 0;

            if (q == NULL)
            {
                continue;
            }

            q = strchr(q + 6, '"');

            if (q == NULL)
            {
                continue;
            }

            for (q++; (*q != '\0') && (*q != '"') && (k + 1 < sizeof(library)); q++)
            {
                if ((q[0] == '\\') && (q[1] == '\\'))
                {
                    q++;
                }

                library[k++] = *q;
            }

            library[k] = '\0';

            if (check(library, ctx, out, size))
            {
                fclose(f);
                return 1;
            }
        }

        if (f != NULL)
        {
            fclose(f);
        }
    }

    return 0;
}

static int remaster_library(const char *library, const void *ctx, char *out, size_t size)
{
    (void)ctx;
    return check_library(library, out, size);
}

int lost_levels_find_remaster(char *out, size_t size)
{
    char folder[FOLDER_PATH];

    game_folder(FOLDER_REMASTER, folder, sizeof(folder));

    return lost_levels_check_remaster(folder, out, size) || steam_search(remaster_library, NULL, out, size);
}

/* ctx: { folder under steamapps\common, a file it has } */
static int game_library(const char *library, const void *ctx, char *out, size_t size)
{
    const char *const *want = (const char *const *)ctx;
    char folder[MAX_PATH];

    snprintf(folder, sizeof(folder), "%s\\steamapps\\common\\%s", library, want[0]);

    if (!has_file(folder, want[1]))
    {
        return 0;
    }

    snprintf(out, size, "%s", folder);
    return 1;
}

int lost_levels_find_steam_game(const char *common, const char *file, char *out, size_t size)
{
    const char *want[2] = { common, file };

    return steam_search(game_library, want, out, size);
}

/* --- the Remaster's texture pages --- */

#define PAGE_PIXELS     (256 * 256)
#define MAX_PAGES       4096

static const char *const page_files[] = { "TEXTURES.BIG", "MOVIES.BIG", "BONUS.BIG", "E3.BIG" };
static uint16_t *pages[MAX_PAGES];
static char remaster_dir[MAX_PATH];

/* As the Remaster finds a page: through those files in that order, each
 * header's page count (16 bits at +2); past a file, the number drops by its
 * count less 2. Red and blue are swapped: the Remaster's pages have red in
 * the top bits (1-5-5-5), the PSX in the bottom ones. */
static const uint16_t *page(int n)
{
    int i = n;
    int f;

    if ((n < 0) || (n >= MAX_PAGES))
    {
        return NULL;
    }

    if (pages[n] != NULL)
    {
        return pages[n];
    }

    for (f = 0; f < (int)(sizeof(page_files) / sizeof(page_files[0])); f++)
    {
        char path[MAX_PATH];
        unsigned char head[4];
        FILE *file;
        int count;

        snprintf(path, sizeof(path), "%s\\%s", remaster_dir, page_files[f]);
        file = fopen(path, "rb");

        if (file == NULL)
        {
            return NULL;
        }

        if (fread(head, 1, 4, file) != 4)
        {
            fclose(file);
            return NULL;
        }

        count = head[2] | (head[3] << 8);

        if (i < count)
        {
            unsigned char *raw = (unsigned char *)malloc(PAGE_PIXELS * 2);
            uint16_t *px = (uint16_t *)malloc(PAGE_PIXELS * 2);
            int k;

            if ((raw == NULL) || (px == NULL) || (_fseeki64(file, 4096 + (__int64)i * PAGE_PIXELS * 2, SEEK_SET) != 0) ||
                (fread(raw, 1, PAGE_PIXELS * 2, file) != PAGE_PIXELS * 2))
            {
                free(raw);
                free(px);
                fclose(file);
                return NULL;
            }

            for (k = 0; k < PAGE_PIXELS; k++)
            {
                uint16_t c = (uint16_t)(raw[k * 2] | (raw[k * 2 + 1] << 8));

                px[k] = (uint16_t)((c & 0x83E0) | ((c & 31) << 10) | ((c >> 10) & 31));
            }

            free(raw);
            fclose(file);
            pages[n] = px;
            return px;
        }

        fclose(file);
        i -= count - 2;
    }

    return NULL;
}

static void free_pages(void)
{
    int i;

    for (i = 0; i < MAX_PAGES; i++)
    {
        free(pages[i]);
        pages[i] = NULL;
    }
}

/* --- units and regions --- */

#define BLOCK_W         512
#define BLOCK_H         256
#define BLOCK_WORDS     (BLOCK_W / 64)
#define MAX_UNITS       64
#define UNIT_NAME       16

typedef struct Region Region;
typedef struct Table Table;

typedef struct
{
    long off;               /* in the unit's body */
    int page;
    int tpage;
    int us[3];
    int vs[3];
    int box[4];             /* x0 y0 x1 y1 on the page */
    Region *region;
    int regionBox[4];       /* the unit's merged box it is part of */
    int done;               /* pointed already (the gate room's, prepare_gate) */
    unsigned char *at;      /* its bytes when not in the unit's body (an object's, add_objects) */
} Entry;

typedef struct
{
    char name[UNIT_NAME];
    unsigned char *data;
    long size;
    long body;
    uint32_t terrain;
    uint32_t ani;
    uint64_t neighbours;
    uint64_t neighbourOf;   /* the units that have this one as a neighbour */
    Entry *entries;
    int entryCount;
    char path[MAX_PATH];    /* where it goes, from lost\ */
} Unit;

struct Region
{
    uint16_t *pix;          /* tw x th */
    int tw, th, pw;
    int mode;               /* 0 4-bit, 1 8-bit, 2 16-bit */
    uint16_t *colours;      /* sorted */
    int colourCount;
    uint64_t users;
    uint64_t blocks;
    int atX, atY;
    Table *table;
    int clutX, clutY;
    int index;              /* for steady sorting */
    unsigned long hash;
};

struct Table
{
    int mode;
    uint16_t colours[256];
    int count;
    uint64_t blocks;
    uint64_t own;
    int atX, atY;
    int index;
};

typedef struct
{
    Unit units[MAX_UNITS];
    int unitCount;
    Region **regions;
    int regionCount;
    Table *tables;
    int tableCount;
    uint64_t (*occupied)[BLOCK_H][BLOCK_WORDS];
    char error[256];
    /* the Undercity's warp gate room (prepare_gate): its unit, its block
     * as it starts, and the places taken in it before the layout */
    int gateUnit;
    uint16_t *gateImage;
    uint64_t (*preset)[BLOCK_H][BLOCK_WORDS];
    /* the objects its units place that draw from their unit's textures
     * (add_objects), written beside the units */
    struct
    {
        char name[UNIT_NAME];
        unsigned char *data;
        long size;
    } objects[32];
    int objectCount;
} Group;

static int compare_u16(const void *a, const void *b)
{
    return (int)*(const uint16_t *)a - (int)*(const uint16_t *)b;
}

/* the region's sorted colours, from its pixels */
static void region_colours(Region *r)
{
    int n = r->tw * r->th;
    uint16_t *s = (uint16_t *)malloc((size_t)n * 2);
    int i;
    int k = 0;

    memcpy(s, r->pix, (size_t)n * 2);
    qsort(s, (size_t)n, 2, compare_u16);

    for (i = 0; i < n; i++)
    {
        if ((k == 0) || (s[k - 1] != s[i]))
        {
            s[k++] = s[i];
        }
    }

    free(r->colours);
    r->colours = s;
    r->colourCount = k;
}

static int per_word(int mode)
{
    return (mode == 0) ? 4 : ((mode == 1) ? 2 : 1);
}

/* a texture entry (TextureFT3, or an object's TextureMT3: the same first
 * 12 bytes): its corners and the box they cover on their page */
static void read_entry(Entry *e, const unsigned char *p)
{
    int k;

    e->us[0] = p[0];
    e->vs[0] = p[1];
    e->page = (p[2] | (p[3] << 8)) & 0x1FFF;
    e->us[1] = p[4];
    e->vs[1] = p[5];
    e->tpage = p[6] | (p[7] << 8);
    e->us[2] = p[8];
    e->vs[2] = p[9];
    e->box[0] = e->box[2] = e->us[0];
    e->box[1] = e->box[3] = e->vs[0];

    for (k = 1; k < 3; k++)
    {
        e->box[0] = min(e->box[0], e->us[k]);
        e->box[1] = min(e->box[1], e->vs[k]);
        e->box[2] = max(e->box[2], e->us[k]);
        e->box[3] = max(e->box[3], e->vs[k]);
    }
}

static unsigned char *entry_bytes(Unit *u, const Entry *e)
{
    return (e->at != NULL) ? e->at : u->data + u->body + e->off;
}

static int load_unit(Group *g, const char *file)
{
    Unit *u = &g->units[g->unitCount];
    const char *base = strrchr(file, '\\');
    uint32_t n, su, texStart, texEnd, off;
    int i;
    size_t len;

    memset(u, 0, sizeof(*u));
    base = (base != NULL) ? base + 1 : file;
    len = strcspn(base, ".");

    if (len >= UNIT_NAME)
    {
        return 0;
    }

    memcpy(u->name, base, len);
    _strlwr(u->name);
    u->data = read_whole(file, &u->size);

    if ((u->data == NULL) || (u->size < 16))
    {
        free(u->data);
        return 0;
    }

    n = le32(u->data);
    u->body = (long)(((n + 512) / 512) * 512 * 4);

    if (u->body + 0x100 > u->size)
    {
        free(u->data);
        return 0;
    }

    u->terrain = le32(u->data + u->body);
    u->ani = le32(u->data + u->body + u->terrain + 0x28);
    su = le32(u->data + u->body + u->terrain + 0x30);
    texStart = le32(u->data + u->body + u->terrain + 0x34);
    texEnd = le32(u->data + u->body + u->terrain + 0x38);

    /* the neighbours come from the StreamUnitPortals, in link_neighbours */
    (void)su;

    u->entryCount = (texEnd > texStart) ? (int)((texEnd - texStart) / 12) : 0;
    u->entries = (Entry *)calloc((size_t)(u->entryCount > 0 ? u->entryCount : 1), sizeof(Entry));

    for (i = 0, off = texStart; i < u->entryCount; i++, off += 12)
    {
        u->entries[i].off = (long)off;
        read_entry(&u->entries[i], u->data + u->body + off);
    }

    {
        const char *area_end = u->name + strcspn(u->name, "0123456789");

        snprintf(u->path, sizeof(u->path), "kain2\\area\\%.*s\\bin\\%s", (int)(area_end - u->name), u->name, u->name);
    }

    g->unitCount++;

    return 1;
}

static void link_neighbours(Group *g)
{
    int a;

    for (a = 0; a < g->unitCount; a++)
    {
        Unit *u = &g->units[a];
        uint32_t su = le32(u->data + u->body + u->terrain + 0x30);
        int count = (int)le32(u->data + u->body + su);
        int i;

        for (i = 0; i < count; i++)
        {
            char name[17];
            const unsigned char *raw = u->data + u->body + su + 4 + i * 0x5C;
            int b;

            if (u->body + (long)su + 4 + (long)(i + 1) * 0x5C > u->size)
            {
                break;
            }

            memcpy(name, raw, 16);
            name[16] = '\0';
            name[strcspn(name, ",")] = '\0';
            _strlwr(name);

            for (b = 0; b < g->unitCount; b++)
            {
                if ((b != a) && (strcmp(g->units[b].name, name) == 0))
                {
                    u->neighbours |= (uint64_t)1 << b;
                }
            }
        }
    }

    for (a = 0; a < g->unitCount; a++)
    {
        int b;

        for (b = 0; b < g->unitCount; b++)
        {
            if (g->units[b].neighbours & ((uint64_t)1 << a))
            {
                g->units[a].neighbourOf |= (uint64_t)1 << b;
            }
        }
    }
}

static unsigned long hash_pixels(const uint16_t *pix, int n, int tw, int th)
{
    uint32_t h = 2166136261u ^ (unsigned long)(tw * 977 + th);
    int i;

    for (i = 0; i < n; i++)
    {
        h = (h ^ pix[i]) * 16777619u;
    }

    return h;
}

/* regions per unit (overlapping boxes on one page merged), the same pixels
 * kept once */
static int make_regions(Group *g)
{
    int capacity = 1024;
    int a;

    g->regions = (Region **)malloc(sizeof(Region *) * (size_t)capacity);

    for (a = 0; a < g->unitCount; a++)
    {
        Unit *u = &g->units[a];
        /* local regions: a box on a page; an entry's box joins every one it
         * overlaps (they become one, the last) */
        typedef struct { int box[4]; int page; int alive; } Local;
        Local *loc = (Local *)malloc(sizeof(Local) * (size_t)(u->entryCount + 1));
        int *of = (int *)malloc(sizeof(int) * (size_t)(u->entryCount + 1));
        int localCount = 0;
        int i, l;

        for (i = 0; i < u->entryCount; i++)
        {
            Entry *e = &u->entries[i];
            int b[4] = { e->box[0], e->box[1], e->box[2], e->box[3] };
            int merged = 1;

            if (e->done)
            {
                of[i] = -1;
                continue;
            }

            while (merged)
            {
                merged = 0;

                for (l = 0; l < localCount; l++)
                {
                    int *o = loc[l].box;
                    int k;

                    if (!loc[l].alive || (loc[l].page != e->page) || (b[2] < o[0]) || (o[2] < b[0]) || (b[3] < o[1]) || (o[3] < b[1]))
                    {
                        continue;
                    }

                    b[0] = min(b[0], o[0]);
                    b[1] = min(b[1], o[1]);
                    b[2] = max(b[2], o[2]);
                    b[3] = max(b[3], o[3]);
                    loc[l].alive = 0;

                    for (k = 0; k < i; k++)
                    {
                        if (of[k] == l)
                        {
                            of[k] = localCount;
                        }
                    }

                    merged = 1;
                    break;
                }
            }

            memcpy(loc[localCount].box, b, sizeof(b));
            loc[localCount].page = e->page;
            loc[localCount].alive = 1;
            of[i] = localCount++;
        }

        for (l = 0; l < localCount; l++)
        {
            const int *box = loc[l].box;
            const uint16_t *px = loc[l].alive ? page(loc[l].page) : NULL;
            int x0 = box[0], y0 = box[1], x1 = box[2], y1 = box[3];
            int tw = x1 - x0 + 1, th = y1 - y0 + 1;
            uint16_t *pix;
            unsigned long h;
            Region *r = NULL;
            int y, k;

            if (!loc[l].alive)
            {
                continue;
            }

            if (px == NULL)
            {
                snprintf(g->error, sizeof(g->error), "%s: texture page %d is missing", u->name, loc[l].page);
                free(loc);
                free(of);
                return 0;
            }

            pix = (uint16_t *)malloc((size_t)tw * th * 2);

            for (y = 0; y < th; y++)
            {
                memcpy(pix + y * tw, px + (y0 + y) * 256 + x0, (size_t)tw * 2);
            }

            h = hash_pixels(pix, tw * th, tw, th);

            for (k = 0; k < g->regionCount; k++)
            {
                Region *c = g->regions[k];

                if ((c->hash == h) && (c->tw == tw) && (c->th == th) && (memcmp(c->pix, pix, (size_t)tw * th * 2) == 0))
                {
                    r = c;
                    break;
                }
            }

            if (r == NULL)
            {
                r = (Region *)calloc(1, sizeof(Region));
                r->pix = pix;
                r->tw = tw;
                r->th = th;
                r->hash = h;
                region_colours(r);
                r->mode = (r->colourCount <= 16) ? 0 : ((r->colourCount <= 256) ? 1 : 2);
                r->pw = (tw + per_word(r->mode) - 1) / per_word(r->mode);
                r->index = g->regionCount;

                if (g->regionCount == capacity)
                {
                    capacity *= 2;
                    g->regions = (Region **)realloc(g->regions, sizeof(Region *) * (size_t)capacity);
                }

                g->regions[g->regionCount++] = r;
            }
            else
            {
                free(pix);
            }

            r->users |= (uint64_t)1 << a;

            for (i = 0; i < u->entryCount; i++)
            {
                if (of[i] == l)
                {
                    u->entries[i].region = r;
                    memcpy(u->entries[i].regionBox, box, sizeof(int[4]));
                }
            }
        }

        free(loc);
        free(of);
    }

    return 1;
}

/* --- fewer colours: median cut --- */

typedef struct
{
    uint16_t c;
    int count;
} ColourCount;

static int sort_channel;

static int channel(uint16_t c, int ch)
{
    return (c >> (ch * 5)) & 31;
}

static int compare_channel(const void *a, const void *b)
{
    const ColourCount *x = (const ColourCount *)a;
    const ColourCount *y = (const ColourCount *)b;
    int d = channel(x->c, sort_channel) - channel(y->c, sort_channel);

    return (d != 0) ? d : ((int)x->c - (int)y->c);
}

/* the region's colours down to `k` (16 or 256), its mode one step down */
static void reduce(Region *r)
{
    int n = r->tw * r->th;
    int k = (r->mode == 2) ? 256 : 16;
    ColourCount *cols = (ColourCount *)malloc(sizeof(ColourCount) * (size_t)(r->colourCount + 1));
    int colCount = 0;
    int keep0 = 0;
    /* boxes: ranges [start, end) of cols */
    int (*boxes)[2] = (int (*)[2])malloc(sizeof(int[2]) * (size_t)(k + 1));
    int boxCount = 0;
    uint16_t *to_value;
    int i, b;

    for (i = 0; i < r->colourCount; i++)
    {
        if (r->colours[i] == 0)
        {
            keep0 = 1;
            continue;
        }

        cols[colCount].c = r->colours[i];
        cols[colCount].count = 0;
        colCount++;
    }

    for (i = 0; i < n; i++)
    {
        uint16_t c = r->pix[i];
        int lo = 0, hi = colCount - 1;

        if (c == 0)
        {
            continue;
        }

        while (lo < hi)
        {
            int mid = (lo + hi) / 2;

            if (cols[mid].c < c)
            {
                lo = mid + 1;
            }
            else
            {
                hi = mid;
            }
        }

        cols[lo].count++;
    }

    if (keep0)
    {
        k--;
    }

    boxes[0][0] = 0;
    boxes[0][1] = colCount;
    boxCount = 1;

    while (boxCount < k)
    {
        long long bestScore = -1;
        int best = -1;
        int bestCh = 0;

        for (b = 0; b < boxCount; b++)
        {
            int lo[3] = { 31, 31, 31 }, hi[3] = { 0, 0, 0 };
            long long total = 0;
            int ch, range = 0, rangeCh = 0;

            if (boxes[b][1] - boxes[b][0] < 2)
            {
                continue;
            }

            for (i = boxes[b][0]; i < boxes[b][1]; i++)
            {
                for (ch = 0; ch < 3; ch++)
                {
                    lo[ch] = min(lo[ch], channel(cols[i].c, ch));
                    hi[ch] = max(hi[ch], channel(cols[i].c, ch));
                }

                total += cols[i].count;
            }

            for (ch = 0; ch < 3; ch++)
            {
                if (hi[ch] - lo[ch] > range)
                {
                    range = hi[ch] - lo[ch];
                    rangeCh = ch;
                }
            }

            if ((long long)range * total > bestScore)
            {
                bestScore = (long long)range * total;
                best = b;
                bestCh = rangeCh;
            }
        }

        if ((best < 0) || (bestScore == 0))
        {
            break;
        }

        {
            int s = boxes[best][0], e = boxes[best][1];
            long long total = 0, acc = 0;
            int cut;

            sort_channel = bestCh;
            qsort(cols + s, (size_t)(e - s), sizeof(ColourCount), compare_channel);

            for (i = s; i < e; i++)
            {
                total += cols[i].count;
            }

            for (cut = s + 1; cut < e; cut++)
            {
                acc += cols[cut - 1].count;

                if (acc * 2 >= total)
                {
                    break;
                }
            }

            if (cut >= e)
            {
                cut = e - 1;
            }

            boxes[best][1] = cut;
            boxes[boxCount][0] = cut;
            boxes[boxCount][1] = e;
            boxCount++;
        }
    }

    /* each colour's replacement: its box's average, weighted by pixels;
     * to_value is indexed by the colour (all 65536) */
    to_value = (uint16_t *)calloc(65536, sizeof(uint16_t));

    for (b = 0; b < boxCount; b++)
    {
        long long w = 0, sum[3] = { 0, 0, 0 }, stp = 0;
        uint16_t rep;
        int ch;

        for (i = boxes[b][0]; i < boxes[b][1]; i++)
        {
            w += cols[i].count;
            stp += (cols[i].c & 0x8000) ? cols[i].count : 0;

            for (ch = 0; ch < 3; ch++)
            {
                sum[ch] += (long long)channel(cols[i].c, ch) * cols[i].count;
            }
        }

        if (w == 0)
        {
            w = 1;
        }

        rep = (uint16_t)(((stp * 2 > w) ? 0x8000 : 0) |
            (int)((sum[0] + w / 2) / w) | ((int)((sum[1] + w / 2) / w) << 5) | ((int)((sum[2] + w / 2) / w) << 10));

        if (rep == 0)
        {
            rep = 0x8000;       /* black, not transparent */
        }

        for (i = boxes[b][0]; i < boxes[b][1]; i++)
        {
            to_value[cols[i].c] = rep;
        }
    }

    for (i = 0; i < n; i++)
    {
        if (r->pix[i] != 0)
        {
            r->pix[i] = to_value[r->pix[i]];
        }
    }

    free(to_value);
    free(cols);
    free(boxes);

    region_colours(r);
    r->mode--;
    r->pw = (r->tw + per_word(r->mode) - 1) / per_word(r->mode);
}

void lost_levels_sixteen_colours(unsigned short *pix, int w, int h, unsigned short colours[16])
{
    Region r = { 0 };

    r.pix = pix;
    r.tw = w;
    r.th = h;
    r.mode = 1;
    region_colours(&r);

    if (r.colourCount > 16)
    {
        reduce(&r);
    }

    memcpy(colours, r.colours, (size_t)r.colourCount * sizeof(*colours));
    free(r.colours);
}

/* --- layout --- */

static void row_masks(int x, int w, uint64_t masks[BLOCK_WORDS])
{
    int k;

    for (k = 0; k < BLOCK_WORDS; k++)
    {
        int lo = max(x, k * 64), hi = min(x + w, (k + 1) * 64);

        if (hi <= lo)
        {
            masks[k] = 0;
        }
        else if (hi - lo == 64)
        {
            masks[k] = ~(uint64_t)0;
        }
        else
        {
            masks[k] = (((uint64_t)1 << (hi - lo)) - 1) << (lo - k * 64);
        }
    }
}

static int fits(Group *g, uint64_t units, int x, int y, int w, int h)
{
    uint64_t m[BLOCK_WORDS];
    int k0 = x / 64, k1 = (x + w - 1) / 64;
    int n;

    row_masks(x, w, m);

    for (n = 0; n < g->unitCount; n++)
    {
        int yy;

        if (!(units & ((uint64_t)1 << n)))
        {
            continue;
        }

        for (yy = y; yy < y + h; yy++)
        {
            int k;

            for (k = k0; k <= k1; k++)
            {
                if (g->occupied[n][yy][k] & m[k])
                {
                    return 0;
                }
            }
        }
    }

    return 1;
}

static void take(Group *g, uint64_t units, int x, int y, int w, int h)
{
    uint64_t m[BLOCK_WORDS];
    int n;

    row_masks(x, w, m);

    for (n = 0; n < g->unitCount; n++)
    {
        int yy, k;

        if (!(units & ((uint64_t)1 << n)))
        {
            continue;
        }

        for (yy = y; yy < y + h; yy++)
        {
            for (k = 0; k < BLOCK_WORDS; k++)
            {
                g->occupied[n][yy][k] |= m[k];
            }
        }
    }
}

static int fullness(Group *g, int n)
{
    int total = 0, y, k;

    for (y = 0; y < BLOCK_H; y++)
    {
        for (k = 0; k < BLOCK_WORDS; k++)
        {
            total += popcount64(g->occupied[n][y][k]);
        }
    }

    return total;
}

static int fullest(Group *g, uint64_t units)
{
    int best = -1, bestFull = -1, n;

    for (n = 0; n < g->unitCount; n++)
    {
        if ((units & ((uint64_t)1 << n)) && (fullness(g, n) > bestFull))
        {
            bestFull = fullness(g, n);
            best = n;
        }
    }

    return best;
}

static uint64_t blocks_of(Group *g, uint64_t users)
{
    uint64_t b = users;
    int n;

    for (n = 0; n < g->unitCount; n++)
    {
        if (users & ((uint64_t)1 << n))
        {
            b |= g->units[n].neighbourOf;
        }
    }

    return b;
}

static int compare_place(const void *a, const void *b)
{
    const Region *x = *(const Region *const *)a;
    const Region *y = *(const Region *const *)b;
    int d = popcount64(y->users) - popcount64(x->users);

    if (d == 0)
    {
        d = y->pw * y->th - x->pw * x->th;
    }

    return (d != 0) ? d : (x->index - y->index);
}

static int compare_area(const void *a, const void *b)
{
    const Region *x = *(const Region *const *)a;
    const Region *y = *(const Region *const *)b;
    int d = y->pw * y->th - x->pw * x->th;

    return (d != 0) ? d : (x->index - y->index);
}

static int compare_for_tables(const void *a, const void *b)
{
    const Region *x = *(const Region *const *)a;
    const Region *y = *(const Region *const *)b;
    int d = x->mode - y->mode;

    if (d == 0)
    {
        d = y->colourCount - x->colourCount;
    }

    return (d != 0) ? d : (x->index - y->index);
}

static Table **table_order;

static int compare_tables(const void *a, const void *b)
{
    const Table *x = *(const Table *const *)a;
    const Table *y = *(const Table *const *)b;
    int d = x->mode - y->mode;

    if (d == 0)
    {
        d = popcount64(y->own) - popcount64(x->own);
    }

    return (d != 0) ? d : (x->index - y->index);
}

/* how many colours the union of a table's and a region's has */
static int union_count(const uint16_t *a, int na, const uint16_t *b, int nb)
{
    int i = 0, j = 0, n = 0;

    while ((i < na) || (j < nb))
    {
        if ((j >= nb) || ((i < na) && (a[i] < b[j])))
        {
            i++;
        }
        else if ((i >= na) || (b[j] < a[i]))
        {
            j++;
        }
        else
        {
            i++;
            j++;
        }

        n++;
    }

    return n;
}

static void table_add(Table *t, const uint16_t *b, int nb)
{
    uint16_t merged[256 + 256];
    int i = 0, j = 0, n = 0;

    while (((i < t->count) || (j < nb)) && (n < 256))
    {
        if ((j >= nb) || ((i < t->count) && (t->colours[i] < b[j])))
        {
            merged[n++] = t->colours[i++];
        }
        else if ((i >= t->count) || (b[j] < t->colours[i]))
        {
            merged[n++] = b[j++];
        }
        else
        {
            merged[n++] = t->colours[i++];
            j++;
        }
    }

    memcpy(t->colours, merged, sizeof(uint16_t) * (size_t)n);
    t->count = n;
}

/* Places every region and colour table: 1, or 0 with *noRoom the unit
 * whose block ran out (-1: a region too wide to place at all). */
static int layout(Group *g, int *noRoom)
{
    Region **order = (Region **)malloc(sizeof(Region *) * (size_t)g->regionCount);
    int i, n;

    if (g->preset != NULL)
    {
        memcpy(g->occupied, g->preset, sizeof(*g->occupied) * (size_t)g->unitCount);
    }
    else
    {
        memset(g->occupied, 0, sizeof(*g->occupied) * (size_t)g->unitCount);
    }

    for (i = 0; i < g->regionCount; i++)
    {
        g->regions[i]->blocks = blocks_of(g, g->regions[i]->users);
        g->regions[i]->table = NULL;
        order[i] = g->regions[i];
    }

    /* a unit's own textures in its block; a place free in every block that
     * wants it first */
    qsort(order, (size_t)g->regionCount, sizeof(Region *), compare_place);

    for (i = 0; i < g->regionCount; i++)
    {
        Region *r = order[i];
        int span = (r->mode == 0) ? 64 : ((r->mode == 1) ? 128 : 256);
        int found = 0;
        int pass;

        if (r->pw > span)
        {
            snprintf(g->error, sizeof(g->error), "a texture is too wide (%d pixels)", r->pw);
            *noRoom = -1;
            free(order);
            return 0;
        }

        for (pass = 0; (pass < 2) && !found; pass++)
        {
            uint64_t group = (pass == 0) ? r->blocks : r->users;
            int x, y;

            for (y = 0; (y + r->th <= BLOCK_H) && !found; y++)
            {
                for (x = 0; x + r->pw <= BLOCK_W; x += 4)
                {
                    if ((x % 64) + r->pw > span)
                    {
                        continue;
                    }

                    if (fits(g, group, x, y, r->pw, r->th))
                    {
                        r->atX = x;
                        r->atY = y;
                        found = 1;
                        break;
                    }
                }
            }
        }

        if (!found)
        {
            *noRoom = fullest(g, r->users);
            free(order);
            return 0;
        }

        take(g, r->users, r->atX, r->atY, r->pw, r->th);
    }

    /* then the neighbours' blocks, where the place is still free */
    qsort(order, (size_t)g->regionCount, sizeof(Region *), compare_area);

    for (i = 0; i < g->regionCount; i++)
    {
        Region *r = order[i];
        uint64_t keep = r->users;

        for (n = 0; n < g->unitCount; n++)
        {
            uint64_t bit = (uint64_t)1 << n;

            if ((r->blocks & bit) && !(r->users & bit) && fits(g, bit, r->atX, r->atY, r->pw, r->th))
            {
                take(g, bit, r->atX, r->atY, r->pw, r->th);
                keep |= bit;
            }
        }

        r->blocks = keep;
    }

    /* colour tables, shared where the colours fit (16 for 4-bit, 256 for
     * 8-bit); 4-bit first, the most colours first */
    free(g->tables);
    g->tables = (Table *)calloc((size_t)g->regionCount + 1, sizeof(Table));
    g->tableCount = 0;

    {
        int count = 0;

        for (i = 0; i < g->regionCount; i++)
        {
            if (g->regions[i]->mode < 2)
            {
                order[count++] = g->regions[i];
            }
        }

        qsort(order, (size_t)count, sizeof(Region *), compare_for_tables);

        for (i = 0; i < count; i++)
        {
            Region *r = order[i];
            int cap = (r->mode == 0) ? 16 : 256;
            Table *best = NULL;
            int bestCount = 0;
            int t;

            for (t = 0; t < g->tableCount; t++)
            {
                Table *c = &g->tables[t];
                int u;

                if (c->mode != r->mode)
                {
                    continue;
                }

                u = union_count(c->colours, c->count, r->colours, r->colourCount);

                if ((u <= cap) && ((best == NULL) || (u < bestCount)))
                {
                    best = c;
                    bestCount = u;
                }
            }

            if (best == NULL)
            {
                best = &g->tables[g->tableCount];
                best->mode = r->mode;
                best->index = g->tableCount;
                g->tableCount++;
            }

            table_add(best, r->colours, r->colourCount);
            best->blocks |= r->blocks;
            best->own |= r->users;
            r->table = best;
        }
    }

    table_order = (Table **)malloc(sizeof(Table *) * (size_t)(g->tableCount + 1));

    for (i = 0; i < g->tableCount; i++)
    {
        table_order[i] = &g->tables[i];
    }

    qsort(table_order, (size_t)g->tableCount, sizeof(Table *), compare_tables);

    for (i = 0; i < g->tableCount; i++)
    {
        Table *t = table_order[i];
        int length = (t->mode == 0) ? 16 : 256;
        int found = 0;
        int pass;
        uint64_t keep;

        for (pass = 0; (pass < 2) && !found; pass++)
        {
            uint64_t group = (pass == 0) ? t->blocks : t->own;
            int x, y;

            for (y = BLOCK_H - 1; (y >= 0) && !found; y--)
            {
                for (x = 0; x + length <= BLOCK_W; x += 16)
                {
                    if (fits(g, group, x, y, length, 1))
                    {
                        t->atX = x;
                        t->atY = y;
                        found = 1;
                        break;
                    }
                }
            }
        }

        if (!found)
        {
            *noRoom = fullest(g, t->own);
            free(table_order);
            free(order);
            return 0;
        }

        keep = t->own;
        take(g, keep, t->atX, t->atY, length, 1);

        for (n = 0; n < g->unitCount; n++)
        {
            uint64_t bit = (uint64_t)1 << n;

            if ((t->blocks & bit) && !(t->own & bit) && fits(g, bit, t->atX, t->atY, length, 1))
            {
                take(g, bit, t->atX, t->atY, length, 1);
                keep |= bit;
            }
        }

        t->blocks = keep;
    }

    /* a region's texels show in a block only if its table is there too */
    for (i = 0; i < g->regionCount; i++)
    {
        Region *r = g->regions[i];

        if (r->table != NULL)
        {
            r->clutX = r->table->atX;
            r->clutY = r->table->atY;
            r->blocks &= r->table->blocks | r->users;
        }
    }

    free(table_order);
    free(order);

    return 1;
}

static int compare_names(const void *a, const void *b)
{
    return strcmp(((const Unit *)a)->name, ((const Unit *)b)->name);
}

/* the region of `unit` to give fewer colours: the largest (then the deepest) */
static Region *largest_region(Group *g, uint64_t unitBit, Region *skip[4], int skipCount)
{
    Region *best = NULL;
    int i, k;

    for (i = 0; i < g->regionCount; i++)
    {
        Region *r = g->regions[i];
        int skipped = 0;

        if (!(r->users & unitBit) || (r->mode == 0))
        {
            continue;
        }

        for (k = 0; k < skipCount; k++)
        {
            skipped |= (skip[k] == r);
        }

        if (skipped)
        {
            continue;
        }

        if ((best == NULL) || (r->pw * r->th > best->pw * best->th) ||
            ((r->pw * r->th == best->pw * best->th) && (r->mode > best->mode)))
        {
            best = r;
        }
    }

    return best;
}

/* --- one group: read, lay out, write --- */

/* as every .crm on the disc starts */
static const unsigned char crm_header[36] = {
    0x10, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x04, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02,
    0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00,
};

/* --- the warp gate rooms of the Undercity (undrct23) and the Retreat (retreat9) ---
 * The game draws a warp gate's destination room with the textures of the
 * room it is in: every gate room of the disc has the same block where any of
 * them points (one atlas with the gate room's textures and every gate's
 * emblem), and the destination's own .crm is never loaded. So each points
 * its textures into that atlas (the Remaster's are the same pictures), and
 * its block holds the whole atlas, for the other gates seen from it. Its
 * emblem, the one texture the atlas lacks, goes where no gate room of the
 * disc nor any unit next to one has textures, nor the other one: index.txt
 * lists those places ("gate_vram x y w h", in the block, undrct23's first)
 * and the game copies them from the room's .crm when another gate shows it
 * (warpgate_hooks.c). Without the retail disc none of this is done: the
 * gates work, but the two rooms look wrong through the other gates. */

#include "proto_disc.h"

#define GATE_TOLERANCE  6       /* of 31, per channel */
#define MAX_GATE_TILES  256
#define MAX_GATE_RECTS  12

/* the rooms, and their far pads' UniqueIDs (fix_gate_pad) */
static const struct { const char *unit; uint32_t padID; } cut_gates[] = { { "undrct23", NEW_UNIQUE_ID }, { "retreat9", 6512 } };

static const char *const gate_rooms[] = {
    "under3", "clfpil3", "huba8", "out10", "city6", "cathy58", "cathy62",
    "stone15", "add6", "aluka43", "fill3", "hubb4", "oracle1", "chrono17",
};

typedef struct
{
    int tpage;              /* without its blending bits */
    int clut;
    int box[4];             /* texels in the tpage */
    int w, h;
    uint16_t *img;          /* the colours */
} GateTile;

typedef struct
{
    uint16_t vram[BLOCK_W * BLOCK_H];   /* a gate room's block */
    unsigned char used[BLOCK_W * BLOCK_H];  /* a gate room points there */
    unsigned char busy[BLOCK_W * BLOCK_H];  /* a gate room or a unit next to one */
    GateTile tiles[MAX_GATE_TILES];
    int tileCount;
    int rects[MAX_GATE_RECTS][4];
    int rectCount;
} GateAtlas;

static GateAtlas *gate_atlas;

static void area_path(const char *unit, const char *ext, char *out, size_t size)
{
    size_t n = strcspn(unit, "0123456789");

    snprintf(out, size, "\\kain2\\area\\%.*s\\bin\\%s.%s", (int)n, unit, unit, ext);
}

/* the texels and colour table an entry points at, as used/busy */
static void mark_entry(unsigned char *map, const unsigned char *p)
{
    int us[3] = { p[0], p[4], p[8] }, vs[3] = { p[1], p[5], p[9] };
    int clut = p[2] | (p[3] << 8), tpage = p[6] | (p[7] << 8);
    int mode = (tpage >> 7) & 3, bx = (tpage & 15) * 64 - 512, per = per_word(mode < 3 ? mode : 2);
    int u0 = min(us[0], min(us[1], us[2])), u1 = max(us[0], max(us[1], us[2]));
    int v0 = min(vs[0], min(vs[1], vs[2])), v1 = max(vs[0], max(vs[1], vs[2]));
    int u, v;

    if ((bx < 0) || (bx >= BLOCK_W))
    {
        return;
    }

    for (v = v0; v <= v1; v++)
    {
        for (u = u0 / per; u <= u1 / per; u++)
        {
            if (bx + u < BLOCK_W)
            {
                map[v * BLOCK_W + bx + u] = 1;
            }
        }
    }

    if (mode < 2)
    {
        int cx = (clut & 63) * 16 - 512, cy = (clut >> 6) & 511, k;

        for (k = 0; k < ((mode == 0) ? 16 : 256); k++)
        {
            if ((cx + k >= 0) && (cx + k < BLOCK_W) && (cy < BLOCK_H))
            {
                map[cy * BLOCK_W + cx + k] = 1;
            }
        }
    }
}

/* a unit's texture entries: count, and where they start in `data` */
static int unit_entries(const unsigned char *d, long size, const unsigned char **start, const unsigned char **portals, int *portalCount)
{
    long body, terrain;
    uint32_t ts, te, su;

    if (size < 16)
    {
        return 0;
    }

    body = (long)(((le32(d) + 512) / 512) * 512 * 4);

    if (body + 0x100 > size)
    {
        return 0;
    }

    terrain = (long)le32(d + body);
    su = le32(d + body + terrain + 0x30);
    ts = le32(d + body + terrain + 0x34);
    te = le32(d + body + terrain + 0x38);

    if ((te < ts) || (body + (long)te > size) || (body + (long)su + 4 > size))
    {
        return 0;
    }

    *start = d + body + ts;

    if (portals != NULL)
    {
        *portals = d + body + su + 4;
        *portalCount = (int)le32(d + body + su);
    }

    return (int)((te - ts) / 12);
}

static uint16_t atlas_texel(const GateAtlas *a, int tpage, int clut, int u, int v)
{
    int mode = (tpage >> 7) & 3, bx = (tpage & 15) * 64 - 512;

    if (mode == 2)
    {
        return a->vram[v * BLOCK_W + bx + u];
    }
    else
    {
        int per = per_word(mode), bits = 16 / per;
        uint16_t w = a->vram[v * BLOCK_W + bx + u / per];
        int index = (w >> ((u % per) * bits)) & ((1 << bits) - 1);
        int cx = (clut & 63) * 16 - 512, cy = (clut >> 6) & 511;

        return a->vram[cy * BLOCK_W + cx + index];
    }
}

static void free_gate_atlas(void)
{
    int i;

    if (gate_atlas == NULL)
    {
        return;
    }

    for (i = 0; i < gate_atlas->tileCount; i++)
    {
        free(gate_atlas->tiles[i].img);
    }

    free(gate_atlas);
    gate_atlas = NULL;
}

/* the retail disc in the disc folder, or NULL */
static ProtoBigFile *open_retail_disc(void)
{
    char folder[MAX_PATH];
    char image[MAX_PATH];
    char *slash;

    game_folder(FOLDER_DISC, folder, sizeof(folder));

    if (!proto_disc_image_in(folder, image, sizeof(image)))
    {
        return NULL;
    }

    return proto_bigfile_open(image);
}

/* the atlas, from the retail disc in the disc folder; NULL without it */
static GateAtlas *load_gate_atlas(void)
{
    ProtoBigFile *bf;
    GateAtlas *a;
    int r, have = 0;

    if ((bf = open_retail_disc()) == NULL)
    {
        return NULL;
    }

    a = (GateAtlas *)calloc(1, sizeof(GateAtlas));

    for (r = 0; (a != NULL) && (r < (int)(sizeof(gate_rooms) / sizeof(gate_rooms[0]))); r++)
    {
        char path[MAX_PATH];
        long size = 0, crmSize = 0;
        unsigned char *d, *c;
        const unsigned char *e, *portals;
        int count, portalCount = 0, i;

        area_path(gate_rooms[r], "drm", path, sizeof(path));
        d = proto_bigfile_read(bf, path, &size);
        area_path(gate_rooms[r], "crm", path, sizeof(path));
        c = proto_bigfile_read(bf, path, &crmSize);

        if ((d == NULL) || (c == NULL) || (crmSize != 36 + BLOCK_W * BLOCK_H * 2) ||
            ((count = unit_entries(d, size, &e, &portals, &portalCount)) == 0))
        {
            free(d);
            free(c);
            continue;
        }

        if (!have)
        {
            memcpy(a->vram, c + 36, sizeof(a->vram));
            have = 1;
        }

        for (i = 0; i < count; i++)
        {
            const unsigned char *p = e + i * 12;
            int tpage = (p[6] | (p[7] << 8)) & ~0x60;
            int clut = p[2] | (p[3] << 8);
            int b[4] = { min(p[0], min(p[4], p[8])), min(p[1], min(p[5], p[9])),
                max(p[0], max(p[4], p[8])), max(p[1], max(p[5], p[9])) };
            int t, merged = 1;

            mark_entry(a->used, p);
            mark_entry(a->busy, p);

            /* the tiles: boxes per tpage and colour table, merged */
            while (merged)
            {
                merged = 0;

                for (t = 0; t < a->tileCount; t++)
                {
                    int *o = a->tiles[t].box;

                    if ((a->tiles[t].tpage == tpage) && (a->tiles[t].clut == clut) &&
                        !((b[2] < o[0]) || (o[2] < b[0]) || (b[3] < o[1]) || (o[3] < b[1])))
                    {
                        b[0] = min(b[0], o[0]);
                        b[1] = min(b[1], o[1]);
                        b[2] = max(b[2], o[2]);
                        b[3] = max(b[3], o[3]);
                        a->tiles[t] = a->tiles[--a->tileCount];
                        merged = 1;
                        break;
                    }
                }
            }

            if (a->tileCount < MAX_GATE_TILES)
            {
                GateTile *tile = &a->tiles[a->tileCount++];

                tile->tpage = tpage;
                tile->clut = clut;
                memcpy(tile->box, b, sizeof(b));
            }
        }

        /* the units next to it: where they point is taken too */
        for (i = 0; i < portalCount; i++)
        {
            char name[17];
            unsigned char *nd;
            long ns = 0;
            const unsigned char *ne;
            int nc, k;

            if (portals + (i + 1) * 0x5C > d + size)
            {
                break;
            }

            memcpy(name, portals + i * 0x5C, 16);
            name[16] = '\0';
            name[strcspn(name, ",")] = '\0';
            _strlwr(name);
            area_path(name, "drm", path, sizeof(path));
            nd = proto_bigfile_read(bf, path, &ns);

            if ((nd != NULL) && ((nc = unit_entries(nd, ns, &ne, NULL, NULL)) > 0))
            {
                for (k = 0; k < nc; k++)
                {
                    mark_entry(a->busy, ne + k * 12);
                }
            }

            free(nd);
        }

        free(d);
        free(c);
    }

    proto_bigfile_close(bf);

    if ((a == NULL) || !have)
    {
        free(a);
        return NULL;
    }

    /* the tiles' pictures */
    for (r = 0; r < a->tileCount; r++)
    {
        GateTile *t = &a->tiles[r];
        int u, v;

        t->w = t->box[2] - t->box[0] + 1;
        t->h = t->box[3] - t->box[1] + 1;
        t->img = (uint16_t *)malloc((size_t)t->w * t->h * 2);

        for (v = 0; v < t->h; v++)
        {
            for (u = 0; u < t->w; u++)
            {
                t->img[v * t->w + u] = atlas_texel(a, t->tpage, t->clut, t->box[0] + u, t->box[1] + v);
            }
        }
    }

    return a;
}

static int near_colour(uint16_t a, uint16_t b)
{
    int k;

    if ((a == 0) != (b == 0))
    {
        return 0;
    }

    for (k = 0; k < 15; k += 5)
    {
        if (abs(((a >> k) & 31) - ((b >> k) & 31)) > GATE_TOLERANCE)
        {
            return 0;
        }
    }

    return 1;
}

static int colour_distance(uint16_t a, uint16_t b)
{
    return abs((a & 31) - (b & 31)) + abs(((a >> 5) & 31) - ((b >> 5) & 31)) + abs(((a >> 10) & 31) - ((b >> 10) & 31));
}

/* where the atlas has the picture `img` (w x h): its tile and offset, the
 * closest of those near it (the dark stones are all near each other) */
static int find_in_atlas(const GateAtlas *a, const uint16_t *img, int w, int h, int *tileOut, int *oxOut, int *oyOut)
{
    int samples[25][2];
    int s, t;
    long best = -1;

    for (s = 0; s < 25; s++)
    {
        samples[s][0] = ((s % 5) * 2 + 1) * w / 10;
        samples[s][1] = ((s / 5) * 2 + 1) * h / 10;
    }

    for (t = 0; t < a->tileCount; t++)
    {
        const GateTile *tile = &a->tiles[t];
        int ox, oy;

        if ((tile->w < w) || (tile->h < h))
        {
            continue;
        }

        for (oy = 0; oy + h <= tile->h; oy++)
        {
            for (ox = 0; ox + w <= tile->w; ox++)
            {
                long score = 0, distance = 0;
                int x, y;

                for (s = 0; s < 25; s++)
                {
                    if (!near_colour(img[samples[s][1] * w + samples[s][0]], tile->img[(oy + samples[s][1]) * tile->w + ox + samples[s][0]]))
                    {
                        break;
                    }
                }

                if (s < 25)
                {
                    continue;
                }

                for (y = 0; y < h; y++)
                {
                    for (x = 0; x < w; x++)
                    {
                        score += near_colour(img[y * w + x], tile->img[(oy + y) * tile->w + ox + x]);
                        distance += colour_distance(img[y * w + x], tile->img[(oy + y) * tile->w + ox + x]);
                    }
                }

                if ((score * 100 >= (long)w * h * 97) && ((best < 0) || (distance < best)))
                {
                    best = distance;
                    *tileOut = t;
                    *oxOut = ox;
                    *oyOut = oy;
                }
            }
        }
    }

    return best >= 0;
}

/* a free place in the atlas's block for w x h words (within one 64-word
 * column, `w` a multiple of 4 from x), taking it */
static int atlas_place(GateAtlas *a, int w, int h, int column, int step, int *xOut, int *yOut)
{
    int x, y;

    for (y = BLOCK_H - h; y >= 0; y--)
    {
        for (x = 0; x + w <= BLOCK_W; x += step)
        {
            int xx, yy, ok = 1;

            if (column && ((x % 64) + w > 64))
            {
                continue;
            }

            for (yy = 0; (yy < h) && ok; yy++)
            {
                for (xx = 0; (xx < w) && ok; xx++)
                {
                    ok = !a->busy[(y + yy) * BLOCK_W + x + xx];
                }
            }

            if (ok)
            {
                for (yy = 0; yy < h; yy++)
                {
                    memset(a->busy + (y + yy) * BLOCK_W + x, 1, (size_t)w);
                }

                *xOut = x;
                *yOut = y;
                return 1;
            }
        }
    }

    return 0;
}

static void gate_rect(GateAtlas *a, int x, int y, int w, int h)
{
    if (a->rectCount < MAX_GATE_RECTS)
    {
        a->rects[a->rectCount][0] = x;
        a->rects[a->rectCount][1] = y;
        a->rects[a->rectCount][2] = w;
        a->rects[a->rectCount][3] = h;
        a->rectCount++;
    }
}

static void take_preset(Group *g, int unit, int x, int y, int w, int h)
{
    int yy, xx;

    for (yy = y; yy < y + h; yy++)
    {
        for (xx = x; xx < x + w; xx++)
        {
            g->preset[unit][yy][xx / 64] |= (uint64_t)1 << (xx % 64);
        }
    }
}

/* The gate's pads: Raziel uses a gate from a pad ("warpg", within 256 of it,
 * RAZIEL/SENSES.c). The disc's gate rooms have one on each circle, either
 * side of the gate; these have one in the middle of the gate, which he
 * can't stand near enough, so the gate lights up but can't be used. Its pad
 * goes to the near circle and a copy, turned round, to the far one, as the
 * disc's two. The intro list moves to the end of the file to take the copy;
 * the pointers in it (campaths' data) move with it, in the relocations. */
static void fix_gate_pad(Unit *u, uint32_t padID)
{
    unsigned char *t = u->data + u->body + u->terrain;
    int count = (int)le32(t + 8);
    uint32_t list = le32(t + 12);
    uint32_t n = le32(u->data);
    uint32_t moved, r;
    long newSize;
    unsigned char *d, *pad = NULL, *copy;
    int i;

    if ((count <= 0) || (u->body + (long)list + (long)count * 0x4C > u->size))
    {
        return;
    }

    for (i = 0; i < count; i++)
    {
        unsigned char *intro = u->data + u->body + list + i * 0x4C;

        /* position (x, y, z) at 32: the middle of the gate, y -6729 */
        if ((memcmp(intro, "warpg", 6) == 0) && ((short)(intro[34] | (intro[35] << 8)) == -6729))
        {
            pad = intro;
        }
    }

    if (pad == NULL)
    {
        return;
    }

    pad[34] = (unsigned char)(short)-6075;
    pad[35] = (unsigned char)((unsigned short)(short)-6075 >> 8);

    moved = (uint32_t)((u->size - u->body + 3) & ~3L);
    newSize = u->body + (long)moved + (long)(count + 1) * 0x4C;
    d = (unsigned char *)realloc(u->data, (size_t)newSize);

    if (d == NULL)
    {
        return;
    }

    memset(d + u->size, 0, (size_t)(newSize - u->size));
    u->data = d;
    t = d + u->body + u->terrain;
    memcpy(d + u->body + moved, d + u->body + list, (size_t)count * 0x4C);
    for (i = 0; i < count; i++)
    {
        unsigned char *intro = d + u->body + moved + i * 0x4C;

        if ((memcmp(intro, "warpg", 6) == 0) && ((short)(intro[34] | (intro[35] << 8)) == -6075))
        {
            pad = intro;
        }
    }

    copy = d + u->body + moved + count * 0x4C;
    memcpy(copy, pad, 0x4C);
    copy[16] = 2;                                   /* intronum, as the disc's far pad's other */
    copy[17] = copy[18] = copy[19] = 0;
    copy[20] = (unsigned char)padID;                /* UniqueID */
    copy[21] = (unsigned char)(padID >> 8);
    copy[22] = copy[23] = 0;
    copy[28] = (unsigned char)(short)-2048;         /* rotation z: turned round */
    copy[29] = (unsigned char)((unsigned short)(short)-2048 >> 8);
    copy[34] = (unsigned char)(short)-7357;         /* y: the far circle */
    copy[35] = (unsigned char)((unsigned short)(short)-7357 >> 8);

    for (r = 0; r < n; r++)
    {
        unsigned char *e = d + 4 + r * 4;
        uint32_t off = le32(e);

        if ((off >= list) && (off < list + (uint32_t)count * 0x4C))
        {
            off = off - list + moved;
            e[0] = (unsigned char)off;
            e[1] = (unsigned char)(off >> 8);
            e[2] = (unsigned char)(off >> 16);
            e[3] = (unsigned char)(off >> 24);
        }
    }

    /* the terrain's numIntros and introList (8, 12), and the level's own
     * (0x78, 0x7C), which some of the game reads instead */
    for (i = 0; i < 2; i++)
    {
        unsigned char *f = (i == 0) ? t + 8 : d + u->body + 0x78;

        if ((le32(f) == (uint32_t)count) && (le32(f + 4) == list))
        {
            f[0] = (unsigned char)(count + 1);
            f[1] = f[2] = f[3] = 0;
            f[4] = (unsigned char)moved;
            f[5] = (unsigned char)(moved >> 8);
            f[6] = (unsigned char)(moved >> 16);
            f[7] = (unsigned char)(moved >> 24);
        }
    }

    u->size = newSize;
}

/* The gate room's entries pointed into the atlas (done), its block started
 * (g->gateImage, with the places taken in g->preset); 0 if it can't be */
static int prepare_gate(Group *g)
{
    GateAtlas *a = gate_atlas;
    Unit *u = NULL;
    int gu = -1, i, k;
    int *group;

    for (i = 0; i < g->unitCount * 2; i++)
    {
        if (strcmp(g->units[i / 2].name, cut_gates[i % 2].unit) == 0)
        {
            gu = i / 2;
            u = &g->units[gu];
            fix_gate_pad(u, cut_gates[i % 2].padID);
        }
    }

    if ((u == NULL) || (a == NULL))
    {
        return 1;
    }

    g->gateUnit = gu;
    g->gateImage = (uint16_t *)calloc(BLOCK_W * BLOCK_H, 2);
    g->preset = calloc((size_t)g->unitCount, sizeof(*g->preset));
    group = (int *)malloc(sizeof(int) * (size_t)(u->entryCount + 1));

    /* the whole atlas */
    for (i = 0; i < BLOCK_W * BLOCK_H; i++)
    {
        if (a->used[i])
        {
            g->gateImage[i] = a->vram[i];
            take_preset(g, gu, i % BLOCK_W, i / BLOCK_W, 1, 1);
        }
    }

    /* the other room's emblem, shown through this one's gate */
    for (i = 0; i < a->rectCount; i++)
    {
        take_preset(g, gu, a->rects[i][0], a->rects[i][1], a->rects[i][2], a->rects[i][3]);
    }

    for (i = 0; i < u->entryCount; i++)
    {
        group[i] = -1;
    }

    /* the entries, a box (the boxes on one page that overlap) at a time */
    for (i = 0; i < u->entryCount; i++)
    {
        Entry *e = &u->entries[i];
        int b[4] = { e->box[0], e->box[1], e->box[2], e->box[3] };
        int grown = 1, w, h, tile, ox, oy, x, y;
        const uint16_t *px;
        uint16_t *img;

        if (group[i] >= 0)
        {
            continue;
        }

        group[i] = i;

        while (grown)
        {
            grown = 0;

            for (k = i + 1; k < u->entryCount; k++)
            {
                Entry *o = &u->entries[k];

                if ((group[k] < 0) && (o->page == e->page) &&
                    !((b[2] < o->box[0]) || (o->box[2] < b[0]) || (b[3] < o->box[1]) || (o->box[3] < b[1])))
                {
                    b[0] = min(b[0], o->box[0]);
                    b[1] = min(b[1], o->box[1]);
                    b[2] = max(b[2], o->box[2]);
                    b[3] = max(b[3], o->box[3]);
                    group[k] = i;
                    grown = 1;
                }
            }
        }

        px = page(e->page);

        if (px == NULL)
        {
            snprintf(g->error, sizeof(g->error), "%s: texture page %d is missing", u->name, e->page);
            free(group);
            return 0;
        }

        w = b[2] - b[0] + 1;
        h = b[3] - b[1] + 1;
        img = (uint16_t *)malloc((size_t)w * h * 2);

        for (y = 0; y < h; y++)
        {
            memcpy(img + y * w, px + (b[1] + y) * 256 + b[0], (size_t)w * 2);
        }

        if (find_in_atlas(a, img, w, h, &tile, &ox, &oy))
        {
            const GateTile *t = &a->tiles[tile];

            for (k = i; k < u->entryCount; k++)
            {
                Entry *o = &u->entries[k];
                unsigned char *p = entry_bytes(u, o);
                int tpage = t->tpage | (o->tpage & 0x60);
                int n;

                if (group[k] != i)
                {
                    continue;
                }

                for (n = 0; n < 3; n++)
                {
                    p[n * 4] = (unsigned char)(o->us[n] - b[0] + t->box[0] + ox);
                    p[n * 4 + 1] = (unsigned char)(o->vs[n] - b[1] + t->box[1] + oy);
                }

                p[2] = (unsigned char)t->clut;
                p[3] = (unsigned char)(t->clut >> 8);
                p[6] = (unsigned char)tpage;
                p[7] = (unsigned char)(tpage >> 8);
                o->done = 1;
            }
        }
        else
        {
            /* the emblem: 16 colours, in a free place, with its table */
            Region r;
            int pw = (w + 3) / 4, cx, cy, yAt, base, clut, n;

            memset(&r, 0, sizeof(r));
            r.pix = img;
            r.tw = w;
            r.th = h;
            region_colours(&r);
            r.mode = (r.colourCount <= 16) ? 0 : ((r.colourCount <= 256) ? 1 : 2);

            while (r.mode > 0)
            {
                reduce(&r);
            }

            img = r.pix;

            if (!atlas_place(a, pw, h, 1, 4, &x, &yAt) || !atlas_place(a, 16, 1, 0, 16, &cx, &cy))
            {
                snprintf(g->error, sizeof(g->error), "%s: no room for its emblem", u->name);
                free(r.colours);
                free(img);
                free(group);
                return 0;
            }

            for (n = 0; n < r.colourCount; n++)
            {
                g->gateImage[cy * BLOCK_W + cx + n] = r.colours[n];
            }

            for (y = 0; y < h; y++)
            {
                for (k = 0; k < pw; k++)
                {
                    uint16_t word = 0;

                    for (n = 0; (n < 4) && (k * 4 + n < w); n++)
                    {
                        const uint16_t *found = (const uint16_t *)bsearch(&img[y * w + k * 4 + n], r.colours,
                            (size_t)r.colourCount, 2, compare_u16);

                        word |= (uint16_t)((found - r.colours) << (n * 4));
                    }

                    g->gateImage[(yAt + y) * BLOCK_W + x + k] = word;
                }
            }

            take_preset(g, gu, x, yAt, pw, h);
            take_preset(g, gu, cx, cy, 16, 1);
            gate_rect(a, x, yAt, pw, h);
            gate_rect(a, cx, cy, 16, 1);

            base = (x / 64) * 64;
            clut = (cy << 6) | ((512 + cx) >> 4);

            for (k = i; k < u->entryCount; k++)
            {
                Entry *o = &u->entries[k];
                unsigned char *p = entry_bytes(u, o);
                int tpage = (o->tpage & 0x60) | ((512 + base) >> 6);

                if (group[k] != i)
                {
                    continue;
                }

                for (n = 0; n < 3; n++)
                {
                    p[n * 4] = (unsigned char)(o->us[n] - b[0] + (x - base) * 4);
                    p[n * 4 + 1] = (unsigned char)(o->vs[n] - b[1] + yAt);
                }

                p[2] = (unsigned char)clut;
                p[3] = (unsigned char)(clut >> 8);
                p[6] = (unsigned char)tpage;
                p[7] = (unsigned char)(tpage >> 8);
                o->done = 1;
            }

            free(r.colours);
        }

        free(img);
    }

    free(group);
    return 1;
}

/* --- -uncut: the Water Forge in aluka47's place ---
 * The Drowned Abbey's aluka47 is the Fire Forge, a reshaped copy of the
 * Water Forge the January 1999 prototype had as aluka13, behind the same
 * doorway of aluka14. The Remaster's aluka13 is that Water Forge, more
 * complete, but on its own: its doorway's portal and signal are gone (the
 * doorway faces point at no signal). With -uncut it takes aluka47's place
 * (lost\uncut, mod_files.c), as aluka47:
 *  - aluka47's portal and signal to aluka14 come back, moved to the
 *    doorway's height (80 higher than aluka47's);
 *  - its scene says what aluka47's does (voice 409), as long as aluka47's
 *    (381 ticks after the voice starts); its script already gives Raziel
 *    the Water Reaver's ability (13), which uncut_content.c imbues him with;
 *  - the Fire Forge's health recharger and portal back to the material
 *    realm are placed as in aluka47 (forge_objects);
 *  - a unit next to the main one is drawn with the main one's textures, so
 *    the forge and aluka14 share a block: aluka14's own, with the forge's
 *    textures where neither aluka14 nor aluka12 (its other neighbour) has
 *    any. The forge gets that block and aluka14 a copy (aluka14.crm). */

#define FORGE_FILE      "ALUKA\\BIN\\ALUKA13.PCM"
#define FORGE_AS        "aluka47"
#define FORGE_HOST      "aluka14"
#define FORGE_VOICE     395     /* VOICE24.XA, its clip 11 (file << 4 | clip) */
#define FORGE_TICKS     381     /* aluka47's scene after its voice starts */

static unsigned char forge_host_header[36];

static void put32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

/* `n` more bytes at the end of the unit's body (zeroed), or -1 */
static long unit_grow(Unit *u, long n)
{
    long at = (u->size - u->body + 3) & ~3L;
    unsigned char *d = (unsigned char *)realloc(u->data, (size_t)(u->body + at + n));

    if (d == NULL)
    {
        return -1;
    }

    memset(d + u->size, 0, (size_t)(u->body + at + n - u->size));
    u->data = d;
    u->size = u->body + at + n;
    return at;
}

/* The Fire Forge's health recharger ("healthr") and the portal back to the
 * material realm ("portal"): retail aluka47's intros (`a`, `size`), with
 * UniqueIDs of their own from `firstID`. In the Water Forge they stand where
 * aluka47 has them, 80 higher as the doorway (the Water Forge's floor is at
 * 0, the Fire Forge's at -79): `place` NULL; else at `place` (x, y, z and
 * the turn about z, for each). Their objects are the disc's, with their own
 * textures. The intro list moves to the end of the body to take them (as
 * fix_gate_pad); neither carries a pointer, so the relocations are only
 * moved. The unit's object list names the two objects too. */
static const char *const names_of_forge_objects[] = { "healthr", "portal" };

static int forge_objects(Unit *u, const unsigned char *a, long size, const short place[2][4], uint32_t firstID,
    char *error, size_t errorSize)
{
    const char *const *names = names_of_forge_objects;
    long ab = (long)(((le32(a) + 512) / 512) * 512 * 4);
    uint32_t at = le32(a + ab), aList = le32(a + ab + at + 12);
    int aCount = (int)le32(a + ab + at + 8);
    unsigned char *t = u->data + u->body + u->terrain;
    int count = (int)le32(t + 8), added = 0, i, k;
    uint32_t list = le32(t + 12), n = le32(u->data), r;
    const unsigned char *found[2] = { NULL, NULL };
    long moved;
    unsigned char *d;

    for (i = 0; (i < aCount) && (ab + (long)aList + (i + 1) * 0x4C <= size); i++)
    {
        const unsigned char *intro = a + ab + aList + i * 0x4C;

        for (k = 0; k < 2; k++)
        {
            if ((strncmp((const char *)intro, names[k], 16) == 0) && (found[k] == NULL) &&
                (le32(intro + 0x30) == 0) && (le32(intro + 0x38) == 0) && (le32(intro + 0x3C) == 0))
            {
                found[k] = intro;
            }
        }
    }

    if ((found[0] == NULL) || (found[1] == NULL) || (count <= 0) ||
        (u->body + (long)list + (long)count * 0x4C > u->size))
    {
        snprintf(error, errorSize, "%s's health recharger and portal aren't on the disc as expected", FORGE_AS);
        return 0;
    }

    for (i = 0; i < count; i++)
    {
        const unsigned char *intro = u->data + u->body + list + i * 0x4C;

        for (k = 0; k < 2; k++)
        {
            if (strncmp((const char *)intro, names[k], 16) == 0)
            {
                return 1;       /* there already */
            }
        }
    }

    moved = unit_grow(u, (long)(count + 2) * 0x4C);

    if (moved < 0)
    {
        snprintf(error, errorSize, "no memory");
        return 0;
    }

    d = u->data;
    t = d + u->body + u->terrain;
    memcpy(d + u->body + moved, d + u->body + list, (size_t)count * 0x4C);

    for (k = 0; k < 2; k++)
    {
        unsigned char *copy = d + u->body + moved + (count + added) * 0x4C;
        short z = (short)(found[k][36] | (found[k][37] << 8));

        memcpy(copy, found[k], 0x4C);
        put32(copy + 20, firstID + (uint32_t)k);    /* UniqueID */

        if (place == NULL)
        {
            z = (short)(z + 80);
            copy[36] = (unsigned char)z;            /* position z */
            copy[37] = (unsigned char)((unsigned short)z >> 8);
        }
        else
        {
            int c;

            for (c = 0; c < 3; c++)
            {
                copy[32 + 2 * c] = (unsigned char)place[k][c];      /* position */
                copy[33 + 2 * c] = (unsigned char)((unsigned short)place[k][c] >> 8);
            }

            copy[28] = (unsigned char)place[k][3];                  /* rotation z */
            copy[29] = (unsigned char)((unsigned short)place[k][3] >> 8);
        }

        memset(copy + 0x34, 0, 4);                  /* instance */
        added++;
    }

    for (r = 0; r < n; r++)
    {
        unsigned char *e = d + 4 + r * 4;
        uint32_t off = le32(e);

        if ((off >= list) && (off < list + (uint32_t)count * 0x4C))
        {
            put32(e, off - list + (uint32_t)moved);
        }
    }

    /* the terrain's numIntros and introList (8, 12), and the level's own
     * (0x78, 0x7C) */
    for (i = 0; i < 2; i++)
    {
        unsigned char *f = (i == 0) ? t + 8 : d + u->body + 0x78;

        if ((le32(f) == (uint32_t)count) && (le32(f + 4) == list))
        {
            put32(f, (uint32_t)(count + added));
            put32(f + 4, (uint32_t)moved);
        }
    }

    /* A unit loads only the objects its objectNameList (0x8C: 16-byte names,
     * then 255) names, and skips intros of others: a longer copy of it, at
     * the end of the body, names the two objects too. */
    {
        uint32_t names = le32(u->data + u->body + 0x8C), end = names;
        long newNames;
        int have[2] = { 0, 0 }, extra = 0;

        while ((u->body + (long)end < u->size) && (u->data[u->body + end] != 255))
        {
            for (k = 0; k < 2; k++)
            {
                have[k] |= (strncmp((const char *)u->data + u->body + end, names_of_forge_objects[k], 16) == 0);
            }

            end += 16;
        }

        if ((names == 0) || (u->body + (long)end >= u->size))
        {
            snprintf(error, errorSize, "%s: its object list isn't as expected", u->name);
            return 0;
        }

        extra = !have[0] + !have[1];

        if (extra == 0)
        {
            return 1;
        }

        newNames = unit_grow(u, (long)(end - names) + extra * 16 + 4);

        if (newNames < 0)
        {
            snprintf(error, errorSize, "no memory");
            return 0;
        }

        d = u->data;
        memcpy(d + u->body + newNames, d + u->body + names, end - names);
        newNames += (long)(end - names);

        for (k = 0; k < 2; k++)
        {
            if (!have[k])
            {
                memset(d + u->body + newNames, 0, 16);
                memcpy(d + u->body + newNames, names_of_forge_objects[k], strlen(names_of_forge_objects[k]));
                newNames += 16;
            }
        }

        d[u->body + newNames] = 255;
        put32(d + u->body + 0x8C, (uint32_t)(newNames - (long)(end - names) - extra * 16));
    }

    return 1;
}

/* the signal list with aluka47's stream signal added, and the portal: from
 * retail aluka47 (`a`, `size`) */
static int forge_portal(Unit *u, const unsigned char *a, long size, char *error, size_t errorSize)
{
    long ab = (long)(((le32(a) + 512) / 512) * 512 * 4);
    uint32_t at = le32(a + ab), asu = le32(a + ab + at + 0x30);
    uint32_t aStart = le32(a + ab + 0xD0), aEnd = le32(a + ab + 0xD4);
    const unsigned char *portal = NULL, *msig = NULL;
    unsigned char *t;
    uint32_t start, end, faces, vertices, signals, n, r, msID;
    int faceCount, i, doorway = 0, minZ = 0x7FFF;
    long sigAt, suAt;

    for (i = 0; (ab + (long)asu + 4 + (i + 1) * 0x5C <= size) && (i < (int)le32(a + ab + asu)); i++)
    {
        if (_strnicmp((const char *)a + ab + asu + 4 + i * 0x5C, FORGE_HOST ",", strlen(FORGE_HOST) + 1) == 0)
        {
            portal = a + ab + asu + 4 + i * 0x5C;
        }
    }

    if (portal == NULL)
    {
        snprintf(error, errorSize, "%s on the disc has no portal to %s", FORGE_AS, FORGE_HOST);
        return 0;
    }

    msID = le32(portal + 16);

    /* aluka47's unit ID: aluka14's doorway asks for it, and a unit loaded
     * under another is one to unload (with what was born in it, the Glyph) */
    {
        unsigned char *lb = u->data + u->body;
        uint32_t was = le32(lb + 0xF8), now = le32(a + ab + 0xF8), pi = le32(lb + 0xDC);

        put32(lb + 0xF8, now);

        /* its scripts' objects name their unit too (unitID, after id and a
         * short, in every kind) */
        if ((pi != 0) && (u->body + (long)pi + 4 <= u->size))
        {
            uint32_t e, count = le32(lb + pi);

            for (e = 0; (e < count) && (u->body + (long)pi + 8 + (long)e * 4 <= u->size); e++)
            {
                uint32_t ev = le32(lb + pi + 4 + e * 4), list;
                int k, objects;

                if (u->body + (long)ev + 0x1C > u->size)
                {
                    continue;
                }

                objects = (int16_t)(lb[ev + 2] | (lb[ev + 3] << 8));
                list = le32(lb + ev + 16);

                for (k = 0; (k < objects) && (u->body + (long)list + (k + 1) * 4 <= u->size); k++)
                {
                    uint32_t o = le32(lb + list + k * 4);

                    if ((u->body + (long)o + 8 <= u->size) && (le32(lb + o + 4) == was))
                    {
                        put32(lb + o + 4, now);
                    }
                }
            }
        }
    }

    /* its MultiSignal: numSignals, signalNum, the signals, 15 */
    for (r = aStart; (r + 8 <= aEnd) && (ab + (long)aEnd <= size); r += 4)
    {
        if ((le32(a + ab + r) == 1) && ((le32(a + ab + r + 4) & 0xFFFF) == msID))
        {
            msig = a + ab + r;
            break;
        }
    }

    if ((msig == NULL) || (le32(msig + 36) != 15))
    {
        snprintf(error, errorSize, "%s on the disc has no signal %u", FORGE_AS, msID);
        return 0;
    }

    t = u->data + u->body + u->terrain;
    faceCount = (int)le32(t + 0x14);
    faces = le32(t + 0x20);
    vertices = le32(t + 0x1C);
    start = le32(u->data + u->body + 0xD0);
    end = le32(u->data + u->body + 0xD4);
    signals = le32(t + 0x50);

    /* the doorway: the signal faces that point at no signal */
    for (i = 0; i < faceCount; i++)
    {
        unsigned char *f = u->data + u->body + faces + i * 12;
        int k;

        if ((u->body + (long)faces + (i + 1) * 12 > u->size) || !(f[6] & 0x40) || ((f[10] | (f[11] << 8)) != 0xFFFF))
        {
            continue;
        }

        for (k = 0; k < 3; k++)
        {
            const unsigned char *v = u->data + u->body + vertices + (f[k * 2] | (f[k * 2 + 1] << 8)) * 12;
            int z = (short)(v[4] | (v[5] << 8));

            minZ = min(minZ, z);
        }

        doorway++;
    }

    if ((doorway == 0) || (end < start) || (signals < start) || (signals >= end))
    {
        snprintf(error, errorSize, "%s: its doorway wasn't found", u->name);
        return 0;
    }

    /* the signals, copied to the end with the new one after them */
    sigAt = unit_grow(u, (long)(end - start) + 40);

    if (sigAt < 0)
    {
        snprintf(error, errorSize, "no memory");
        return 0;
    }

    memcpy(u->data + u->body + sigAt, u->data + u->body + start, end - start);
    memcpy(u->data + u->body + sigAt + (end - start), msig, 40);

    for (i = 0; i < faceCount; i++)
    {
        unsigned char *f = u->data + u->body + faces + i * 12;
        uint32_t off = (uint32_t)sigAt + (end - start) - ((uint32_t)sigAt + (signals - start));

        if ((f[6] & 0x40) && ((f[10] | (f[11] << 8)) == 0xFFFF))
        {
            f[10] = (unsigned char)off;
            f[11] = (unsigned char)(off >> 8);
        }
    }

    /* every pointer into the old list, to the copy (the list's end too) */
    n = le32(u->data);

    for (r = 0; r < n; r++)
    {
        uint32_t off = le32(u->data + 4 + r * 4);
        unsigned char *ptr = u->data + u->body + off;
        uint32_t v;

        if (u->body + (long)off + 4 > u->size)
        {
            continue;
        }

        v = le32(ptr);

        if ((v >= start) && (v < end))
        {
            put32(ptr, v - start + (uint32_t)sigAt);
        }
    }

    put32(u->data + u->body + 0xD4, (uint32_t)sigAt + (end - start) + 40);

    /* the portal, as aluka47's, at the doorway's height */
    suAt = unit_grow(u, 4 + 0x5C);

    if (suAt < 0)
    {
        snprintf(error, errorSize, "no memory");
        return 0;
    }

    {
        unsigned char *e = u->data + u->body + suAt + 4;
        int dz = minZ - (short)(portal[0x1C] | (portal[0x1D] << 8));
        int k;

        put32(u->data + u->body + suAt, 1);
        memcpy(e, portal, 0x5C);
        put32(e + 0x28, 0);                         /* toStreamUnit */

        for (k = 0; k < 2; k++)                     /* minz, maxz */
        {
            unsigned char *z = e + 0x1C + k * 8;
            int v = (short)(z[0] | (z[1] << 8)) + dz;

            z[0] = (unsigned char)v;
            z[1] = (unsigned char)(v >> 8);
        }

        for (k = 0; k < 6; k++)                     /* t1, t2 */
        {
            unsigned char *z = e + 0x2C + k * 8 + 4;
            int v = (short)(z[0] | (z[1] << 8)) + dz;

            z[0] = (unsigned char)v;
            z[1] = (unsigned char)(v >> 8);
        }

        put32(u->data + u->body + u->terrain + 0x30, (uint32_t)suAt);
    }

    return 1;
}

/* the scene's voice (FORGE_VOICE), after its screen wipe, and the scene as
 * long as aluka47's after it */
static int forge_voice(Unit *u, char *error, size_t errorSize)
{
    uint32_t pi = le32(u->data + u->body + 0xDC);
    uint32_t ev, al, sp, data;
    int size, i, wipe = -1, ticks = 0, lastTimer = -1, at;
    short *code, *out;
    long newAt;

    if ((pi == 0) || (le32(u->data + u->body + pi) == 0))
    {
        snprintf(error, errorSize, "%s: no scene", u->name);
        return 0;
    }

    ev = le32(u->data + u->body + pi + 4);
    al = le32(u->data + u->body + ev + 24);
    sp = le32(u->data + u->body + al);
    size = u->data[u->body + sp] | (u->data[u->body + sp + 1] << 8);
    data = le32(u->data + u->body + sp + 4);
    code = (short *)(u->data + u->body + data);

    /* lines start with 5; GAME (28) .SCREENWIPE (2, 74), .TIMER (2, 49) n */
    for (i = 0; i + 4 < size; i++)
    {
        if ((code[i] == 5) && (code[i + 1] == 28) && (code[i + 2] == 2))
        {
            if ((code[i + 3] == 74) && (wipe < 0))
            {
                for (wipe = i + 4; (wipe < size) && (code[wipe] != 5); wipe++)
                {
                }
            }
            else if ((code[i + 3] == 49) && (wipe >= 0))
            {
                ticks += code[i + 4];

                if ((lastTimer < 0) || (code[i + 4] > code[lastTimer]))
                {
                    lastTimer = i + 4;
                }
            }
        }
    }

    if ((wipe < 0) || (lastTimer < 0))
    {
        snprintf(error, errorSize, "%s: its scene isn't the one expected", u->name);
        return 0;
    }

    newAt = unit_grow(u, (long)(size + 7) * 2);

    if (newAt < 0)
    {
        snprintf(error, errorSize, "no memory");
        return 0;
    }

    code = (short *)(u->data + u->body + data);
    out = (short *)(u->data + u->body + newAt);

    for (i = 0, at = 0; i < size; i++)
    {
        if (i == wipe)
        {
            /* GAME .VOICEPLAY NUM(409) = */
            static const short voice[7] = { 5, 28, 2, 118, 12, FORGE_VOICE, 3 };

            memcpy(out + at, voice, sizeof(voice));
            at += 7;
        }

        out[at++] = code[i];

        if ((i == lastTimer) && (ticks < FORGE_TICKS))
        {
            out[at - 1] = (short)(code[i] + FORGE_TICKS - ticks);
        }
    }

    u->data[u->body + sp] = (unsigned char)(size + 7);
    u->data[u->body + sp + 1] = (unsigned char)((size + 7) >> 8);
    put32(u->data + u->body + sp + 4, (uint32_t)newAt);
    return 1;
}

/* its music: the Forges' (aluka47's dynamicMusicName, "al"), a pointer the
 * relocations get */
static int forge_music(Unit *u, const unsigned char *a, long size, char *error, size_t errorSize)
{
    long ab = (long)(((le32(a) + 512) / 512) * 512 * 4);
    uint32_t name = le32(a + ab + 0xF4), n = le32(u->data);
    size_t len;
    long at;

    if ((name == 0) || (ab + (long)name >= size) ||
        ((len = strnlen((const char *)a + ab + name, (size_t)(size - ab - name))) == 0) || (len > 15))
    {
        snprintf(error, errorSize, "%s on the disc has no music", FORGE_AS);
        return 0;
    }

    /* the body stays where it is */
    if (((n + 1 + 512) / 512 != (n + 512) / 512) || (le32(u->data + u->body + 0xF4) != 0))
    {
        snprintf(error, errorSize, "%s: no room for its music", u->name);
        return 0;
    }

    at = unit_grow(u, (long)((len + 4) & ~3));

    if (at < 0)
    {
        snprintf(error, errorSize, "no memory");
        return 0;
    }

    memcpy(u->data + u->body + at, a + ab + name, len);
    put32(u->data + u->body + 0xF4, (uint32_t)at);
    put32(u->data + 4 + n * 4, 0xF4);
    put32(u->data, n + 1);
    return 1;
}

/* the forge with the Soul Reaver only, in the material realm (as aluka47's,
 * which Raziel interacts with): its condition with PLAYER .ABILITY == 3
 * (the ability's bit number: 0x8, the Soul Reaver) and PLAYER .MATERIAL == 1 before its end */
static int forge_condition(Unit *u, char *error, size_t errorSize)
{
    static const short more[14] = { 5, 29, 2, 0x89, 12, 3, 4, 5, 29, 2, 0x15, 12, 1, 4 };
    uint32_t pi = le32(u->data + u->body + 0xDC), ev, cl, sp, data;
    int size, last;
    short *code, *out;
    long newAt;

    if ((pi == 0) || (le32(u->data + u->body + pi) < 2))
    {
        snprintf(error, errorSize, "%s: no trigger", u->name);
        return 0;
    }

    ev = le32(u->data + u->body + pi + 8);
    cl = le32(u->data + u->body + ev + 20);
    sp = (cl != 0) ? le32(u->data + u->body + cl) : 0;

    if (sp == 0)
    {
        snprintf(error, errorSize, "%s: no trigger", u->name);
        return 0;
    }

    size = u->data[u->body + sp] | (u->data[u->body + sp + 1] << 8);
    data = le32(u->data + u->body + sp + 4);
    code = (short *)(u->data + u->body + data);

    /* the last line's start, before its end */
    for (last = size - 1; (last >= 0) && (code[last] != 5); last--)
    {
    }

    if (last <= 0)
    {
        snprintf(error, errorSize, "%s: its trigger isn't the one expected", u->name);
        return 0;
    }

    newAt = unit_grow(u, (long)(size + 14) * 2);

    if (newAt < 0)
    {
        snprintf(error, errorSize, "no memory");
        return 0;
    }

    code = (short *)(u->data + u->body + data);
    out = (short *)(u->data + u->body + newAt);
    memcpy(out, code, (size_t)last * 2);
    memcpy(out + last, more, sizeof(more));
    memcpy(out + last + 14, code + last, (size_t)(size - last) * 2);

    u->data[u->body + sp] = (unsigned char)(size + 14);
    u->data[u->body + sp + 1] = (unsigned char)((size + 14) >> 8);
    put32(u->data + u->body + sp + 4, (uint32_t)newAt);
    return 1;
}

/* Raziel's light (razielLightGroup and razielSpectralLightGroup, a
 * LightGroup each): the unit `host`'s (`h`, `size`), as he is lit there */
static int forge_raziel_light(Unit *u, const char *host, const unsigned char *h, long size, char *error, size_t errorSize)
{
    long hb = (long)(((le32(h) + 512) / 512) * 512 * 4);
    uint32_t n = le32(u->data);
    int k;

    if (((n + 2 + 512) / 512 != (n + 512) / 512) || (le32(u->data + u->body + 0x180) != 0) ||
        (le32(u->data + u->body + 0x184) != 0))
    {
        snprintf(error, errorSize, "%s: no room for Raziel's light", u->name);
        return 0;
    }

    for (k = 0; k < 2; k++)
    {
        uint32_t from = le32(h + hb + 0x180 + k * 4);
        long at;

        if ((from == 0) || (hb + (long)from + 64 > size))
        {
            snprintf(error, errorSize, "%s on the disc has no light for Raziel", host);
            return 0;
        }

        at = unit_grow(u, 64);

        if (at < 0)
        {
            snprintf(error, errorSize, "no memory");
            return 0;
        }

        memcpy(u->data + u->body + at, h + hb + from, 64);
        put32(u->data + u->body + 0x180 + k * 4, (uint32_t)at);
        put32(u->data + 4 + n * 4, 0x180 + k * 4);
        put32(u->data, ++n);
    }

    return 1;
}

/* aluka14's block (g->gateImage), the places it and aluka12 point at taken
 * (g->preset), and the portal and scene, from the retail disc */
/* The group's one unit is laid out in `host`'s block, beside its textures
 * and those of its neighbours but `replaced` (the unit it stands in for):
 * the block as the disc has it, those places taken. Its header goes in
 * `header` (for the host's copy) */
static int host_block(Group *g, ProtoBigFile *bf, const char *host, const char *replaced, unsigned char header[36])
{
    unsigned char *busy = NULL, *hd = NULL, *hc = NULL;
    long hs = 0, hcs = 0;
    const unsigned char *e, *portals;
    char path[MAX_PATH];
    int count, portalCount = 0, i, ok = 0;

    area_path(host, "drm", path, sizeof(path));
    hd = proto_bigfile_read(bf, path, &hs);
    area_path(host, "crm", path, sizeof(path));
    hc = proto_bigfile_read(bf, path, &hcs);
    busy = (unsigned char *)calloc(BLOCK_W * BLOCK_H, 1);

    if ((hd == NULL) || (hc == NULL) || (busy == NULL) || (hcs != 36 + BLOCK_W * BLOCK_H * 2) ||
        ((count = unit_entries(hd, hs, &e, &portals, &portalCount)) == 0))
    {
        snprintf(g->error, sizeof(g->error), "%s isn't on the disc as expected", host);
        goto done;
    }

    for (i = 0; i < count; i++)
    {
        mark_entry(busy, e + i * 12);
    }

    for (i = 0; (i < portalCount) && (portals + (i + 1) * 0x5C <= hd + hs); i++)
    {
        char name[17];
        unsigned char *nd;
        long ns = 0;
        const unsigned char *ne;
        int nc, k;

        memcpy(name, portals + i * 0x5C, 16);
        name[16] = '\0';
        name[strcspn(name, ",")] = '\0';
        _strlwr(name);

        if (strcmp(name, replaced) == 0)
        {
            continue;
        }

        area_path(name, "drm", path, sizeof(path));
        nd = proto_bigfile_read(bf, path, &ns);

        if ((nd != NULL) && ((nc = unit_entries(nd, ns, &ne, NULL, NULL)) > 0))
        {
            for (k = 0; k < nc; k++)
            {
                mark_entry(busy, ne + k * 12);
            }
        }

        free(nd);
    }

    memcpy(header, hc, 36);
    g->gateUnit = 0;
    g->gateImage = (uint16_t *)malloc(BLOCK_W * BLOCK_H * 2);
    g->preset = calloc((size_t)g->unitCount, sizeof(*g->preset));

    if ((g->gateImage == NULL) || (g->preset == NULL))
    {
        snprintf(g->error, sizeof(g->error), "no memory");
        goto done;
    }

    memcpy(g->gateImage, hc + 36, BLOCK_W * BLOCK_H * 2);

    for (i = 0; i < BLOCK_W * BLOCK_H; i++)
    {
        if (busy[i])
        {
            take_preset(g, 0, i % BLOCK_W, i / BLOCK_W, 1, 1);
        }
    }

    ok = 1;

done:
    free(busy);
    free(hd);
    free(hc);
    return ok;
}

static int prepare_forge(Group *g)
{
    ProtoBigFile *bf = open_retail_disc();
    unsigned char *hd = NULL, *ad = NULL;
    long hs = 0, as = 0;
    char path[MAX_PATH];
    int ok = 0;
    Unit *u = &g->units[0];

    if (bf == NULL)
    {
        snprintf(g->error, sizeof(g->error), "the game's disc isn't in the disc folder");
        return 0;
    }

    area_path(FORGE_HOST, "drm", path, sizeof(path));
    hd = proto_bigfile_read(bf, path, &hs);
    area_path(FORGE_AS, "drm", path, sizeof(path));
    ad = proto_bigfile_read(bf, path, &as);

    if ((hd == NULL) || (ad == NULL))
    {
        snprintf(g->error, sizeof(g->error), "%s or %s isn't on the disc as expected", FORGE_HOST, FORGE_AS);
        goto done;
    }

    if (!forge_portal(u, ad, as, g->error, sizeof(g->error)) || !forge_voice(u, g->error, sizeof(g->error)) ||
        !forge_music(u, ad, as, g->error, sizeof(g->error)) || !forge_condition(u, g->error, sizeof(g->error)) ||
        !forge_raziel_light(u, FORGE_HOST, hd, hs, g->error, sizeof(g->error)) ||
        !forge_objects(u, ad, as, NULL, NEW_UNIQUE_ID + 1, g->error, sizeof(g->error)))
    {
        goto done;
    }

    ok = host_block(g, bf, FORGE_HOST, FORGE_AS, forge_host_header);

done:
    free(hd);
    free(ad);
    proto_bigfile_close(bf);
    return ok;
}

/* --- -uncut: the Sunlight Forge, in bonus1's place ---
 * With -uncut, the Remaster's Sunlight Forge (forge6) takes bonus1's place,
 * behind conecte1 (made at start-up: port/src/uncut_forges.c). Here, into
 * lost\sunlight (forge6.drm, and forge6.crm: the block for both):
 *  - a unit next to the main one is drawn with the main one's textures, so
 *    the forge's are laid out in conecte1's block, beside conecte1's and
 *    conectc1's (its other neighbour), at fewer colours where they don't
 *    fit;
 *  - Raziel is lit as in conecte1;
 *  - its music is the other forges' (aluka47's "al"), with aluka47's unit
 *    flags (0x100: the forge's part of it, RAZIEL.c ProcessInteractiveMusic);
 *  - its scene says what the Water Forge's does (voice 395, forge_voice),
 *    and its forge needs the Soul Reaver and the material realm
 *    (forge_condition); its script gives Raziel the Sunlight Reaver's
 *    ability (12), which uncut_content.c imbues him with, in the scene as
 *    the Water Forge's does (sunlight_ability_in_scene), and the Water
 *    Forge's camera (sunlight_camera);
 *  - the Fire Forge's health recharger and portal to the material realm
 *    stand as in the Water Forge, about 700 in from the forge's entrance
 *    (its hostfor) either side of the hall: the forge is built the other way
 *    round (hostfor turned 180), so they are too; the recharger in the
 *    middle of the raised floor there (y -457 to 200, a step down to -83
 *    after it), off the step's edge. */

#define SUNLIGHT_FILE   "FORGE\\BIN\\FORGE6.PCM"
#define SUNLIGHT_HOST   "conecte1"
#define SUNLIGHT_AS     "bonus1"
#define SUNLIGHT_IDS    6460    /* the recharger's and portal's: the forge's intros are 6454 on (uncut_forges.c) */

static const short sunlight_objects[2][4] = {
    { 4551, -120, -3, 2048 },   /* healthr (the Water Forge's at 704, 776) */
    { 4607, 1649, -3, 2048 },   /* portal (at 648, -850) */
};

/* the Sunlight Reaver's ability (PLAYER .ABILITY = 12) as the Water
 * Forge's comes: not as Raziel uses the forge (its trigger's action) but in
 * the scene, after the reaver is held up (PLAYER .REAVER .13, as aluka13's
 * scene) */
static int sunlight_ability_in_scene(Unit *u, char *error, size_t errorSize)
{
    static const short give[7] = { 5, 29, 2, 111, 12, 12, 3 };
    static const short after[6] = { 5, 29, 2, 29, 2, 13 };
    uint32_t pi = le32(u->data + u->body + 0xDC), ev, sp[2], data[2];
    int size[2], at[2] = { -1, -1 }, i, k;
    short *code;
    long newAt;

    if ((pi == 0) || (le32(u->data + u->body + pi) < 2))
    {
        snprintf(error, errorSize, "%s: no scene and trigger", u->name);
        return 0;
    }

    for (k = 0; k < 2; k++)
    {
        ev = le32(u->data + u->body + pi + 4 + k * 4);
        sp[k] = le32(u->data + u->body + le32(u->data + u->body + ev + 24));
        size[k] = u->data[u->body + sp[k]] | (u->data[u->body + sp[k] + 1] << 8);
        data[k] = le32(u->data + u->body + sp[k] + 4);
        code = (short *)(u->data + u->body + data[k]);

        for (i = 0; (i + 7 <= size[k]) && (at[k] < 0); i++)
        {
            if ((k == 1) ? (memcmp(code + i, give, sizeof(give)) == 0) :
                ((memcmp(code + i, after, sizeof(after)) == 0) && (i + 6 < size[k]) && (code[i + 6] == 5)))
            {
                at[k] = (k == 1) ? i : i + 6;
            }
        }
    }

    if ((at[0] < 0) || (at[1] < 0))
    {
        snprintf(error, errorSize, "%s: its scene and trigger aren't the ones expected", u->name);
        return 0;
    }

    /* out of the trigger's action, in place */
    code = (short *)(u->data + u->body + data[1]);
    memmove(code + at[1], code + at[1] + 7, (size_t)(size[1] - at[1] - 7) * 2);
    u->data[u->body + sp[1]] = (unsigned char)(size[1] - 7);
    u->data[u->body + sp[1] + 1] = (unsigned char)((size[1] - 7) >> 8);

    /* into the scene, a longer copy */
    newAt = unit_grow(u, (long)(size[0] + 7) * 2);

    if (newAt < 0)
    {
        snprintf(error, errorSize, "no memory");
        return 0;
    }

    code = (short *)(u->data + u->body + data[0]);
    memcpy(u->data + u->body + newAt, code, (size_t)at[0] * 2);
    memcpy(u->data + u->body + newAt + at[0] * 2, give, sizeof(give));
    memcpy(u->data + u->body + newAt + (at[0] + 7) * 2, code + at[0], (size_t)(size[0] - at[0]) * 2);
    u->data[u->body + sp[0]] = (unsigned char)(size[0] + 7);
    u->data[u->body + sp[0] + 1] = (unsigned char)((size[0] + 7) >> 8);
    put32(u->data + u->body + sp[0] + 4, (uint32_t)newAt);
    return 1;
}

/* The scene's camera follows its instance 1's spline (SPLINE0) and looks at
 * instance 2's (SPLINE1), around instance 0, the marker Raziel is set on.
 * forge6's look at a point below the marker (Raziel's legs, on the forge's
 * dais); the Water Forge's (the Remaster's aluka13: the same scene) look at
 * his chest from far behind him, sweeping across the hall. Those are carried
 * over, about the marker: turned as the markers are (forge6 faces the other
 * way), moved as from one marker to the other. Splines hold places in the
 * level, so their keys (and slopes) are turned and moved; the intros' own
 * positions too. */
static long scene_intro(const unsigned char *data, long body, long size, int k)
{
    uint32_t pi = le32(data + body + 0xDC), ev, list, ob, id, t, il;
    int count, i;

    if ((pi == 0) || (le32(data + body + pi) == 0))
    {
        return -1;
    }

    ev = le32(data + body + pi + 4);
    list = le32(data + body + ev + 0x10);
    ob = le32(data + body + list + k * 4);
    id = le32(data + body + ob + 8);
    t = le32(data + body);
    il = le32(data + body + t + 12);
    count = (int)le32(data + body + t + 8);

    for (i = 0; (i < count) && (body + (long)il + (i + 1) * 0x4C <= size); i++)
    {
        if (le32(data + body + il + i * 0x4C + 20) == id)
        {
            return (long)il + i * 0x4C;
        }
    }

    return -1;
}

static short get16(const unsigned char *p)
{
    return (short)(p[0] | (p[1] << 8));
}

static void put16(unsigned char *p, int v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)((unsigned)v >> 8);
}

static int sunlight_camera(Unit *u, char *error, size_t errorSize)
{
    char file[MAX_PATH];
    unsigned char *w;
    long ws = 0, wb, wIntro[3], uIntro[3];
    double turn, c, sn;
    int k, i, mw[3], mu[3];

    snprintf(file, sizeof(file), "%s\\AREA\\" FORGE_FILE, remaster_dir);
    w = read_whole(file, &ws);

    if (w == NULL)
    {
        snprintf(error, errorSize, "the Water Forge (%s) can't be read", FORGE_FILE);
        return 0;
    }

    wb = (long)(((le32(w) + 512) / 512) * 512 * 4);

    for (k = 0; k < 3; k++)
    {
        wIntro[k] = scene_intro(w, wb, ws, k);
        uIntro[k] = scene_intro(u->data, u->body, u->size, k);

        if ((wIntro[k] < 0) || (uIntro[k] < 0) || ((k > 0) &&
            ((le32(w + wb + wIntro[k] + 0x38) == 0) || (le32(u->data + u->body + uIntro[k] + 0x38) == 0))))
        {
            snprintf(error, errorSize, "%s: its scene's camera isn't the one expected", u->name);
            free(w);
            return 0;
        }
    }

    for (i = 0; i < 3; i++)
    {
        mw[i] = get16(w + wb + wIntro[0] + 32 + 2 * i);
        mu[i] = get16(u->data + u->body + uIntro[0] + 32 + 2 * i);
    }

    turn = (get16(u->data + u->body + uIntro[0] + 28) - get16(w + wb + wIntro[0] + 28)) * (3.14159265358979 * 2 / 4096);
    c = cos(turn);
    sn = sin(turn);

    for (k = 1; k < 3; k++)
    {
        uint32_t wSpline = le32(w + wb + le32(w + wb + wIntro[k] + 0x38));
        uint32_t uSpline = le32(u->data + u->body + le32(u->data + u->body + uIntro[k] + 0x38));
        uint32_t wKeys = le32(w + wb + wSpline);
        int n = get16(w + wb + wSpline + 4), j;
        long keys;
        unsigned char *intro;

        if ((wSpline == 0) || (uSpline == 0) || (n <= 0) || (wb + (long)wKeys + n * 0x20 > ws))
        {
            snprintf(error, errorSize, "%s: its scene's camera isn't the one expected", u->name);
            free(w);
            return 0;
        }

        /* the keys: in place when as many, else a new list */
        if (get16(u->data + u->body + uSpline + 4) == n)
        {
            keys = (long)le32(u->data + u->body + uSpline);
        }
        else if ((keys = unit_grow(u, (long)n * 0x20)) < 0)
        {
            snprintf(error, errorSize, "no memory");
            free(w);
            return 0;
        }

        for (j = 0; j < n; j++)
        {
            const unsigned char *from = w + wb + wKeys + j * 0x20;
            unsigned char *to = u->data + u->body + keys + j * 0x20;
            double x = get16(from + 2) - mw[0], y = get16(from + 4) - mw[1];
            int v;

            memcpy(to, from, 0x20);
            put16(to + 2, mu[0] + (int)floor(x * c - y * sn + 0.5));
            put16(to + 4, mu[1] + (int)floor(x * sn + y * c + 0.5));
            put16(to + 6, mu[2] + get16(from + 6) - mw[2]);

            for (v = 8; v < 0x20; v += 12)
            {
                double dx = (int32_t)le32(from + v), dy = (int32_t)le32(from + v + 4);

                put32(to + v, (uint32_t)(int32_t)floor(dx * c - dy * sn + 0.5));
                put32(to + v + 4, (uint32_t)(int32_t)floor(dx * sn + dy * c + 0.5));
            }
        }

        put32(u->data + u->body + uSpline, (uint32_t)keys);
        put16(u->data + u->body + uSpline + 4, n);
        memcpy(u->data + u->body + uSpline + 6, w + wb + wSpline + 6, 2);   /* type, flags */

        intro = u->data + u->body + uIntro[k];

        {
            const unsigned char *wi = w + wb + wIntro[k];
            double x = get16(wi + 32) - mw[0], y = get16(wi + 34) - mw[1];

            put16(intro + 32, mu[0] + (int)floor(x * c - y * sn + 0.5));
            put16(intro + 34, mu[1] + (int)floor(x * sn + y * c + 0.5));
            put16(intro + 36, mu[2] + get16(wi + 36) - mw[2]);
        }
    }

    free(w);
    return 1;
}

static int prepare_sunlight(Group *g)
{
    ProtoBigFile *bf = open_retail_disc();
    unsigned char header[36];
    unsigned char *hd = NULL, *ad = NULL;
    long hs = 0, as = 0;
    char path[MAX_PATH];
    Unit *u = &g->units[0];
    int ok = 0;

    if (bf == NULL)
    {
        snprintf(g->error, sizeof(g->error), "the game's disc isn't in the disc folder");
        return 0;
    }

    area_path(SUNLIGHT_HOST, "drm", path, sizeof(path));
    hd = proto_bigfile_read(bf, path, &hs);
    area_path(FORGE_AS, "drm", path, sizeof(path));
    ad = proto_bigfile_read(bf, path, &as);

    if ((hd == NULL) || (ad == NULL))
    {
        snprintf(g->error, sizeof(g->error), "%s or %s isn't on the disc as expected", SUNLIGHT_HOST, FORGE_AS);
        goto done;
    }

    if (!forge_raziel_light(u, SUNLIGHT_HOST, hd, hs, g->error, sizeof(g->error)) ||
        !forge_music(u, ad, as, g->error, sizeof(g->error)) || !forge_voice(u, g->error, sizeof(g->error)) ||
        !forge_condition(u, g->error, sizeof(g->error)) || !sunlight_ability_in_scene(u, g->error, sizeof(g->error)) ||
        !sunlight_camera(u, g->error, sizeof(g->error)) ||
        !forge_objects(u, ad, as, sunlight_objects, SUNLIGHT_IDS, g->error, sizeof(g->error)))
    {
        goto done;
    }

    /* aluka47's unit flags */
    {
        long ab = (long)(((le32(ad) + 512) / 512) * 512 * 4);

        if (ab + 0xD0 > as)
        {
            snprintf(g->error, sizeof(g->error), "%s isn't on the disc as expected", FORGE_AS);
            goto done;
        }

        memcpy(u->data + u->body + 0xCC, ad + ab + 0xCC, 4);
    }

    ok = host_block(g, bf, SUNLIGHT_HOST, SUNLIGHT_AS, header);

done:
    free(hd);
    free(ad);
    proto_bigfile_close(bf);
    return ok;
}

static int convert_group(Group *g, const char *lost, int *reducedOut)
{
    int reduced = 0;
    int budget = BLOCK_W * BLOCK_H * 70 / 100;
    char order[MAX_UNITS];
    int i, a;

    link_neighbours(g);

    /* a block started already (the Water Forge's, prepare_forge) stays */
    if (g->gateImage == NULL)
    {
        g->gateUnit = -1;

        if (!prepare_gate(g))
        {
            return 0;
        }
    }

    if (!make_regions(g))
    {
        return 0;
    }

    /* The gate rooms' textures leave no row for a table of 256 colours, so
     * what a gate's doorway shows gets 16 */
    for (i = 0; (g->gateUnit >= 0) && (i < g->regionCount); i++)
    {
        while ((g->regions[i]->mode > 0) && (g->regions[i]->users & g->units[g->gateUnit].neighbours))
        {
            reduce(g->regions[i]);
        }
    }

    g->occupied = calloc((size_t)g->unitCount, sizeof(*g->occupied));

    /* first without trying: each unit's own textures down to 70% of its
     * block, the units in name order */
    for (a = 0; a < g->unitCount; a++)
    {
        order[a] = (char)a;
    }

    for (a = 0; a < g->unitCount; a++)
    {
        int b;

        for (b = a + 1; b < g->unitCount; b++)
        {
            if (strcmp(g->units[(int)order[b]].name, g->units[(int)order[a]].name) < 0)
            {
                char t = order[a];

                order[a] = order[b];
                order[b] = t;
            }
        }
    }

    for (a = 0; a < g->unitCount; a++)
    {
        uint64_t bit = (uint64_t)1 << order[a];

        for (;;)
        {
            long own = 0;
            Region *r;

            for (i = 0; i < g->regionCount; i++)
            {
                if (g->regions[i]->users & bit)
                {
                    own += g->regions[i]->pw * g->regions[i]->th;
                }
            }

            if (own <= budget)
            {
                break;
            }

            r = largest_region(g, bit, NULL, 0);

            if (r == NULL)
            {
                break;
            }

            reduce(r);
            reduced++;
        }
    }

    for (;;)
    {
        int noRoom = -1;
        Region *done[4];
        int k;

        if (layout(g, &noRoom))
        {
            break;
        }

        if (noRoom < 0)
        {
            return 0;
        }

        for (k = 0; k < 4; k++)
        {
            done[k] = largest_region(g, (uint64_t)1 << noRoom, done, k);

            if (done[k] == NULL)
            {
                break;
            }

            reduce(done[k]);
            reduced++;
        }

        if (k == 0)
        {
            snprintf(g->error, sizeof(g->error), "%s: its textures don't fit even at 16 colours", g->units[noRoom].name);
            return 0;
        }
    }

    *reducedOut = reduced;

    /* the next gate room's emblem goes where this one has nothing */
    for (i = 0; (gate_atlas != NULL) && (g->gateUnit >= 0) && (i < BLOCK_W * BLOCK_H); i++)
    {
        gate_atlas->busy[i] |= (g->occupied[g->gateUnit][i / BLOCK_W][(i % BLOCK_W) / 64] >> (i % 64)) & 1;
    }

    /* each unit's block and entries */
    {
        uint16_t *image = (uint16_t *)malloc(BLOCK_W * BLOCK_H * 2);

        for (a = 0; a < g->unitCount; a++)
        {
            Unit *u = &g->units[a];
            uint64_t bit = (uint64_t)1 << a;
            char path[MAX_PATH];
            int t;

            if ((a == g->gateUnit) && (g->gateImage != NULL))
            {
                memcpy(image, g->gateImage, BLOCK_W * BLOCK_H * 2);
            }
            else
            {
                memset(image, 0, BLOCK_W * BLOCK_H * 2);
            }

            for (i = 0; i < g->regionCount; i++)
            {
                Region *r = g->regions[i];
                int y;

                if (!(r->blocks & bit))
                {
                    continue;
                }

                for (y = 0; y < r->th; y++)
                {
                    uint16_t *line = image + (r->atY + y) * BLOCK_W + r->atX;
                    const uint16_t *row = r->pix + y * r->tw;
                    int px;

                    if (r->mode == 2)
                    {
                        memcpy(line, row, (size_t)r->tw * 2);
                        continue;
                    }

                    for (px = 0; px < r->pw; px++)
                    {
                        int per = per_word(r->mode);
                        int bits = 16 / per;
                        uint16_t w = 0;
                        int k;

                        for (k = 0; k < per; k++)
                        {
                            int tx = px * per + k;

                            if (tx < r->tw)
                            {
                                const uint16_t *found = (const uint16_t *)bsearch(&row[tx], r->table->colours,
                                    (size_t)r->table->count, 2, compare_u16);

                                w |= (uint16_t)((found - r->table->colours) << (k * bits));
                            }
                        }

                        line[px] = w;
                    }
                }
            }

            for (t = 0; t < g->tableCount; t++)
            {
                Table *tb = &g->tables[t];

                if (tb->blocks & bit)
                {
                    memcpy(image + tb->atY * BLOCK_W + tb->atX, tb->colours, (size_t)tb->count * 2);
                }
            }

            /* the entries */
            for (i = 0; i < u->entryCount; i++)
            {
                if (u->entries[i].done)
                {
                    continue;
                }

                Entry *e = &u->entries[i];
                Region *r = e->region;
                unsigned char *p = entry_bytes(u, e);
                int base = (r->atX / 64) * 64;
                int per = per_word(r->mode);
                int texel0 = (r->atX - base) * per;
                int abr = (e->tpage >> 5) & 3;
                int tpage = (r->mode << 7) | (abr << 5) | ((512 + base) >> 6);
                int clut = (r->mode < 2) ? ((r->clutY << 6) | ((512 + r->clutX) >> 4)) : 0;
                int k;

                for (k = 0; k < 3; k++)
                {
                    int uu = e->us[k] - e->regionBox[0] + texel0;
                    int vv = e->vs[k] - e->regionBox[1] + r->atY;

                    if ((uu < 0) || (uu > 255) || (vv < 0) || (vv > 255))
                    {
                        snprintf(g->error, sizeof(g->error), "%s: a texture landed out of its page", u->name);
                        free(image);
                        return 0;
                    }

                    p[k * 4] = (unsigned char)uu;
                    p[k * 4 + 1] = (unsigned char)vv;
                }

                p[2] = (unsigned char)clut;
                p[3] = (unsigned char)(clut >> 8);
                p[6] = (unsigned char)tpage;
                p[7] = (unsigned char)(tpage >> 8);
            }

            /* the unit's VRAM block, and no animated textures for now (they
             * move rectangles in the Remaster's coordinates) */
            {
                unsigned char *h = u->data + u->body + 0x9C;

                memset(h, 0, 4);
                h[4] = BLOCK_W & 0xFF;
                h[5] = BLOCK_W >> 8;
                h[6] = BLOCK_H & 0xFF;
                h[7] = BLOCK_H >> 8;

                if (u->ani != 0)
                {
                    memset(u->data + u->body + u->ani, 0, 4);
                }
            }

            snprintf(path, sizeof(path), "%s\\%s.drm", lost, u->path);

            if (!write_file(path, u->data, (size_t)u->size, NULL, 0))
            {
                snprintf(g->error, sizeof(g->error), "cannot write %s", path);
                free(image);
                return 0;
            }

            snprintf(path, sizeof(path), "%s\\%s.crm", lost, u->path);

            if (!write_file(path, crm_header, sizeof(crm_header), image, BLOCK_W * BLOCK_H * 2))
            {
                snprintf(g->error, sizeof(g->error), "cannot write %s", path);
                free(image);
                return 0;
            }
        }

        free(image);
    }

    return 1;
}

/* The Remaster's objects with no textures of their own (no .crm): their
 * faces draw from the unit they are in, at the Remaster's places. Each unit
 * that places one gets its texture entries as entries of its own, so they
 * are laid out with the unit's; the object is written with them pointing
 * there (write_objects). An object in several units of a group points the
 * same way in each: its pages are its own, so its regions are the same. */
static int add_objects(Group *g)
{
    int a;

    for (a = 0; a < g->unitCount; a++)
    {
        Unit *u = &g->units[a];
        const unsigned char *t = u->data + u->body + u->terrain;
        int count = (int)le32(t + 8), i;
        uint32_t list = le32(t + 0xC);

        for (i = 0; (i < count) && (u->body + (long)list + (i + 1) * 0x4C <= u->size); i++)
        {
            char name[UNIT_NAME + 1], file[MAX_PATH];
            unsigned char *d;
            long size = 0, body;
            int o, m, models, total = 0;
            Entry *grown;

            memcpy(name, u->data + u->body + list + i * 0x4C, UNIT_NAME);
            name[UNIT_NAME] = '\0';

            for (o = 0; (o < g->objectCount) && (_stricmp(g->objects[o].name, name) != 0); o++)
            {
            }

            if (o == g->objectCount)
            {
                snprintf(file, sizeof(file), "%s\\OBJECT\\%s\\%s.PCM", remaster_dir, name, name);
                d = read_whole(file, &size);

                if (d == NULL)
                {
                    continue;
                }

                body = (long)(((le32(d) + 512) / 512) * 512 * 4);

                /* its own textures (vramSize.x isn't -1), or room for no more */
                if ((body + 0x48 > size) || ((le32(d + body + 0x44) & 0xFFFF) != 0xFFFF) ||
                    (g->objectCount == (int)(sizeof(g->objects) / sizeof(g->objects[0]))))
                {
                    free(d);
                    continue;
                }

                snprintf(g->objects[o].name, sizeof(g->objects[o].name), "%s", name);
                _strlwr(g->objects[o].name);
                g->objects[o].data = d;
                g->objects[o].size = size;
                g->objectCount++;
            }
            else
            {
                /* once per unit */
                int seen = 0, j;

                for (j = 0; j < i; j++)
                {
                    seen |= (_strnicmp((const char *)u->data + u->body + list + j * 0x4C, name, UNIT_NAME) == 0);
                }

                if (seen)
                {
                    continue;
                }
            }

            d = g->objects[o].data;
            size = g->objects[o].size;
            body = (long)(((le32(d) + 512) / 512) * 512 * 4);
            models = (int)(int16_t)(d[body + 8] | (d[body + 9] << 8));

            for (m = 0; m < models; m++)
            {
                uint32_t model = le32(d + body + le32(d + body + 0xC) + m * 4);
                uint32_t start = le32(d + body + model + 0x30), end = le32(d + body + model + 0x34);

                total += ((start != 0) && (end > start) && (body + (long)end <= size)) ? (int)((end - start) / 16) : 0;
            }

            if (total == 0)
            {
                continue;
            }

            grown = (Entry *)realloc(u->entries, (size_t)(u->entryCount + total) * sizeof(Entry));

            if (grown == NULL)
            {
                snprintf(g->error, sizeof(g->error), "no memory for %s's objects", u->name);
                return 0;
            }

            u->entries = grown;

            for (m = 0; m < models; m++)
            {
                uint32_t model = le32(d + body + le32(d + body + 0xC) + m * 4);
                uint32_t start = le32(d + body + model + 0x30), end = le32(d + body + model + 0x34), off;

                if ((start == 0) || (end <= start) || (body + (long)end > size))
                {
                    continue;
                }

                for (off = start; off < end; off += 16)
                {
                    Entry *e = &u->entries[u->entryCount++];

                    memset(e, 0, sizeof(*e));
                    e->at = d + body + off;
                    read_entry(e, e->at);
                }
            }
        }
    }

    return 1;
}

/* the objects of add_objects, beside the units ("" or "uncut\") */
static int write_objects(Group *g, const char *lost, const char *prefix)
{
    int o;

    for (o = 0; o < g->objectCount; o++)
    {
        char path[MAX_PATH];

        snprintf(path, sizeof(path), "%s\\%skain2\\object\\%s\\%s.drm", lost, prefix, g->objects[o].name, g->objects[o].name);

        if (!write_file(path, g->objects[o].data, (size_t)g->objects[o].size, NULL, 0))
        {
            snprintf(g->error, sizeof(g->error), "cannot write %s", path);
            return 0;
        }
    }

    return 1;
}

static void free_group(Group *g)
{
    int i;

    for (i = 0; i < g->objectCount; i++)
    {
        free(g->objects[i].data);
    }

    for (i = 0; i < g->unitCount; i++)
    {
        free(g->units[i].data);
        free(g->units[i].entries);
    }

    for (i = 0; i < g->regionCount; i++)
    {
        free(g->regions[i]->pix);
        free(g->regions[i]->colours);
        free(g->regions[i]);
    }

    free(g->regions);
    free(g->tables);
    free(g->occupied);
    free(g->gateImage);
    free(g->preset);
    memset(g, 0, sizeof(*g));
}

/* the files of one pattern of a group ("UNDRCT\BIN\*.PCM") */
static int add_pattern(Group *g, const char *pattern)
{
    char query[MAX_PATH];
    char folder[MAX_PATH];
    WIN32_FIND_DATAA found;
    HANDLE h;
    char *slash;

    snprintf(query, sizeof(query), "%s\\AREA\\%s", remaster_dir, pattern);
    snprintf(folder, sizeof(folder), "%s", query);
    slash = strrchr(folder, '\\');
    *slash = '\0';
    h = FindFirstFileA(query, &found);

    if (h == INVALID_HANDLE_VALUE)
    {
        return 0;
    }

    do
    {
        char file[MAX_PATH];

        if (g->unitCount >= MAX_UNITS)
        {
            break;
        }

        snprintf(file, sizeof(file), "%s\\%s", folder, found.cFileName);

        if (!load_unit(g, file))
        {
            snprintf(g->error, sizeof(g->error), "%s can't be read", found.cFileName);
            FindClose(h);
            return 0;
        }
    } while (FindNextFileA(h, &found));

    FindClose(h);

    /* the units in name order, as the converter reads them */
    return 1;
}

/* The objects the Lost Levels use that the disc lacks: every object of the
 * Remaster's OBJECT folder with a .PCM (the disc has none of them) */
static int copy_objects(const char *lost, int *copied)
{
    char query[MAX_PATH];
    WIN32_FIND_DATAA found;
    HANDLE h;

    *copied = 0;
    snprintf(query, sizeof(query), "%s\\OBJECT\\*", remaster_dir);
    h = FindFirstFileA(query, &found);

    if (h == INVALID_HANDLE_VALUE)
    {
        return 0;
    }

    do
    {
        char name[64];
        char src[MAX_PATH];
        char dst[MAX_PATH];
        unsigned char *data;
        long size = 0;

        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (found.cFileName[0] == '.') ||
            (strlen(found.cFileName) >= sizeof(name)))
        {
            continue;
        }

        snprintf(name, sizeof(name), "%s", found.cFileName);
        snprintf(src, sizeof(src), "%s\\OBJECT\\%s\\%s.PCM", remaster_dir, name, name);
        data = read_whole(src, &size);

        if (data == NULL)
        {
            continue;
        }

        _strlwr(name);
        snprintf(dst, sizeof(dst), "%s\\kain2\\object\\%s\\%s.drm", lost, name, name);

        if (write_file(dst, data, (size_t)size, NULL, 0))
        {
            (*copied)++;
        }

        free(data);
    } while (FindNextFileA(h, &found));

    FindClose(h);

    return 1;
}

int lost_levels_extract(const char *remaster, LostLevelsProgress progress, void *ctx, char *report, size_t reportSize)
{
    char lost[MAX_PATH];
    char path[MAX_PATH];
    FILE *units;
    int objects = 0;
    int gi;
    int ok = 1;

    if ((report != NULL) && (reportSize > 0))
    {
        report[0] = '\0';
    }

    snprintf(remaster_dir, sizeof(remaster_dir), "%s", remaster);
    lost_levels_folder(lost, sizeof(lost));
    CreateDirectoryA(lost, NULL);

    /* not ready while it works */
    snprintf(path, sizeof(path), "%s\\" INDEX_NAME, lost);
    DeleteFileA(path);

    snprintf(path, sizeof(path), "%s\\units.txt", lost);
    units = fopen(path, "w");

    if (units == NULL)
    {
        append(report, reportSize, "Cannot write to %s.\n", lost);
        return 0;
    }

    fprintf(units, "# The Lost Levels' units the disc lacks borrow %s's bigfile directory\n", BORROWED_UNIT);

    /* the objects first: the units' conversion rewrites some (add_objects) */
    say(progress, ctx, "Copying the objects the disc lacks...");
    copy_objects(lost, &objects);

    say(progress, ctx, "Reading the warp gate rooms from the game's disc...");
    gate_atlas = load_gate_atlas();

    for (gi = 0; (gi < (int)(sizeof(groups) / sizeof(groups[0]))) && ok; gi++)
    {
        Group *g = (Group *)calloc(1, sizeof(Group));
        int reduced = 0;
        int p;

        say(progress, ctx, "Converting the %s (its textures from the Remaster's pages)...", groups[gi].name);

        for (p = 0; groups[gi].files[p] != NULL; p++)
        {
            if (!add_pattern(g, groups[gi].files[p]) && (g->error[0] != '\0'))
            {
                break;
            }
        }

        qsort(g->units, (size_t)g->unitCount, sizeof(Unit), compare_names);

        if ((g->unitCount == 0) || (g->error[0] != '\0') || !add_objects(g) || !convert_group(g, lost, &reduced) ||
            !write_objects(g, lost, ""))
        {
            append(report, reportSize, "%s: %s\n", groups[gi].name,
                (g->error[0] != '\0') ? g->error : "its units weren't found in the Remaster's AREA folder");
            ok = 0;
        }
        else
        {
            int a;

            for (a = 0; a < g->unitCount; a++)
            {
                if (strcmp(g->units[a].name, BORROWED_UNIT) != 0)
                {
                    fprintf(units, "%s = %s\n", g->units[a].name, BORROWED_UNIT);
                }
            }
        }

        free_group(g);
        free(g);
    }

    fclose(units);

    /* -uncut: the Water Forge in aluka47's place (lost\uncut) */
    if (ok)
    {
        Group *g = (Group *)calloc(1, sizeof(Group));
        int reduced = 0;
        char file[MAX_PATH];

        say(progress, ctx, "Putting the Water Forge in the Fire Forge's place, for -uncut...");
        snprintf(file, sizeof(file), "%s\\AREA\\" FORGE_FILE, remaster_dir);

        if ((g == NULL) || !load_unit(g, file))
        {
            append(report, reportSize, "The Water Forge (%s) can't be read.\n", FORGE_FILE);
            ok = 0;
        }
        else
        {
            Unit *u = &g->units[0];

            snprintf(u->name, sizeof(u->name), "%s", FORGE_AS);
            snprintf(u->path, sizeof(u->path), "uncut\\kain2\\area\\aluka\\bin\\%s", FORGE_AS);

            if (!prepare_forge(g) || !add_objects(g) || !convert_group(g, lost, &reduced) || !write_objects(g, lost, "uncut\\"))
            {
                append(report, reportSize, "The Water Forge for -uncut: %s\n", g->error);
                ok = 0;
            }
            else
            {
                /* aluka14's block: the forge's (its own, with the forge's
                 * textures added) */
                unsigned char *block;
                long blockSize = 0;
                char from[MAX_PATH];

                snprintf(from, sizeof(from), "%s\\%s.crm", lost, u->path);
                block = read_whole(from, &blockSize);
                snprintf(path, sizeof(path), "%s\\uncut\\kain2\\area\\aluka\\bin\\%s.crm", lost, FORGE_HOST);

                if ((block == NULL) || (blockSize != 36 + BLOCK_W * BLOCK_H * 2) ||
                    !write_file(path, forge_host_header, sizeof(forge_host_header), block + 36, BLOCK_W * BLOCK_H * 2))
                {
                    append(report, reportSize, "Cannot write %s.\n", path);
                    ok = 0;
                }

                free(block);
            }
        }

        if (g != NULL)
        {
            free_group(g);
            free(g);
        }
    }

    /* -uncut: the Sunlight Forge's textures in conecte1's block
     * (lost\sunlight) */
    if (ok)
    {
        Group *g = (Group *)calloc(1, sizeof(Group));
        int reduced = 0;
        char file[MAX_PATH];

        say(progress, ctx, "Laying the Sunlight Forge's textures out beside conecte1's, for -uncut...");
        snprintf(file, sizeof(file), "%s\\AREA\\" SUNLIGHT_FILE, remaster_dir);

        if ((g == NULL) || !load_unit(g, file))
        {
            append(report, reportSize, "The Sunlight Forge (%s) can't be read.\n", SUNLIGHT_FILE);
            ok = 0;
        }
        else
        {
            snprintf(g->units[0].path, sizeof(g->units[0].path), "sunlight\\%s", g->units[0].name);

            if (!prepare_sunlight(g) || !convert_group(g, lost, &reduced))
            {
                append(report, reportSize, "The Sunlight Forge for -uncut: %s\n", g->error);
                ok = 0;
            }
        }

        if (g != NULL)
        {
            free_group(g);
            free(g);
        }
    }

    free_pages();

    /* Cathedral Pinnacle, from the Defiance Remaster when it is installed
     * (else it is converted when chosen, the launcher asking for its folder) */
    if (ok)
    {
        char defiance[MAX_PATH];
        char error[512];

        if (defiance_find(defiance, sizeof(defiance)))
        {
            say(progress, ctx, "Converting Cathedral Pinnacle from Legacy of Kain: Defiance Remastered...");

            if (!defiance_convert(defiance, error, sizeof(error)))
            {
                append(report, reportSize, "Cathedral Pinnacle: %s\n", error);
                ok = 0;
            }
        }
    }

    if (ok)
    {
        FILE *index;

        snprintf(path, sizeof(path), "%s\\" INDEX_NAME, lost);
        index = fopen(path, "w");

        if (index != NULL)
        {
            int r;

            fprintf(index, "objects %d\nversion %d\n", objects, INDEX_VERSION);

            /* the two rooms' emblems, for the other warp gates */
            for (r = 0; (gate_atlas != NULL) && (r < gate_atlas->rectCount); r++)
            {
                fprintf(index, "gate_vram %d %d %d %d\n", gate_atlas->rects[r][0], gate_atlas->rects[r][1],
                    gate_atlas->rects[r][2], gate_atlas->rects[r][3]);
            }

            fclose(index);
        }
        else
        {
            ok = 0;
        }
    }

    free_gate_atlas();

    return ok;
}
