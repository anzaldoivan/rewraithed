/*
 * -uncut: Turel's fight (port/src/uncut_turel.c). The level files' test is
 * turel_scene.c.
 *
 * The test reaches Turel's functions as the game does. MonsterTranslateAnim
 * binds the object, MONTABLE gives the functions, and the Reaver's two
 * collide functions call the hook. MONAPI, MONTABLE, REAVER, STATE, MATH3D
 * and ANIMG2 are the game's. The shared monster states, the world and the
 * calls that start a clip are fixtures that write what they get to a log.
 * rand() gives `dice`, then the numbers after it.
 */
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Game/CAMERA.h"
#include "Game/COLLIDE.h"
#include "Game/FX.h"
#include "Game/GAMELOOP.h"
#include "Game/GAMEPAD.h"
#include "Game/INSTANCE.h"
#include "Game/LIST.h"
#include "Game/LOAD3D.h"
#include "Game/MATH3D.h"
#include "Game/MEMPACK.h"
#include "Game/MONSTER/MISSILE.h"
#include "Game/MONSTER/MONAPI.h"
#include "Game/MONSTER/MONLIB.h"
#include "Game/MONSTER/MONMSG.h"
#include "Game/MONSTER/MONSTER.h"
#include "Game/MONSTER/MONTABLE.h"
#include "Game/PHYSOBS.h"
#include "Game/REAVER.h"
#include "Game/SAVEINFO.h"
#include "Game/STATE.h"
#include "Game/STREAM.h"
#include "Game/VOICEXA.h"

#include "uncut_turel.h"

#define COUNT(w)        ((int)(sizeof(w) / sizeof((w)[0])))

/* the fixture's tuning: one value for each timer, so that no two can swap */
enum
{
    LAUGH_ODDS = 8, LEVEL_HEIGHT = 600, SHOT_RADIUS = 200, SHOT_FROM = 600, SHOT_TO = 300,
    LAUGH_FRAMES = 60, BLIND_FRAMES = 40, SCREAM_SPEED = 5, SCREAM_FRAMES = 120, SCREAM_POWER = 1200,
    SCREAM_FRAME = 10, THROW_SPEED = 50, THROW_RISE = 100, HOP_RISE = 40, FIRE_FRAMES = 100,
    MISSILE_FRAME = 19, PIVOT = 64, UNIT = 12, FRAME_MS = 33,
    /* MATH3D_LengthXY gives 5 for a step of 6 along one axis, and 6 for 7 */
    SLOW_STEP = 6, FAST_STEP = 7,
    ROUTE_MS = 200, COMBAT_RANGE = 700, MAX_HEALTH = 12288,
    /* and MATH3D_LengthXYZ gives 100 for 107 along one axis, and 101 for 108 */
    GUARD_NEAR = 107, GUARD_FAR = 108,
    /* MATH3D_Normalize gives 4369 for a vector along one axis */
    THROW_AXIS = 4369 * THROW_SPEED / 4096
};

/* Turel's own variables, as MORBOSS_Init allocates them */
typedef struct
{
    Position lastSeen;
    unsigned long screamTime;
    unsigned long fireTime;
    unsigned long stunEnd;
    unsigned long hitTime;
    unsigned long routeTime;
    int way;
    Position next;
    unsigned long sinkTime;
    int sinkFrom;
    int sinkFloor;
    int flowTime;
    long burnTicks;
    unsigned long pushTime;
    int pushLeft;
    Normal push;
} Vars;

static short tune[] =
{
    LAUGH_ODDS, LEVEL_HEIGHT, SHOT_RADIUS, SHOT_FROM, SHOT_TO, LAUGH_FRAMES, BLIND_FRAMES,
    SCREAM_SPEED, SCREAM_FRAMES, SCREAM_POWER, SCREAM_FRAME, THROW_SPEED, THROW_RISE, FIRE_FRAMES
};

static char auxAnims[2];
static MonsterMissile missileDef;
static MonsterAttributes attributes;
static MonsterAttackAttributes strikes[2];
static MonsterSubAttributes kinds[3];
static MonsterSubAttributes *kindList[3] = {&kinds[0], &kinds[1], &kinds[2]};
static MonsterCombatAttributes combat;
static MonsterSubAttributes sub;
static Object object;
static Intro intro;
static Instance boss, target, raziel, blade, bolt, missile;
static Instance *held;      /* the weapon in Raziel's hand */
static MonsterIR enemy;
static MonsterVars mv;
static MonsterAnim row;
static Vars *vars;
static CollideInfo hit;
static HSphere sphere0, sphere1;
static ReaverData reaverData;
static InstanceList instances;     /* none: turel_bolt.c has the projectiles in the air */
static PhysObData boltData, missileData;
static PhysObWeaponAttributes weapon;
static MATRIX matrices[2];
static Model model = {.numVertices = 3};
static Model *modelList[1] = {&model};
static CVECTOR colours[4];
static BSPTree trees[3];
static short video[256][512];
static Terrain terrain;
static BSPNode root;
static BSPLeaf leaves[3];
static TFace faces[6];
static TVertex vertices[18];
static char textures[64];
static FXTracker tracker;
static FX_MATRIX fxMatrices[4];
static FX_PRIM prims[8];
static Level level;
static MonsterFunctionTable *table;

static int uncut;
static unsigned long now;
static int passedFrame, playing, blocked, noMissile, clip, key, ticks;
/* his way, what the shared code answers him, and Raziel's height over the floor */
static int hasWay, rolls, edge, stateFlags, height, pushRooms;
static Position way;
static unsigned long gains, answer;
static int matrixCount, matrixLimit, primCount, primLimit, dice, talking;
static char *freed;

/* The pillar's faces: the middle and the texture of each. Two leaves have
 * five, and the last is of a leaf after the tree's. Each face has the three
 * corners about its middle, and starts at a different one. */
static const Position middles[6] = {{100, 200, 500}, {420, 200, 300}, {100, -120, 300}, {260, 360, 100}, {-220, 200, 300}, {0, 0, 0}};
static const unsigned short textoffs[6] = {0x10, 0x20, 0xFFFF, 0x30, 0, 0};
static const Position corners[3] = {{-3, -6, -9}, {0, 3, 12}, {3, 3, -3}};
/* The speed of each shard from the pillar's centre, which is at 100 200.
 * MATH3D_LengthXY gives 300 for 320 along one axis, and 210 for 160 160. */
static const short flings[5][2] = {{0, 0}, {64, 0}, {0, -64}, {45, 45}, {-64, 0}};

static char seen[2048];

static void note(const char *format, ...)
{
    va_list args;
    size_t used = strlen(seen);

    va_start(args, format);
    vsnprintf(seen + used, sizeof(seen) - used, format, args);
    va_end(args);
}

static void expect_at(int line, const char *format, ...)
{
    char expected[2048];
    va_list args;

    va_start(args, format);
    vsnprintf(expected, sizeof(expected), format, args);
    va_end(args);

    if (strcmp(seen, expected) != 0)
    {
        fprintf(stderr, "line %d\nexpected: %s\n     got: %s\n", line, expected, seen);
        abort();
    }

    seen[0] = 0;
}

#define expect(...) expect_at(__LINE__, __VA_ARGS__)

static const char *name_of(void *instance)
{
    return (instance == &boss) ? "turel" : (instance == &target) ? "target" : (instance == &raziel) ? "raziel" :
           (instance == &blade) ? "blade" : (instance == &bolt) ? "bolt" : (instance == &missile) ? "missile" : "none";
}

/* --- the fixture's world --- */

char monVersion[] = "fixture";

MonsterFunctionTable SOUL_FunctionTable, SLUAGH_FunctionTable, VWRAITH_FunctionTable, WORSHIP_FunctionTable, HUMAN_FunctionTable;

int port_has_flag(const char *name)
{
    return (uncut != 0) && (strcmp(name, "-uncut") == 0);
}

#define SHARED(name) void name(Instance *instance) { assert(instance == &boss); note(#name ";"); }
#define SHARED_STATE(name) SHARED(name##Entry) SHARED(name)

SHARED_STATE(MON_Birth) SHARED_STATE(MON_Pursue) SHARED_STATE(MON_Idle) SHARED_STATE(MON_MissileHit)
SHARED_STATE(MON_Fall) SHARED_STATE(MON_Wander) SHARED_STATE(MON_Attack) SHARED_STATE(MON_ImpaleDeath)
SHARED_STATE(MON_Hit) SHARED_STATE(MON_Stunned) SHARED_STATE(MON_Grabbed) SHARED_STATE(MON_Thrown)
SHARED_STATE(MON_Impact) SHARED(MON_CombatEntry) SHARED_STATE(MON_BreakHold) SHARED_STATE(MON_LandOnFeet)
SHARED_STATE(MON_GeneralDeath) SHARED_STATE(MON_EnvironmentDamage) SHARED_STATE(MON_LandInWater)
SHARED_STATE(MON_Flee) SHARED_STATE(MON_Hide) SHARED_STATE(MON_SurpriseAttack) SHARED_STATE(MON_Parry)
SHARED_STATE(MON_Dead) SHARED_STATE(MON_Surprised) SHARED_STATE(MON_Notice) SHARED_STATE(MON_Pupate)
SHARED_STATE(MON_Embrace) SHARED_STATE(MON_Projectile) SHARED_STATE(MON_TerrainImpaleDeath)
SHARED_STATE(MON_Petrified)
SHARED(MON_DefaultInit) SHARED(MON_CleanUp) SHARED(MON_DefaultQueueHandler)

/* the shared combat can start an evade: `gains` are the flags that it sets */
static int evadesLeft;

int MON_AnimPlaying(Instance *instance, enum MonsterAnim animtype)
{
    assert((instance == &boss) && (animtype == MONSTER_ANIM_EVADELEFT));
    return evadesLeft;
}

void PhysicsSetVelFromRot(Instance *instance, Rotation *rot, long magnitude)
{
    assert((instance == &boss) && (rot == &boss.rotation));
    note("slide %d at %ld;", boss.rotation.z, magnitude);
    boss.xVel = 1;
    boss.yVel = 2;
    boss.zVel = 3;
}

void PhysicsMove(Instance *instance, Position *position, long time)
{
    assert((instance == &boss) && (position == &boss.position));
    note("move %d %d %d accl %d %d %d time %ld;", (int)boss.xVel, (int)boss.yVel, (int)boss.zVel, (int)boss.xAccl, (int)boss.yAccl, (int)boss.zAccl, time);
}

void MON_Combat(Instance *instance)
{
    assert(instance == &boss);
    note("MON_Combat;");
    mv.mvFlags |= gains;
}

long MON_AnimCallback(G2Anim *anim, int sectionID, G2AnimCallbackMsg message, long messageDataA, long messageDataB, void *data)
{
    (void)anim; (void)sectionID; (void)message; (void)messageDataA; (void)messageDataB; (void)data;
    assert(0);
    return 0;
}

void FX_MakeHitFX(SVector *position)
{
    note("spark %d %d %d;", position->x, position->y, position->z);
}

unsigned long SOUND_Play3dSound(Position *position, int sfxToneID, int pitch, int maxVolume, int minVolDist)
{
    note("sound %d %d %d %d", sfxToneID, pitch, maxVolume, minVolDist);
    note((position == &boss.position) ? ";" : " at %d %d %d;", position->x, position->y, position->z);
    return 9000 + sfxToneID;    /* the sound's handle */
}

void SndEndLoop(unsigned long handle)
{
    note("end loop %lu;", handle);
}

/* the game's ticks of this frame, by the caller's own rest */
int port_game_ticks(long *accumulator)
{
    assert(accumulator == &vars->burnTicks);
    return ticks;
}

void MON_DamageEffect(Instance *instance, evFXHitData *data)
{
    assert(instance == &boss);

    if (data == NULL)
    {
        note("smoke;");
    }
    else
    {
        note("burn %x %d;", data->type, data->amount);
    }
}

uintptr_t __wrap_MonsterQuery(Instance *instance, unsigned long query)
{
    assert(instance == &boss);
    note("query %lu;", query);
    return answer;
}

void __wrap_MonsterMessage(Instance *instance, unsigned long message, unsigned long data)
{
    assert(instance == &boss);

    if (message == 0x1000000)
    {
        evMonsterHitData *blow = (evMonsterHitData *)data;

        note("forward hit %s %s %ld;", name_of(blow->sender), name_of(blow->lastHit), blow->power);
    }
    else
    {
        note((data < 0x10000) ? "forward %lx %lu;" : "forward %lx data;", message, data);
    }
}

void __wrap_G2EmulationInstanceSwitchAnimationAlpha(Instance *instance, int CurrentSection, int NewAnim, int NewFrame, int Frames, int Mode, int AlphaTable)
{
    assert(instance == &boss);
    note("clip %d: %d %d %d %d %d;", CurrentSection, NewAnim, NewFrame, Frames, Mode, AlphaTable);
}

void __wrap_G2EmulationInstanceSetAnimSpeed(Instance *instance, int CurrentSection, int speed)
{
    assert(instance == &boss);
    note("speed %d: %d;", CurrentSection, speed);
}

int __wrap_G2EmulationInstanceQueryAnimation(Instance *instance, int CurrentSection)
{
    assert((instance == &boss) && (CurrentSection == 0));
    return clip;
}

int __wrap_G2EmulationInstanceQueryFrame(Instance *instance, int CurrentSection)
{
    assert((instance == &boss) && (CurrentSection == 0));
    return key;
}

void MON_TurnOffAllSpheres(Instance *instance)
{
    assert(instance == &boss);
    note("spheres off;");
}

void __wrap_MonsterCollide(Instance *instance, GameTracker *gameTracker)
{
    assert((instance == &boss) && (gameTracker == &gameTrackerX));
    note("collide;");
}

unsigned long MON_GetTime(Instance *instance)
{
    assert(instance == &boss);
    return now;
}

void MON_SwitchState(Instance *instance, enum MonsterState state)
{
    assert(instance == &boss);
    note("switch %d;", state);
}

void MON_SwitchStateDoEntry(Instance *instance, enum MonsterState state)
{
    assert(instance == &boss);
    note("enter %d;", state);
}

void MON_PlayAnimFromList(Instance *instance, char *animList, int animtype, int mode)
{
    assert(instance == &boss);
    note("%s %d %d;", (animList == auxAnims) ? "aux" : (animList == missileDef.animList) ? "shot" : "other", animtype, mode);
}

void MON_PlayAnim(Instance *instance, enum MonsterAnim animtype, int mode)
{
    assert(instance == &boss);
    note("anim %d %d;", animtype, mode);
}

int MON_AnimPlayingFromList(Instance *instance, char *animList, int animtype)
{
    assert((instance == &boss) && (animList == missileDef.animList) && (animtype == missileDef.anim));
    return playing;
}

int MON_TurnToPosition(Instance *instance, Position *position, short turnspeed)
{
    assert(instance == &boss);
    note((position == &target.position) ? "turn %d;" : "turn to way %d;", turnspeed);
    return 0;
}

void MON_MonsterGlow(Instance *instance, long color, int glowtime, int glowin, int glowfade)
{
    assert(instance == &boss);
    note("glow %lx %d %d %d;", color, glowtime, glowin, glowfade);
}

int __wrap_G2EmulationInstanceQueryPassedFrame(Instance *instance, int CurrentSection, int frame)
{
    assert((instance == &boss) && (CurrentSection == 0));
    return frame == passedFrame;
}

FXBlastringEffect *FX_DoBlastRing(Instance *instance, SVector *position, MATRIX *mat, int segment, int radius, int endRadius, int colorChangeRadius, int size1, int size2, int vel, int accl, int height1, int height2, int height3, long startColor, long endColor, int pred_offset, int lifeTime, int sortInWorld)
{
    (void)mat; (void)segment; (void)colorChangeRadius; (void)size1; (void)size2; (void)accl;
    (void)height1; (void)height2; (void)height3; (void)startColor; (void)endColor; (void)pred_offset; (void)sortInWorld;
    assert(instance == NULL);

    if (position != (SVector *)&boss.position)
    {
        note("dust %d %d %d %d %d;", position->x, position->y, position->z, radius, endRadius);
        return NULL;
    }

    /* a ring that grows past its end radius dies before its life time ends */
    note("ring %d;", (radius == 1) && (endRadius >= (vel / 4096) * lifeTime));
    return NULL;
}

Instance *MISSILE_FireAtInstance(Instance *instance, MonsterMissile *missiledef, Instance *to)
{
    assert((instance == &boss) && (missiledef == &missileDef) && (to == &target));
    note("fire;");
    return (noMissile != 0) ? NULL : &missile;
}

/* `blocked` bit n stops the nth line of a check of his shot. A line of type 1
 * looks for the floor under his enemy, who is `height` above it. */
int port_uncut_turel_line(Level *in, Position *start, Position *end, int type)
{
    int stops;

    assert(in == &level);

    /* behind Raziel, in a push */
    if ((type == 1) && (start->z == end->z) && (start->x == raziel.position.x))
    {
        pushRooms++;
        assert((start->y == raziel.position.y) && (start->z == raziel.position.z + 300));
        assert((end->x == start->x - 123) && (end->y == start->y - 164));
        return blocked & 1;
    }

    /* a level line: the room at his side in an evade */
    if ((type == 1) && (start->z == end->z))
    {
        note("room %d %d %d;", start->z - boss.position.z, end->x - start->x, end->y - start->y);
        assert((start->x == boss.position.x) && (start->y == boss.position.y));
        return blocked & 1;
    }

    assert(end->x == target.position.x);

    if (type == 1)
    {
        assert((start->x == end->x) && (start->z > target.position.z));
        return (target.position.z - height) >= end->z;
    }

    assert((type == 3) && (start->x == boss.position.x));
    note("line %d %d;", start->z, end->z);
    stops = blocked & 1;
    blocked >>= 1;

    return stops;
}

int port_uncut_turel_route(Instance *instance, Instance *to, Position *next)
{
    assert((instance == &boss) && (to == &target));
    note("route;");
    *next = way;
    return hasWay;
}

int MON_ShouldIFireAtTarget(Instance *instance, MonsterIR *at)
{
    assert((instance == &boss) && (at == &enemy));
    return ((mv.mvFlags & 0x20)) ? rolls : 0;
}

int MON_GroundMoveQueueHandler(Instance *instance)
{
    assert(instance == &boss);
    note("messages;");
    mv.mvFlags |= stateFlags;
    return edge;
}

void MON_PlayCombatIdle(Instance *instance, int mode)
{
    assert(instance == &boss);
    note("stand %d;", mode);
}

void MON_PlayAnimIfNotPlaying(Instance *instance, enum MonsterAnim animtype, int mode)
{
    assert(instance == &boss);
    note("keep %d %d;", animtype, mode);
}

void MON_MoveToPosition(Instance *instance, Position *position, short turnSpeed)
{
    assert(instance == &boss);
    note("go %d %d at %d;", position->x, position->y, turnSpeed);
}

void COLLIDE_SegmentCollisionOff(Instance *instance, int segment)
{
    note("%s off %d;", name_of(instance), segment);
}

void COLLIDE_SetBSPTreeFlag(CollideInfo *collideInfo, short flag)
{
    (void)collideInfo;
    (void)flag;
}

char *MEMPACK_Malloc(unsigned long allocSize, unsigned char memType)
{
    note("malloc %lu %d;", allocSize, memType);
    return memset(malloc(allocSize), 0x55, allocSize);      /* the game does not clear it */
}

void RAZIEL_SetInteractiveMusic(int modifier, int action)
{
    note("music %d %d;", modifier, action);
}

void __wrap_MonsterProcess(Instance *instance, GameTracker *gameTracker)
{
    assert((instance == &boss) && (gameTracker == &gameTrackerX));
    note("monster;");
}

int __wrap_port_psx_rand(void)
{
    return dice++;
}

int VOICEXA_IsPlaying()
{
    return talking;
}

void LOAD_PlayXA(int number)
{
    note("voice %d;", number);
}

void CAMERA_SetShake(Camera *camera, long shake, long scale)
{
    assert(camera == &theCamera);
    note("shake %ld %ld;", shake, scale);
}

void GAMEPAD_Shock(int motor0_speed, int motor0_time, int motor1_speed, int motor1_time)
{
    note("shock %d %d %d %d;", motor0_speed, motor0_time, motor1_speed, motor1_time);
}

FX_MATRIX *FX_GetMatrix(FXTracker *fxTracker)
{
    assert(fxTracker == &tracker);
    return (matrixCount < matrixLimit) ? &fxMatrices[matrixCount++] : NULL;
}

FX_PRIM *FX_GetPrim(FXTracker *fxTracker)
{
    assert(fxTracker == &tracker);
    return (primCount < primLimit) ? &prims[primCount++] : NULL;
}

void FX_ShatterProcess(FX_PRIM *fxPrim, FXTracker *fxTracker)
{
    (void)fxPrim;
    (void)fxTracker;
    assert(0);
}

/* a shard is complete when it joins the list */
void LIST_InsertFunc(NodeType *list, NodeType *node)
{
    FX_PRIM *shard = (FX_PRIM *)node;

    assert((list == &tracker.usedPrimList) && (shard->process == FX_ShatterProcess));
    note("shard %d m%d %lx %ld %d: %d %d %d, %d %d %d, %d %d %d at %d %d %d vel %d %d %d accl %d %d %d work %d %d %d life %d;",
         (int)(shard - prims), (int)(shard->matrix - fxMatrices), shard->color, shard->flags,
         (shard->texture != NULL) ? (int)((char *)shard->texture - textures) : -1,
         shard->v0.x, shard->v0.y, shard->v0.z, shard->v1.x, shard->v1.y, shard->v1.z, shard->v2.x, shard->v2.y, shard->v2.z,
         shard->position.x, shard->position.y, shard->position.z,
         shard->duo.phys.xVel, shard->duo.phys.yVel, shard->duo.phys.zVel,
         shard->duo.phys.xAccl, shard->duo.phys.yAccl, shard->duo.phys.zAccl,
         shard->work0, shard->work1, shard->work3, shard->timeToLive);
}

void MEMPACK_Free(char *address)
{
    note("free;");
    freed = address;
}

Level *STREAM_GetLevelWithID(long id)
{
    assert(id == UNIT);
    return &level;
}

/* the top of video memory: a copy with no overlap */
int port_MoveImage(RECT *rect, int x, int y)
{
    assert((rect->x >= 512) && (rect->x + rect->w <= 1024) && (rect->y >= 0) && (rect->y + rect->h <= 256));
    assert((x >= 512) && (x + rect->w <= 1024) && (y >= 0) && (y + rect->h <= 256));
    assert((x + rect->w <= rect->x) || (rect->x + rect->w <= x) || (y + rect->h <= rect->y) || (rect->y + rect->h <= y));
    for (int i = 0; i < rect->h; i++)
    {
        memcpy(&video[y + i][x - 512], &video[rect->y + i][rect->x - 512], (size_t)rect->w * sizeof(short));
    }
    return 0;
}

long STREAM_GetWaterZLevel(Level *current, Instance *instance)
{
    assert((current == &level) && (instance == &boss));
    return current->waterZLevel;
}

PhysObWeaponAttributes *PhysObGetWeapon(Instance *instance)
{
    assert(instance == &missile);
    return &weapon;
}

/* these cases have no projectile that touches his: turel_bolt.c has them */
int CheckPhysObFamily(Instance *instance, unsigned short family)
{
    assert((instance == hit.inst1) && (hit.type1 == 1) && (family == 7));
    return 0;
}

Instance *razGetHeldWeapon()
{
    return held;
}

/* the last step of the game's function removes the missile */
void ProcessPhysicalObject(Instance *instance, GameTracker *gameTracker)
{
    assert((instance == &missile) && (gameTracker == &gameTrackerX));
    note("process;");
    memset(&missileData, 0, sizeof(missileData));
}

void CollidePhysicalObject(Instance *instance, GameTracker *gameTracker)
{
    assert(((instance == &bolt) || (instance == &missile)) && (gameTracker == &gameTrackerX));

    if (instance == &missile)
    {
        note("hits with %ld;", weapon.Damage);
    }
}

uintptr_t INSTANCE_Query(Instance *Inst, int Query)
{
    return (Inst->queryFunc != NULL) ? Inst->queryFunc(Inst, Query) : 0;
}

void INSTANCE_Post(Instance *Inst, int Message, intptr_t Data)
{
    if (Message == 0x1000000)
    {
        evMonsterHitData *data = (evMonsterHitData *)Data;

        note("post %s %x %s %ld;", name_of(Inst), Message, name_of(data->sender), data->power);
    }
    else if ((Message == 0x100001D) || (Message == 0x100001E))
    {
        note("post %s %x %s;", name_of(Inst), Message, name_of((void *)Data));
    }
    else
    {
        note((Data >= 0) && (Data < 0x10000) ? "post %s %x %ld;" : "post %s %x data;", name_of(Inst), Message, (long)Data);
    }

    if (Inst->messageFunc != NULL)
    {
        Inst->messageFunc(Inst, Message, Data);
    }
}

/* PsyCross GTE links these host callbacks. None are on the fixture path. */
void port_osd_note(const char *format, ...)
{
    (void)format;
    assert(0);
}

void PsyX_PortVideoHotkey(int scancode)
{
    (void)scancode;
    assert(0);
}

void PsyX_PortCycleDisplay(void)
{
    assert(0);
}

int port_feedback_allowed(int y)
{
    (void)y;
    assert(0);
    return 0;
}

void port_save_screenshot(const unsigned char *rgba, int width, int height)
{
    (void)height;
    (void)rgba;
    (void)width;
    assert(0);
}

/* --- set-up --- */

static void reset_object(void)
{
    missileDef = (MonsterMissile){.frame = MISSILE_FRAME, .anim = 0, .numAnims = 1, .animList = {4, -1}, .fireChance = 100};
    strikes[0] = (MonsterAttackAttributes){.attackRange = 800};
    strikes[1] = (MonsterAttackAttributes){.attackRange = 400, .attackHeight = 125, .turnFrames = 3};
    kinds[0] = kinds[1] = (MonsterSubAttributes){0};
    kinds[2] = (MonsterSubAttributes){.fallDistance = 1200};
    attributes = (MonsterAttributes){.whatAmI = 0x10402, .tunData = tune, .auxAnimList = auxAnims, .missileList = &missileDef,
                                     .numAttackAttributes = 2, .attackAttributesList = strikes, .numMissiles = 1,
                                     .numSubAttributes = 3, .subAttributesList = kindList};
    object = (Object){.data = &attributes, .oflags = 0x8000001, .oflags2 = 0x1, .numAnims = 13};
    uncut = 1;
    seen[0] = 0;
}

static MonsterState *state_of(int state)
{
    return MONTABLE_GetStateFuncs(&boss, state);
}

static void enter(int state)
{
    state_of(state)->entryFunction(&boss);
}

static void run(int state)
{
    state_of(state)->stateFunction(&boss);
}

/* Turel at the origin after his init at time 1000, with his enemy 601 above
 * him at rest: one more than his level's height. Three terrain groups, whose
 * IDs are not their indexes. The second is the pillar, with its centre at
 * 1100 2200 3300 in the world. His model has two sections. */
static void setup(void)
{
    reset_object();

    combat = (MonsterCombatAttributes){.missileAttack = 0, .combatRange = COMBAT_RANGE};
    sub = (MonsterSubAttributes){.combatAttributes = &combat, .speedPivotTurn = PIVOT, .speedRunTurn = 48, .numSections = 2, .downOnGroundOffset = 7};
    target = (Instance){.position = {0, 0, LEVEL_HEIGHT + 1}};
    raziel = (Instance){.position = {-500, 0, 900}};
    enemy = (MonsterIR){.instance = &target, .distance = 3000};
    mv = (MonsterVars){.subAttr = &sub, .enemy = &enemy, .guardRange = 500, .anim = &row, .maxHitPoints = MAX_HEALTH};
    intro = (Intro){0};
    hit = (CollideInfo){.type0 = 1, .type1 = 3, .bspID = 2, .prim0 = &sphere0, .prim1 = &sphere1, .inst1 = &boss};
    sphere0 = (HSphere){.id = 9};
    sphere1 = (HSphere){.id = 8};
    boss = (Instance){.object = &object, .data = &attributes, .extraData = &mv, .collideInfo = &hit, .intro = &intro, .currentStreamUnitID = UNIT};

    held = NULL;
    reaverData = (ReaverData){.CurrentReaver = 9};
    blade = (Instance){.extraData = &reaverData, .queryFunc = SoulReaverQuery, .LinkParent = &raziel, .collideInfo = &hit, .matrix = matrices, .oldMatrix = matrices, .currentStreamUnitID = UNIT};
    memset(&boltData, 0, sizeof(boltData));
    ((int *)&boltData)[1] = 11;
    bolt = (Instance){.extraData = &boltData, .collideInfo = &hit, .position = {10, 200, 0}, .oldPos = {10, 100, 50}, .matrix = matrices, .oldMatrix = matrices, .currentStreamUnitID = UNIT};
    memset(&missileData, 0, sizeof(missileData));
    missile = (Instance){.extraData = &missileData, .collideInfo = &hit, .parent = &boss};
    weapon = (PhysObWeaponAttributes){.LeftHandSphere = 1, .RightHandSphere = 2, .ThrowSphere = 3};

    trees[0] = (BSPTree){.ID = 7, .flags = 0x200};
    trees[1] = (BSPTree){.ID = 2, .flags = 0x200, .bspRoot = &root, .startLeaves = &leaves[0], .endLeaves = &leaves[2], .globalOffset = {1000, 2000, 3000}};
    trees[2] = (BSPTree){.ID = 0, .flags = 0x200};
    terrain = (Terrain){.numBSPTrees = 3, .BSPTreeArray = trees, .vertexList = vertices, .StartTextureList = (TextureFT3 *)textures};
    root = (BSPNode){.sphere = {{100, 200, 300}, 400}};
    leaves[0] = (BSPLeaf){.faceList = &faces[0], .numFaces = 2};
    leaves[1] = (BSPLeaf){.faceList = &faces[2], .numFaces = 3};
    leaves[2] = (BSPLeaf){.faceList = &faces[5], .numFaces = 1};

    for (int f = 0; f < 6; f++)
    {
        faces[f] = (TFace){.face = {f * 3 + f % 3, f * 3 + (f + 1) % 3, f * 3 + (f + 2) % 3}, .textoff = textoffs[f]};

        for (int k = 0, v = f * 3; k < 3; k++, v++)
        {
            vertices[v] = (TVertex){.vertex = {middles[f].x + corners[k].x, middles[f].y + corners[k].y, middles[f].z + corners[k].z},
                                    .r0 = v + 1, .g0 = v + 0x20, .b0 = v + 0x40};
        }
    }

    memset(fxMatrices, 0x55, sizeof(fxMatrices));
    memset(prims, 0, sizeof(prims));
    gFXT = &tracker;
    matrixCount = 0;
    matrixLimit = 4;
    primCount = 0;
    primLimit = 8;
    dice = 100;
    talking = 0;
    level = (Level){.terrain = &terrain};

    gameTrackerX.timeMult = 4096;
    gameTrackerX.playerInstance = &raziel;
    gameTrackerX.instanceList = &instances;
    theCamera.mode = 0;
    passedFrame = -1;
    playing = 1;
    blocked = 0;
    hasWay = 0;
    rolls = 0;
    edge = 0;
    stateFlags = 0;
    height = 0;
    noMissile = 0;
    clip = 0;
    key = 0;
    ticks = 1;
    gains = 0;
    answer = 0;
    now = 1000;

    MonsterTranslateAnim(&object);
    table = (MonsterFunctionTable *)object.relocModule;
    ((void (*)(Instance *))MONTABLE_GetInitFunc(&boss))(&boss);
    MONTABLE_SetMessageFunc(&boss);
    vars = (Vars *)mv.extraVars;
    vars->lastSeen = target.position;
    seen[0] = 0;
}

static int tree_flags(int a, int b, int c)
{
    return (trees[0].flags == a) && (trees[1].flags == b) && (trees[2].flags == c);
}

/* the log of a clip that starts on the two sections */
static const char *clip_log(int number, int blend, int speed)
{
    static char text[128];

    snprintf(text, sizeof(text), "clip 0: %d 0 %d 1 0;speed 0: %d;clip 1: %d 0 %d 1 0;speed 1: %d;", number, blend, speed, number, blend, speed);
    return text;
}

/* The log of a pillar that breaks: the dust ring, the sound, the shake, the
 * rumble, and `count` shards that turn with `groups` matrices. */
static const char *burst_log(int groups, int count)
{
    static char text[2048];
    int used = snprintf(text, sizeof(text), "dust 1100 2200 3300 100 800;sound 48 0 127 20000 at 1100 2200 3300;shake 20 4096;shock 1 %d 200 %d;", 15 << 12, 20 << 12);

    for (int f = 0; f < count; f++)
    {
        const Position *v0 = &corners[f % 3], *v1 = &corners[(f + 1) % 3], *v2 = &corners[(f + 2) % 3];
        int first = f * 3 + f % 3, textured = textoffs[f] != 0xFFFF, roll = 100 + f * 4;
        long colour = ((first + 0x40) << 16) | ((first + 0x20) << 8) | (first + 1) | (textured ? 0x24000000 : 0x20000000);

        used += snprintf(text + used, sizeof(text) - used,
                         "shard %d m%d %lx %d %d: %d %d %d, %d %d %d, %d %d %d at %d %d %d vel %d %d %d accl 0 0 -6 work 2900 4096 %d life 60;",
                         f, ((f & 3) < groups) ? f & 3 : 0, colour, textured, textured ? textoffs[f] : -1,
                         v0->x, v0->y, v0->z, v1->x, v1->y, v1->z, v2->x, v2->y, v2->z,
                         middles[f].x + 1000, middles[f].y + 2000, middles[f].z + 3000,
                         flings[f][0] + roll % 30 - 15, flings[f][1] + (roll + 1) % 30 - 15, (roll + 2) % 40, (roll + 3) % 8 - 4);
    }

    return text;
}

/* the first `groups` matrices are unity, and the others were not taken */
static int groups_set(int groups)
{
    MATRIX unity, unused;

    memset(&unity, 0x55, sizeof(unity));
    memset(&unused, 0x55, sizeof(unused));
    MATH3D_SetUnityMatrix(&unity);

    for (int i = 0; i < 4; i++)
    {
        if (memcmp(&fxMatrices[i].lwTransform, (i < groups) ? &unity : &unused, sizeof(MATRIX)) != 0)
        {
            return 0;
        }
    }

    return 1;
}

/* A clip has no row, sets the flag that MON_PlayAnimID sets, and ends as a
 * row's animation ends. The test then takes the three back. */
static int clip_started(void)
{
    G2AnimSection *section = &boss.anim.section[0];
    int started = (mv.anim == NULL) && ((mv.mvFlags & 0x4000000)) && (section->callback == (long (*)())MON_AnimCallback) &&
                  (section->callbackData == &boss);

    mv.anim = &row;
    mv.mvFlags &= ~0x4000000;
    section->callback = NULL;
    section->callbackData = NULL;
    return started;
}

/* --- the tests --- */

static void test_bind(void)
{
    static MonsterFunctionTable other;

    /* without -uncut the game drops an object that has the module flag and no module */
    reset_object();
    uncut = 0;
    MonsterTranslateAnim(&object);
    assert((object.data == NULL) && (object.relocModule == NULL) && (object.oflags == 0x8000001));

    reset_object();
    attributes.whatAmI = 0x10403;
    port_uncut_turel_bind(&object);
    assert((object.relocModule == NULL) && (object.oflags == 0x8000001) && (strikes[0].attackHeight == 0));

    reset_object();
    object.relocModule = &other;
    port_uncut_turel_bind(&object);
    assert((object.relocModule == &other) && (object.oflags == 0x8000001));

    reset_object();
    attributes.tunData = NULL;
    port_uncut_turel_bind(&object);
    assert((object.relocModule == NULL) && (object.oflags == 0x8000001));

    /* an object with no death clip, which is clip 12 */
    reset_object();
    object.numAnims = 12;
    port_uncut_turel_bind(&object);
    assert((object.relocModule == NULL) && (object.oflags == 0x8000001));

    reset_object();
    MonsterTranslateAnim(&object);
    table = (MonsterFunctionTable *)object.relocModule;
    assert((object.data == &attributes) && (table != NULL) && (object.oflags == 0x1));
    /* the game loads the sound bank of an object that has this flag */
    assert(object.oflags2 == 0x800001);

    /* a strike with no height gets one that reaches Raziel's chest on his floor, a range that his weapon
     * reaches and a turn. A strike with a height keeps the three. */
    assert((strikes[0].attackHeight == 300) && (strikes[0].attackRange == 500) && (strikes[0].turnFrames == 8));
    assert((strikes[1].attackHeight == 125) && (strikes[1].attackRange == 400) && (strikes[1].turnFrames == 3));

    /* he does not walk off a step, his feet follow a ramp down, and he fires at the Turelim's odds */
    for (int i = 0; i < 3; i++)
    {
        assert((kinds[i].fallDistance == 300) && (kinds[i].downOnGroundOffset == 150));
    }
    assert(missileDef.fireChance == 50);
    assert(table->versionID == monVersion);
    assert((table->initFunc != NULL) && (table->cleanUpFunc != NULL) && (table->messageFunc != NULL));

    /* twelve states are his, and the others stay the shared ones */
    boss = (Instance){.object = &object};
    {
        static const int own[] =
        {
            MONSTER_STATE_IDLE, MONSTER_STATE_PURSUE, MONSTER_STATE_COMBAT, MONSTER_STATE_PROJECTILE, MONSTER_STATE_STUNNED,
            MONSTER_STATE_HIT, MONSTER_STATE_MISSILEHIT, MONSTER_STATE_THROWN, MONSTER_STATE_IMPACT, MONSTER_STATE_FALL,
            MONSTER_STATE_LANDONFEET, MONSTER_STATE_GENERALDEATH
        };
        int count = 0;

        for (int state = 0; state <= MONSTER_STATE_PETRIFIED; state++)
        {
            MonsterState *funcs = state_of(state);
            int his = (funcs >= &table->stateFuncs[0].functions) && (funcs <= &table->stateFuncs[11].functions);
            int listed = 0;

            for (int i = 0; i < 12; i++)
            {
                listed |= own[i] == state;
            }

            count += his;
            assert(his == listed);
        }

        assert(count == 12);
        for (int i = 0; i < 12; i++)
        {
            assert(state_of(own[i])->stateFunction != NULL);
        }
        assert(state_of(MONSTER_STATE_HIT)->stateFunction == state_of(MONSTER_STATE_MISSILEHIT)->stateFunction);
    }
    run(MONSTER_STATE_ATTACK);
    expect("MON_Attack;");
}

/* a hit on him gives the block's spark and sound, and Raziel never finds him stunned */
static void test_table(void)
{
    evFXHitData fx = {.location = {11, 22, 33}};

    setup();
    table->damageEffectFunc(&boss, &fx);
    expect("spark 11 22 33;sound 21 650 80 15500;");

    table->damageEffectFunc(&boss, NULL);
    expect("");

    /* in the water he burns, one step in each tick of the game */
    mv.causeOfDeath = MONSTER_CAUSEOFDEATH_WATER;
    table->damageEffectFunc(&boss, NULL);
    expect("smoke;");
    ticks = 0;
    table->damageEffectFunc(&boss, NULL);
    expect("");
    ticks = 3;
    table->damageEffectFunc(&boss, NULL);
    expect("smoke;smoke;smoke;");
    table->damageEffectFunc(&boss, &fx);
    expect("spark 11 22 33;sound 21 650 80 15500;");

    answer = 0x20000000;
    assert(table->queryFunc(&boss, queryHitState) == 0x1000000);
    expect("query %d;", queryHitState);

    answer = 0x40000000;
    assert(table->queryFunc(&boss, queryHitState) == 0x40000000);

    answer = 0x20000000;
    assert(table->queryFunc(&boss, 5) == 0x20000000);
    expect("query %d;query 5;", queryHitState);

    /* a dying Turel gives the game's answer, which is no target for a lock-on */
    mv.mvFlags = 0x200000;
    answer = 0x4000000;
    assert(table->queryFunc(&boss, queryHitState) == 0x4000000);
    expect("query %d;", queryHitState);
}

static void test_init(void)
{
    setup();

    /* setup's init again, with its log */
    mv.guardRange = 500;
    mv.age = 0;
    mv.soulJuice = 5;
    boss.collideFunc = NULL;
    boss.processFunc = NULL;
    now = 2000;
    table->initFunc(&boss);
    /* the boss part of the music is on while he is there */
    expect("MON_DefaultInit;malloc %d %d;music %d 1;", (int)sizeof(Vars), MEMORY_TYPE_MORBOSSDATA, SOUND_MODIFIER_BOSS_LOADED);
    vars = (Vars *)mv.extraVars;
    assert((boss.collideFunc != NULL) && (boss.processFunc != NULL) && (vars != NULL));
    assert((vars->screamTime == 2000 + SCREAM_FRAMES * FRAME_MS) && (vars->fireTime == 2000 + FIRE_FRAMES * FRAME_MS));
    assert((mv.guardRange == 0) && (mv.age == 3) && (mv.soulJuice == 0));

    ((void (*)(Instance *))MONTABLE_GetCleanUpFunc(&boss))(&boss);
    expect("free;music %d 0;MON_CleanUp;", SOUND_MODIFIER_BOSS_LOADED);
    assert(freed == (char *)vars);
}

/* The arena's water. The pictures at 528 and 544 fall 2 rows in a frame. The one
 * at 512 flows 1 row in 2 frames. */
static void test_water(void)
{
    static const struct { int x, rows; } flows[] = { {528, 60}, {544, 60}, {512, 15} };
    static short before[256][512];

    setup();
    for (int i = 0; i < 256 * 512; i++)
    {
        video[i / 512][i % 512] = before[i / 512][i % 512] = (short)(i * 7 + i / 512);
    }
    now = 2000;
    boss.processFunc(&boss, &gameTrackerX);     /* no group of the chute */
    assert(memcmp(video, before, sizeof(video)) == 0);
    trees[1].ID = 9;
    trees[1].flags = 0x3;
    now = 3000;
    boss.processFunc(&boss, &gameTrackerX);     /* it does not show */
    assert((memcmp(video, before, sizeof(video)) == 0) && (vars->flowTime == 3000));

    trees[1].flags = 0;
    now = 4000;
    boss.processFunc(&boss, &gameTrackerX);
    boss.processFunc(&boss, &gameTrackerX);     /* the same time: no move */
    for (int i = 0; i < COUNT(flows); i++)
    {
        for (int y = 0; y < 63; y++)
        {
            assert(memcmp(&video[y][flows[i].x - 512], &before[(y + flows[i].rows) % 63][flows[i].x - 512], 16 * sizeof(short)) == 0);
            memcpy(&video[y][flows[i].x - 512], &before[y][flows[i].x - 512], 16 * sizeof(short));
        }
    }
    /* nothing else moves but the scratch place, 16 x 63 at (544, 189) */
    for (int y = 0; y < 63; y++)
    {
        memcpy(&video[189 + y][32], &before[189 + y][32], 16 * sizeof(short));
    }
    assert(memcmp(video, before, sizeof(video)) == 0);
    expect("monster;monster;monster;monster;");
}

static void test_pursue(void)
{
    setup();
    enter(MONSTER_STATE_PURSUE);
    expect("MON_PursueEntry;");

    /* on his level: no ranged attack */
    target.position.z = LEVEL_HEIGHT;
    mv.behaviorState = 7;
    mv.mvFlags = 0x20;
    vars->fireTime = 0;
    run(MONSTER_STATE_PURSUE);
    expect("route;MON_Pursue;");
    assert((mv.behaviorState == 0) && (mv.mvFlags == 0) && (mv.auxFlags == 0));

    now += ROUTE_MS;
    target.position.z = -LEVEL_HEIGHT;
    run(MONSTER_STATE_PURSUE);
    expect("route;MON_Pursue;");
    assert(mv.mvFlags == 0);

    /* off his level before the fire deadline: he still comes, and does not go home */
    setup();
    now = vars->fireTime - 1;
    run(MONSTER_STATE_PURSUE);
    expect("route;MON_Pursue;");
    assert((mv.behaviorState == 0) && (mv.mvFlags == 0));

    /* at the fire deadline with a slow enemy: the shared code can fire the
     * missile, and the scream waits its whole time again */
    setup();
    now = vars->fireTime;
    target.position.x += SLOW_STEP;
    run(MONSTER_STATE_PURSUE);
    expect("route;MON_Pursue;");
    assert((mv.mvFlags == 0x20) && (mv.auxFlags == 0) && (vars->screamTime == now + SCREAM_FRAMES * FRAME_MS));
    assert(vars->lastSeen.x == target.position.x);

    /* a fast enemy does not move the scream deadline */
    now = vars->screamTime - 1;
    target.position.y += FAST_STEP;
    run(MONSTER_STATE_PURSUE);
    expect("route;MON_Pursue;");
    assert((mv.mvFlags == 0x20) && (mv.auxFlags == 0) && (vars->screamTime == now + 1));

    now++;
    target.position.y += FAST_STEP;
    run(MONSTER_STATE_PURSUE);
    expect("switch %d;MON_DefaultQueueHandler;", MONSTER_STATE_PROJECTILE);
    assert((mv.auxFlags == 1) && (mv.mvFlags == 0));

    /* Raziel in the air over his own floor: he fires, and does not scream */
    setup();
    now = vars->screamTime;
    target.position.z = 301;
    target.position.y += FAST_STEP;
    height = 301;
    run(MONSTER_STATE_PURSUE);
    expect("route;MON_Pursue;");
    assert((mv.mvFlags == 0x20) && (mv.auxFlags == 0));

    height = 300;
    run(MONSTER_STATE_PURSUE);
    expect("MON_Pursue;");
    assert(mv.mvFlags == 0);

    height = 301;
    vars->fireTime = now + 1;
    run(MONSTER_STATE_PURSUE);
    expect("MON_Pursue;");
    assert(mv.mvFlags == 0);

    /* a script holds him */
    setup();
    now = vars->fireTime;
    mv.mvFlags = 0x24;
    mv.behaviorState = 7;
    target.position.x += 50;
    run(MONSTER_STATE_PURSUE);
    expect("MON_Pursue;");
    assert((mv.mvFlags == 0x24) && (mv.behaviorState == 7) && (vars->lastSeen.x == 0));
}

/* He walks his way himself. Rotation 0 looks along -y. */
static void test_chase(void)
{
    setup();
    target.position = (Position){0, -3000, 0};
    way = (Position){0, -1000, 0};
    hasWay = TUREL_WAY;
    run(MONSTER_STATE_PURSUE);
    expect("route;messages;keep %d 2;go 0 -1000 at 48;", MONSTER_ANIM_RUN);

    /* the same way until its time is over */
    way = (Position){-3000, 0, 0};
    now += ROUTE_MS - 1;
    run(MONSTER_STATE_PURSUE);
    expect("messages;keep %d 2;go 0 -1000 at 48;", MONSTER_ANIM_RUN);

    /* he turns on the spot to a point at his side */
    now++;
    run(MONSTER_STATE_PURSUE);
    expect("route;messages;stand 2;turn to way %d;", PIVOT);

    /* the game sees an edge in front of him on the steep ramp: he goes on */
    way = (Position){0, -1000, 0};
    now += ROUTE_MS;
    edge = 0x4010080;
    run(MONSTER_STATE_PURSUE);
    expect("route;messages;keep %d 2;go 0 -1000 at 48;", MONSTER_ANIM_RUN);
    edge = 0;

    /* under Raziel he waits, and in reach he fights */
    target.position = (Position){0, -400, 900};
    enemy.distance = 985;
    height = 900;
    run(MONSTER_STATE_PURSUE);
    expect("messages;stand 2;turn %d;", PIVOT);

    enemy.distance = COMBAT_RANGE - 201;
    run(MONSTER_STATE_PURSUE);
    expect("messages;switch %d;", MONSTER_STATE_COMBAT);

    /* Raziel is where he can't go: he waits at the last marker, and fires on his own level too */
    hasWay = TUREL_WAY_NEAR;
    target.position = (Position){0, -3000, 317};
    enemy.distance = 3000;
    height = 0;
    now += ROUTE_MS;
    vars->fireTime = now + 1;
    way = (Position){0, -400, 0};
    run(MONSTER_STATE_PURSUE);
    expect("route;messages;keep %d 2;go 0 -400 at 48;", MONSTER_ANIM_RUN);
    assert((mv.mvFlags == 0) && (sub.downOnGroundOffset == 150));

    now += ROUTE_MS;
    vars->fireTime = now;
    way = (Position){0, -200, 0};
    run(MONSTER_STATE_PURSUE);
    expect("route;messages;stand 2;turn %d;", PIVOT);
    assert(mv.mvFlags == 0x20);

    /* on a narrow step his feet reach the next one, and only there */
    hasWay = TUREL_WAY_DOWN;
    way = (Position){0, -1000, 0};
    now += ROUTE_MS;
    vars->fireTime = now + 1;
    run(MONSTER_STATE_PURSUE);
    expect("route;messages;keep %d 2;go 0 -1000 at 48;", MONSTER_ANIM_RUN);
    assert((sub.downOnGroundOffset == 300) && (mv.mvFlags == 0));

    hasWay = TUREL_WAY;
    now += ROUTE_MS;
    run(MONSTER_STATE_PURSUE);
    expect("route;messages;keep %d 2;go 0 -1000 at 48;", MONSTER_ANIM_RUN);
    assert(sub.downOnGroundOffset == 150);

    hasWay = TUREL_WAY_DOWN;
    now += ROUTE_MS;
    run(MONSTER_STATE_PURSUE);
    hasWay = TUREL_NO_WAY;
    now += ROUTE_MS;
    run(MONSTER_STATE_PURSUE);
    expect("route;messages;keep %d 2;go 0 -1000 at 48;route;MON_Pursue;", MONSTER_ANIM_RUN);
    assert(sub.downOnGroundOffset == 150);

    /* he leaves the chase while he steps down: the next state has his own feet again */
    hasWay = TUREL_WAY_DOWN;
    now += ROUTE_MS;
    enemy.distance = COMBAT_RANGE - 201;
    run(MONSTER_STATE_PURSUE);
    expect("route;messages;switch %d;", MONSTER_STATE_COMBAT);
    assert(sub.downOnGroundOffset == 150);
    hasWay = TUREL_WAY;
    now += ROUTE_MS;

    /* a shot comes before a step */
    enemy.distance = 985;
    height = 900;
    vars->fireTime = 0;
    rolls = 2;
    run(MONSTER_STATE_PURSUE);
    expect("route;switch %d;MON_DefaultQueueHandler;", MONSTER_STATE_PROJECTILE);
    rolls = 0;

    /* a message changed his state */
    stateFlags = 1;
    run(MONSTER_STATE_PURSUE);
    expect("messages;");
    stateFlags = 0;
    mv.mvFlags = 0;

    /* no enemy */
    mv.enemy = NULL;
    run(MONSTER_STATE_PURSUE);
    expect("MON_Pursue;");
}

static void test_idle(void)
{
    int shot = SHOT_RADIUS + SHOT_FROM, at = LEVEL_HEIGHT + 1 + SHOT_RADIUS + SHOT_TO;

    setup();
    enter(MONSTER_STATE_IDLE);
    expect("MON_IdleEntry;");

    /* the script's hold stays while its camera runs */
    target.position.z = 0;
    mv.mvFlags = 0x4;
    theCamera.mode = 5;
    run(MONSTER_STATE_IDLE);
    expect("MON_Idle;");
    assert(mv.mvFlags == 0x4);

    /* and while Raziel has no control: a scene stops him before its camera starts */
    theCamera.mode = 0;
    gameTrackerX.gameFlags = 0x10;
    run(MONSTER_STATE_IDLE);
    expect("MON_Idle;");
    assert(mv.mvFlags == 0x4);

    gameTrackerX.gameFlags = 0;
    mv.behaviorState = 7;
    run(MONSTER_STATE_IDLE);
    expect("switch %d;MON_DefaultQueueHandler;", MONSTER_STATE_PURSUE);
    assert((mv.mvFlags == 0) && (mv.behaviorState == 0));

    /* off his level: he waits while terrain blocks the path */
    setup();
    blocked = 1;
    run(MONSTER_STATE_IDLE);
    expect("line %d %d;MON_Idle;", shot, at);
    assert(mv.auxFlags == 0);

    run(MONSTER_STATE_IDLE);
    expect("line %d %d;line %d %d;switch %d;MON_DefaultQueueHandler;", shot, at, shot - 2 * SHOT_RADIUS, at - 2 * SHOT_RADIUS, MONSTER_STATE_PURSUE);

    /* a guard goes back only from more than 100 past his guard range */
    setup();
    mv.behaviorState = 7;
    boss.position.x = GUARD_NEAR;
    target.position.x = GUARD_NEAR;
    vars->lastSeen.x = GUARD_NEAR;
    blocked = 1;
    run(MONSTER_STATE_IDLE);
    expect("line %d %d;MON_Idle;", shot, at);
    assert(mv.behaviorState == 7);

    boss.position.x = GUARD_FAR;
    target.position.x = GUARD_FAR;
    run(MONSTER_STATE_IDLE);
    expect("switch %d;MON_DefaultQueueHandler;", MONSTER_STATE_PURSUE);
    assert(mv.behaviorState == 0);

    mv.behaviorState = 6;
    blocked = 1;
    run(MONSTER_STATE_IDLE);
    expect("line %d %d;MON_Idle;", shot, at);

    /* the scream needs the fire deadline and the enemy's speed */
    setup();
    now = vars->fireTime;
    vars->screamTime = now;
    target.position.x += FAST_STEP;
    blocked = 1;
    run(MONSTER_STATE_IDLE);
    expect("line %d %d;switch %d;MON_DefaultQueueHandler;", shot, at, MONSTER_STATE_PROJECTILE);
    assert(mv.auxFlags == 1);

    mv.auxFlags = 0;
    vars->fireTime = now + 1;
    target.position.x += FAST_STEP;
    blocked = 1;
    run(MONSTER_STATE_IDLE);
    expect("line %d %d;MON_Idle;", shot, at);

    vars->fireTime = now;
    blocked = 1;
    run(MONSTER_STATE_IDLE);
    expect("line %d %d;MON_Idle;", shot, at);
    assert(mv.auxFlags == 0);

    /* and not at a Raziel in the air */
    height = 301;
    target.position.x += FAST_STEP;
    blocked = 1;
    run(MONSTER_STATE_IDLE);
    expect("line %d %d;MON_Idle;", shot, at);
    assert(mv.auxFlags == 0);
}

static void test_projectile(void)
{
    /* the scream */
    setup();
    mv.auxFlags = 1;
    now = 5000;
    enter(MONSTER_STATE_PROJECTILE);
    expect("shot 0 1;voice 198;");
    assert((vars->fireTime == 5000 + FIRE_FRAMES * FRAME_MS) && (vars->screamTime == 5000 + SCREAM_FRAMES * FRAME_MS));

    passedFrame = MISSILE_FRAME;
    run(MONSTER_STATE_PROJECTILE);
    expect("MON_DefaultQueueHandler;");

    passedFrame = SCREAM_FRAME;
    run(MONSTER_STATE_PROJECTILE);
    expect("post target 1000000 turel 2048;ring 1;MON_DefaultQueueHandler;");
    assert(mv.auxFlags == 1);

    boss.flags2 = 0x10;
    run(MONSTER_STATE_PROJECTILE);
    expect("switch %d;MON_DefaultQueueHandler;", MONSTER_STATE_COMBAT);
    assert(mv.auxFlags == 0);

    /* the roar after a throw: the scream with no hit and no ring */
    setup();
    mv.auxFlags = 0x9;
    /* his voice waits for a line that plays */
    talking = 1;
    enter(MONSTER_STATE_PROJECTILE);
    expect("shot 0 1;");

    passedFrame = SCREAM_FRAME;
    run(MONSTER_STATE_PROJECTILE);
    expect("MON_DefaultQueueHandler;");

    boss.flags2 = 0x10;
    run(MONSTER_STATE_PROJECTILE);
    expect("switch %d;MON_DefaultQueueHandler;", MONSTER_STATE_COMBAT);
    assert(mv.auxFlags == 0x8);

    /* the missile */
    setup();
    now = 5000;
    enter(MONSTER_STATE_PROJECTILE);
    expect("MON_ProjectileEntry;");
    assert((vars->fireTime == 5000 + FIRE_FRAMES * FRAME_MS) && (vars->screamTime == 1000 + SCREAM_FRAMES * FRAME_MS));

    passedFrame = SCREAM_FRAME;
    run(MONSTER_STATE_PROJECTILE);
    expect("turn %d;MON_DefaultQueueHandler;", PIVOT);

    passedFrame = MISSILE_FRAME;
    playing = 0;
    run(MONSTER_STATE_PROJECTILE);
    expect("turn %d;MON_DefaultQueueHandler;", PIVOT);

    playing = 1;
    noMissile = 1;
    run(MONSTER_STATE_PROJECTILE);
    expect("fire;turn %d;MON_DefaultQueueHandler;", PIVOT);
    assert((missile.processFunc == NULL) && (missile.collideFunc == NULL));

    noMissile = 0;
    run(MONSTER_STATE_PROJECTILE);
    expect("fire;turn %d;MON_DefaultQueueHandler;", PIVOT);
    assert((missile.processFunc != NULL) && (missile.collideFunc != NULL));

    boss.flags2 = 0x10;
    run(MONSTER_STATE_PROJECTILE);
    expect("switch %d;MON_DefaultQueueHandler;", MONSTER_STATE_COMBAT);
    assert(mv.attackState == 1);

    boss.flags2 = 0;
    mv.enemy = NULL;
    run(MONSTER_STATE_PROJECTILE);
    expect("switch %d;MON_DefaultQueueHandler;", MONSTER_STATE_COMBAT);
}

static void test_stunned(void)
{
    /* the laugh */
    setup();
    now = 2000;
    enter(MONSTER_STATE_STUNNED);
    expect("aux 1 2;voice 231;");
    assert(vars->stunEnd == 2000 + LAUGH_FRAMES * FRAME_MS);

    now = vars->stunEnd - 1;
    run(MONSTER_STATE_STUNNED);
    expect("MON_DefaultQueueHandler;");

    now++;
    run(MONSTER_STATE_STUNNED);
    expect("switch %d;MON_DefaultQueueHandler;", MONSTER_STATE_COMBAT);

    /* the Sunlight Glyph */
    mv.auxFlags = 0x4;
    now = 2000;
    enter(MONSTER_STATE_STUNNED);
    expect("aux 0 1;");
    assert((vars->stunEnd == 2000 + BLIND_FRAMES * FRAME_MS) && (mv.auxFlags == 0));
}

static void test_hit(void)
{
    static const int states[] = { MONSTER_STATE_HIT, MONSTER_STATE_MISSILEHIT };

    for (int i = 0; i < 2; i++)
    {
        /* the flinch: no knock-back, and Raziel's next hit can come */
        setup();
        enemy.mirConditions = 0x1;
        mv.mvFlags = 0x1;
        enter(states[i]);
        expect("anim %d 1;", MONSTER_ANIM_HIT1);
        assert((enemy.mirConditions == 0x401) && (mv.mvFlags == 0x10001) && (mv.mode == 0x8000));

        /* nothing runs until the hit animation ends */
        dice = 0;
        run(states[i]);
        expect("");

        boss.flags2 = 0x10;
        dice = 0x7FFF / LAUGH_ODDS - 1;
        run(states[i]);
        expect("switch %d;MON_DefaultQueueHandler;", MONSTER_STATE_STUNNED);

        dice = 0x7FFF / LAUGH_ODDS;
        run(states[i]);
        expect("switch %d;MON_DefaultQueueHandler;", MONSTER_STATE_COMBAT);

        mv.enemy = NULL;
        enter(states[i]);
        expect("anim %d 1;", MONSTER_ANIM_HIT1);
    }
}

static void test_combat(void)
{
    setup();
    enter(MONSTER_STATE_COMBAT);
    expect("MON_CombatEntry;");

    /* An evade: the side jump at two times its speed, in each frame. His
     * recovery from a throw ends here. */
    mv.auxFlags = 0xF;
    gains = 0x40000000;
    boss.rotation.z = 100;
    boss.xAccl = boss.yAccl = boss.zAccl = 9;
    gameTrackerX.timeMult = 5000;
    evadesLeft = 1;
    key = 3;
    run(MONSTER_STATE_COMBAT);
    /* and he slides to his left, with his heading and his rest as before */
    expect("MON_Combat;speed 0: 8192;speed 1: 8192;slide 1124 at 350;room 300 1 2;slide 1124 at 88;move 1 2 3 accl 0 0 0 time 5000;");
    assert(mv.auxFlags == 0x7);
    assert((boss.rotation.z == 100) && (boss.xVel == 0) && (boss.yVel == 0) && (boss.zVel == 0));

    /* to his right, and slower with each key: none is left at the clip's end */
    evadesLeft = 0;
    key = 14;
    run(MONSTER_STATE_COMBAT);
    expect("MON_Combat;speed 0: 8192;speed 1: 8192;slide -924 at 350;room 300 1 2;slide -924 at 41;move 1 2 3 accl 0 0 0 time 5000;");
    assert(boss.rotation.z == 100);
    key = 24;
    run(MONSTER_STATE_COMBAT);
    expect("MON_Combat;speed 0: 8192;speed 1: 8192;slide -924 at 350;room 300 1 2;slide -924 at 0;move 1 2 3 accl 0 0 0 time 5000;");

    /* no slide into a wall */
    key = 3;
    blocked = 1;
    run(MONSTER_STATE_COMBAT);
    expect("MON_Combat;speed 0: 8192;speed 1: 8192;slide -924 at 350;room 300 1 2;slide -924 at 0;move 1 2 3 accl 0 0 0 time 5000;");
    blocked = 0;

    /* no evade */
    mv.mvFlags = 0x3FFFFFFF;
    gains = 0;
    run(MONSTER_STATE_COMBAT);
    expect("MON_Combat;");

    /* His strike's range follows Raziel, from Dumah's to his own. The game
     * lets a strike start 150 nearer or farther than it. Near him it does less. */
    static const short ranges[][3] = {{0, 275, 45}, {275, 275, 45}, {276, 276, 45}, {349, 349, 45}, {350, 350, 60}, {499, 499, 60}, {500, 500, 60}, {3000, 500, 60}};

    for (int i = 0; i < (int)(sizeof(ranges) / sizeof(ranges[0])); i++)
    {
        enemy.distance = ranges[i][0];
        run(MONSTER_STATE_COMBAT);
        assert((strikes[0].attackRange == ranges[i][1]) && (strikes[1].attackRange == 400));
        assert((strikes[0].damage == ranges[i][2]) && (strikes[1].damage == 0));
    }

    /* no enemy, no change */
    strikes[0].attackRange = 1;
    mv.enemy = NULL;
    run(MONSTER_STATE_COMBAT);
    assert(strikes[0].attackRange == 1);
}

/* No hit hurts him. One hit in each 4,950 ms makes him flinch. */
static void test_flinch(void)
{
    static const unsigned long hits[] = { 0x1000000, 0x100001F, 0x1000021 };
    static const unsigned long holds[] = { 0x1000002, 0x100000A };

    for (int i = 0; i < 3; i++)
    {
        setup();
        vars->hitTime = now;
        mv.auxFlags = 0x5;
        boss.constrictAngle = 2;
        boss.messageFunc(&boss, hits[i], SetMonsterHitData(&raziel, &target, 77, 1, 2));

        /* a claw makes him flinch. He laughs at each hit of the Reaver, and it ends a scream or a blindness. */
        if (i == 0)
        {
            expect("forward hit raziel target 0;");
            assert((mv.auxFlags == 0x5) && (boss.constrictAngle == 2));
        }
        else
        {
            expect("enter %d;", MONSTER_STATE_STUNNED);
            assert(mv.auxFlags == 0);
        }

        assert(vars->hitTime == 1000 + 4950);

        now = vars->hitTime - 1;
        boss.messageFunc(&boss, hits[i], SetMonsterHitData(&raziel, &target, 77, 1, 2));
        expect("");
        assert(vars->hitTime == 1000 + 4950);

        /* not from a throw to the end of his roar */
        now = 20000;
        mv.auxFlags = 0x8;
        boss.messageFunc(&boss, hits[i], SetMonsterHitData(&raziel, &target, 77, 1, 2));
        expect("");
        assert(vars->hitTime == 1000 + 4950);
    }

    /* the blow of a Reaver in his hand has no hit data. Other data is the start of a grab. */
    setup();
    boss.messageFunc(&boss, 0x1000023, 0x1001);
    expect("");
    assert(vars->hitTime == 0);

    boss.messageFunc(&boss, 0x1000023, 0x1000);
    expect("enter %d;", MONSTER_STATE_STUNNED);
    assert(vars->hitTime == 1000 + 4950);

    boss.messageFunc(&boss, 0x1000023, 0x1000);
    expect("");

    /* and at a hit that takes all his health, as the constrict's. The next one starts from its first circle,
     * also when he does not react. */
    setup();
    boss.constrictAngle = 2;
    boss.messageFunc(&boss, 0x1000000, SetMonsterHitData(&raziel, &boss, MAX_HEALTH, 0, 0));
    expect("enter %d;", MONSTER_STATE_STUNNED);
    assert((boss.constrictAngle == 0) && (vars->hitTime == 1000 + 4950));

    boss.constrictAngle = -2;
    boss.messageFunc(&boss, 0x1000000, SetMonsterHitData(&raziel, &boss, MAX_HEALTH, 0, 0));
    expect("");
    assert(boss.constrictAngle == 0);

    now = vars->hitTime;
    boss.messageFunc(&boss, 0x1000000, SetMonsterHitData(&raziel, &boss, MAX_HEALTH - 1, 0, 0));
    expect("forward hit raziel turel 0;");

    /* no grab, no impale and no hit of a thrown object */
    for (int i = 0; i < 2; i++)
    {
        boss.messageFunc(&boss, holds[i], 1);
        expect("");

        boss.messageFunc(&boss, holds[i], 0);
        expect("forward %lx 0;", holds[i]);
    }

    boss.messageFunc(&boss, 0x1000019, 0);
    expect("");
}

/* the log of clip 12 from the key `from` on both sections */
#define DEATH_CLIP(from, blend, speed) \
    "clip 0: 12 " #from " " #blend " 1 0;speed 0: " #speed ";clip 1: 12 " #from " " #blend " 1 0;speed 1: " #speed ";"
#define DEATH_HOLDS         "speed 0: 0;speed 1: 0;"

static void test_messages(void)
{
    static const unsigned long swallowed[] = { 0x40009, 0x80001, 0x80002, 0x80003, 0x80004, 0x80005 };

    /* the blade throws him away from the one who holds it */
    setup();
    boss.messageFunc(&boss, 0x100001D, (intptr_t)&blade);
    expect("enter %d;", MONSTER_STATE_THROWN);
    assert((boss.xVel == THROW_AXIS) && (boss.yVel == 0) && (boss.zVel == HOP_RISE) && (mv.auxFlags == 0xA));

    setup();
    raziel.position = (Position){0, 700, -300};
    boss.messageFunc(&boss, 0x100001D, (intptr_t)&blade);
    assert((boss.xVel == 0) && (boss.yVel == -THROW_AXIS) && (boss.zVel == HOP_RISE));

    setup();
    blade.LinkParent = NULL;
    boss.messageFunc(&boss, 0x100001D, (intptr_t)&blade);
    expect("enter %d;", MONSTER_STATE_THROWN);
    assert((boss.xVel == 0) && (boss.zVel == 0) && (mv.auxFlags == 0xA));

    /* the bolt throws him the way it flew */
    setup();
    boss.messageFunc(&boss, 0x100001E, (intptr_t)&bolt);
    expect("enter %d;", MONSTER_STATE_THROWN);
    assert((boss.xVel == 0) && (boss.yVel == THROW_AXIS) && (boss.zVel == HOP_RISE) && (mv.auxFlags == 0xA));

    /* The script's first part is the turn. It leaves his state, and the game
     * gets no message. */
    setup();
    mv.auxFlags = 4;
    boss.messageFunc(&boss, 0x1000017, 1);
    expect(DEATH_CLIP(0, 3, 4096));
    assert((mv.damageType == 0) && (mv.auxFlags == 4) && (!(mv.mvFlags & 0x200000)));

    /* the second is the water death */
    setup();
    boss.messageFunc(&boss, 0x1000017, 2);
    expect("enter %d;forward 1000017 2;", MONSTER_STATE_GENERALDEATH);
    assert((mv.damageType == 0x10) && (mv.auxFlags == 0));

    /* and it ends a throw, a roar and a scream. The glyph's flag is not its matter. */
    setup();
    mv.auxFlags = 0xF;
    boss.messageFunc(&boss, 0x1000017, 2);
    expect("enter %d;forward 1000017 2;", MONSTER_STATE_GENERALDEATH);
    assert(mv.auxFlags == 4);

    /* Nothing takes a dying Turel out of his death: the game gets each message
     * as it is. The last part follows the swim, one time. */
    setup();
    mv.mvFlags = 0x200000;
    boss.messageFunc(&boss, 0x100001D, (intptr_t)&blade);
    boss.messageFunc(&boss, 0x80006, 0);
    boss.messageFunc(&boss, 0x1000017, 1);
    boss.messageFunc(&boss, 0x1000017, 2);
    expect("forward 100001d data;forward 80006 0;forward 1000017 1;forward 1000017 2;");
    assert((mv.auxFlags == 0) && (mv.damageType == 0));
    boss.messageFunc(&boss, 0x1000017, 0);
    expect("enter %d;forward 1000017 0;", MONSTER_STATE_GENERALDEATH);
    assert(mv.auxFlags == 0x10);
    boss.messageFunc(&boss, 0x1000017, 0);
    expect("forward 1000017 0;");

    /* a last part with no swim, and a part that he does not have */
    for (int part = 0; part <= 3; part += 3)
    {
        setup();
        boss.messageFunc(&boss, 0x1000017, part);
        expect("forward 1000017 %d;", part);
        assert((mv.damageType == 0) && (mv.auxFlags == 0));
    }

    setup();
    boss.messageFunc(&boss, 0x80006, 0);
    expect("glow ffffff 70 10 20;enter %d;", MONSTER_STATE_STUNNED);
    assert(mv.auxFlags == 4);

    for (int i = 0; i < 6; i++)
    {
        boss.messageFunc(&boss, swallowed[i], 1);
        expect("");
    }

    boss.messageFunc(&boss, 0x40008, 1);
    boss.messageFunc(&boss, 0x80000, 2);
    boss.messageFunc(&boss, 0x80007, 3);
    expect("forward 40008 1;forward 80000 2;forward 80007 3;");
    assert(mv.auxFlags == 4);
}

/* The script's death: he swims, then he falls, sinks and is a charred
 * corpse. No state comes after. */
static void test_death(void)
{
    /* The swim. The water burns him, and the game ends the sound's loop by
     * the handle. */
    setup();
    object.modelList = modelList;
    level.waterZLevel = -900;
    boss.position.z = -1800;    /* the water is 900 over his feet */
    mv.damageType = 0x10;
    mv.mvFlags = 0x10;
    boss.xVel = boss.yVel = boss.zVel = 5;
    boss.xAccl = boss.yAccl = boss.zAccl = 6;
    boss.checkMask = 0x21;      /* 0x20: a throw's, which the death ends */
    enter(MONSTER_STATE_GENERALDEATH);
    expect("spheres off;" DEATH_CLIP(105, 3, 4096) "burn 10 0;voice 198;sound 35 600 80 10000;");
    assert((mv.mvFlags == 0x4202000) && (boss.flags2 == 0x80) && (mv.causeOfDeath == MONSTER_CAUSEOFDEATH_WATER) && (mv.anim == NULL));
    assert((mv.effect == (void *)9035) && (mv.effectTimer == now + 12000) && (boss.checkMask == 0x1));
    assert((boss.xVel == 0) && (boss.yVel == 0) && (boss.zVel == 0) && (boss.xAccl == 0) && (boss.yAccl == 0) && (boss.zAccl == 0));

    /* the water lifts him from 1000 over his feet, and never puts him down */
    clip = 12;
    key = 137;
    run(MONSTER_STATE_GENERALDEATH);
    assert(boss.position.z == -1800);
    level.waterZLevel = -600;
    run(MONSTER_STATE_GENERALDEATH);
    assert(boss.position.z == -1600);
    level.waterZLevel = -700;
    run(MONSTER_STATE_GENERALDEATH);
    assert(boss.position.z == -1600);
    expect("");

    /* The keys 115 to 138 repeat. He is silent, and no message gets an answer. */
    key = 138;
    EnMessageQueueData(&mv.messageQueue, 0x100000B, 0);
    run(MONSTER_STATE_GENERALDEATH);
    expect(DEATH_CLIP(115, 3, 4096));
    assert(mv.messageQueue.Head == mv.messageQueue.Tail);

    /* His death: he falls at half speed. The entry does not end the sound or
     * start the burn again. */
    mv.auxFlags = 0x10;
    now = 5000;
    level.waterZLevel = 9000;
    enter(MONSTER_STATE_GENERALDEATH);
    expect(DEATH_CLIP(75, 8, 2048));
    assert((mv.effect == (void *)9035) && (mv.effectTimer == 13000));

    /* his origin stays in the clip's blend, then goes up 650 in 600 ms */
    key = 75;
    talking = 1;
    now = 5529;
    run(MONSTER_STATE_GENERALDEATH);
    assert(boss.position.z == -1600);
    now = 5830;
    run(MONSTER_STATE_GENERALDEATH);
    assert(boss.position.z == -1600 + 325);
    expect("");

    /* the cry comes after a line that still plays, and one time */
    talking = 0;
    key = 90;
    now = 6130;
    EnMessageQueueData(&mv.messageQueue, 0x100000B, 0);
    EnMessageQueueData(&mv.messageQueue, 0x1000000, 0);
    run(MONSTER_STATE_GENERALDEATH);
    expect("voice 212;");
    assert((boss.position.z == -1600 + 650) && (mv.auxFlags == 0x30) && (mv.messageQueue.Head == mv.messageQueue.Tail));

    /* He stays flat, sinks 425 units in a second, and burns to the end */
    boss.perVertexColor = colours;
    memset(colours, 0x77, sizeof(colours));
    key = 91;
    now = 7941;
    run(MONSTER_STATE_GENERALDEATH);
    expect(DEATH_HOLDS);
    assert((boss.position.z == -1719) && (mv.effectTimer == 13000) && (colours[0].r == 0x77));

    /* He stops 80 over his place on the floor. The smoke and the sound end one time, and each
     * vertex is black. */
    for (now = 7942; now <= 8942; now += 1000)
    {
        run(MONSTER_STATE_GENERALDEATH);
        expect((now == 7942) ? DEATH_HOLDS "end loop 9035;" : DEATH_HOLDS);
        assert((boss.position.z == -1720) && (mv.effectTimer == 0) && (mv.effect == NULL));
        for (int i = 0; i < 4; i++)
        {
            assert(*(int *)&colours[i] == ((i < 3) ? 0x101010 : 0x77777777));
        }
    }

    /* with no memory for the colours he keeps his skin */
    boss.perVertexColor = NULL;
    run(MONSTER_STATE_GENERALDEATH);
    expect(DEATH_HOLDS);

    /* The kill can come while he is flat, in the get-up or in the roar. From
     * each, the death takes his throw's flags, and the end of a clip starts
     * no get-up, no roar and no other state. */
    {
        static const struct { int state, clip, flags; } from[] =
        {
            {MONSTER_STATE_THROWN, 10, 0xA}, {MONSTER_STATE_LANDONFEET, 10, 0x8}, {MONSTER_STATE_LANDONFEET, 11, 0x8},
            {MONSTER_STATE_PROJECTILE, 0, 0x9}
        };

        for (int i = 0; i < COUNT(from); i++)
        {
            setup();
            level.waterZLevel = -5000;
            boss.currentMainState = from[i].state;
            clip = from[i].clip;
            mv.auxFlags = from[i].flags;
            boss.checkMask = 0x20;
            boss.messageFunc(&boss, 0x1000017, 2);
            expect("enter %d;forward 1000017 2;", MONSTER_STATE_GENERALDEATH);
            boss.currentMainState = MONSTER_STATE_GENERALDEATH;
            enter(MONSTER_STATE_GENERALDEATH);
            expect("spheres off;" DEATH_CLIP(105, 3, 4096) "burn 10 0;voice 198;sound 35 600 80 10000;");
            assert((mv.auxFlags == 0) && (boss.checkMask == 0) && (boss.zVel == 0));

            /* the clip that played ends */
            boss.flags2 |= 0x10;
            run(MONSTER_STATE_GENERALDEATH);
            expect("");

            /* in his death the floor's answer is the game's again */
            hit.type1 = 3;
            boss.collideFunc(&boss, &gameTrackerX);
            expect("collide;");
        }
    }

    /* each other death is the game's, to its end */
    setup();
    mv.damageType = 0x20;
    enter(MONSTER_STATE_GENERALDEATH);
    key = 91;
    run(MONSTER_STATE_GENERALDEATH);
    expect("MON_GeneralDeathEntry;MON_GeneralDeath;");
    assert(mv.auxFlags == 0);
}

/* The turn, in the state that the script holds him in: the keys 40 to 65
 * repeat. Another clip and the swim have their own ends. */
static void test_turn(void)
{
    setup();
    clip = 12;
    key = 64;
    boss.processFunc(&boss, &gameTrackerX);
    expect("monster;");
    key = 65;
    boss.processFunc(&boss, &gameTrackerX);
    expect("monster;" DEATH_CLIP(40, 3, 4096));
    clip = 11;
    boss.processFunc(&boss, &gameTrackerX);
    expect("monster;");
    clip = 12;
    mv.mvFlags = 0x200000;
    boss.processFunc(&boss, &gameTrackerX);
    expect("monster;");
}

static void test_thrown(void)
{
    /* in the air he holds the first key of the clip that falls flat */
    setup();
    enter(MONSTER_STATE_THROWN);
    expect("MON_ThrownEntry;%s", clip_log(10, 0, 0));
    /* the floor under his flight does not catch him */
    assert(clip_started() && (sub.downOnGroundOffset == 0));

    /* on his way up he is not on the ground */
    mv.mvFlags = 0x3;
    boss.zVel = 1;
    run(MONSTER_STATE_THROWN);
    expect("MON_Thrown;");
    assert(mv.mvFlags == 0x1);

    mv.mvFlags = 0x3;
    boss.zVel = 0;
    run(MONSTER_STATE_THROWN);
    expect("MON_Thrown;");
    assert(mv.mvFlags == 0x3);

    /* the impact stops him and does not hurt him */
    boss.xVel = 1;
    boss.yVel = 2;
    boss.zVel = 3;
    boss.checkMask = 0x21;
    enter(MONSTER_STATE_IMPACT);
    expect("anim %d 1;voice 131;", MONSTER_ANIM_IMPACT);
    assert((boss.xVel == 0) && (boss.yVel == 0) && (boss.zVel == 0) && (mv.mode == 0x8000) && (boss.checkMask == 0x1));
    run(MONSTER_STATE_IMPACT);
    expect("MON_Impact;");

    enter(MONSTER_STATE_FALL);
    expect("MON_FallEntry;%s", clip_log(10, 0, 0));
    assert(clip_started());
    run(MONSTER_STATE_FALL);
    expect("MON_Fall;");

    /* the landing stops him and does not hurt him: he falls flat */
    mv.auxFlags = 0x7;
    boss.xVel = 1;
    boss.yVel = 2;
    boss.zVel = 3;
    boss.xAccl = 4;
    boss.yAccl = 5;
    boss.zAccl = 6;
    boss.checkMask = 0x21;
    enter(MONSTER_STATE_LANDONFEET);
    expect("%s", clip_log(10, 3, 4096));
    assert(clip_started() && (mv.auxFlags == 0x5) && (boss.checkMask == 0x1) && (sub.downOnGroundOffset == 150));
    assert((boss.xVel == 0) && (boss.yVel == 0) && (boss.zVel == 0));
    assert((boss.xAccl == 0) && (boss.yAccl == 0) && (boss.zAccl == 0));

    clip = 10;
    run(MONSTER_STATE_LANDONFEET);
    expect("MON_DefaultQueueHandler;");

    /* then the get-up, then the roar */
    boss.flags2 = 0x10;
    run(MONSTER_STATE_LANDONFEET);
    expect("%sMON_DefaultQueueHandler;", clip_log(11, 3, 4096));
    assert(clip_started() && (mv.auxFlags == 0x5));

    mv.auxFlags = 0x8;
    clip = 11;
    run(MONSTER_STATE_LANDONFEET);
    expect("switch %d;MON_DefaultQueueHandler;", MONSTER_STATE_PROJECTILE);
    assert(mv.auxFlags == 0x9);
}

static uintptr_t raziel_query(Instance *instance, unsigned long query)
{
    assert((instance == &raziel) && (query == queryInvincible));
    return answer;
}

/* his claw is on Raziel, who is at (-300, -400) from him */
static void claw(void)
{
    setup();
    raziel.queryFunc = raziel_query;
    raziel.currentStreamUnitID = UNIT;
    raziel.position = (Position){-300, -400, 7};
    hit.type1 = 1;
    hit.inst1 = &raziel;
}

static void push_frame(int time, int x, int y)
{
    now = 1000 + time;
    boss.processFunc(&boss, &gameTrackerX);
    assert((raziel.position.x == x) && (raziel.position.y == y) && (raziel.position.z == 7));
}

static void test_push(void)
{
    /* The game gives the hit. He pushes Raziel 260 units away in 300 ms, most
     * of them at the start. */
    claw();
    boss.collideFunc(&boss, &gameTrackerX);
    expect("collide;");
    pushRooms = 0;
    push_frame(0, -300, -400);
    push_frame(100, -389, -518);
    push_frame(200, -442, -589);
    push_frame(350, -459, -611);
    assert(pushRooms == 4);
    push_frame(400, -459, -611);
    assert(pushRooms == 4);

    /* a wall ends it */
    claw();
    boss.collideFunc(&boss, &gameTrackerX);
    push_frame(100, -389, -518);
    blocked = 1;
    push_frame(200, -389, -518);
    blocked = 0;
    push_frame(250, -389, -518);

    /* no push: he was just hit, another sphere of the two, another instance,
     * terrain */
    for (int i = 0; i < 5; i++)
    {
        claw();
        answer = (i == 0);
        sphere0.id = (i == 1) ? 8 : 9;
        sphere1.id = (i == 2) ? 9 : 8;
        hit.inst1 = (i == 3) ? &target : &raziel;
        hit.type1 = (i == 4) ? 3 : 1;
        boss.collideFunc(&boss, &gameTrackerX);
        push_frame(100, -300, -400);
    }

    /* His projectile has its own damage while it hits, and pushes too. The
     * push needs him: still there, and not another instance in his place. */
    for (int i = 0; i < 4; i++)
    {
        claw();
        passedFrame = MISSILE_FRAME;
        run(MONSTER_STATE_PROJECTILE);
        seen[0] = 0;
        boss.instanceID = (i != 1);
        missile.parent = (i == 2) ? NULL : (i == 3) ? &target : &boss;
        target.instanceID = 1;
        target.extraData = &mv;
        weapon.Damage = 4096;
        missile.collideFunc(&missile, &gameTrackerX);
        expect("hits with %d;", 30 * 256);
        assert(weapon.Damage == 4096);
        push_frame(100, (i == 0) ? -389 : -300, (i == 0) ? -518 : -400);
    }
}

static void test_collide(void)
{
    /* a thrown Turel breaks the pillar that has the record's ID */
    setup();
    mv.auxFlags = 0x3;
    terrain.UnitChangeFlags = 0x4;
    boss.collideFunc(&boss, &gameTrackerX);
    expect("%scollide;", burst_log(4, 5));
    assert(tree_flags(0x200, 0x203, 0x200) && (mv.auxFlags == 0x1));
    /* a save keeps the groups of a unit that has this flag */
    assert((terrain.UnitChangeFlags == 0x6) && groups_set(4));

    /* a broken pillar does not use the throw up */
    mv.auxFlags = 0x2;
    terrain.UnitChangeFlags = 0;
    boss.collideFunc(&boss, &gameTrackerX);
    expect("collide;");
    assert(tree_flags(0x200, 0x203, 0x200) && (mv.auxFlags == 0x2) && (terrain.UnitChangeFlags == 0));

    /* a pillar that is only hidden breaks */
    trees[1].flags = 0x201;
    boss.collideFunc(&boss, &gameTrackerX);
    assert(tree_flags(0x200, 0x203, 0x200) && (mv.auxFlags == 0));

    /* not a pillar */
    setup();
    mv.auxFlags = 0x2;
    trees[1].flags = 0x40;
    boss.collideFunc(&boss, &gameTrackerX);
    expect("collide;");
    assert(tree_flags(0x200, 0x40, 0x200) && (mv.auxFlags == 0x2) && (terrain.UnitChangeFlags == 0));

    /* no group has the ID */
    setup();
    mv.auxFlags = 0x2;
    hit.bspID = 1;
    boss.collideFunc(&boss, &gameTrackerX);
    assert(tree_flags(0x200, 0x200, 0x200) && (mv.auxFlags == 0x2));

    /* not thrown */
    setup();
    mv.auxFlags = 0x5;
    boss.collideFunc(&boss, &gameTrackerX);
    expect("collide;");
    assert(tree_flags(0x200, 0x200, 0x200));

    /* not terrain */
    setup();
    mv.auxFlags = 0x2;
    hit.type1 = 1;
    boss.collideFunc(&boss, &gameTrackerX);
    expect("collide;");
    assert(tree_flags(0x200, 0x200, 0x200) && (mv.auxFlags == 0x2));

    /* flat or in his get-up, the floor does not push him */
    setup();
    boss.currentMainState = MONSTER_STATE_LANDONFEET;
    boss.collideFunc(&boss, &gameTrackerX);
    expect("");

    /* but another instance does */
    hit.type1 = 1;
    boss.collideFunc(&boss, &gameTrackerX);
    expect("collide;");

    /* and the floor does in his other states */
    setup();
    boss.currentMainState = MONSTER_STATE_FALL;
    boss.collideFunc(&boss, &gameTrackerX);
    expect("collide;");
}

/* the shards of a pillar when the game has no more of them to give */
static void test_shards(void)
{
    /* no matrix: the pillar breaks with no shard */
    setup();
    mv.auxFlags = 0x2;
    matrixLimit = 0;
    boss.collideFunc(&boss, &gameTrackerX);
    expect("%scollide;", burst_log(0, 0));
    assert(tree_flags(0x200, 0x203, 0x200) && (mv.auxFlags == 0) && (primCount == 0));

    /* one matrix turns all the shards */
    setup();
    mv.auxFlags = 0x2;
    matrixLimit = 1;
    boss.collideFunc(&boss, &gameTrackerX);
    expect("%scollide;", burst_log(1, 5));
    assert(groups_set(1));

    /* two shards only */
    setup();
    mv.auxFlags = 0x2;
    primLimit = 2;
    boss.collideFunc(&boss, &gameTrackerX);
    expect("%scollide;", burst_log(4, 2));
}

/* his projectile touches Raziel's body, and the Reaver charges */
static void contact(void)
{
    claw();
    passedFrame = MISSILE_FRAME;
    run(MONSTER_STATE_PROJECTILE);
    seen[0] = 0;
    boss.instanceID = 1;
    held = &blade;
    reaverData.ReaverChargeTime = 1;
    missileData = (PhysObData){.Mode = 0x1010, .LinkNode = 7, .Step = 7};
    missile.xVel = missile.yVel = missile.zVel = 100;
}

/* The Reaver takes the projectile only on Raziel's body and only when it
 * charges in his hand. turel_bolt.c has the length of the pull, the hit and
 * the burst. */
static void test_missile(void)
{
    contact();
    missile.collideFunc(&missile, &gameTrackerX);
    expect("missile off 1;missile off 2;missile off 3;");
    assert((missileData.Force == &blade) && (missileData.LinkNode == 0) && (missileData.Step == 0));
    assert((missile.xVel == 0) && (missile.yVel == 0) && (missile.zVel == 0));

    /* the other sphere of his body, in the same frame */
    missileData.Step = 3;
    missile.collideFunc(&missile, &gameTrackerX);
    expect("");
    assert(missileData.Step == 3);

    /* A hit: an empty hand, another weapon, another sphere of the two, another
     * instance and terrain. The first two are on his body, so they push him too. */
    for (int i = 0; i < 6; i++)
    {
        contact();
        held = (i == 0) ? NULL : &blade;
        blade.queryFunc = (i == 1) ? NULL : SoulReaverQuery;
        sphere0.id = (i == 2) ? 8 : 9;
        sphere1.id = (i == 3) ? 9 : 8;
        hit.inst1 = (i == 4) ? &target : &raziel;
        hit.type1 = (i == 5) ? 3 : 1;
        missile.collideFunc(&missile, &gameTrackerX);
        expect("hits with %d;", 30 * 256);
        assert(missileData.Mode == 0x1010);
        push_frame(100, (i < 2) ? -389 : -300, (i < 2) ? -518 : -400);
    }

    /* its last step makes the Reaver type 9 */
    contact();
    missileData = (PhysObData){.Force = &blade, .Steps = 10, .Step = 8};
    missile.processFunc(&missile, &gameTrackerX);
    expect("process;");

    missileData = (PhysObData){.Force = &blade, .Steps = 10, .Step = 9};
    missile.processFunc(&missile, &gameTrackerX);
    expect("process;post blade 800103 9;");

    /* only a Reaver */
    missileData = (PhysObData){.Force = &raziel, .Steps = 10, .Step = 9};
    raziel.queryFunc = NULL;
    missile.processFunc(&missile, &gameTrackerX);
    expect("process;");
}

static int has(const char *text)
{
    int found = strstr(seen, text) != NULL;

    seen[0] = 0;
    return found;
}

static void test_reaver_blade(void)
{
    /* the charged blade on Turel: the throw, which uses the charge up */
    setup();
    hit.type1 = 1;
    assert(port_uncut_turel_reaver(&blade) == 1);
    expect("blade off 0;post turel 100001d blade;enter %d;", MONSTER_STATE_THROWN);
    assert((reaverData.CurrentReaver == 2) && (boss.xVel == THROW_AXIS) && (mv.auxFlags == 0xA));

    /* SoulReaverCollide then does not do the game's hit */
    setup();
    hit.type1 = 1;
    SoulReaverCollide(&blade, &gameTrackerX);
    expect("blade off 0;post turel 100001d blade;enter %d;", MONSTER_STATE_THROWN);
    assert((boss.flags & 0x4));

    /* other spheres: no throw and no hit of the game, and the charge stays */
    setup();
    hit.type1 = 1;
    sphere0.id = 8;
    assert(port_uncut_turel_reaver(&blade) == 1);
    sphere0.id = 9;
    sphere1.id = 9;
    SoulReaverCollide(&blade, &gameTrackerX);
    expect("");
    assert(reaverData.CurrentReaver == 9);

    /* a blade with no charge is the game's */
    setup();
    hit.type1 = 1;
    reaverData.CurrentReaver = 2;
    assert(port_uncut_turel_reaver(&blade) == 0);
    expect("");
    SoulReaverCollide(&blade, &gameTrackerX);
    assert(has("post raziel 100001f data;") && (reaverData.CurrentReaver == 2) && (mv.auxFlags == 0));

    /* the charged blade on a pillar */
    setup();
    assert(port_uncut_turel_reaver(&blade) == 0);
    expect("%sblade off 0;", burst_log(4, 5));
    assert(tree_flags(0x200, 0x203, 0x200) && (reaverData.CurrentReaver == 2));

    /* on other terrain the charge stays */
    setup();
    trees[1].flags = 0;
    SoulReaverCollide(&blade, &gameTrackerX);
    expect("");
    assert(tree_flags(0x200, 0, 0x200) && (reaverData.CurrentReaver == 9));

    setup();
    reaverData.CurrentReaver = 8;
    SoulReaverCollide(&blade, &gameTrackerX);
    assert(tree_flags(0x200, 0x200, 0x200) && (reaverData.CurrentReaver == 8));

    /* the record is not the Reaver's sphere */
    setup();
    hit.type0 = 2;
    assert(port_uncut_turel_reaver(&blade) == 0);
    expect("");
    assert(tree_flags(0x200, 0x200, 0x200) && (reaverData.CurrentReaver == 9));
}

static void test_reaver_bolt(void)
{
    /* the charged Reaver's bolt on Turel */
    setup();
    hit.type1 = 1;
    assert(port_uncut_turel_reaver(&bolt) == 1);
    expect("post turel 100001e bolt;enter %d;", MONSTER_STATE_THROWN);
    assert((boss.yVel == THROW_AXIS) && (mv.auxFlags == 0xA));

    setup();
    hit.type1 = 1;
    CollideReaverProjectile(&bolt, &gameTrackerX);
    expect("post turel 100001e bolt;enter %d;", MONSTER_STATE_THROWN);
    assert((boss.flags & 0x4));

    /* a bolt of the Material Reaver is the game's */
    setup();
    hit.type1 = 1;
    ((int *)&boltData)[1] = 4;
    assert(port_uncut_turel_reaver(&bolt) == 0);
    expect("");
    CollideReaverProjectile(&bolt, &gameTrackerX);
    assert(has("post turel 1000021 data;") && (mv.auxFlags == 0));

    /* on a pillar */
    setup();
    assert(port_uncut_turel_reaver(&bolt) == 0);
    expect("%s", burst_log(4, 5));
    assert(tree_flags(0x200, 0x203, 0x200));

    setup();
    ((int *)&boltData)[1] = 4;
    CollideReaverProjectile(&bolt, &gameTrackerX);
    assert(tree_flags(0x200, 0x200, 0x200));

    setup();
    hit.type0 = 2;
    assert(port_uncut_turel_reaver(&bolt) == 0);
    assert(tree_flags(0x200, 0x200, 0x200));
}

int main(void)
{
    test_bind();
    test_table();
    test_init();
    test_water();
    test_pursue();
    test_chase();
    test_idle();
    test_projectile();
    test_stunned();
    test_hit();
    test_combat();
    test_flinch();
    test_messages();
    test_death();
    test_turn();
    test_thrown();
    test_push();
    test_collide();
    test_shards();
    test_missile();
    test_reaver_blade();
    test_reaver_bolt();
    return 0;
}
