/*
 * The world map (port/src/world_map.c) in the pause menu, with the game's menus, font, events
 * and save. What the page draws is read back from the primitives and the printed words.
 */
#include "common.h"
#include "Game/DEBUG.h"
#include "Game/DRAW.h"
#include "Game/EVENT.h"
#include "Game/FONT.h"
#include "Game/GAMELOOP.h"
#include "Game/GAMEPAD.h"
#include "Game/INSTANCE.h"
#include "Game/LOCAL/LOCALSTR.h"
#include "Game/MEMPACK.h"
#include "Game/MENU/MENU.h"
#include "Game/MENU/MENUDEFS.h"
#include "Game/MENU/MENUUTIL.h"
#include "Game/SAVEINFO.h"
#include "Game/SOUND.h"
#include "Game/STREAM.h"
#include "port/textures.h"
#include "settings.h"
#include "world_map.h"
#include "../common/check.h"

#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* units by their IDs, one or two of a place */
enum
{
    UNDER1 = -9234, TRAIN7 = 1532, PILLARS1 = 31442, CLIFF1 = 18513, HUBA6 = 7002, FIRE1 = 1477, SKINNR1 = 20993, SKINNR9 = 21001,
    OUT1 = 992, OUT15 = 1006, CATHY1 = -4798, CATHY8 = -4791, CATHY55 = -4744, TOMB1 = -1703, BOSS2 = 6738, ALUKA6 = 21388,
    NIGHTA1 = -27823, NIGHTA4 = -27820, ORACLE10 = -26866, CHRONO13 = -23383, CHRONO1 = -23395, MRLOCK1 = -10927, MRLOCK8 = -10920,
    ALUKA40 = 21422, LAIR1 = -4607, MRLOCK6 = -10922, UNDRCT17 = -29835, RETREAT1 = -29628
};

enum { UP = 1, DOWN = 2, ENGAGE = 0x80, CANCEL = 0x10, SCENE = 0x4, FORCE_GLYPH = 0x40000, FIRE_GLYPH = 0x400000, NO_GLYPHS = 0x3FFFF, WORDS = 64, NO_LETTER = 0x24 };

GameTracker gameTrackerX;
STracker StreamTracker;
PortSettings port_settings;
long DoMainMenu;

extern unsigned char fontTransTable[128];       /* FONT.c */
extern int g_portViewW, g_portViewH;            /* psyx_port.cpp */

void SAVE_Init_psx(GameTracker *gt);

static int uncut, abilities;
static int pictures, tries;         /* what the reader of the pictures says, and its calls */
static int unit_of_event;           /* the unit that is loaded */
static Level loaded_level;
static Instance raziel;
static InstanceList instances;
static struct { menu_stack_t before; menu_t menu; } memory;      /* menu_push reads the entry before the first one */
static menu_t *menu = &memory.menu;
static int sound, covered;          /* in the last frame: the menu's sounds, and the map was drawn */
static PrimPool prims;
static unsigned long *table[8];

static struct { int x, y, color; char text[40]; } words[WORDS];
static int word_count;

int port_has_flag(const char *name) { return uncut && (strcmp(name, "-uncut") == 0); }
int __wrap_port_world_map_read_pictures(void) { tries++; return pictures; }
int rcos(int angle) { (void)angle; return 4096; }        /* the arrow at its highest */
int port_earlier_areas_on(void) { return 0; }
void port_daylight_restore(void) { }
void port_daylight_save(void) { }

uintptr_t INSTANCE_Query(Instance *instance, int query)
{
    CHECK((instance == &raziel) && (query == queryRazielAbilities));
    return abilities;
}

Level *STREAM_GetLevelWithID(long id) { return (id == unit_of_event) ? &loaded_level : NULL; }
int STREAM_PollLoadQueue(void) { return 0; }
void GAMELOOP_RequestLevelChange(char *name, short number, GameTracker *gameTracker) { (void)name, (void)number, (void)gameTracker; }
int GAMEPAD_DualShockEnabled(void) { return 0; }
void GAMEPAD_DisableDualShock(void) { }
void GAMEPAD_DisplayControllerStatus(int msgY) { (void)msgY; }
void SOUND_SetSfxVolume(int newVol) { (void)newVol; }
void SOUND_SetMusicVolume(int newVol) { (void)newVol; }
void SOUND_SetVoiceVolume(int newVol) { (void)newVol; }
unsigned long SndPlay(unsigned int sample) { (void)sample; sound++; return 0; }
char *localstr_get(localstr_t id) { return (id == LOCALSTR_save_game) ? "save" : (id == LOCALSTR_options) ? "options" : "."; }
void DEBUG_FatalError(const char *fmt, ...) { (void)fmt; CHECK(!"the game stops"); }

char *MEMPACK_Malloc(unsigned long allocSize, unsigned char memType)
{
    static long save[SAVE_BYTES / 4];

    CHECK((memType == MEMORY_TYPE_SAVEINFO) && (allocSize <= sizeof(save)));
    return (char *)save;
}

void DRAW_FlatQuad(CVECTOR *color, short x0, short y0, short x1, short y1, short x2, short y2, short x3, short y3, PrimPool *primPool,
    unsigned long **ot)
{
    (void)color, (void)x1, (void)y1, (void)x2, (void)y2, (void)primPool, (void)ot;
    CHECK((x0 >= 0) && (y0 >= 0) && (x3 > x0) && (y3 > y0) && (y3 <= 240));
}

/* the box of the pause menu */
void DRAW_TranslucentQuad(short x0, short y0, short x1, short y1, short x2, short y2, short x3, short y3,
    short r, short g, short b, short abr, PrimPool *primPool, unsigned long **ot)
{
    (void)x0, (void)y0, (void)x1, (void)y1, (void)x2, (void)y2, (void)x3, (void)y3;
    (void)r, (void)g, (void)b, (void)abr, (void)primPool, (void)ot;
}

void __real_menu_print(int xpos, int ypos, char *text, int color);

void __wrap_menu_print(int xpos, int ypos, char *text, int color)
{
    CHECK((word_count < WORDS) && (strlen(text) < sizeof(words[0].text)));
    words[word_count].x = xpos;
    words[word_count].y = ypos;
    words[word_count].color = color;
    strcpy(words[word_count++].text, text);
    __real_menu_print(xpos, ypos, text, color);
}

/* --- the player --- */

/* a new game, or a start of the program */
static void start(const char *name, int isUncut)
{
    scenario = name;
    uncut = isUncut;
    abilities = 0;
    unit_of_event = 0;
    SAVE_Init_psx(&gameTrackerX);
    raziel.currentStreamUnitID = UNDER1;
}

static void go(long unit)
{
    raziel.currentStreamUnitID = unit;
    port_world_map_visit();
}

/* to each unit that has a place */
static void go_everywhere(void)
{
    int unit;

    for (unit = -32768; unit < 32768; unit++)
    {
        if (port_world_map_place(unit) >= 0)
        {
            go(unit);
        }
    }
}

/* a frame of the menu, with a button */
static void frame(int button)
{
    word_count = sound = 0;
    prims.nextPrim = prims.prim;
    prims.lastPrim = &prims.prim[COUNT(prims.prim)];
    fontTracker.font_buffIndex = 0;
    gameTrackerX.controlCommand[0][1] = button;
    menu_process(menu);
    covered = port_world_map_covers();
}

/* a button, and the next frame, which shows what it did. Returns the sounds */
static int press(int button)
{
    int sounds;

    frame(button);
    sounds = sound;
    frame(0);
    return sounds;
}

static void pause_game(void)
{
    menu_set(menu, menudefs_pause_menu);
    frame(0);
}

/* the lines of the pause menu that can be chosen */
static const char *lines(void)
{
    static char text[80];
    int i;

    text[0] = '\0';

    for (i = 0; i < menu->nitems; i++)
    {
        if (menu->items[i].fn != NULL)
        {
            strcat(strcat(text, menu->items[i].text), " ");
        }
    }

    return text;
}

static void open_map(void)
{
    int i;

    pause_game();

    for (i = 0; (i < 8) && (strcmp(menu->items[menu->stack[0].index].text, "map") != 0); i++)
    {
        press(DOWN);
    }

    CHECK(!covered);
    press(ENGAGE);
    CHECK(covered);
}

static int shows(const char *text)
{
    int i;

    for (i = 0; i < word_count; i++)
    {
        if (strcmp(words[i].text, text) == 0)
        {
            return 1;
        }
    }

    return 0;
}

/* the words are on the screen beside the icons, in letters that the font has */
static void check_words(void)
{
    int i, k;

    CHECK(fontTracker.font_buffIndex < 255);

    for (i = 0; i < word_count; i++)
    {
        int right = words[i].x + FONT_GetStringWidth(words[i].text);

        CHECK((words[i].x >= 24) && (words[i].y >= 8) && (words[i].y <= 226) && (right <= ((words[i].x < 200) ? 188 : 492)));

        for (k = 0; words[i].text[k] != '\0'; k++)
        {
            CHECK((words[i].text[k] == ' ') || (fontTransTable[(int)words[i].text[k]] != NO_LETTER));
        }
    }
}

/* the chosen line of the list: its number in words[] */
static int chosen_line(void)
{
    int i;

    for (i = 0; i < word_count; i++)
    {
        if ((words[i].x < 200) && (words[i].color == 4))
        {
            return i;
        }
    }

    CHECK(!"no line is chosen");
    return 0;
}

static const char *chosen(void)
{
    return words[chosen_line()].text;
}

static void choose(const char *name)
{
    int i;

    for (i = 0; (i < PLACES) && (strcmp(chosen(), name) != 0); i++)
    {
        press(DOWN);
    }

    CHECK(strcmp(chosen(), name) == 0);
}

/* the middles of the icons that the page draws, and how many */
static int icons(int at[PLACES][2])
{
    const POLY_FT4 *poly = (const POLY_FT4 *)prims.prim;
    int count = 0;

    for (; (const unsigned long *)poly < prims.nextPrim; poly++)
    {
        int tile = poly->tpage & PORT_PAGE_NUMBER;
        int y = ((tile / PORT_SHEET_COLUMNS) * PORT_SHEET_TILE) + poly->v0;

        CHECK((port_page_slot(poly->tpage) == PORT_MAP_SLOT) && (poly->u3 > poly->u0) && (poly->v3 > poly->v0));
        CHECK((poly->x3 > poly->x0) && (poly->y3 > poly->y0) && (poly->x3 <= 512));

        if ((y >= MAP_BACKGROUND_SIZE) && (y < MAP_BACKGROUND_SIZE + (3 * MAP_ICON_SIZE)))
        {
            at[count][0] = (poly->x0 + poly->x3) / 2;
            at[count++][1] = (poly->y0 + poly->y3) / 2;
        }
    }

    return count;
}

/* the only polygon with this piece of the sheet, or NULL */
static const POLY_FT4 *drawn(MapPiece piece)
{
    const POLY_FT4 *poly = (const POLY_FT4 *)prims.prim, *found = NULL;

    for (; (const unsigned long *)poly < prims.nextPrim; poly++)
    {
        int tile = poly->tpage & PORT_PAGE_NUMBER;

        if ((((tile % PORT_SHEET_COLUMNS) * PORT_SHEET_TILE) + poly->u0 == piece.x) &&
            (((tile / PORT_SHEET_COLUMNS) * PORT_SHEET_TILE) + poly->v0 == piece.y))
        {
            CHECK(found == NULL);
            found = poly;
        }
    }

    return found;
}

/* `piece` is in the middle of the icon, from left to right */
static int is_over(MapPiece piece, int place)
{
    const POLY_FT4 *poly = drawn(piece), *icon = drawn(port_world_map_icon(place));

    CHECK((poly != NULL) && (icon != NULL));
    return abs((poly->x0 + poly->x3) - (icon->x0 + icon->x3)) <= 2;
}

static int icon_count(void)
{
    int at[PLACES][2];

    return icons(at);
}

/* --- what a save has, made with the game's own functions --- */

static void set_event(long unit, int event, int variable, int value)
{
    SavedEventSmallVars *saved = (SavedEventSmallVars *)SAVE_GetSavedEvent(unit, event);

    saved = (saved == NULL) ? (SavedEventSmallVars *)EVENT_CreateSaveEvent(unit, event) : saved;
    saved->eventVariables[variable] = (char)value;
}

/* --- the scenarios --- */

static void test_entry(void)
{
    long used;

    start("the mod is off", 0);
    port_settings.mods[MOD_WORLD_MAP] = 0;
    pictures = 1;
    used = SAVE_SizeOfFreeSpace();
    go(CATHY1);
    pause_game();
    CHECK(strcmp(lines(), ". save options . ") == 0);
    CHECK((SAVE_SizeOfFreeSpace() == used) && (tries == 0));

    port_settings.mods[MOD_WORLD_MAP] = 1;

#if !PORT_RETAIL
    scenario = "the prototype has no map";
    go(CATHY1);
    pause_game();
    CHECK(strcmp(lines(), ". save options . ") == 0);
    CHECK((SAVE_SizeOfFreeSpace() == used) && (tries == 0));
#else
    /* the answer is kept until the game ends, so it has a process of its own */
    scenario = "a picture is missing";
    int status;

    if (fork() == 0)
    {
        pictures = 0;
        pause_game();
        pause_game();
        CHECK((strcmp(lines(), ". save options . ") == 0) && (tries == 1));
        _exit(0);
    }

    CHECK((wait(&status) > 0) && (status == 0));

    scenario = "the mod is on";
    pause_game();
    pause_game();
    CHECK((strcmp(lines(), ". save map options . ") == 0) && (tries == 1));

    scenario = "a pause in a scene";
    gameTrackerX.streamFlags = SCENE;
    pause_game();
    CHECK(strcmp(lines(), ". ") == 0);
    gameTrackerX.streamFlags = 0;
#endif
}

static void test_save(void)
{
    static char kept[SAVE_BYTES];
    char *buffer = MEMPACK_Malloc(SAVE_BYTES, MEMORY_TYPE_SAVEINFO);
    long used;

    start("the places seen stay in the save", 0);
    go(UNDER1);
    go(TRAIN7);
    go(CHRONO1);
    used = SAVE_SizeOfFreeSpace();
    go(FIRE1);
    CHECK(SAVE_SizeOfFreeSpace() == used);
    SAVE_SaveGame();
    memcpy(kept, buffer, SAVE_BYTES);
    SAVE_ClearMemory(&gameTrackerX);
    memcpy(buffer, kept, SAVE_BYTES);
    SAVE_RestoreGame();
    raziel.currentStreamUnitID = UNDER1;
    open_map();
    CHECK(shows("underworld exit") && shows("fire glyph") && !shows("sanctuary") && (icon_count() == 3));
    choose("chronoplast");

    scenario = "a new game after it";
    start("a new game", 0);
    open_map();
    CHECK(icon_count() == 0);
}

static void test_older_save(void)
{
    SavedLevel *level;

    start("a save from before the mod", 0);
    set_event(CATHY8, 2, 0, 1);
    level = (SavedLevel *)SAVE_GetSavedBlock(SAVED_ID_LEVEL, 8);
    level->areaID = SKINNR1;
    go(TRAIN7);
    open_map();
    CHECK(shows("underworld exit") && shows("necropolis") && shows("cathedral") && !shows("fire glyph") && (icon_count() == 3));

    scenario = "the mod was off for a time";
    abilities = FIRE_GLYPH | NO_GLYPHS;
    set_event(HUBA6, 1, 0, 1);
    open_map();
    CHECK(shows("stronghold") && shows("fire glyph") && (icon_count() == 5));
}

static void test_full_save(void)
{
    long space;
    int i;

    start("a save without space", 0);
    set_event(CATHY8, 2, 0, 1);

    for (i = 1; SAVE_SizeOfFreeSpace() > 500; i++)
    {
        EVENT_CreateSaveEvent(CATHY1, i);
    }

    space = SAVE_SizeOfFreeSpace();
    go(TRAIN7);
    CHECK(SAVE_SizeOfFreeSpace() == space);
    open_map();
    CHECK(shows("underworld exit") && shows("cathedral") && (icon_count() == 2));
}

/* who has a glyph was at its place, also without a trace of a room */
static void test_glyphs(void)
{
    static const char *const names[] =
    {
        "force glyph", "stone glyph", "sound glyph", "water glyph", "fire glyph", "sunlight glyph", NULL, "spirit glyph"
    };
    int i;

    for (i = 0; i < COUNT(names); i++)
    {
        start("a glyph opens its place", 1);
        abilities = FORCE_GLYPH << i;
        open_map();
        CHECK(icon_count() == (names[i] != NULL));

        if (names[i] != NULL)
        {
            choose(names[i]);
        }
    }
}

/* the same unit can be another place's with -uncut */
static void test_units(void)
{
    static const struct { long unit; const char *retail, *uncut; } rows[] =
    {
        { MRLOCK1, "oracle's cave", "ruined city" }, { MRLOCK8, "human citadel", "spirit glyph" },
        { ALUKA40, "drowned abbey", "force glyph" }, { OUT15, "force glyph", "force glyph" }, { OUT15 - 1, "force glyph", "necropolis" },
        { LAIR1, NULL, "smokestack" }, { PILLARS1, "sanctuary", "sanctuary" }, { UNDER1, NULL, NULL },
    };
    int i, k;

    for (i = 0; i < 2 * COUNT(rows); i++)
    {
        const char *name = (i % 2) ? rows[i / 2].uncut : rows[i / 2].retail;

        start((i % 2) ? "a place with -uncut" : "a place of retail", i % 2);
        go(rows[i / 2].unit);
        open_map();
        CHECK(icon_count() == (name != NULL));
        CHECK(strcmp(chosen(), (name != NULL) ? name : "locked") == 0);

        for (k = 0; (name == NULL) && (k < word_count); k++)
        {
            CHECK((words[k].x > 200) || (words[k].y < 50) || (strcmp(words[k].text, "locked") == 0));
        }
    }
}

/* the steps of the story: what makes each one done, and the first words of the next */
typedef struct { long unit; int event, variable, value; const char *next; } Step;

static void walk(const Step *steps, int count, int isUncut)
{
    int i, last;

    for (last = 0; last < 2; last++)
    {
        start(last ? "a later step counts for the ones before" : "each step of the story", isUncut);

        for (i = 0; i < count; i++)
        {
            /* an old save has not the variables of all the steps */
            if (last)
            {
                start(scenario, isUncut);
            }

            set_event(steps[i].unit, steps[i].event, steps[i].variable, steps[i].value - 1);
            open_map();
            CHECK(last || (i == 0) || shows(steps[i - 1].next));
            set_event(steps[i].unit, steps[i].event, steps[i].variable, steps[i].value);
            open_map();
            CHECK((steps[i].next != NULL) ? shows(steps[i].next) && shows("objective") : !shows("objective"));
            check_words();
        }
    }
}

static void test_objective(void)
{
#define START \
    { CLIFF1, 1, 0, 1, "of the razielim" }, { HUBA6, 1, 0, 1, "past your keep" }, { OUT1, 2, 0, 1, "hunt the youngest" }, \
    { SKINNR9, 1, 0, 2, "the fallen empire" }
#define END \
    { TOMB1, 1, 0, 1, "defiled crypts" }, { BOSS2, 1, 4, 1, "beneath the flood" }, { ALUKA6, 1, 4, 4, "clan of the north" }, \
    { NIGHTA1, 1, 2, 1, "find the proudest" }, { NIGHTA4, 2, 1, 1, "frozen caves" }, { ORACLE10, 3, 0, 1, "of time itself" }
    static const Step retail[] = { START, { 31450, 1, 0, 1, "at the throne" }, { PILLARS1, 1, 4, 2, "of a dead faith" },
        { CATHY8, 2, 0, 1, "in the spire" }, { CATHY55, 4, 4, 2, "past the pillars" }, END,
        { CHRONO13, 1, 0, 1, "end your hunt" }, { CHRONO1, 4, 3, 2, NULL } };
    static const Step uncutOrder[] = { START, { 31450, 1, 0, 1, "of a dead faith" }, { CATHY8, 2, 0, 1, "in the spire" },
        { CATHY55, 4, 4, 2, "broken pillars" }, { PILLARS1, 1, 4, 2, "past the pillars" }, END,
        { CHRONO13, 1, 0, 1, "face your maker" }, { CHRONO1, 4, 3, 2, "cut out the rot" } };
    static Event event = { .eventNumber = 1 };
    static union { EventPointers events; long space[4]; } events;

    walk(retail, COUNT(retail), 0);
    walk(uncutOrder, COUNT(uncutOrder), 1);

    start("a brother who can be found early", 1);
    set_event(MRLOCK6, 1, 0, 2);
    go(RETREAT1);
    open_map();
    CHECK(shows("of your execution"));

    scenario = "after the end of retail's story";
    set_event(CHRONO1, 4, 3, 2);
    open_map();
    CHECK(shows("cut out the rot"));
    check_words();
    set_event(MRLOCK6, 1, 0, 1);
    set_event(UNDRCT17, 1, 0, 3);
    open_map();
    CHECK(shows("no one speaks of"));
    check_words();
    set_event(MRLOCK6, 1, 0, 2);
    open_map();
    CHECK(!shows("objective"));         /* he was in the Retreat */

    start("the way to the Retreat", 1);
    set_event(CHRONO1, 4, 3, 2);
    set_event(UNDRCT17, 1, 0, 3);
    set_event(MRLOCK6, 1, 0, 2);
    go(CHRONO1);
    open_map();
    CHECK(shows("maker's refuge"));
    check_words();
    go(RETREAT1);
    open_map();
    CHECK(!shows("objective"));

    start("the other way into the necropolis", 0);
    open_map();
    CHECK(shows("of your execution"));
    set_event(OUT1, 4, 0, 1);
    open_map();
    CHECK(shows("hunt the youngest"));

    start("the unit is loaded, and not saved yet", 0);
    events.events.numPuzzles = 1;
    events.events.eventInstances[0] = &event;
    event.eventVariables[0] = 1;
    loaded_level.PuzzleInstances = &events.events;
    unit_of_event = CLIFF1;
    open_map();
    CHECK(shows("of the razielim"));
}

static void test_page(void)
{
    int i;

    start("up and down over both ends", 0);
    go(TRAIN7);
    go(CHRONO1);
    go(FIRE1);
    open_map();
    CHECK(strcmp(chosen(), "fire glyph") == 0);         /* where he is */
    choose("underworld exit");
    CHECK((press(UP) == 1) && (strcmp(chosen(), "chronoplast") == 0));
    press(DOWN);
    CHECK(strcmp(chosen(), "underworld exit") == 0);

    for (i = 0; i < PLACES_OF_RETAIL; i++)
    {
        press(DOWN);
    }

    CHECK((press(ENGAGE) == 0) && covered);
    CHECK(strcmp(chosen(), "underworld exit") == 0);

    scenario = "back, and open again";
    press(DOWN);
    frame(CANCEL);
    CHECK(covered);                     /* it is still in the picture that this frame shows */
    frame(0);
    CHECK(!covered);
    CHECK(strcmp(menu->items[menu->stack[0].index].text, "map") == 0);
    go(CHRONO1);
    press(ENGAGE);
    CHECK(strcmp(chosen(), "chronoplast") == 0);
}

static void test_marks(void)
{
    const POLY_FT4 *line;
    int i, y;

    start("the arrow is over the place where he is, the light over the chosen one", 0);
    go(TRAIN7);
    go(FIRE1);
    open_map();
    CHECK(is_over(port_world_map_arrow, PLACE_FIRE));
    CHECK(is_over(port_world_map_glow, PLACE_FIRE) && is_over(port_world_map_ray, PLACE_FIRE));
    CHECK(drawn(port_world_map_arrow)->y3 < drawn(port_world_map_icon(PLACE_FIRE))->y3);
    choose("underworld exit");
    CHECK(is_over(port_world_map_arrow, PLACE_FIRE));
    CHECK(is_over(port_world_map_glow, PLACE_EXIT) && is_over(port_world_map_ray, PLACE_EXIT));
    choose("locked");
    CHECK((drawn(port_world_map_glow) == NULL) && (drawn(port_world_map_ray) == NULL));

    scenario = "the line is under the chosen name";

    for (i = 0; i < PLACES_OF_RETAIL; i++)
    {
        y = words[chosen_line()].y;
        line = drawn(port_world_map_line[0]);
        CHECK((line != NULL) && (line->y0 > y + 8) && (line->y3 < y + 18));
        press(DOWN);
    }

    start("a place without a room of the map", 0);
    open_map();
    CHECK(drawn(port_world_map_arrow) == NULL);
}

static void test_upgrades(void)
{
    int i, k, mode;

    start("the upgrades of a place", 0);
    go(CATHY1);
    open_map();
    CHECK(shows("0/2") && shows("0/1"));
    SAVE_SetDeadDeadBit(6022, 1);
    SAVE_SetDeadDeadBit(5211, 1);
    open_map();
    CHECK(shows("1/2") && shows("1/1"));
    choose("locked");
    CHECK(shows("?/?") && !shows("1/2"));

    start("an upgrade that is in another room", 1);
    go(HUBA6);
    SAVE_SetDeadDeadBit(6453, 1);
    open_map();
    CHECK(shows("1/2") && shows("0/1"));
    SAVE_SetDeadDeadBit(4194, 1);
    open_map();
    CHECK(shows("1/2"));

    for (mode = 0; mode < 2; mode++)
    {
        int found[2] = { 0, 0 }, all[2] = { 0, 0 };

        start("all upgrades", mode);

        for (i = 1; i < 8192; i++)
        {
            SAVE_SetDeadDeadBit(i, 1);
        }

        go_everywhere();
        open_map();
        CHECK(icon_count() == (mode ? PLACES : PLACES_OF_RETAIL));

        for (i = 0; i < (mode ? PLACES : PLACES_OF_RETAIL); i++)
        {
            for (k = 0; k < 2; k++)
            {
                int a, b;

                CHECK(sscanf(words[word_count - 1 - (2 * (1 - k))].text, "%d/%d", &a, &b) == 2);
                found[k] += a;
                all[k] += b;
            }

            press(DOWN);
        }

        CHECK((found[0] == 15) && (all[0] == 15) && (found[1] == 5) && (all[1] == 5));
    }
}

/* every line of the list in turn, and no icon covers another */
static void test_look(void)
{
    int mode, row, i;

    for (mode = 0; mode < 2; mode++)
    {
        int at[PLACES][2], count;

        start("the words and the icons", mode);
        go_everywhere();
        open_map();
        count = icons(at);

        for (i = 0; i < count * count; i++)
        {
            int x = abs(at[i % count][0] - at[i / count][0]) * 5 / 8, y = abs(at[i % count][1] - at[i / count][1]);

            CHECK((i % count == i / count) || ((x * x) + (y * y) >= 11 * 11));
        }

        for (row = 0; row < count; row++)
        {
            check_words();
            press(DOWN);
        }
    }

    for (i = 0; i < 2; i++)
    {
        const POLY_FT4 *icon;

        start("an icon is round in each form of the picture", 0);
        g_portViewW = (i == 0) ? 1440 : 1920;
        g_portViewH = 1080;
        go(FIRE1);
        open_map();
        icon = drawn(port_world_map_icon(PLACE_FIRE));
        CHECK(abs(((icon->x3 - icon->x0) * g_portViewW / 512) - ((icon->y3 - icon->y0) * g_portViewH / 240)) <= 4);
    }
}

int main(void)
{
    gameTrackerX.menu = menu;
    gameTrackerX.playerInstance = &raziel;
    gameTrackerX.instanceList = &instances;
    gameTrackerX.primPool = &prims;
    gameTrackerX.drawOT = table;
    menu_initialize(menu, &gameTrackerX);

    test_entry();
#if PORT_RETAIL
    test_save();
    test_older_save();
    test_full_save();
    test_glyphs();
    test_units();
    test_objective();
    test_page();
    test_marks();
    test_upgrades();
    test_look();
#endif
    return 0;
}
