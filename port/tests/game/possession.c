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
#include "../common/check.h"

#include <math.h>
#include <string.h>

#define COUNT(a)        ((int)(sizeof(a) / sizeof((a)[0])))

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

static Instance raziel, monster, other, lever;
static MonsterAttributes attributes = { .magicnum = 0xACE00065 };
static MonsterVars vars;
static PhysObSwitchProperties properties;
static PhysObData leverData;
static Object object;
static InstanceList list;
static int frame, playing, left, played[ANIMS], swings, seen, halts;
static short direction;                                         /* what the monster was sent with */
static int message, stepSize = STEP, clips, clipLeft, idles, walks, stuck;                      /* of the monster */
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
    static MonsterVars otherVars;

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
    memset(&other, 0, sizeof(other));
    memset(&theCamera, 0, sizeof(theCamera));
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
    other = monster;            /* it joins the list in test_aim */
    other.extraData = &otherVars;
    other.introUniqueID = 915;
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

/* The stick, or the pad's four keys, and what the monster gets: his way in the
 * world, from the camera's. Raziel gets nothing. */
static void test_directions(void)
{
    enum { DOWN = 0x2, LEFT = 0x4, RIGHT = 0x8, SLOW = 0x200, KEEP = 0xC000 };
    static const struct { const char *name; long keys; short x, y, yaw; } way[] =
    {
        { "up", UP, 0, -128, 2048 }, { "up and right", UP | RIGHT, 128, -128, 1536 }, { "right", RIGHT, 128, 0, 1024 },
        { "down and right", DOWN | RIGHT, 128, 128, 512 }, { "down", DOWN, 0, 128, 0 }, { "down and left", DOWN | LEFT, -128, 128, 3584 },
        { "left", LEFT, -128, 0, 3072 }, { "up and left", UP | LEFT, -128, -128, 2560 }
    };
    long *command = gameTrackerX.controlCommand[0];
    int i, k;

    for (i = 0; i < COUNT(way) * 2; i++)
    {
        int stick = i & 1, yaw = (way[i / 2].yaw + 300) & 0xFFF;
        long held = (stick ? 0 : way[i / 2].keys) | ((i & 2) ? SLOW : 0);

        start(way[i / 2].name, 6, ENABLED);
        monster.position.z = 70;
        theCamera.lagZ = 300;
        command[1] = command[2] = 0xFFFF;
        command[3] = stick ? way[i / 2].x : 0;
        command[4] = stick ? way[i / 2].y : 0;
        stuck = 1;
        step(held);
        CHECK((walks == 1) && (direction == yaw) && (message == (0x10000000 | ((i & 2) ? 0x1000 : 0))));
        CHECK(abs(vars.destination.x - monster.position.x - (int)lround(sin(yaw * 3.14159265 / 2048) * 1500)) <= 1);
        CHECK(abs(vars.destination.y - monster.position.y + (int)lround(cos(yaw * 3.14159265 / 2048) * 1500)) <= 1);
        CHECK(vars.destination.z == 70);
        CHECK((command[0] == held) && (command[1] == KEEP) && (command[2] == KEEP) && (command[3] == 0) && (command[4] == 0));

        for (k = 0; k < 3; k++)         /* he hears one time that nothing is pushed */
        {
            message = -1;
            step(0);
            CHECK((walks == 1) && (message == ((k == 0) ? 0 : -1)));
        }
    }
}

/* A scene that the monster sets off is written for Raziel. He is where he stood when it ends, also if its script moves him after that. */
static void test_cutscene(void)
{
    static const Position stood = { 10, 520, 30 };
    int i;

    start("a cutscene starts", 6, ENABLED);
    raziel.position = stood;
    raziel.rotation.z = 700;
    port_uncut_cutscene(1);
    CHECK(!(raziel.flags & 0x100) && (theCamera.focusInstance == &raziel));
    raziel.position.x = 5000;
    raziel.rotation.z = 0;
    step(AIM);
    step(AIM | FEED);
    CHECK(!(raziel.flags & 0x100) && (raziel.position.x == 5000));      /* nobody can be possessed in it */

    scenario = "a cutscene ends";
    port_uncut_cutscene(0);

    for (i = 0; i < 4; i++)
    {
        CHECK((raziel.position.x == ((i < 3) ? stood.x : 5000)) && (raziel.rotation.z == ((i < 3) ? 700 : 0)));
        CHECK((i == 3) || ((raziel.position.y == stood.y) && (raziel.position.z == stood.z) && (raziel.oldPos.x == stood.x)));
        raziel.position.x = 5000;
        raziel.rotation.z = 0;
        step(0);
    }

    scenario = "a cutscene that Raziel sets off himself";
    port_uncut_cutscene(1);
    port_uncut_cutscene(0);
    step(0);
    CHECK(raziel.position.x == 5000);
}

/* Which monster he takes: the camera is at (0, 0), and he is 500 in front of it.
 * MATH3D_LengthXYZ gives 6% less than the distance along an axis. */
static void test_aim(void)
{
    static const struct { const char *name; short at[2][2]; long held; int state, flags, flags2, takes; } aim[] =
    {
        { "a monster in range", { { 0, 8900 } }, AIM, MONSTER_STATE_IDLE, 0, 0, 1 },
        { "a monster too far away", { { 0, 9100 } }, AIM, MONSTER_STATE_IDLE, 0, 0, 0 },
        { "55 degrees off the middle", { { 1638, 1147 } }, AIM, MONSTER_STATE_IDLE, 0, 0, 1 },
        { "58 degrees off the middle", { { -1696, 1060 } }, AIM, MONSTER_STATE_IDLE, 0, 0, 0 },
        { "he does not aim", { { 0, 1000 } }, 0x400, MONSTER_STATE_IDLE, 0, 0, 0 },
        { "a dead one", { { 0, 1000 } }, AIM, MONSTER_STATE_GENERALDEATH, 0, 0, 0 },
        { "an impaled one", { { 0, 1000 } }, AIM, MONSTER_STATE_IMPALEDEATH, 0, 0, 0 },
        { "one on a spike", { { 0, 1000 } }, AIM, MONSTER_STATE_TERRAINIMPALEDEATH, 0, 0, 0 },
        { "a hidden one", { { 0, 1000 } }, AIM, MONSTER_STATE_IDLE, 0x800, 0, 0 },
        { "one of the other realm", { { 0, 1000 } }, AIM, MONSTER_STATE_IDLE, 0, 0x4000000, 0 },
        { "the one nearer to the middle", { { 700, 1500 }, { 50, 2000 } }, AIM, MONSTER_STATE_IDLE, 0, 0, 2 },
        { "the nearer one", { { 0, 1500 }, { 0, 2000 } }, AIM, MONSTER_STATE_IDLE, 0, 0, 1 }
    };
    int i;

    for (i = 0; i < COUNT(aim); i++)
    {
        start(aim[i].name, 6, ENABLED);
        step(FEED);
        CHECK(!(raziel.flags & 0x100));
        step(0);
        monster.position.x = aim[i].at[0][0];
        monster.position.y = aim[i].at[0][1];
        monster.currentMainState = aim[i].state;
        monster.flags = aim[i].flags;
        monster.flags2 = aim[i].flags2;

        if (aim[i].at[1][1] != 0)
        {
            other.position.x = aim[i].at[1][0];
            other.position.y = aim[i].at[1][1];
            other.next = &lever;
            monster.next = &other;
        }

        step(aim[i].held);
        gameTrackerX.controlCommand[0][1] = FEED;
        step(aim[i].held | FEED);
        CHECK(((raziel.flags & 0x100) != 0) == (aim[i].takes != 0));
        CHECK(theCamera.focusInstance == ((aim[i].takes == 0) ? &raziel : (aim[i].takes == 1) ? &monster : &other));
        CHECK(gameTrackerX.controlCommand[0][1] == ((aim[i].takes == 0) ? FEED : 0));       /* the press is not Raziel's */
        step(0);
        monster.flags = monster.flags2 = 0;
        monster.currentMainState = MONSTER_STATE_IDLE;
    }
}

int main(void)
{
    test_directions();
    test_cutscene();
    test_aim();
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

int rsin(int a) { return (int)lround(sin(a * 3.14159265 / 2048) * 4096); }
int rcos(int a) { return (int)lround(cos(a * 3.14159265 / 2048) * 4096); }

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

void INSTANCE_Post(Instance *instance, int id, intptr_t data)
{
    if (instance == &lever)
    {
        PhysicalObjectPost(instance, id, data);
    }

    halts += (instance == &raziel) && (id == 0) && (data >= 4);
    swings += (instance == &monster) && (id == (int)0x80000000);

    message = (instance == &monster) ? id : message;

    if ((instance == &monster) && ((id & 0x10000000) != 0))
    {
        walks++;
        direction = (short)data;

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
    instance->position.x = data->x;
    instance->position.y = data->y;
    instance->position.z = data->z;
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
