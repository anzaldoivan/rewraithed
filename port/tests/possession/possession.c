/* uncut_possession.c: a possessed monster at a switch, Raziel's body and the
 * camera. The lever is the game's
 * (PHYSOBS.c), and the test reads it as a level script does (EVENT.c,
 * EVENT_GetInstanceValue). A frame has the game's order: the pad, the scripts,
 * then the objects. */
#include "common.h"
#include "Game/CAMERA.h"
#include "Game/EVENT.h"
#include "Game/EXTRA.h"
#include "Game/GAMELOOP.h"
#include "Game/INSTANCE.h"
#include "Game/MONSTER/MONSTER.h"
#include "Game/PHYSOBS.h"
#include "Game/STREAM.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *scenario;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s (%d): %s\n", scenario, __LINE__, #expr); \
        abort(); \
    } \
} while (0)

enum { UP = 0x1, ATTACK = 0x20, FEED = 0x40, AIM = 0xC00 };     /* the pad's commands */
enum { ON = 0x1, ENABLED = 0x2, TURNING_ON = 0x4 };             /* a switch's status */
enum { ON_ANIM = 0, OFF_ANIM = 1, FAILED_ANIM = 2, ANIMS };
enum { PULL = 14, LEVER_ID = 912 };                             /* frames of an animation */
enum { TURNING = 0x10000000, ANIM_RUNS = 0x4000000 };           /* mv->auxFlags and mvFlags */
enum { CLIP = 19, TURN = 200, STEP = 25, ARM = 390 };           /* frames of the monster's clip, its turn and its walk in a frame, and its reach */

GameTracker gameTrackerX;
MainTracker mainTrackerX;
Camera theCamera;

void port_uncut_frame(GameTracker *gameTracker);
void port_uncut_cutscene(int on);

static Instance raziel, monster, lever;
static MonsterAttributes attributes = { .magicnum = 0xACE00065 };
static MonsterVars vars;
static PhysObSwitchProperties properties;
static PhysObData leverData;
static Object object;
static InstanceList list;
static int frame, playing, left, played[ANIMS], swings, seen, halts;
static int stepSize = STEP, clips, clipLeft, idles, walks, stuck;                      /* of the monster */
static char roles[MONSTER_ANIM_FLIPSWITCH + 1];
static MonsterSubAttributes subAttributes = { .animList = roles };

static int status(void)
{
    return (int)PhysicalObjectQuery(&lever, queryPhysicalStatus);
}

/* what a controlled monster does in its idle state (MON_Idle) */
static void monster_frame(void)
{
    if (vars.auxFlags & TURNING)
    {
        AngleMoveToward(&monster.rotation.z, vars.destination.z, TURN);
        vars.auxFlags &= (monster.rotation.z == vars.destination.z) ? ~TURNING : -1;
    }

    if ((clipLeft > 0) && (--clipLeft == 0))
    {
        vars.mvFlags &= ~ANIM_RUNS;
    }
}

static void step(long held)
{
    InstanceObject lookedAt = { &lever, ATTR_SWITCHON };

    gameTrackerX.controlCommand[0][0] = held;
    port_uncut_frame(&gameTrackerX);

    if ((gameTrackerX.gameMode != 6) && !(gameTrackerX.streamFlags & 0x100000))
    {
        seen += (EVENT_GetInstanceValue(&lookedAt) != 0);
        ProcessPhysicalObject(&lever, &gameTrackerX);
        monster_frame();
    }

    frame++;
}

static void steps(int count, long held)
{
    while (count-- > 0)
    {
        step(held);
    }
}

/* a possessed monster in front of a switch of the class, which has these states */
static void start(const char *name, int class, int state)
{
    scenario = name;

    if (list.first != NULL)
    {
        step((raziel.flags & 0x100) ? FEED : 0);
        steps(PULL * 4, 0);     /* what the scenario before leaves comes to its end */
    }

    memset(&gameTrackerX, 0, sizeof(gameTrackerX));
    memset(&raziel, 0, sizeof(raziel));
    memset(&monster, 0, sizeof(monster));
    memset(&lever, 0, sizeof(lever));
    memset(&vars, 0, sizeof(vars));
    memset(&leverData, 0, sizeof(leverData));
    memset(played, 0, sizeof(played));
    memset(roles, -1, sizeof(roles));
    clips = clipLeft = idles = walks = stuck = 0;

    vars.subAttr = &subAttributes;
    monster.currentMainState = MONSTER_STATE_IDLE;
    monster.data = &attributes;
    monster.extraData = &vars;
    monster.introUniqueID = 914;
    monster.position.y = 1000;
    monster.next = &lever;
    lever.object = &object;
    lever.data = &properties;
    lever.extraData = &leverData;
    lever.introUniqueID = LEVER_ID;
    lever.position.y = 1200;
    raziel.position.y = 500;
    raziel.next = &monster;
    list.first = &raziel;

    properties = (PhysObSwitchProperties){ .Properties = { .family = 2, .ID = 0xB00B, .Type = 0x40 }, .Class = class, .onAnim = ON_ANIM,
        .offAnim = OFF_ANIM, .failedOnAnim = FAILED_ANIM, .enableAnim = 0xFF, .shutAnim = 0xFF, .engageXYDistance = 500, .engageZMinDelta = -8, .engageZMaxDelta = 8 };
    leverData.xForce = state;

    gameTrackerX.playerInstance = &raziel;
    gameTrackerX.instanceList = &list;
    gameTrackerX.timeMult = 4096;
    mainTrackerX.mainState = 1;
    playing = -1;
    seen = 0;

    step(AIM);
    step(AIM | FEED);
    step(0);
    CHECK(raziel.flags & 0x100);
}

/* the lever is up again: a script saw one pull, and both ways were played one time */
static void check_one_pull(void)
{
    CHECK(seen > 0);
    CHECK((status() & (ON | TURNING_ON)) == 0);
    CHECK((played[ON_ANIM] == 1) && (played[OFF_ANIM] == 1) && (swings == 0));
}

static void test_lever(void)
{
    start("a tap works the lever", 6, ENABLED);
    step(ATTACK);
    CHECK(status() & TURNING_ON);
    steps(PULL, 0);
    CHECK((played[OFF_ANIM] == 0) && (status() & ON));
    steps(PULL * 2, 0);
    check_one_pull();

    start("a held lever stays down", 6, ENABLED);
    steps(PULL * 5, ATTACK);
    CHECK((status() & ON) && (played[OFF_ANIM] == 0) && (seen > PULL));
    step(0);
    CHECK(!(status() & ON));
    steps(PULL, 0);
    check_one_pull();

    start("Attack again during the pull", 6, ENABLED);
    step(ATTACK);
    steps(3, 0);
    steps(2, ATTACK);
    steps(PULL * 3, 0);
    check_one_pull();
    step(ATTACK);
    CHECK((played[ON_ANIM] == 2) && (status() & TURNING_ON));

    start("the glyph menu opens at the end of the pull", 6, ENABLED);
    step(ATTACK);
    steps(PULL, 0);
    CHECK((seen == 0) && !(status() & TURNING_ON));
    gameTrackerX.streamFlags |= 0x100000;
    steps(5, 0);
    gameTrackerX.streamFlags &= ~0x100000;
    steps(PULL * 2, 0);
    check_one_pull();
}

static void test_leaving(void)
{
    static const char *const name[] = { "Feed during the pull", "the monster dies during the pull", "a cutscene during the pull" };
    int i;

    for (i = 0; i < 3; i++)
    {
        start(name[i], 6, ENABLED);
        steps(3, ATTACK);

        if (i == 1)
        {
            monster.currentMainState = MONSTER_STATE_DEAD;
        }
        else if (i == 2)
        {
            port_uncut_cutscene(1);
        }

        steps(PULL * 3, ATTACK | ((i == 0) ? FEED : 0));        /* Raziel's Attack does not hold it */
        CHECK(!(raziel.flags & 0x100));
        check_one_pull();
        port_uncut_cutscene(0);
    }

    start("the lever's room goes", 6, ENABLED);
    step(ATTACK);
    monster.next = NULL;
    leverData.xForce = ON | ENABLED;
    steps(PULL, 0);
    CHECK(leverData.xForce == (ON | ENABLED));
}

/* the monster has a clip for a switch, and looks away from it */
static void start_hands(const char *name, int state)
{
    start(name, 6, state);
    roles[MONSTER_ANIM_FLIPSWITCH] = 40;
    monster.rotation.z = 1000;
    lever.position.y = monster.position.y + ARM;
}

static int faces_lever(void)
{
    return monster.rotation.z == (MATH3D_AngleFromPosToPos(&monster.position, &lever.position) & 0xFFF);
}

/* he goes to the lever and turns, until his clip starts */
static void until_clip(long held)
{
    int i;

    for (i = 0; (i < 40) && (clips == 0); i++)
    {
        CHECK((played[ON_ANIM] == 0) && (played[OFF_ANIM] == 0));
        step(held);
    }
}

static void test_hands(void)
{
    int i;

    start_hands("he turns, then his hands move with the lever", ENABLED);
    CHECK(!faces_lever());
    step(ATTACK);
    until_clip(UP);
    CHECK((clips == 1) && faces_lever() && (played[ON_ANIM] == 1) && (status() & TURNING_ON));
    step(ATTACK);
    steps(CLIP - 2, UP);
    CHECK((walks == 0) && (idles == 0));        /* he hears nothing until the end */
    steps(3, UP);
    CHECK((idles == 1) && (walks > 0));
    steps(PULL * 2, 0);
    CHECK(clips == 1);
    check_one_pull();

    start_hands("a lever that is on goes off, and stays", ON | ENABLED);
    step(ATTACK);
    until_clip(0);
    steps(3, 0);
    step(ATTACK);                               /* the lever is let go of, and he still pulls */
    steps(60, 0);
    CHECK((clips == 1) && (idles == 1) && !(status() & ON) && (played[OFF_ANIM] == 1) && (played[ON_ANIM] == 0) && (swings == 0));

    for (i = 0; i < 2; i++)
    {
        static const short place[2][2] = { { 60, 40 }, { -300, 780 } };

        start_hands((i == 0) ? "he is on top of the lever, and walks away from it" : "he is too far, and walks to it", ENABLED);
        lever.position.x = place[i][0];
        lever.position.y = monster.position.y + place[i][1];
        step(ATTACK);
        step(0);
        CHECK((played[ON_ANIM] == 0) && (walks == 1));
        steps(120, 0);
        CHECK((clips == 1) && (idles == 1) && faces_lever());
        CHECK(abs(MATH3D_LengthXYZ(monster.position.x - lever.position.x, monster.position.y - lever.position.y, 0) - ARM) <= STEP);
        check_one_pull();
    }

    start_hands("a wall is in his way", ENABLED);
    lever.position.y = monster.position.y + 800;
    stuck = 1;
    step(ATTACK);
    steps(200, 0);
    CHECK((clips == 1) && (idles == 1));
    check_one_pull();

    start_hands("he runs, and stands first", ENABLED);
    monster.currentMainState = MONSTER_STATE_PURSUE;
    step(ATTACK);
    steps(5, 0);
    CHECK(!(vars.auxFlags & TURNING) && (clips == 0));
    monster.currentMainState = MONSTER_STATE_IDLE;
    steps(60, 0);
    CHECK((clips == 1) && (idles == 1));
    check_one_pull();

    start_hands("Feed while he turns", ENABLED);
    steps(4, ATTACK);
    CHECK(vars.auxFlags & TURNING);
    step(FEED);
    CHECK(!(raziel.flags & 0x100) && !(vars.auxFlags & TURNING));
    steps(60, 0);
    CHECK((clips == 0) && (played[ON_ANIM] == 0) && (idles == 0));

    start_hands("the lever's room goes while he turns", ENABLED);
    steps(4, ATTACK);
    monster.next = NULL;
    steps(2, UP);
    CHECK((walks > 0) && (clips == 0) && !(vars.auxFlags & TURNING));

    start_hands("a hit while he turns", ENABLED);
    steps(4, ATTACK);
    CHECK(vars.auxFlags & TURNING);
    monster.currentMainState = MONSTER_STATE_HIT;
    step(0);
    CHECK(!(vars.auxFlags & TURNING));

    start_hands("a long way at 60 frames in a second", ENABLED);
    gameTrackerX.timeMult = 2048;
    lever.position.y = monster.position.y + ARM + 500;
    stepSize = STEP / 8;
    step(ATTACK);
    steps(400, 0);
    CHECK((clips == 1) && (abs(lever.position.y - monster.position.y - ARM) <= 40));
    stepSize = STEP;

    start_hands("he is out of the game, and not dead", ENABLED);
    monster.flags |= 0x800;
    steps(2, 0);
    CHECK(!(raziel.flags & 0x100) && !(monster.flags2 & 0x80));
}

static void test_other_switches(void)
{
    start("a wall switch stays", 1, ENABLED);
    step(ATTACK);
    steps(PULL * 3, 0);
    CHECK((status() & ON) && (played[ON_ANIM] == 1) && (played[OFF_ANIM] == 0));
    step(ATTACK);
    steps(PULL * 3, 0);
    CHECK(!(status() & ON) && (played[OFF_ANIM] == 1) && (swings == 0));

    start("no switch in reach", 6, ENABLED);
    lever.position.y = 9000;
    step(ATTACK);
    steps(PULL, 0);
    CHECK((swings == 1) && (played[ON_ANIM] == 0));
    swings = 0;
}

/* The game tells Raziel that nothing is pushed only while he has his controls.
 * StateHandlerMove takes a count of 4 for an answer while a key is held. */
static void test_body(void)
{
    start("Raziel's body stands still", 6, ENABLED);
    halts = 0;
    steps(10, 0);
    CHECK(halts == 10);
    step(FEED);
    halts = 0;
    steps(10, 0);
    CHECK(halts == 0);
}

/* The distance to the camera puts an instance to sleep (INSTANCE_DeactivateFarInstances),
 * and a script's camera can be far from the monster. */
static void test_awake(void)
{
    start("he stays awake while he is possessed", 6, ENABLED);
    CHECK(monster.flags2 & 0x80);
    monster.flags2 &= ~0x80;        /* a state of his ends (MONLIB.c) */
    step(0);
    CHECK(monster.flags2 & 0x80);
    step(FEED);
    steps(2, 0);
    CHECK(!(monster.flags2 & 0x80));
}

/* CAMERA_RestoreMode gives the camera to Raziel when a script's camera (mode 5) ends */
static void test_camera(void)
{
    start("a script's camera comes back to the monster", 6, ENABLED);
    CHECK(theCamera.focusInstance == &monster);
    theCamera.mode = 5;
    theCamera.focusInstance = &raziel;
    step(0);
    CHECK(theCamera.focusInstance == &raziel);
    theCamera.mode = 13;
    step(0);
    CHECK(theCamera.focusInstance == &monster);
    step(FEED);
    steps(2, 0);
    CHECK(theCamera.focusInstance == &raziel);
}

int main(void)
{
    test_lever();
    test_leaving();
    test_hands();
    test_other_switches();
    test_awake();
    test_camera();
    test_body();
    puts("PASS possession");

    return 0;
}

/* --- the rest of the game --- */

int port_has_flag(const char *name)
{
    return strcmp(name, "-uncut") == 0;
}

void port_cut_content_frame(void)
{
}

/* the direction that he is sent to does not matter here */
int rsin(int a) { (void)a; return 0; }
int rcos(int a) { (void)a; return 4096; }

int port_cut_possession_on(void)
{
    return 1;
}

void port_qol_reaver_projectile_light(Instance *instance)
{
    (void)instance;
}

unsigned long INSTANCE_Query(Instance *instance, int query)
{
    return (instance == &lever) ? PhysicalObjectQuery(instance, query) : 0;
}

void INSTANCE_Post(Instance *instance, int message, intptr_t data)
{
    if (instance == &lever)
    {
        PhysicalObjectPost(instance, message, data);
    }

    halts += (instance == &raziel) && (message == 0) && (data >= 4);
    swings += (instance == &monster) && (message == (int)0x80000000);

    if ((instance == &monster) && ((message & 0x10000000) != 0))
    {
        walks++;

        if (!stuck)
        {
            monster.position.x += (short)lround(sin(data * 3.14159265 / 2048) * stepSize);
            monster.position.y -= (short)lround(cos(data * 3.14159265 / 2048) * stepSize);
        }
    }
}

void MON_PlayAnim(Instance *instance, enum MonsterAnim animtype, int mode)
{
    CHECK((instance == &monster) && (animtype == MONSTER_ANIM_FLIPSWITCH) && (mode == 1));
    clips++;
    clipLeft = CLIP;
    vars.mvFlags |= ANIM_RUNS;
}

void MON_SwitchState(Instance *instance, enum MonsterState state)
{
    CHECK((instance == &monster) && (state == MONSTER_STATE_IDLE));
    idles++;
}

Instance *INSTANCE_Find(long introUniqueID)
{
    Instance *i;

    for (i = list.first; (i != NULL) && (i->introUniqueID != introUniqueID); i = i->next)
    {
    }

    return i;
}

void CAMERA_SetInstanceFocus(Camera *camera, Instance *instance)
{
    camera->focusInstance = instance;
}

short MON_FacingOffset(Instance *instance, Instance *target)
{
    (void)instance;
    (void)target;

    return 0;
}

void STREAM_SetInstancePosition(Instance *instance, evPositionData *data)
{
    (void)instance;
    (void)data;
}

int STREAM_IsMorphInProgress(void)
{
    return 0;
}

void G2EmulationInstanceSetAnimation(Instance *instance, int section, int id, int from, int frames)
{
    (void)instance;
    (void)section;
    (void)from;
    (void)frames;
    CHECK(id < ANIMS);
    playing = id;
    left = PULL;
    played[id]++;
}

void G2EmulationInstanceSetMode(Instance *instance, int section, int mode)
{
    (void)instance;
    (void)section;
    CHECK(mode == 1);
}

void G2EmulationInstancePlayAnimation(Instance *instance)
{
    if ((playing >= 0) && (--left == 0))
    {
        playing = -1;
        PhysobAnimCallback(&instance->anim, 0, G2ANIM_MSG_DONE, 0, 0, instance);
    }
}

void G2AnimSection_SetPaused(G2AnimSection *section)
{
    (void)section;
}
