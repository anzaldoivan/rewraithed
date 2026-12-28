/*
 * The mod MOD_WORLD_MAP: a map of Nosgoth in the pause menu. It has the places that Raziel
 * has seen, where he is, the health and energy upgrades of each place, and what to do
 * next. The pictures are the player's own (world_map_pictures.c).
 *
 * The map reads what each save has already, so it is right in older saves too. The story is
 * in the variables of the units' events, and the upgrades are objects that are gone for
 * good. Only the places seen are the map's own. They are an event of the unit 0, which does
 * not exist. So the game keeps it in the save and never asks for it, also without the mod.
 *
 * With -uncut some units belong to another place, and four places are new. The tables
 * have rows for retail, for -uncut and for both.
 *
 * Called from the pause menu (MENUDEFS.c) and from GAMELOOP.c, for each new unit and for the
 * HUD (fixups).
 */
#include "common.h"
#include "Game/DRAW.h"
#include "Game/EVENT.h"
#include "Game/FONT.h"
#include "Game/GAMELOOP.h"
#include "Game/INSTANCE.h"
#include "Game/LOAD3D.h"
#include "Game/MENU/MENU.h"
#include "Game/MENU/MENUUTIL.h"
#include "Game/SAVEINFO.h"
#include "mod_list.h"
#include "port/textures.h"
#include "settings.h"
#include "world_map.h"

int port_has_flag(const char *name);
int port_event_variable(long area, int number, int variable);   /* qol.c */

extern int g_portViewW, g_portViewH;        /* port/psycross/psyx_port.cpp */

enum { RETAIL = 1, UNCUT = 2, BOTH = RETAIL | UNCUT, LATE = 4 };

/* the list, from the top. x, y: the middle of the icon, on the screen */
static const struct
{
    unsigned char place, version;
    short x, y;
    int glyph;                  /* the one that is there (its number in GLYPH.c), or 0. Who has it was there */
    char *name;                 /* the font has small letters only */
} places[] = {
    { PLACE_EXIT, BOTH, 320, 100, 0, "underworld exit" },
    { PLACE_SANCTUARY, BOTH, 264, 200, 0, "sanctuary" },
    { PLACE_LAKE, BOTH, 306, 80, 0, "lake of the dead" },
    { PLACE_STRONGHOLD, BOTH, 270, 80, 0, "stronghold" },
    { PLACE_SUNLIGHT, UNCUT, 306, 158, 6, "sunlight glyph" },
    { PLACE_FIRE, BOTH, 290, 132, 5, "fire glyph" },
    { PLACE_NECROPOLIS, BOTH, 208, 85, 0, "necropolis" },
    { PLACE_FORCE, RETAIL, 228, 90, 1, "force glyph" },
    { PLACE_FORCE, UNCUT, 188, 168, 1, "force glyph" },
    { PLACE_STONE, BOTH, 205, 65, 2, "stone glyph" },
    { PLACE_CATHEDRAL, BOTH, 400, 90, 0, "cathedral" },
    { PLACE_SOUND, RETAIL, 421, 92, 3, "sound glyph" },
    { PLACE_SOUND, UNCUT, 246, 218, 3, "sound glyph" },
    { PLACE_TOMB, BOTH, 220, 230, 0, "sarafan tomb" },
    { PLACE_ABBEY, BOTH, 210, 160, 0, "drowned abbey" },
    { PLACE_CITADEL, BOTH, 306, 26, 0, "human citadel" },
    { PLACE_WATER, BOTH, 308, 48, 4, "water glyph" },
    { PLACE_UNDERCITY, UNCUT, 326, 14, 0, "undercity" },
    { PLACE_SUNLIGHT, RETAIL, 395, 124, 6, "sunlight glyph" },
    { PLACE_CITY, BOTH, 360, 45, 0, "ruined city" },
    { PLACE_SPIRIT, UNCUT, 386, 51, 8, "spirit glyph" },
    { PLACE_SMOKESTACK, UNCUT, 418, 36, 0, "smokestack" },
    { PLACE_RETREAT, UNCUT, 436, 56, 0, "kain's retreat" },
    { PLACE_ORACLE, BOTH, 374, 25, 0, "oracle's cave" },
    { PLACE_CHRONOPLAST, BOTH, 394, 15, 0, "chronoplast" },
};

/* The units of each place: a name and its first and last number. The first row that has a
 * unit counts. Only under1-4 and train1-6, where the game starts, have no place. */
static const struct
{
    char *name;
    unsigned char first, last, place, version;
} units[] = {
    { "out", 13, 14, PLACE_NECROPOLIS, UNCUT },
    { "out", 16, 16, PLACE_NECROPOLIS, UNCUT },
    { "aluka", 40, 40, PLACE_FORCE, UNCUT },
    { "train", 10, 10, PLACE_SUNLIGHT, UNCUT },
    { "mrlock", 1, 2, PLACE_CITY, UNCUT },
    { "adda", 1, 2, PLACE_CITY, UNCUT },
    { "mrlock", 7, 8, PLACE_SPIRIT, UNCUT },
    { "mrlock", 3, 13, PLACE_SMOKESTACK, UNCUT },
    { "lair", 1, 35, PLACE_SMOKESTACK, UNCUT },
    { "retreat", 1, 9, PLACE_RETREAT, UNCUT },
    { "treat", 10, 14, PLACE_RETREAT, UNCUT },
    { "undrct", 1, 26, PLACE_UNDERCITY, UNCUT },
    { "city", 12, 12, PLACE_UNDERCITY, UNCUT },
    { "city", 16, 16, PLACE_UNDERCITY, UNCUT },
    { "forge", 6, 6, PLACE_TOMB, UNCUT },

    { "train", 7, 8, PLACE_EXIT, BOTH },
    { "train", 11, 12, PLACE_EXIT, BOTH },
    { "train", 9, 9, PLACE_SANCTUARY, BOTH },
    { "pillars", 1, 10, PLACE_SANCTUARY, BOTH },
    { "cliff", 1, 1, PLACE_LAKE, BOTH },
    { "clfpil", 1, 4, PLACE_LAKE, BOTH },
    { "clfsubb", 1, 3, PLACE_LAKE, BOTH },
    { "huba", 1, 20, PLACE_STRONGHOLD, BOTH },
    { "fire", 1, 9, PLACE_FIRE, BOTH },
    { "out", 1, 11, PLACE_NECROPOLIS, BOTH },
    { "skinnr", 1, 18, PLACE_NECROPOLIS, BOTH },
    { "out", 13, 16, PLACE_FORCE, BOTH },
    { "stone", 1, 15, PLACE_STONE, BOTH },
    { "cathy", 1, 76, PLACE_CATHEDRAL, BOTH },
    { "soundg", 1, 6, PLACE_SOUND, BOTH },
    { "tomb", 1, 1, PLACE_TOMB, BOTH },
    { "add", 1, 8, PLACE_TOMB, BOTH },
    { "tompil", 1, 5, PLACE_TOMB, BOTH },
    { "chapel", 4, 4, PLACE_TOMB, BOTH },
    { "conecta", 1, 1, PLACE_TOMB, BOTH },
    { "conectb", 1, 1, PLACE_TOMB, BOTH },
    { "conectc", 1, 1, PLACE_TOMB, BOTH },
    { "conectd", 1, 1, PLACE_TOMB, BOTH },
    { "conecte", 1, 1, PLACE_TOMB, BOTH },
    { "boss", 2, 2, PLACE_TOMB, BOTH },
    { "pillar", 3, 3, PLACE_TOMB, BOTH },
    { "bonus", 1, 1, PLACE_TOMB, BOTH },
    { "conect", 1, 1, PLACE_TOMB, BOTH },
    { "conectg", 1, 5, PLACE_ABBEY, BOTH },
    { "aluka", 1, 48, PLACE_ABBEY, BOTH },
    { "city", 1, 21, PLACE_CITADEL, BOTH },
    { "cityout", 1, 5, PLACE_CITADEL, BOTH },
    { "mrlock", 7, 8, PLACE_CITADEL, BOTH },
    { "tower", 1, 6, PLACE_CITADEL, BOTH },
    { "tower", 7, 12, PLACE_WATER, BOTH },
    { "fill", 1, 5, PLACE_SUNLIGHT, BOTH },
    { "pistair", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "suntnl", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "htotun", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "litein", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "litetun", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "gasrm", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "pisaira", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "pisairb", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "filtuna", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "filtunb", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "intvaly", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "sunrm", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "litrnda", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "litrndb", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "suntnlb", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "piston", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "htorm", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "gastuna", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "gastunb", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "pistunl", 1, 1, PLACE_SUNLIGHT, BOTH },
    { "hubb", 1, 4, PLACE_CITY, BOTH },
    { "nighta", 1, 13, PLACE_CITY, BOTH },
    { "nightb", 1, 11, PLACE_CITY, BOTH },
    { "oracle", 1, 24, PLACE_ORACLE, BOTH },
    { "mrlock", 1, 2, PLACE_ORACLE, BOTH },
    { "mrlock", 14, 14, PLACE_ORACLE, BOTH },
    { "chrono", 1, 19, PLACE_CHRONOPLAST, BOTH },
};

enum { HEALTH, ENERGY, KINDS };

/* the upgrades (healthu and eaggotu): the UniqueID and the unit of each */
static const struct
{
    short id, moved;            /* `moved`: its ID with -uncut, when that is another */
    char *unit;
    unsigned char kind;
} upgrades[] = {
    { 4817, 0, "aluka30", HEALTH },
    { 1492, 0, "cathy1", HEALTH },
    { 6022, 0, "cathy48", HEALTH },
    { 789, 0, "city2", HEALTH },
    { 4552, 0, "city15", HEALTH },
    { 1605, 0, "huba4", HEALTH },
    { 4194, 6453, "huba18", HEALTH },      /* huba16 with -uncut */
    { 6263, 0, "mrlock8", HEALTH },
    { 5868, 0, "nightb11", HEALTH },      /* adda2 with -uncut */
    { 859, 0, "out4", HEALTH },
    { 994, 0, "out5", HEALTH },
    { 2973, 0, "pillars8", HEALTH },
    { 917, 0, "stone1", HEALTH },
    { 3170, 0, "train7", HEALTH },
    { 3923, 0, "train9", HEALTH },
    { 2598, 0, "aluka40", ENERGY },      /* out15 with -uncut */
    { 5211, 0, "cathy8", ENERGY },
    { 2218, 0, "city4", ENERGY },
    { 4202, 0, "huba5", ENERGY },
    { 2334, 0, "skinnr18", ENERGY },
};

/* The story, in its order: each step is done when a variable of an event is at least so
 * much. A step that is done counts for the ones before it. A LATE one does not, as he can
 * be there before the story asks for it. A row without words is a second sign of the step
 * above it. The words are hints, and name no enemy. */
static const struct
{
    char *unit;
    unsigned char event, variable, least, version;
    char *words[2];
} goals[] = {
    { "cliff1", 1, 0, 1, BOTH, { "seek the abyss", "of your execution" } },
    { "huba6", 1, 0, 1, BOTH, { "learn the fate", "of the razielim" } },
    { "out1", 2, 0, 1, BOTH, { "search the crypts", "past your keep" } },
    { "out1", 4, 0, 1, BOTH, { NULL } },
    { "skinnr9", 1, 0, 2, BOTH, { "hunt the youngest", "of your brothers" } },
    { "pillars9", 1, 0, 1, BOTH, { "enter the seat of", "the fallen empire" } },
    { "pillars1", 1, 4, 2, RETAIL, { "seek the truth", "at the throne" } },
    { "cathy8", 2, 0, 1, BOTH, { "find the spire", "of a dead faith" } },
    { "cathy55", 4, 4, 2, BOTH, { "slay what nests", "in the spire" } },
    { "pillars1", 1, 4, 2, UNCUT, { "return to the", "broken pillars" } },
    { "tomb1", 1, 0, 1, BOTH, { "unearth the crime", "past the pillars" } },
    { "boss2", 1, 4, 1, BOTH, { "descend into the", "defiled crypts" } },
    { "aluka6", 1, 4, 4, BOTH, { "hunt the brother", "beneath the flood" } },
    { "nighta1", 1, 2, 1, BOTH, { "swim to the lost", "clan of the north" } },
    { "nighta4", 2, 1, 1, BOTH, { "find the proudest", "of your brothers" } },
    { "oracle10", 3, 0, 1, BOTH, { "seek the seer's", "frozen caves" } },
    { "chrono13", 1, 0, 1, BOTH, { "brave the tides", "of time itself" } },
    { "chrono1", 4, 3, 2, RETAIL, { "end your hunt", "for your maker" } },
    { "chrono1", 4, 3, 2, UNCUT, { "face your maker", "beyond time" } },
    { "undrct17", 1, 0, 3, UNCUT | LATE, { "cut out the rot", "under the citadel" } },      /* both doors of the arena */
    { "mrlock6", 1, 0, 2, UNCUT | LATE, { "find the brother", "no one speaks of" } },
    /* The map's own event: he was in the Retreat. This is right while the Retreat is the last place. */
    { "", 0, 2, 1 << (PLACE_RETREAT - 16), UNCUT | LATE, { "climb to your", "maker's refuge" } },
};

/* on the screen */
enum
{
    GOAL_Y = 10,
    LIST_X = 24, LIST_Y = 57, LINE = 13, LINES = 12,
    BAR_X = 15, BAR_HEIGHT = (LINES * LINE) - 4,
    PANEL_X = 336, PANEL_Y = 184, PANEL_WIDTH = 158, PANEL_HEIGHT = 46,
    ICON = 30
};

enum { WHITE = 0, GRAY = 3, YELLOW = 4 };       /* the font's colours */
enum { PLAIN = 0x808080 };                      /* a picture in its own colours */

enum { SPARE_SPACE = 512 };         /* bytes of the save that stay free for the game's own blocks */

/* what the page shows, read when it opens */
static struct
{
    unsigned char rows[PLACES];     /* of places[] */
    int count, chosen;
    int here;                       /* PLACE_, or -1 */
    int seen;                       /* a bit for each PLACE_ */
    int goal;                       /* of goals[], or -1 when the story is over */
    unsigned char found[PLACES][KINDS], all[PLACES][KINDS];
} map;

static int drawn;                   /* the page, in this frame */

static int version(void)
{
    return port_has_flag("-uncut") ? UNCUT : RETAIL;
}

static int is_on(void)
{
    return PORT_RETAIL && port_settings.mods[MOD_WORLD_MAP];
}

int port_world_map_place(long unit)
{
    int now = version();
    int i;

    for (i = 0; i < (int)ARRAY_COUNT(units); i++)
    {
        int number = (short)(unit - LOAD_HashUnit(units[i].name));

        if ((units[i].version & now) && (number >= units[i].first) && (number <= units[i].last))
        {
            return units[i].place;
        }
    }

    return -1;
}

/* The places that a save shows he was in, also from before the mod or with it off. One of
 * their units has a saved event or a change, or he has the glyph there. Another unit's script can
 * make a unit's event, but the disc has that only for the Sanctuary, after he was there. */
static int seen_before(void)
{
    int abilities = INSTANCE_Query(gameTrackerX.playerInstance, queryRazielAbilities);
    int now = version();
    int seen = 0;
    int i, number;

    for (i = 0; i < (int)ARRAY_COUNT(units); i++)
    {
        for (number = units[i].first; (units[i].version & now) && (number <= units[i].last); number++)
        {
            long unit = (short)(LOAD_HashUnit(units[i].name) + number);

            if ((SAVE_GetSavedNextEvent(unit, NULL) != NULL) || (SAVE_HasSavedLevel(unit) != NULL))
            {
                seen |= 1 << port_world_map_place(unit);
            }
        }
    }

    for (i = 0; i < (int)ARRAY_COUNT(places); i++)
    {
        if ((places[i].glyph != 0) && (abilities & (1 << (places[i].glyph + 17))))
        {
            seen |= 1 << places[i].place;
        }
    }

    return seen;
}

/* Adds these places and the one that he is in to those of the save, and returns all. Without
 * space nothing is written: the game stops when a block does not fit. */
static int add_seen(int seen)
{
    SavedEventSmallVars *saved = (SavedEventSmallVars *)SAVE_GetSavedEvent(0, 0);
    int here = port_world_map_place(gameTrackerX.playerInstance->currentStreamUnitID);
    int i;

    seen |= (here >= 0) ? 1 << here : 0;

    if ((saved == NULL) && (SAVE_SizeOfFreeSpace() > SPARE_SPACE))
    {
        saved = (SavedEventSmallVars *)EVENT_CreateSaveEvent(0, 0);
    }

    for (i = 0; (saved != NULL) && (i < 3); i++)
    {
        saved->eventVariables[i] |= (char)(seen >> (i * 8));
        seen |= (unsigned char)saved->eventVariables[i] << (i * 8);
    }

    return seen;
}

void port_world_map_visit(void)
{
    if (is_on())
    {
        add_seen(0);
    }
}

int port_world_map_ready(void)
{
    static int pictures;        /* 1 read, -1 not there */

    if (is_on() && (pictures == 0))
    {
        pictures = port_world_map_read_pictures() ? 1 : -1;
    }

    return pictures == 1;
}

int port_world_map_covers(void)
{
    int covers = drawn;

    drawn = 0;
    return covers;
}

static int next_goal(void)
{
    int now = version();
    int next = -1;
    int i;

    for (i = (int)ARRAY_COUNT(goals) - 1; i >= 0; i--)
    {
        if (!(goals[i].version & now))
        {
            continue;
        }

        if (port_event_variable(LOAD_HashUnit(goals[i].unit), goals[i].event, goals[i].variable) < goals[i].least)
        {
            next = (goals[i].words[0] != NULL) ? i : next;
        }
        else if (!(goals[i].version & LATE))
        {
            break;
        }
    }

    return next;
}

static void open_map(void)
{
    int now = version();
    int i;

    memset(&map, 0, sizeof(map));
    map.here = port_world_map_place(gameTrackerX.playerInstance->currentStreamUnitID);
    map.seen = add_seen(seen_before());
    map.goal = next_goal();

    for (i = 0; i < (int)ARRAY_COUNT(places); i++)
    {
        if (places[i].version & now)
        {
            map.chosen = (places[i].place == map.here) ? map.count : map.chosen;
            map.rows[map.count++] = (unsigned char)i;
        }
    }

    for (i = 0; i < (int)ARRAY_COUNT(upgrades); i++)
    {
        int place = port_world_map_place(LOAD_HashUnit(upgrades[i].unit));

        map.all[place][upgrades[i].kind]++;
        map.found[place][upgrades[i].kind] += SAVE_IsUniqueIDDeadDead(upgrades[i].id) || SAVE_IsUniqueIDDeadDead(upgrades[i].moved);
    }

    /* the main menu leaves another colour in it */
    FONT_SetColorIndexCol(YELLOW, 0xDC, 0xDC, 0x40);
}

static int is_seen(int row)
{
    return (map.seen >> places[map.rows[row]].place) & 1;
}

static char *name_of(int row)
{
    return is_seen(row) ? places[map.rows[row]].name : "locked";
}

/* the width of what is `size` high and square */
static int square(int size)
{
    return (g_portViewW > 0) ? (size * SCREEN_WIDTH * g_portViewH) / (SCREEN_HEIGHT * g_portViewW) : (size * 8) / 5;
}

/* What is put first is in front. */
static void put(const MapPiece *piece, int x, int y, int w, int h, unsigned int color, int solid)
{
    unsigned long **table = gameTrackerX.drawOT + 1;       /* the menus' boxes are there, the words in front */
    POLY_FT4 *poly = (POLY_FT4 *)gameTrackerX.primPool->nextPrim;
    int u = piece->x % PORT_SHEET_TILE, v = piece->y % PORT_SHEET_TILE;
    int right = u + piece->w - 1, bottom = v + piece->h - 1;

    if ((unsigned long *)(poly + 1) > gameTrackerX.primPool->lastPrim)
    {
        return;
    }

    *(unsigned int *)&poly->r0 = color;
    setPolyFT4(poly);
    setSemiTrans(poly, !solid);
    setXY4(poly, x, y, x + w, y, x, y + h, x + w, y + h);
    setUV4(poly, u, v, right, v, u, bottom, right, bottom);
    poly->clut = !solid;            /* by its alpha */
    poly->tpage = (unsigned short)(PORT_PAGE_OUTSIDE | PORT_PAGE_SHEET | PORT_PAGE_MAP | (2 << 7) |
        ((piece->y / PORT_SHEET_TILE) * PORT_SHEET_COLUMNS) | (piece->x / PORT_SHEET_TILE));

    *(unsigned int *)poly = getaddr(table) | 0x9000000;
    *table = (unsigned long *)((uintptr_t)poly & 0xFFFFFF);
    gameTrackerX.primPool->nextPrim = (unsigned long *)(poly + 1);
}

/* over the icon of a row, `down` lower than its middle */
static void put_at(const MapPiece *piece, int row, int down, int w, int h, unsigned int color)
{
    int x = places[map.rows[row]].x, y = places[map.rows[row]].y;

    w = square(w);
    put(piece, x - (w / 2), y + down - (h / 2), w, h, color, 0);
}

static void put_halves(const MapPiece halves[2], int x, int y, int w, int h)
{
    put(&halves[0], x, y, w / 2, h, PLAIN, 0);
    put(&halves[1], x + (w / 2), y, w - (w / 2), h, PLAIN, 0);
}

static void put_bar(int y, int h, int r, int g, int b)
{
    CVECTOR color = { (unsigned char)r, (unsigned char)g, (unsigned char)b, 0 };

    DRAW_FlatQuad(&color, BAR_X, y, BAR_X + 1, y, BAR_X, y + h, BAR_X + 1, y + h, gameTrackerX.primPool, gameTrackerX.drawOT + 1);
}

static void draw_pictures(int first)
{
    /* a wave of 1.5 seconds, 0 to 2048 */
    int wave = (rcos((int)((gameTrackerX.currentTime % 1500) * 4096 / 1500)) + 4096) / 4;
    unsigned int glow = 0x60 + (wave * 0x40 / 2048);
    int thumb = (BAR_HEIGHT * LINES) / map.count;
    int i;

    for (i = map.count - 1; i >= 0; i--)
    {
        int place = places[map.rows[i]].place;
        MapPiece icon = port_world_map_icon(place);

        if (place == map.here)
        {
            put_at(&port_world_map_arrow, i, -11 - (wave / 1024), 17, 9, PLAIN);
        }

        if (is_seen(i))
        {
            put_at(&icon, i, 0, ICON, ICON, PLAIN);
        }
    }

    if (is_seen(map.chosen))
    {
        put_at(&port_world_map_ray, map.chosen, -6, 34, 40, glow * 0x10101);
        put_at(&port_world_map_glow, map.chosen, 0, 40, 32, glow * 0x10101);
    }

    put_halves(port_world_map_line, LIST_X - 4, LIST_Y + ((map.chosen - first) * LINE) + 11, FONT_GetStringWidth(name_of(map.chosen)) + 14, 4);
    put_bar(LIST_Y + (((BAR_HEIGHT - thumb) * first) / (map.count - LINES)), thumb, 214, 208, 180);
    put_bar(LIST_Y, BAR_HEIGHT, 60, 60, 60);
    put_halves(port_world_map_panel, PANEL_X, PANEL_Y, PANEL_WIDTH, PANEL_HEIGHT);

    for (i = 0; i < 16; i++)
    {
        MapPiece tile = { (i % 4) * PORT_SHEET_TILE, (i / 4) * PORT_SHEET_TILE, PORT_SHEET_TILE, PORT_SHEET_TILE };

        put(&tile, (i % 4) * (SCREEN_WIDTH / 4), (i / 4) * (SCREEN_HEIGHT / 4), SCREEN_WIDTH / 4, SCREEN_HEIGHT / 4, PLAIN, 1);
    }
}

static void draw_words(int first)
{
    static char *const kinds[KINDS] = { "health", "energy" };
    char *name = name_of(map.chosen);
    int place = places[map.rows[map.chosen]].place;
    int i;

    if (map.goal >= 0)
    {
        menu_print(LIST_X, GOAL_Y, "objective", GRAY);

        for (i = 0; i < 2; i++)
        {
            menu_print(LIST_X, GOAL_Y + ((i + 1) * LINE), goals[map.goal].words[i], WHITE);
        }
    }

    for (i = first; i < first + LINES; i++)
    {
        menu_print(LIST_X, LIST_Y + ((i - first) * LINE), name_of(i), (i == map.chosen) ? YELLOW : (is_seen(i) ? WHITE : GRAY));
    }

    menu_print(PANEL_X + ((PANEL_WIDTH - FONT_GetStringWidth(name)) / 2), PANEL_Y + 3, name, YELLOW);

    for (i = 0; i < KINDS; i++)
    {
        char count[8] = "?/?";
        int y = PANEL_Y + 17 + (i * LINE);

        if (is_seen(map.chosen))
        {
            sprintf(count, "%d/%d", map.found[place][i], map.all[place][i]);
        }

        menu_print(PANEL_X + 14, y, kinds[i], WHITE);
        menu_print(PANEL_X + PANEL_WIDTH - 14 - FONT_GetStringWidth(count), y, count, WHITE);
    }
}

/* the page's only entry takes up and down. "Back" is the menu's */
static int move(void *gt, long parameter, menu_ctrl_t ctrl)
{
    (void)gt;
    (void)parameter;

    if ((ctrl != menu_ctrl_up) && (ctrl != menu_ctrl_down))
    {
        return menu_sound_none;
    }

    map.chosen = (map.chosen + ((ctrl == menu_ctrl_down) ? 1 : map.count - 1)) % map.count;
    return menu_sound_select;
}

int port_world_map_page(void *gt, int index)
{
    menu_t *menu = ((GameTracker *)gt)->menu;
    int first;

    if (index < 0)
    {
        open_map();
    }

    first = MAX(0, MIN(map.chosen - (LINES / 2), map.count - LINES));
    menu_format(menu, 0, 0, 0, 0, 0, 0, 0);
    menu_item(menu, move, 0, "");
    draw_pictures(first);
    draw_words(first);
    drawn = 1;
    return 0;
}
