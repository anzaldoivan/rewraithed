/*
 * A frame is shown one time (GAMELOOP_DisplayFrame in GAMELOOP.c, VblTick in MAIN.c).
 *
 * The game and the vblank thread can both show it. On a PlayStation the vblank comes between two instructions of the
 * game, so the test tries each place. The processor's trap flag stops the game after each instruction. In the first
 * frame, VblTick comes after the first instruction, in the next frame after the second one. The last frame is through
 * before its vblank.
 */
#include "common.h"
#include "Game/GAMELOOP.h"
#include "Game/DEBUG.h"
#include "Game/FONT.h"
#include "Game/PSX/MAIN.h"
#include "Game/SAVEINFO.h"
#include "Game/TIMER.h"
#include "port/gpu_hooks.h"
#include "port/timer_hooks.h"
#include "../common/check.h"
#include "../common/psycross.h"

#include <signal.h>
#include <ucontext.h>

enum { PAUSED = 0x8000000, TRAP_FLAG = 0x100, ENOUGH = 1000 };

void GAMELOOP_DisplayFrame_psx(GameTracker *gameTracker);

GameTracker gameTrackerX;
GlobalSaveTracker *GlobalSave;
volatile int gameTimer;

static DISPENV pages[2];
static int locked;                                  /* the 30 FPS limit */
static volatile sig_atomic_t stepping, step;        /* the instructions of this frame until now */
static int vblank_at;                               /* the instruction that the vblank comes after */
static volatile sig_atomic_t shown;

DISPENV *__wrap_PutDispEnv(DISPENV *page)
{
    CHECK(page != NULL);
    CHECK(page == &pages[gameTrackerX.gameData.asmData.dispPage]);
    shown++;

    return page;
}

static void after_instruction(int number, siginfo_t *info, void *context)
{
    greg_t *flags = &((ucontext_t *)context)->uc_mcontext.gregs[REG_EFL];

    (void)number, (void)info;

    if (stepping && (++step == vblank_at))
    {
        VblTick();
    }

    *flags = stepping ? (*flags | TRAP_FLAG) : (*flags & ~TRAP_FLAG);
}

/* the last call before the frame is shown, and the first one after it */
void port_frame_limit(void)
{
    stepping = 1;
    raise(SIGTRAP);
}

unsigned long TIMER_TimeDiff(unsigned long start)
{
    (void)start;
    stepping = 0;

    return 0;
}

int port_fps_locked(void) { return locked; }
int port_vsync_paced(void) { return 0; }

/* the picture of the pause screen: nothing to draw */
static int map_open, huds;
int port_world_map_covers(void) { return map_open; }
void HUD_Draw(void) { huds++; }
void port_qol_frame(void) { }
void DEBUG_Draw(GameTracker *gameTracker, unsigned long **ot) { (void)gameTracker, (void)ot; }
void DEBUG_DrawShrinkCels(unsigned long **ot) { (void)ot; }
void FONT_Flush(void) { }
int __wrap_DrawSync(int mode) { (void)mode; return 0; }
DRAWENV *port_PutDrawEnv(DRAWENV *env) { return env; }
void port_DrawOTag(u_long *p) { (void)p; }
int port_GetRCnt(int counter) { (void)counter; return 0; }
int port_no_letterbox(void) { return 1; }

/* 0 when the frame was through before the vblank */
static int frame(int vblanks)
{
    gameTrackerX.reqDisp = NULL;
    gameTrackerX.drawTimerReturn = (long *)&gameTrackerX.drawTime;
    gameTrackerX.vblFrames = vblanks;
    step = shown = 0;

    GAMELOOP_DisplayFrame_psx(&gameTrackerX);

    CHECK(shown == 1);
    CHECK(gameTrackerX.reqDisp == NULL);
    CHECK(gameTrackerX.vblFrames <= 1);     /* counted again from the time when it was shown */

    return step >= vblank_at;
}

int main(void)
{
    static const struct { const char *name; int vblanks, locked; } frames[] =
    {
        { "a late frame", 2, 1 },
        { "a frame in time, which waits for the vblank", 1, 1 },
        { "a frame at 60 FPS, which does not wait", 1, 0 },
    };
    static GlobalSaveTracker save;
    static PrimPool pool;
    static BLK_FILL picture;
    struct sigaction trap = { .sa_sigaction = after_instruction, .sa_flags = SA_SIGINFO };
    int i;

    sigaction(SIGTRAP, &trap, NULL);
    GlobalSave = &save;
    gameTrackerX.primPool = &pool;
    gameTrackerX.savedOTStart = gameTrackerX.savedOTEnd = (void *)&picture;
    gameTrackerX.gameFlags = PAUSED;
    gameTrackerX.frameRateLock = 1;
    gameTrackerX.disp = (void *)pages;

    for (i = 0; i < COUNT(frames); i++)
    {
        scenario = frames[i].name;
        locked = frames[i].locked;

        for (vblank_at = 1; (vblank_at < ENOUGH) && frame(frames[i].vblanks); vblank_at++) { }

        /* only the wait for the vblank has no end without one */
        CHECK(vblank_at > 1);
        CHECK((vblank_at < ENOUGH) || (locked && (frames[i].vblanks == 1)));
        printf("%s %s: a vblank after each of %d instructions\n", VARIANT, scenario, vblank_at - 1);
    }

    scenario = "the world map covers the HUD";
    CHECK(huds > 0);
    huds = 0;
    map_open = 1;
    vblank_at = ENOUGH;
    frame(2);
    CHECK(huds == 0);

    return 0;
}
