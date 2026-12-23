#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Game/COLLIDE.h"
#include "Game/FX.h"
#include "Game/GAMELOOP.h"
#include "Game/MATH3D.h"
#include "Game/MONSTER/MONAPI.h"
#include "Game/MONSTER/MONLIB.h"
#include "Game/MONSTER/MONMSG.h"
#include "Game/MONSTER/MONSENSE.h"
#include "Game/MONSTER/MONSTER.h"
#include "Game/PLAN/ENMYPLAN.h"
#include "Game/PLAN/PLANAPI.h"
#include "Game/SOUND.h"
#include "Game/STATE.h"
#include "Game/STREAM.h"
#include "Overlays/skinbos/skinbos.h"

void SKINBOS_Collide(Instance *instance, GameTracker *gameTracker);

enum
{
    GateZeroCenter = 1,
    GateZeroForward,
    GateOneCenter,
    GateOneForward,
    MasherCenter,
    MasherInner,
    MasherOuter
};

static const Position markers[] = {
    [GateZeroCenter] = {100, 10, 25},
    [GateZeroForward] = {200, 10, 25},
    [GateOneCenter] = {2000, 30, 50},
    [GateOneForward] = {1900, 30, 50},
    [MasherCenter] = {4000, 0, 0},
    [MasherInner] = {4100, 0, 0},
    [MasherOuter] = {4200, 0, 0},
};

static SkinbosAttributes tune = {.max_allowed_damage = 2,
                                 .max_fadeout = 3072,
                                 .min_phase_time = 60,
                                 .low_backstep = 6,
                                 .mid_backstep = 12,
                                 .high_backstep = 18,
                                 .gate_zero_center_marker = GateZeroCenter,
                                 .gate_zero_forward_marker = GateZeroForward,
                                 .gate_one_center_marker = GateOneCenter,
                                 .gate_one_forward_marker = GateOneForward,
                                 .masher_center_marker = MasherCenter,
                                 .masher_radius_marker_inner = MasherInner,
                                 .masher_radius_marker_outer = MasherOuter};

static char auxAnims[16];
static char anims[16];
static MonsterAttributes attributes = {.tunData = &tune, .auxAnimList = auxAnims};
static MonsterCombatAttributes combat = {.combatRange = 200};
static MonsterSubAttributes sub = {.combatAttributes = &combat, .animList = anims};
static MonsterAnim walk = {.distance = 80};
static Object gateObject = {.name = "SkGaTe__"};
static Object otherObject = {.name = "stone___"};
static Instance gate = {.object = &gateObject};
static Instance stone = {.object = &otherObject};
static Instance target = {.position = {10000, 0, 0}};
static MonsterIR enemy = {.instance = &target, .distance = 10000};
typedef struct PhaseObservations
{
    unsigned long time;
    unsigned int transitionsOut;
    unsigned int transitionsIn;
    unsigned int fxStarted;
    unsigned int fxEnded;
    unsigned int moved;
    unsigned int transformed;
    unsigned int hitMessage;
    int marker;
} PhaseObservations;

static PhaseObservations observed;
static Instance boss;
static MonsterVars vars;
static SkinbosVars phase;
static HSphere sphere = {.id = 8};
static CollideInfo collision;
static BSPTree tree = {.globalOffset = {100, 200, 300}};
static TVertex vertex = {.vertex = {11, 22, 33}};
static TextureFT3 texture;
static TFace face = {.textoff = 0};
static Terrain terrain = {.vertexList = &vertex, .BSPTreeArray = &tree, .StartTextureList = &texture};
static Level level = {.terrain = &terrain};
static StreamUnit unit;

static void reset(int hits)
{
    observed = (PhaseObservations){.time = 1000};
    phase = (SkinbosVars){.num_hits = hits};
    vars = (MonsterVars){.extraVars = &phase, .subAttr = &sub, .enemy = &enemy, .mvFlags = 0x20000};
    collision = (CollideInfo){.type0 = 1, .type1 = 5, .prim0 = &sphere, .inst1 = &gate, .offset = {3, 4, 0}};
    boss = (Instance){.data = &attributes, .extraData = &vars, .collideInfo = &collision, .currentStreamUnitID = 12};
    gameTrackerX.playerInstance = &target;
    gameTrackerX.gameData.asmData.MorphType = 0;
    gameTrackerX.gameData.asmData.MorphTime = 1000;
}

unsigned long MON_GetTime(Instance *instance)
{
    assert(instance == &boss);
    return observed.time;
}

void MON_PlayAnimFromList(Instance *instance, char *list, int index, int mode)
{
    assert(instance == &boss && list == auxAnims && index == 9 && mode == 1);
    observed.transitionsOut++;
}

void MON_PlayCombatIdle(Instance *instance, int mode)
{
    assert(instance == &boss && mode == 2);
    observed.transitionsIn++;
}

void FX_StartPassthruFX(Instance *instance, SVector *normal, SVector *point)
{
    assert(instance == &boss && normal == &phase.normal && point == &phase.point);
    assert(phase.phase_level == 7 && phase.anim_state == 0);
    observed.fxStarted++;
}

void FX_EndPassthruFX(Instance *instance)
{
    assert(instance == &boss && phase.phase_level == 0 && phase.anim_state == 0);
    observed.fxEnded++;
}

StreamUnit *STREAM_GetStreamUnitWithID(long id)
{
    assert(id == 12);
    return &unit;
}

Level *STREAM_GetLevelWithID(long id)
{
    assert(id == 12);
    return &level;
}

int PLANAPI_FindNodePositionInUnit(StreamUnit *stream, Position *out, int id, int type)
{
    assert(stream == &unit && type == 5 && id >= GateZeroCenter && id <= MasherOuter);
    if (id == GateZeroForward || id == GateOneForward)
    {
        observed.marker = id;
    }
    *out = markers[id];
    return 1;
}

void INSTANCE_Post(Instance *instance, int message, intptr_t data)
{
    assert(instance == &boss);
    assert(message == 0x1000008 || message == 0x1000007);
    observed.hitMessage++;
    SKINBOS_Message(instance, message, data);
}

uintptr_t INSTANCE_Query(Instance *instance, unsigned long query)
{
    assert(instance == &boss && query == queryWhatAmI);
    return 0;
}

long COLLIDE_FindCollisionFaceNormal(CollideInfo *info, Normal *out)
{
    assert(info == &collision);
    *out = (Normal){.x = 4096};
    return 1;
}

void COLLIDE_UpdateAllTransforms(Instance *instance, SVECTOR *offset)
{
    assert(instance == &boss && offset == (SVECTOR *)&collision.offset);
    observed.transformed++;
}

// Minimal world response for the terrain contact branch.
Intro *MON_TestForTerrainImpale(Instance *instance, Terrain *hitTerrain)
{
    assert(instance == &boss && hitTerrain == &terrain);
    return NULL;
}

MonsterAnim *MON_GetAnim(Instance *instance, char *list, int anim)
{
    assert(instance == &boss && list == anims && anim == MONSTER_ANIM_WALK);
    return &walk;
}

int ENMYPLAN_MoveToTargetFinal(Instance *instance, Position *out, int slot, Position *destination, int nodeTypes)
{
    assert(instance == &boss && slot == 0 && nodeTypes == 0x1F);
    assert(destination->x == target.position.x && destination->y == target.position.y &&
           destination->z == target.position.z);
    *out = *destination;
    return MOVE_TO_TARGET;
}

int MON_TurnToPosition(Instance *instance, Position *position, short turnSpeed)
{
    assert(instance == &boss && turnSpeed == 0);
    instance->rotation.z = MATH3D_AngleFromPosToPos(&instance->position, position);
    return 0;
}

void MON_PlayAnimIfNotPlaying(Instance *instance, enum MonsterAnim animation, int mode)
{
    assert(instance == &boss && animation == MONSTER_ANIM_RUN && mode == 2);
    observed.moved++;
}

void MON_DefaultQueueHandler(Instance *instance)
{
    assert(instance == &boss);
}

// Dependencies of game branches outside the fixture's inputs.
void MON_GetSaveInfo(Instance *instance, MonsterSaveInfo *save)
{
    (void)instance;
    (void)save;
    assert(0);
}
void SndEndLoop(unsigned long handle)
{
    (void)handle;
    assert(0);
}
void MONSENSE_StartMonsterIRList(Instance *instance)
{
    (void)instance;
    assert(0);
}
void MONSENSE_SenseInstance(Instance *instance, evCollideInstanceStatsData *data)
{
    (void)instance;
    (void)data;
    assert(0);
}
void MON_RelocateCoords(Instance *instance, SVector *offset)
{
    (void)offset;
    (void)instance;
    assert(0);
}
void STREAM_SetInstancePosition(Instance *instance, evPositionData *data)
{
    (void)instance;
    (void)data;
    assert(0);
}
void MON_PlayAnim(Instance *instance, enum MonsterAnim animation, int mode)
{
    (void)mode;
    (void)instance;
    (void)animation;
    assert(0);
}
void MON_SwitchState(Instance *instance, enum MonsterState state)
{
    (void)instance;
    (void)state;
    assert(0);
}
void MON_SwitchStateDoEntry(Instance *instance, enum MonsterState state)
{
    (void)state;
    (void)instance;
    assert(0);
}
void MON_GetPlanSlot(MonsterVars *monster)
{
    (void)monster;
    assert(0);
}
void MON_Pursue(Instance *instance)
{
    (void)instance;
    assert(0);
}
void MON_PlayAnimFromListIfNotPlaying(Instance *instance, char *list, int anim, int mode)
{
    (void)mode;
    (void)instance;
    (void)anim;
    (void)list;
    assert(0);
}
void MONSTER_InitVertexColors(Instance *instance, Model *model)
{
    (void)model;
    (void)instance;
    assert(0);
}
void MONSTER_ProcessClosestVerts(Instance *instance, SVector *location, void (*callback)(), void *data)
{
    (void)callback;
    (void)location;
    (void)instance;
    (void)data;
    assert(0);
}
void MON_TurnOffWeaponSpheres(Instance *instance)
{
    (void)instance;
    assert(0);
}
void MON_CheckTerrainAndRespond(Instance *instance, BSPTree *bsp, TFace *tface)
{
    (void)tface;
    (void)bsp;
    (void)instance;
    assert(0);
}

// PsyCross GTE links these host callbacks. None are on the fixture path.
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

static int follow_trace(const char *steps, const char *direction)
{
    size_t first = 0;
    int firstActual = 0;
    char actual[80] = {0};
    assert(strlen(steps) < sizeof(actual));

    for (size_t i = 0; steps[i]; ++i)
    {
        SKINBOS_Pursue(&boss);
        int expected = steps[i] - '0';
        int actualPhase = phase.phase_level;
        assert(actualPhase >= 0 && actualPhase <= 7);
        actual[i] = '0' + actualPhase;
        if (!first && actualPhase != expected)
        {
            first = i + 1;
            firstActual = actualPhase;
        }
        assert(vars.targetFade == (tune.max_fadeout * actualPhase) / 7);
        assert(((boss.flags & 0x1000) != 0) == (actualPhase != 0));
    }
    if (first)
    {
        fprintf(stderr,
                "hits=%d %s frame=%zu expected=%c got=%d expected-trace=%s actual-trace=%s state=%d fx-starts=%u "
                "fx-ends=%u\n",
                phase.num_hits, direction, first, steps[first - 1], firstActual, steps, actual, phase.anim_state,
                observed.fxStarted, observed.fxEnded);
        return 1;
    }
    return 0;
}

static int cross_gate(int gateIndex, const char *outward, const char *inward)
{
    int center = gateIndex == 0 ? GateZeroCenter : GateOneCenter;
    int forward = gateIndex == 0 ? GateZeroForward : GateOneForward;
    unsigned int starts = observed.fxStarted;
    unsigned int ends = observed.fxEnded;
    unsigned int hits = observed.hitMessage;
    unsigned int outAnims = observed.transitionsOut;
    unsigned int moves = observed.moved;

    boss.position = markers[center];
    boss.rotation.z = MATH3D_AngleFromPosToPos(&boss.position, &target.position);
    collision.inst1 = &gate;

    SKINBOS_Collide(&boss, &gameTrackerX);
    assert(observed.hitMessage == hits + 1);
    assert(phase.anim_state == 10 && phase.phase_level == 0 && !(vars.mvFlags & 0x20000));
    assert(observed.transitionsOut == outAnims + 1 && observed.marker == forward);
    assert(phase.point.x == markers[center].x && phase.point.y == markers[center].y &&
           phase.point.z == markers[center].z);
    assert(phase.normal.x == (gateIndex == 0 ? 4369 : -4369) && phase.normal.y == 0 && phase.normal.z == 0);
    if (follow_trace(outward, "out"))
    {
        return 1;
    }
    assert(phase.phase_level == 7 && phase.anim_state == 0 && observed.fxStarted == starts + 1);
    assert((unsigned long)phase.phase_hit_timer == observed.time + tune.min_phase_time * 33);

    // While phased, gate contact latches overlap without moving the boss.
    Position atGate = boss.position;
    unsigned int transforms = observed.transformed;
    SKINBOS_Collide(&boss, &gameTrackerX);
    assert(vars.auxFlags & 4);
    assert(boss.position.x == atGate.x && boss.position.y == atGate.y && boss.position.z == atGate.z);
    assert(observed.transformed == transforms && observed.hitMessage == hits + 1);
    SKINBOS_Pursue(&boss);
    assert(!(vars.auxFlags & 4) && phase.anim_state == 0);
    assert(observed.moved == moves + 1 && (vars.mvFlags & 0x20000));

    // One tick before the deadline, clear terrain still cannot trigger phase-in.
    observed.time = phase.phase_hit_timer - 1;
    unsigned int idle = observed.transitionsIn;
    SKINBOS_Pursue(&boss);
    assert(phase.anim_state == 0 && observed.transitionsIn == idle);
    observed.time++;
    SKINBOS_Collide(&boss, &gameTrackerX);
    SKINBOS_Pursue(&boss);
    assert(phase.anim_state == 0 && observed.transitionsIn == idle && !(vars.auxFlags & 4));

    // After clearance, pursuit enters state 11 and phases back on subsequent updates.
    boss.position = markers[forward];
    boss.rotation.z = MATH3D_AngleFromPosToPos(&boss.position, &target.position);
    SKINBOS_Pursue(&boss);
    assert(phase.anim_state == 11 && observed.transitionsIn == idle + 1 && !(vars.mvFlags & 0x20000));
    if (follow_trace(inward, "in"))
    {
        return 1;
    }
    assert(phase.phase_level == 0 && phase.anim_state == 0);
    assert(observed.fxStarted == starts + 1 && observed.fxEnded == ends + 1);
    SKINBOS_Pursue(&boss);
    assert(observed.moved == moves + 2 && (vars.mvFlags & 0x20000));
    assert(observed.fxStarted == starts + 1 && observed.fxEnded == ends + 1);
    return 0;
}

static void collision_controls(void)
{
    reset(0);
    collision.inst1 = &stone;
    SKINBOS_Collide(&boss, &gameTrackerX);
    assert(observed.hitMessage == 1 && observed.transformed == 1);
    assert(phase.anim_state == 0 && phase.phase_level == 0 && boss.position.x == 3 && boss.position.y == 4);

    phase.phase_level = 7;
    SKINBOS_Collide(&boss, &gameTrackerX);
    assert(!(vars.auxFlags & 4) && (vars.mvFlags & 8));
    assert(observed.hitMessage == 1 && observed.transformed == 2);
    assert(boss.position.x == 6 && boss.position.y == 8);

    reset(0);
    collision.type1 = 3;
    collision.inst1 = &tree;
    collision.prim1 = &face;
    collision.level = &level;
    texture.attr = 0x1000;
    SKINBOS_Collide(&boss, &gameTrackerX);
    assert(phase.anim_state == 10 && phase.phase_level == 0 && observed.hitMessage == 1);
    assert(phase.point.x == 111 && phase.point.y == 222 && phase.point.z == 333);
    assert(phase.normal.x == 4096 && phase.normal.y == 0 && phase.normal.z == 0);
    phase.phase_level = 7;
    phase.anim_state = 0;
    unsigned int transforms = observed.transformed;
    SKINBOS_Collide(&boss, &gameTrackerX);
    assert((vars.auxFlags & 4) && observed.transformed == transforms);
    vars.auxFlags &= ~4;
    texture.attr = 0;
    SKINBOS_Collide(&boss, &gameTrackerX);
    assert(!(vars.auxFlags & 4) && observed.transformed == transforms + 1);
}

int main(void)
{
    // One character per original-PSX RNG-driven phase update at seed 1.
    // The two zero-hit crossings consume one continuous sequence.
    // Real tune data caps accumulated gate hits at two. The last case injects
    // a higher hit count to exercise the original fallback threshold.
    static const struct
    {
        const char *outward;
        const char *inward;
    } trace[] = {
        {"012223344567", "776543210"},
        {"0122122334567", "7665432121110"},
        {"0122122334556655555545566555554322222232221232222212223343344334455666555567",
         "767766666656666544321110"},
        {"0111011223445544444434444333332100000010000121111101112232233223344555444456667",
         "766666656666544321110"},
    };

    collision_controls();
    int failures = 0;
    for (int hits = 0; hits < 4; ++hits)
    {
        reset(hits);
        srand(1);
        int failed = cross_gate(0, trace[hits].outward, trace[hits].inward);
        if (hits == 0 && !failed)
        {
            failed = cross_gate(1, "112333444444444567", "666555433210");
        }
        failures += failed;
    }
    return failures != 0;
}
