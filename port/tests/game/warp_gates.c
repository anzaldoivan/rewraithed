/*
 * The warp gates' order (STREAM.c and warpgate_hooks.c), with and without
 * -uncut's two rooms.
 */
#include "common.h"
#include "Game/STREAM.h"

#include <assert.h>
#include <string.h>

extern WarpRoom port_warp_rooms[16];
extern WarpGateLoadInformation WarpGateLoadInfo;

GameTracker gameTrackerX;
int hud_warp_arrow_flash;

static int uncut, converted;

int port_has_flag(const char *name)
{
    return uncut && (strcmp(name, "-uncut") == 0);
}

int port_mod_has_file(const char *game_path)
{
    return converted && (strstr(game_path, "retreat9.drm") != NULL);
}

unsigned long SndPlayVolPan(unsigned int sample, unsigned short vol, unsigned short pan, short pitch)
{
    (void)sample, (void)vol, (void)pan, (void)pitch;

    return 0;
}

/* `room` and the one after it, both ways */
static void check_step(char *room, char *next)
{
    static Instance face;

    WarpGateLoadInfo.warpFaceInstance = &face;
    WarpGateLoadInfo.loading = 4;
    CurrentWarpNumber = WARPGATE_GetWarpRoomIndex(room);
    WARPGATE_IncrementIndex();
    assert(strcmp(port_warp_rooms[CurrentWarpNumber].name, next) == 0);

    WarpGateLoadInfo.warpFaceInstance = &face;
    WarpGateLoadInfo.loading = 4;
    WARPGATE_DecrementIndex();
    assert(strcmp(port_warp_rooms[CurrentWarpNumber].name, room) == 0);
}

int main(void)
{
    int i;

    for (i = 0; i < 3; i++)
    {
        uncut = i & 1;
        converted = i & 2;
        check_step("chrono17", "under3");
    }

    uncut = converted = 1;
    check_step("city6", "cathy58");
    check_step("chrono17", "undrct23");
    check_step("undrct23", "retreat9");
    check_step("retreat9", "under3");

    return 0;
}
