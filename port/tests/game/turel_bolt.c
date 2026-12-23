/*
 * -uncut: Turel's projectile (port/src/uncut_turel.c) from the shot to its end.
 *
 * The moves, the touches and the bursts are the game's code (PHYSOBS, PHYSICS,
 * COLLIDE and REAVER). The test does the steps of a frame in the game's order.
 * First come the process functions, from the newest instance to the oldest.
 * Then come the matrices and COLLIDE_InstanceList. The speeds, the heights,
 * the spheres and the collision groups are those of the fight. Each case runs
 * at 120, 60, 30 and 22 frames a second.
 */
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "Game/COLLIDE.h"
#include "Game/GAMELOOP.h"
#include "Game/INSTANCE.h"
#include "Game/MATH3D.h"
#include "Game/MONSTER/MISSILE.h"
#include "Game/MONSTER/MONSTER.h"
#include "Game/PHYSOBS.h"
#include "Game/REAVER.h"
#include "Game/STATE.h"
#include "Game/STREAM.h"

#include "uncut_turel.h"

enum
{
    FLIES = 0x10, BURST = 0x80000,                      /* PhysObData.Mode */
    FORCE = 1, SHOT = 3, BOLT = 4, CHARGED = 11,        /* evObjectBirthProjectileData.joint */
    SHOT_SPEED = 100, BOLT_SPEED = 343,                 /* units in 1/30 s */
    SHOT_HEIGHT = 482, BODY_HEIGHT = 250,               /* he fires at Raziel's hips */
    BOLT_START = 28, BOLT_HEIGHT = 340,
    BLADE_START = 432, BLADE_HEIGHT = 376,              /* the blade of an aiming Raziel */
    LEAST = 700, MOST = 2600,                           /* the way of his projectile to Raziel */
    NEVER = 9999,
    UNIT = 12
};

static const int rates[] = {1024, 2048, 4096, 5585};    /* GameTracker.timeMult */

/* one body of the game, with its matrices of this frame and of the one before */
typedef struct
{
    Instance instance;
    PhysObData data;
    MATRIX matrices[2][4];
    HPrim prims[2];
    HModel collision;
} Body;

/* what came of one shot */
typedef struct
{
    int end;            /* the frame of its burst or of its absorption */
    int hits;
    int damage;
    int pull;           /* frames of its way into the blade */
    int from;           /* its distance from the blade when the pull starts */
    int left;           /* and at the last step */
    int charges;
    int clash;          /* the two bolts burst, in the same frame */
    int flies;          /* Raziel's bolt still flies */
    int burst;          /* or it burst */
    int late;           /* it is so far behind its own way */
} Shot;

static Body turel, raziel, reaver, shot, bolt, oldBolt;
static ReaverData reaverData;
static HSphere weaponSphere = {.id = 9, .radius = 105, .radiusSquared = 105 * 105};
static HSphere bodySpheres[2] = {{.id = 8, .radius = 107, .radiusSquared = 107 * 107}, {.id = 8, .position = {0, 0, 90}, .radius = 108, .radiusSquared = 108 * 108}};
static PhysObWeaponAttributes weapon = {.Damage = 4096, .Class = 16};
static PhysObProjData looks[CHARGED + 1] = {[8] = {.model = 1, .weapon = &weapon}, [FORCE] = {.weapon = &weapon}, [SHOT] = {.weapon = &weapon}, [BOLT] = {.weapon = &weapon}, [CHARGED] = {.model = 1, .weapon = &weapon}};
static PhysObProjectileProperties properties = {.Properties = {.ID = 0xB00B, .family = 7}, .data = looks};
static Segment segments[4];
static Model small = {.numSegments = 4, .segmentList = segments, .maxRad = 110};
static Model large = {.numSegments = 4, .segmentList = segments, .maxRad = 600};
static Model *smallModels[1] = {&small};
static Model *largeModels[1] = {&large};
static Object force = {.modelList = smallModels};
static Object player = {.modelList = largeModels};
static short tune[16];
static MonsterMissile missileDef = {.numAnims = 1};
static MonsterCombatAttributes combat;
static MonsterSubAttributes sub = {.combatAttributes = &combat};
static MonsterSubAttributes *subs[1] = {&sub};
static MonsterAttributes attributes = {.whatAmI = 0x10402, .tunData = tune, .missileList = &missileDef, .numMissiles = 1, .numSubAttributes = 1, .subAttributesList = subs};
static Object morboss = {.oflags = 0x8000000, .numAnims = 13, .data = &attributes};
static MonsterIR enemy = {.instance = &raziel.instance};
static MonsterVars mv = {.subAttr = &sub, .mvFlags = 0x200000};
static int extraVars[64];
static InstanceList list;
ObjectAccess objectAccess[20];     /* 19 is the projectiles' object */
static void (*fire)(Instance *instance);
static int rise;            /* Turel is so much higher than on Raziel's floor */
static Shot seen;

char monVersion[] = "fixture";

int port_has_flag(const char *name)
{
    return strcmp(name, "-uncut") == 0;
}

char *MEMPACK_Malloc(unsigned long allocSize, unsigned char memType)
{
    (void)memType;
    assert(allocSize <= sizeof(extraVars));
    return (char *)extraVars;
}

/* Only Turel is in a level. Its terrain has no groups, so no water flows. */
Level *STREAM_GetLevelWithID(long id)
{
    static Terrain terrain;
    static Level level = {.terrain = &terrain};

    return (id == UNIT) ? &level : NULL;
}

Instance *razGetHeldWeapon()
{
    return &reaver.instance;
}

Instance *MISSILE_FireAtInstance(Instance *instance, MonsterMissile *missiledef, Instance *target)
{
    assert((instance == &turel.instance) && (missiledef == &missileDef) && (target == &raziel.instance));
    return &shot.instance;
}

int MON_AnimPlayingFromList(Instance *instance, char *animList, int animtype)
{
    (void)instance; (void)animList; (void)animtype;
    return 1;
}

int __wrap_G2EmulationInstanceQueryPassedFrame(Instance *instance, int CurrentSection, int frame)
{
    (void)instance; (void)CurrentSection; (void)frame;
    return 1;
}

uintptr_t INSTANCE_Query(Instance *instance, int query)
{
    return (instance->queryFunc != NULL) ? instance->queryFunc(instance, query) : 0;
}

int INSTANCE_Linked(Instance *instance1, Instance *instance2)
{
    return instance1 == instance2;
}

static int from_blade(void)
{
    Position *at = &shot.instance.position, *to = &reaver.instance.position;

    return MATH3D_LengthXYZ(at->x - to->x, at->y - to->y, at->z - to->z);
}

/* the last step of the pull */
void INSTANCE_KillInstance(Instance *instance)
{
    assert(instance == &shot.instance);
    seen.left = from_blade();
    instance->flags |= 0x20;
}

void INSTANCE_Post(Instance *instance, int message, intptr_t data)
{
    if ((instance == &raziel.instance) && (message == 0x1000000))
    {
        seen.hits++;
        seen.damage += ((evMonsterHitData *)data)->power;
    }
    else if ((instance == &reaver.instance) && (message == 0x800103))
    {
        assert(data == 9);
        seen.charges++;
    }
}

/* the bolt that the Reaver fires, or none when the game has no place for it */
Instance *INSTANCE_BirthObject(Instance *parent, Object *object, int modelNum)
{
    (void)modelNum;
    assert((parent == &raziel.instance) && (object == &force));
    return (bolt.instance.object != NULL) ? &bolt.instance : NULL;
}

/* drawing, sound and the monster's own frame, which these cases do without */
#define NOTHING(name, ...) void name(__VA_ARGS__) { }
NOTHING(MON_DefaultQueueHandler) NOTHING(RAZIEL_SetInteractiveMusic)
NOTHING(port_qol_reaver_projectile_light) NOTHING(FX_EndInstanceEffects) NOTHING(G2EulerAngles_FromMatrix)
NOTHING(GAMEPAD_Shock1)
int MON_TurnToPosition(Instance *instance, Position *position, short turnspeed) { return 0; }
NOTHING(INSTANCE_LinkToParent, Instance *instance, Instance *parent, int node)
NOTHING(MON_DefaultInit, Instance *instance)
NOTHING(MonsterProcess, Instance *instance, GameTracker *gameTracker)
NOTHING(__wrap_G2EmulationInstanceSetAnimation, Instance *instance, int CurrentSection, int NewAnim, int NewFrame, int Frames)
NOTHING(__wrap_G2EmulationInstanceSetMode, Instance *instance, int CurrentSection, int Mode)

unsigned long MON_GetTime(Instance *instance)
{
    (void)instance;
    return 0;
}

/* `ahead` of Raziel to Turel and `side` of that line, which is on no axis */
static void place(Body *body, Object *object, int ahead, int side, int z)
{
    memset(body, 0, sizeof(*body));
    body->instance.object = object;
    body->instance.position = body->instance.oldPos = (Position){((ahead * 3) - (side * 4)) / 5, ((ahead * 4) + (side * 3)) / 5, z};
}

static void add_spheres(Body *body, HSphere *spheres, int count, int segment)
{
    int i;

    for (i = 0; i < count; i++)
    {
        body->prims[i] = (HPrim){.hpFlags = 0x2f, .withFlags = 0x76, .type = 1, .segment = segment, .data.hsphere = &spheres[i]};
    }

    body->collision = (HModel){.hPrimList = body->prims, .numHPrims = count};
    body->instance.hModelList = &body->collision;
}

/* a projectile in the air, as ThrowPhysOb leaves it */
static void throw(Body *body, Body *from, int look, int speed, int zVel)
{
    body->data = (PhysObData){.Mode = 0x1010, .physObTimer = 614400, .throwingInstance = &from->instance};
    ((evObjectBirthProjectileData *)&body->data)->joint = look;
    add_spheres(body, &weaponSphere, 1, 0);
    body->instance.data = &properties;
    body->instance.extraData = &body->data;
    body->instance.parent = &from->instance;
    body->instance.processFunc = ProcessPhysicalObject;
    body->instance.collideFunc = CollidePhysicalObject;
    body->instance.xVel = (speed * 3) / 5;
    body->instance.yVel = (speed * 4) / 5;
    body->instance.zVel = zVel;
    body->instance.maxXVel = body->instance.maxYVel = body->instance.maxZVel = 1000;
}

/* the matrices of G2Instance_BuildTransforms: the first time there is no old one */
static void build(Body *body)
{
    MATRIX *matrix;
    int i;

    matrix = body->matrices[body->instance.matrix == body->matrices[0]];

    for (i = 0; i < 4; i++)
    {
        matrix[i] = (MATRIX){.m = {{4096, 0, 0}, {0, 4096, 0}, {0, 0, 4096}}, .t = {body->instance.position.x, body->instance.position.y, body->instance.position.z}};
    }

    body->instance.oldMatrix = body->instance.matrix;
    body->instance.matrix = matrix;
}

static void process(Body *body)
{
    if (body->instance.object != NULL)
    {
        body->instance.oldPos = body->instance.position;

        if (body->instance.processFunc != NULL)
        {
            body->instance.processFunc(&body->instance, &gameTrackerX);
        }
    }
}

/* The lists of the game: the process goes from the newest to the oldest, and
 * the projectiles are in collision group 15, Raziel in 7. */
static void link_all(void)
{
    static Body *const order[] = {&bolt, &shot, &oldBolt, &turel, &raziel};
    Instance **next;
    NodeType *last;
    int i;

    memset(&list, 0, sizeof(list));
    next = &list.first;
    last = &list.group[15];

    for (i = 0; i < 5; i++)
    {
        if (order[i]->instance.object == NULL)
        {
            continue;
        }

        *next = &order[i]->instance;
        next = &order[i]->instance.next;
        *next = NULL;

        order[i]->instance.node.next = NULL;

        if (i < 2)
        {
            last->next = &order[i]->instance.node;
            last = last->next;
        }
    }

    list.group[7].next = &raziel.instance.node;
}

/* One shot from `way` units before Raziel. He aims until the frame `aim`. Then
 * he lets go, and his own bolt `look` starts, `side` units off the line. With 0
 * he has none. */
static Shot run(int rate, int way, int aim, int look, int side)
{
    int frame, wasShot, wasBolt;

    seen = (Shot){.end = NEVER};
    gameTrackerX.timeMult = rate;
    gameTrackerX.playerInstance = &raziel.instance;
    gameTrackerX.instanceList = &list;
    gameTrackerX.gameData.asmData.MorphTime = 1000;

    place(&turel, &morboss, way, 0, 0);
    place(&raziel, &player, 0, 0, BODY_HEIGHT);
    place(&reaver, &player, BLADE_START, 0, BLADE_HEIGHT);
    place(&shot, &force, way, 0, SHOT_HEIGHT + rise);
    place(&bolt, NULL, 0, 0, 0);

    /* a bolt that he fired before, which still bursts */
    place(&oldBolt, &force, way, 1000, BOLT_HEIGHT);
    throw(&oldBolt, &raziel, BOLT, 0, 0);
    oldBolt.instance.collideFunc = CollideReaverProjectile;
    oldBolt.data.Mode = BURST | 0x1001;

    add_spheres(&raziel, bodySpheres, 2, 1);
    build(&reaver);

    reaverData = (ReaverData){.CurrentReaver = 2, .ReaverOn = 1, .ReaverChargeTime = 61440};
    reaver.instance.extraData = &reaverData;
    reaver.instance.queryFunc = SoulReaverQuery;

    turel.instance.data = &attributes;
    turel.instance.extraData = &mv;
    turel.instance.instanceID = 1;
    turel.instance.currentStreamUnitID = UNIT;
    ((MonsterFunctionTable *)morboss.relocModule)->initFunc(&turel.instance);

    throw(&shot, &turel, SHOT, -SHOT_SPEED, ((BODY_HEIGHT - SHOT_HEIGHT - rise) * SHOT_SPEED) / way);
    mv.enemy = &enemy;
    mv.auxFlags = 0;
    fire(&turel.instance);

    for (frame = 0; frame < 240; frame++)
    {
        if (frame > 0)
        {
            process(&bolt);
            process(&shot);
            process(&turel);
        }

        if (frame == aim)
        {
            reaverData.ReaverChargeTime = 0;

            if (look != 0)
            {
                place(&bolt, &force, BOLT_START, side, BOLT_HEIGHT);
                throw(&bolt, &raziel, look, BOLT_SPEED, (rise * BOLT_SPEED) / way);

                if (look != FORCE)
                {
                    bolt.instance.collideFunc = CollideReaverProjectile;
                }
            }
        }

        if ((shot.instance.flags & 0x20))
        {
            seen.pull = frame - seen.end;
            break;
        }

        build(&raziel);
        build(&shot);

        if (bolt.instance.object != NULL)
        {
            build(&bolt);
        }

        link_all();

        wasShot = shot.data.Mode & FLIES;
        wasBolt = bolt.data.Mode & FLIES;

        COLLIDE_InstanceList(&list);

        if ((wasShot != 0) && (!(shot.data.Mode & FLIES)))
        {
            seen.end = frame;
            seen.from = from_blade();
            seen.clash = (wasBolt != 0) && ((shot.data.Mode & BURST) != 0) && ((bolt.data.Mode & BURST) != 0);
        }

        if ((shot.data.Mode & BURST))
        {
            break;
        }
    }

    seen.flies = (bolt.data.Mode & FLIES) != 0;
    seen.burst = (bolt.data.Mode & BURST) != 0;
    seen.late = ((BOLT_START * 3) / 5) + ((frame - aim) * ((bolt.instance.xVel * rate) / 4096)) - bolt.instance.position.x;

    return seen;
}

/* He aims until it touches him: the Reaver takes it, in the same time at each rate */
static void test_absorbed(int rate)
{
    Shot result;
    int way;

    for (way = LEAST; way <= MOST; way += 7)
    {
        result = run(rate, way, NEVER, 0, 0);

        assert((result.hits == 0) && (result.charges == 1));

        /* at the contact, not before: the spheres reach 212 */
        assert(abs((way * 4096) / (SHOT_SPEED * rate) - result.end) * rate * SHOT_SPEED <= 4096 * 260);

        /* 1/6 s, or 10 of the 1/60 s, to one step before the blade */
        assert(abs((result.pull * rate) - (10 * 2048)) < rate);
        assert(abs((result.left * result.pull) - result.from) <= 2 * result.pull + result.from / 8);
    }
}

/* He lets go before it comes, or in the frame of the contact, and has no bolt */
static void test_hit(int rate)
{
    Shot result;
    int contact, way, aim;

    for (way = LEAST; way <= MOST; way += 95)
    {
        contact = run(rate, way, NEVER, 0, 0).end;

        for (aim = 0; aim <= contact; aim++)
        {
            result = run(rate, way, aim, 0, 0);
            assert((result.hits == 1) && (result.damage == 30 * 256) && (result.charges == 0) && (result.end == contact));
        }

        /* after the contact it is the Reaver's */
        result = run(rate, way, contact + 1, 0, 0);
        assert((result.hits == 0) && (result.charges == 1));
    }
}

/* He fires in each frame of the flight, also with the two lines apart. `first`
 * is the least way. A charged bolt bursts with the shot. The shot flies on
 * through each other one, which bursts alone. */
static void test_clash(int rate, int first, int look)
{
    static const int sides[] = {0, 75, -75, 170, -170};
    Shot result;
    int contact, way, aim, i;

    for (way = first; way <= MOST; way += ((look == CHARGED) && (rise == 0)) ? 37 : 171)
    {
        contact = run(rate, way, NEVER, 0, 0).end;

        for (aim = 0; aim < contact; aim++)
        {
            /* 170 is the most that two flat lines can be apart, and a steep one is apart in height too */
            for (i = 0; i < ((rise == 0) ? 5 : 3); i++)
            {
                result = run(rate, way, aim, look, sides[i]);
                assert(result.charges == 0);

                if (look == CHARGED)
                {
                    assert((result.clash != 0) && (result.hits == 0));
                    continue;
                }

                assert((result.hits == 1) && (result.damage == 30 * 256));
                assert((result.end >= contact) && (result.end <= contact + 1));

                /* nothing stops the plain force bolt where it passes the shot in one frame */
                assert((result.burst != 0) || ((look == FORCE) && (rate > 1024)));
            }
        }
    }
}

/* He fires while the Reaver draws it in: his bolt flies on through it */
static void test_fires_in_the_pull(int rate)
{
    Shot result;
    int contact, way;

    for (way = LEAST; way <= MOST; way += 95)
    {
        contact = run(rate, way, NEVER, 0, 0).end;
        result = run(rate, way, contact + 1, BOLT, 0);

        assert((result.charges == 1) && (result.hits == 0) && (result.flies != 0) && (result.late == 0));
    }
}

/* Two lines that are farther apart than the two spheres reach */
static void test_miss(int rate)
{
    Shot result;
    int contact, way, aim;

    for (way = LEAST; way <= MOST; way += 95)
    {
        contact = run(rate, way, NEVER, 0, 0).end;

        for (aim = 0; aim < contact; aim++)
        {
            result = run(rate, way, aim, CHARGED, 300);
            assert((result.clash == 0) && (result.flies != 0) && (result.hits == 1) && (result.damage == 30 * 256));
            assert((result.end >= contact) && (result.end <= contact + 1));
        }
    }
}

/* The charged Reaver fires one bolt with Turel's projectile in it, and is
 * the Material Reaver again. No bolt, no loss. The Fire Reaver stays. */
static void test_launch(void)
{
    static const int cases[][4] = {{9, 1, CHARGED, 2}, {9, 0, 0, 9}, {6, 1, 8, 6}};
    int i;

    objectAccess[19].object = &force;

    for (i = 0; i < 3; i++)
    {
        place(&raziel, &player, 0, 0, BODY_HEIGHT);
        place(&reaver, &player, BLADE_START, 0, BLADE_HEIGHT);
        place(&bolt, (cases[i][1] != 0) ? &force : NULL, 0, 0, 0);
        build(&reaver);
        reaverData = (ReaverData){.CurrentReaver = cases[i][0], .ReaverOn = 1, .ReaverChargeTime = 61440};
        reaver.instance.extraData = &reaverData;
        reaver.instance.LinkParent = &raziel.instance;
        bolt.instance.data = &properties;
        bolt.instance.extraData = &bolt.data;

        SoulReaverPost(&reaver.instance, 0x800010, 0);

        assert(((evObjectBirthProjectileData *)&bolt.data)->joint == cases[i][2]);
        assert((reaverData.CurrentReaver == cases[i][3]) && (reaverData.ReaverChargeTime == 0));
    }
}

int main(void)
{
    MonsterStateChoice *choice;
    int i;

    port_uncut_turel_bind(&morboss);

    for (choice = ((MonsterFunctionTable *)morboss.relocModule)->stateFuncs; choice->state != MONSTER_STATE_PROJECTILE; choice++)
    {
        assert(choice->state != -1);
    }

    fire = choice->functions.stateFunction;

    test_launch();

    for (i = 0; i < 4; i++)
    {
        test_absorbed(rates[i]);
        test_hit(rates[i]);
        test_clash(rates[i], LEAST, CHARGED);
        test_clash(rates[i], LEAST, BOLT);
        test_clash(rates[i], LEAST, FORCE);
        test_fires_in_the_pull(rates[i]);
        test_miss(rates[i]);

        /* he is on another level: the shot and the bolt are steep */
        for (rise = -600; rise <= 600; rise += 1200)
        {
            test_clash(rates[i], 1300, CHARGED);
            test_clash(rates[i], 1300, BOLT);
        }

        rise = 0;
    }

    return 0;
}
