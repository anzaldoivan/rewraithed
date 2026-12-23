/*
 * Holding Cross through a cutscene (cutscene_hooks.c): it skips a scene, but
 * not one that carries a gliding Raziel through a shaft.
 */
#include <SDL.h>

#include "common.h"
#include "Game/CAMERA.h"
#include "Game/STREAM.h"
#include "Game/VOICEXA.h"

#include <assert.h>

#define SCENE_UPDATES   300     /* 10 seconds */

GameTracker gameTrackerX;
Camera theCamera;
XAVoiceTracker voiceTracker;
STracker StreamTracker;

static Instance raziel;
static Uint32 now;
static int updates, skip_all;

void GAMELOOP_Process(GameTracker *gameTracker);

Uint32 SDL_GetTicks(void)
{
    return now;
}

int port_has_flag(const char *name)
{
    (void)name;

    return 0;
}

unsigned short CINE_Pad(int pad)
{
    return (pad == 0) ? (unsigned short)~0x4000 : 0xFFFF;   /* Cross is held */
}

/* one update of a scene that gives control back at its end */
void GAMELOOP_Process_psx(GameTracker *gameTracker)
{
    if (++updates == SCENE_UPDATES)
    {
        gameTracker->gameFlags &= ~0x10;
    }
}

void GAMELOOP_DisplayFrame_psx(GameTracker *gameTracker) { (void)gameTracker; }
void port_warpgate_push_covers(void) {}
void port_warpgate_restore_covers(void) {}
void port_achievements_frame(void) {}

void putVoiceCommand(XAVoiceTracker *vt, unsigned char voiceCmd, unsigned char nextVoiceStatus, int voiceCmdParam)
{
    (void)vt, (void)voiceCmd, (void)nextVoiceStatus, (void)voiceCmdParam;
}

/* the pictures shown of a scene in `unit`, 30 a second, with Cross held */
static int frames_shown(long unit)
{
    int frames;

    raziel.currentStreamUnitID = unit;
    gameTrackerX.playerInstance = &raziel;
    gameTrackerX.debugFlags2 = skip_all ? 0x800000 : 0;
    gameTrackerX.gameFlags = 0x10;
    theCamera.mode = 5;
    updates = 0;

    for (frames = 0; gameTrackerX.gameFlags & 0x10; frames++)
    {
        now += 33;
        GAMELOOP_Process(&gameTrackerX);
    }

    GAMELOOP_Process(&gameTrackerX);    /* play goes on */

    return frames;
}

int main(void)
{
    now = 1000;

    assert(frames_shown(-4791) < 40);                   /* cathy8: skipped after a second */
    assert(frames_shown(-4784) == SCENE_UPDATES);       /* cathy15 */
    assert(frames_shown(-4575) == SCENE_UPDATES);       /* lair33 */
    assert(frames_shown(-29623) == SCENE_UPDATES);      /* retreat6 */

    /* "Skip All Puppet Shows" still skips every scene */
    skip_all = 1;
    assert(frames_shown(-4784) == 1);

    return 0;
}
