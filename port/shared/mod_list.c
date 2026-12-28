/*
 * The built-in mods (mod_list.h): one entry each, in the order of the Mods
 * window.
 */
#include <stddef.h>
#include <stdio.h>

#include "game_folders.h"
#include "lost_levels.h"
#include "mod_list.h"

/* one of the pictures that port/src/world_map_pictures.c reads */
static int world_map_available(char *problem, size_t size)
{
    char folder[FOLDER_PATH];
    char picture[FOLDER_PATH + 32];
    FILE *f = NULL;

    if (lost_levels_find_remaster(folder, sizeof(folder)))
    {
        snprintf(picture, sizeof(picture), "%s\\PIX\\MAP_EMPTY_HD.DDS", folder);
        f = fopen(picture, "rb");
    }

    if (f == NULL)
    {
        snprintf(problem, size, "The World Map takes its pictures from Soul Reaver 1 & 2 Remastered, which wasn't found "
            "in Steam's libraries.");
        return 0;
    }

    fclose(f);
    return 1;
}

const PortMod port_mods[MOD_COUNT + 1] = {
    { "WorldMap", "World Map", "Adds a map of Nosgoth to the pause menu, with the places Raziel has been to, the "
        "health and energy upgrades of each, and where to go next. With -uncut it has the restored places too.\n\n"
        "Its pictures come from your own copy of Soul Reaver 1 & 2 Remastered. Not in the July 14 prototype.",
        world_map_available, FOLDER_REMASTER },
    { NULL, NULL, NULL, NULL, -1 }      /* the end */
};
