#ifndef PORT_WORLD_MAP_H
#define PORT_WORLD_MAP_H

/* The world map of the mod MOD_WORLD_MAP: port/src/world_map.c, and its pictures in
 * port/src/world_map_pictures.c. */

/* A save has a bit for each place that Raziel has seen, with these numbers: add new
 * ones at the end only. The icons have the same order in the sheet. */
enum
{
    PLACE_EXIT,
    PLACE_SANCTUARY,
    PLACE_LAKE,
    PLACE_STRONGHOLD,
    PLACE_FIRE,
    PLACE_NECROPOLIS,
    PLACE_FORCE,
    PLACE_STONE,
    PLACE_CATHEDRAL,
    PLACE_SOUND,
    PLACE_TOMB,
    PLACE_ABBEY,
    PLACE_CITADEL,
    PLACE_WATER,
    PLACE_SUNLIGHT,
    PLACE_CITY,
    PLACE_ORACLE,
    PLACE_CHRONOPLAST,
    PLACES_OF_RETAIL,

    PLACE_SPIRIT = PLACES_OF_RETAIL,    /* the others are -uncut's */
    PLACE_UNDERCITY,
    PLACE_SMOKESTACK,
    PLACE_RETREAT,
    PLACES
};

/* the screen's size, whatever its form, and the sheet (port/textures.h): the background in
 * 16 tiles, then the icons and the other pieces */
enum
{
    SCREEN_WIDTH = 512,
    SCREEN_HEIGHT = 240,
    MAP_BACKGROUND_SIZE = 1024,
    MAP_ICON_SIZE = 128,
    MAP_ICONS_IN_ROW = MAP_BACKGROUND_SIZE / MAP_ICON_SIZE
};

typedef struct
{
    short x, y, w, h;
} MapPiece;

static inline MapPiece port_world_map_icon(int place)
{
    MapPiece icon = { (place % MAP_ICONS_IN_ROW) * MAP_ICON_SIZE,
        MAP_BACKGROUND_SIZE + ((place / MAP_ICONS_IN_ROW) * MAP_ICON_SIZE), MAP_ICON_SIZE, MAP_ICON_SIZE };

    return icon;
}

extern const MapPiece port_world_map_glow, port_world_map_ray, port_world_map_arrow;
extern const MapPiece port_world_map_panel[2], port_world_map_line[2];     /* the left half, the right half */

/* Makes the sheet from the player's files. 0 when one is missing, which the log names. */
int port_world_map_read_pictures(void);

/* the pause menu's entry (MENUDEFS.c): the mod is on and its pictures are there */
int port_world_map_ready(void);
int port_world_map_page(void *gt, int index);

/* The map covers the screen in this frame (GAMELOOP.c). Ask one time in a frame. */
int port_world_map_covers(void);

/* Raziel is in another unit (GAMELOOP.c) */
void port_world_map_visit(void);

/* the PLACE_ of a unit, by its ID, or -1 */
int port_world_map_place(long unit);

#endif
