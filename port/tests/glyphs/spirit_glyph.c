#include "uncut_spirit.h"
#include "Game/FX.h"
#include "Game/CAMERA.h"
#include "Game/COLLIDE.h"
#include "Game/DRAW.h"
#include "Game/G2/INSTNCG2.h"
#include "Game/MEMPACK.h"
#include "Game/MONSTER/MONAPI.h"
#include "Game/MONSTER/MONMSG.h"
#include "Game/MONSTER/MONSENSE.h"
#include "Game/PHYSICS.h"
#include "Game/PSX/PSX_G2/QUATVM.h"
#include "Game/PLAN/ENMYPLAN.h"
#include "Game/GAMEPAD.h"
#include "Game/STREAM.h"
#include "Game/G2/ANIMG2.h"
#include "Game/G2/ANMG2ILF.h"
#include "Game/GAMELOOP.h"
#include "Game/HASM.h"
#include "Game/GLYPH.h"
#include "Game/INSTANCE.h"
#include "Game/MONSTER/HUMAN.h"
#include "Game/MONSTER/MONLIB.h"
#include "Game/MONSTER/MONTABLE.h"
#include "Game/MONSTER/MONSTER.h"
#include "Game/MONSTER/SOUL.h"
#include "Game/OBTABLE.h"
#include "Game/PHYSOBS.h"
#include "Game/RAZIEL/RAZIEL.h"
#include "Game/RAZIEL/RAZLIB.h"
#include "Game/RAZIEL/HEALTH.h"
#include "Game/SAVEINFO.h"
#include "Game/SOUND.h"
#include "Game/STATE.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* RAZIEL.c includes this implementation with file-local player state.
 * Give that same production health code a small fixture in each variant. */
static Player Raziel;
static RazielData *PlayerData;
static unsigned long ControlFlag;
static GameTracker *gameTracker;
extern FXBlastringEffect *fx_blastring;
void Glyph_EndFX(void);
#ifdef VERSION_RETAIL
#include "Game/RAZIEL/HEALTH.c"
#else
#include "Game/RAZIEL/HEALTH-JLY14.c"
#endif

_Static_assert(sizeof(void *) == 4, "game instance ABI must be 32-bit");

enum
{
    TARGETS = 7,
    FIRST_BODY = 20,
    FIRST_SOUL = 8192,
    TRIGGER = 3840,
    RING_CLOSE = 5600,
    ARRIVAL = 5800,
    ANIMATION_DONE = 6000,
};

typedef struct
{
    int posts;
    int hit;
    int births;
    int absorbed;
    int mana;
    int energy;
    int arrival;
} Observation;

typedef struct
{
    MonsterAttributes attributes;
    MonsterVars vars;
    Instance body;
    Instance soul;
    MonsterVars soul_vars;
    MATRIX pose[2];
    MATRIX previous[2];
    Observation seen;
} Target;

static Target targets[TARGETS];
static InstanceList list;
static Instance player;
static MATRIX player_pose[16];
static Model player_model = {.numSegments = 16};
static Object glyph_object;
static GlyphTuneData glyph_tune;
static GlyphData glyph_data;
static Instance glyph;
static Object monster_object;
static Object soul_object;
ObjectAccess objectAccess[10];
static int enabled;
static int fail_allocation;
static int reaver_calls;
static int sound_calls;
static int history_calls;
static int trigger_calls;
static int done_calls;
static int ordinary_moves;
static int force_posts;
static int now;
static const char *scenario;
static struct
{
    G2AnimFxHeader header;
    ObjectEffect effect;
    G2AnimFxHeader end;
} effect_key = {{0x20, 1, 32}, {8, {0, 0, 0}}, {0, -1, 0}};
static G2AnimKeylist keylist = {
    .sectionCount = 3, .s0TailTime = 120, .keyCount = 50,
    .timePerKey = 120, .fxList = &effect_key.header,
};

#ifdef VERSION_RETAIL
#define VARIANT "retail"
#else
#define VARIANT "jly14"
#endif
#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s %s, cast %ld, anim t=%d (%d): %s\n", \
                VARIANT, scenario, port_uncut_spirit_cast_id(), now, __LINE__, #expr); \
        abort(); \
    } \
} while (0)

static long animation_effect(G2Anim *anim, int section, G2AnimCallbackMsg msg, long kind, const ObjectEffect *effect, void *data)
{
    CHECK(anim == &player.anim && section == 0 && data == &player);
    if (msg == G2ANIM_MSG_DONE)
    {
        done_calls++;
        return kind;
    }
    CHECK(msg == G2ANIM_MSG_PLAYEFFECT);
    CHECK(kind == 1 && effect->effectNumber == 8 && data == &player);
    trigger_calls++;
    GlyphTrigger();
    return 0;
}

static void reset(const char *name)
{
    port_uncut_spirit_end();
    if (fx_blastring != NULL)
    {
        FXBlastringEffect *previous = fx_blastring;
        Glyph_EndFX();
        FX_ContinueBlastRing(previous, NULL);
    }
    scenario = name;
    now = 0;
    trigger_calls = 0;
    done_calls = 0;
    ordinary_moves = 0;
    force_posts = 0;
    enabled = 1;
    fail_allocation = 0;
    reaver_calls = 0;
    sound_calls = 0;
    history_calls = 0;
    memset(targets, 0, sizeof(targets));
    memset(player_pose, 0, sizeof(player_pose));
    list = (InstanceList){0};
    player = (Instance){.instanceID = 1, .matrix = player_pose};
    player.anim.modelData = &player_model;
    player.anim.section[0] = (G2AnimSection){
        .keylistID = 179, .keylist = &keylist, .speedAdjustment = 4096, .firstSeg = 1,
        .callback = (void *)animation_effect, .callbackData = &player,
    };
    glyph_tune = (GlyphTuneData){0};
    glyph_object.data = &glyph_tune;
    glyph_data = (GlyphData){.selectedGlyph = 8};
    glyph = (Instance){.object = &glyph_object, .extraData = &glyph_data, .parent = &player};
    objectAccess[9].object = &soul_object;
    Raziel = (Player){.CurrentPlane = 1, .HealthScale = 4, .HitPoints = 100000};
    gameTrackerX = (GameTracker){.playerInstance = &player, .instanceList = &list, .debugFlags2 = 0x800, .timeMult = 4096};
    gameTrackerX.gameData.asmData.MorphTime = 1000;
}

static Target *target(int index, int what, int energy, short x, short z)
{
    Target *t = &targets[index];

    t->attributes.whatAmI = what;
    t->vars = (MonsterVars){.soulJuice = energy, .pathSlotID = -1, .chance = 0};
    t->body = (Instance){
        .object = &monster_object, .data = &t->attributes, .extraData = &t->vars,
        .introUniqueID = FIRST_BODY + index, .currentMainState = MONSTER_STATE_IDLE,
        .position = {x, 0, z}, .matrix = t->pose, .oldMatrix = t->previous, .next = list.first,
    };
    t->pose[0].t[0] = t->pose[1].t[0] = x;
    t->pose[0].t[2] = t->pose[1].t[2] = z;
    t->previous[0] = t->pose[0];
    list.first = &t->body;
    return t;
}

static void advance(int clock, int delta)
{
    int index;
    G2AnimSection *section = &player.anim.section[0];

    now = clock;
    gameTrackerX.currentMaterialTime = clock / 3;
    gameTrackerX.timeMult = delta;
    if (clock > section->elapsedTime && delta != 0)
    {
        G2AnimSection_AdvanceOverInterval(section, (short)(clock - section->elapsedTime));
    }

    /* New instances are prepended. Let existing souls and queued monster
     * hits run before the glyph, as they can in the native instance loop. */
    for (index = 0; index < TARGETS; index++)
    {
        Target *t = &targets[index];
        Message *message;

        if (t->soul.currentMainState == MONSTER_STATE_GRABBED && t->soul.extraData != NULL && !(t->soul.flags & 0x20))
        {
            SOUL_SoulSuck(&t->soul);
        }
        while ((message = DeMessageQueue(&t->vars.messageQueue)) != NULL)
        {
            CHECK(message->ID == 0x80008);
            port_uncut_spirit_hit(&t->body, message->Data);
        }
    }

    FXBlastringEffect *next_fx = fx_blastring;
    _GlyphGenericProcess(&glyph, 0, 0);
    if (next_fx != NULL)
    {
        /* Run the real FX callback. Spirit radius is set by the animation
         * clock, including on steps where no fixed FX tick is due. */
        FX_ContinueBlastRing(next_fx, NULL);
    }
    for (index = 0; index < TARGETS; index++)
    {
        targets[index].previous[0] = targets[index].pose[0];
    }
}

/* Fixture world and device boundaries. Engine modules own the ring, linked
 * birth, death entry, soul state, and health calculation. */
int port_has_flag(const char *name)
{
    return strcmp(name, "-uncut") == 0;
}

int port_cut_spirit_on(void)
{
    return enabled;
}

static Target *body_target(const Instance *body)
{
    long index = body->introUniqueID - FIRST_BODY;
    CHECK(index >= 0 && index < TARGETS && body == &targets[index].body);
    return &targets[index];
}

uintptr_t INSTANCE_Query(Instance *instance, int query)
{
    if (instance == &player)
    {
        return query == queryWhatAmI ? 1 : 0;
    }
    if (query == queryWhatAmI && instance->data != NULL)
    {
        return ((const MonsterAttributes *)instance->data)->whatAmI;
    }
    return 0;
}

int INSTANCE_InPlane(Instance *instance, int plane)
{
    return ((instance->flags2 & 0x8000000) != 0) == plane;
}

void INSTANCE_Post(Instance *instance, int message, intptr_t data)
{
    if (instance == &player)
    {
        /* No normal devour animation or energy messages during Spirit. */
        CHECK(message == 0x40008 && data == 0);
        return;
    }

    if (message == 0x80001)
    {
        CHECK(data == 0 && instance == &targets[0].body);
        force_posts++;
        return;
    }

    CHECK(message == 0x80008);
    Target *t = body_target(instance);
    t->seen.posts++;
    EnMessageQueueData(&t->vars.messageQueue, message, data);
}

Instance *INSTANCE_Find(long id)
{
    Instance *instance;
    for (instance = list.first; instance != NULL; instance = instance->next)
    {
        if (instance->introUniqueID == id && !(instance->flags & 0x20))
        {
            return instance;
        }
    }
    return NULL;
}

Instance *INSTANCE_BirthObject(Instance *parent, Object *object, int model)
{
    Target *t = body_target(parent);
    Instance *soul = &t->soul;

    CHECK(object == &soul_object && model == 0);
    if (fail_allocation)
    {
        return NULL;
    }

    t->seen.births++;
    t->soul_vars = (MonsterVars){.pathSlotID = -1, .soulID = parent->introUniqueID};
    *soul = (Instance){
        .object = object, .extraData = &t->soul_vars, .parent = parent,
        .introUniqueID = FIRST_SOUL + (t - targets), .flags2 = 0x20000,
        .position = parent->position, .next = list.first,
    };
    list.first = soul;
    return soul;
}

static void damage(Instance *instance, evFXHitData *data)
{
    CHECK(data != NULL);
    Target *t = body_target(instance);
    t->seen.hit++;
}

void *MONTABLE_GetDamageEffectFunc(Instance *instance)
{
    (void)instance;
    return damage;
}

Instance *PHYSOB_BirthCollectible(Instance *body, int x, int y, int z, int type, int life)
{
    (void)x;
    (void)y;
    (void)z;
    (void)type;
    CHECK(life == 10);
    body_target(body)->seen.mana++;
    return NULL;
}

void SAVE_DeleteInstance(Instance *instance)
{
    (void)instance;
}

void SAVE_MarkDeadDead(Instance *instance)
{
    long index = instance->introUniqueID - FIRST_SOUL;
    CHECK(index >= 0 && index < TARGETS);
    targets[index].seen.absorbed++;
}

unsigned long SOUND_Play3dSound(Position *pos, int id, int pitch, int volume, int distance)
{
    (void)pos;
    (void)pitch;
    (void)volume;
    (void)distance;
    CHECK(id == 8);
    sound_calls++;
    return 0;
}

void GAMEPAD_Shock1(int speed, int time)
{
    CHECK(speed == 0x80 && time == 0x5000);
}

int razReaverOn(void)
{
    reaver_calls++;
    return 0;
}

void razSetPlayerEventHistory(unsigned long event)
{
    CHECK(event == 0x1000);
    history_calls++;
}

static void begin(void)
{
    advance(TRIGGER - 10, 4096);
    CHECK(trigger_calls == 0);
    advance(TRIGGER, 4096);
    CHECK(trigger_calls == 1 && fx_blastring != NULL);
    CHECK(fx_blastring->radius == PORT_SPIRIT_RADIUS * 4096);
}

static void check_simulation(const char *name, const int *steps, size_t count, int *hit_times)
{
    Target *far;
    Target *human;
    Target *center;
    Target *outer;
    Target *outside;
    Target *high;
    Target *spectral;
    int elapsed = TRIGGER;
    size_t step_index = 0;
    int i;
    long health = 100000;

    reset(name);
    outer = target(0, 2, 4096, 11188, 0);    /* veclen2 is 10752 */
    outside = target(1, 2, 4096, 11190, 0);
    far = target(2, 2, 2048, 9500, 3000);
    human = target(3, 8, 20000, 4000, 250);
    center = target(4, 2, 4096, 0, 0);
    high = target(5, 2, 4096, 4000, 9500);
    spectral = target(6, 2, 4096, 4000, 0);
    spectral->body.flags2 |= 0x8000000;

    begin();
    while (elapsed < ANIMATION_DONE)
    {
        int step = steps[step_index++ % count];

        elapsed += step;
        if (elapsed >= ANIMATION_DONE)
        {
            break;
        }
        player_pose[15].t[0] = elapsed - TRIGGER;
        player_pose[15].t[2] = 384;
        advance(elapsed, step * 4096 / 100);
        for (i = 0; i < TARGETS; i++)
        {
            Target *t = &targets[i];
            if (t->seen.births != 0 && hit_times[i] == 0)
            {
                hit_times[i] = elapsed;
                CHECK(t->seen.births == 1 && t->body.currentMainState == MONSTER_STATE_GENERALDEATH);
                CHECK(t->vars.soulID == t->soul.introUniqueID && t->soul_vars.soulID == t->body.introUniqueID);
                CHECK(t->seen.absorbed == 0);
            }
            if (t->seen.absorbed != 0 && t->seen.energy == 0)
            {
                CHECK(elapsed >= ARRIVAL && elapsed < ANIMATION_DONE);
                CHECK(t->soul.position.x == player_pose[15].t[0] && t->soul.position.z == 384);
                CHECK(t->body.currentMainState == MONSTER_STATE_GENERALDEATH);
                t->seen.energy = t->soul_vars.soulJuice;
                t->seen.arrival = elapsed;
                health += t->seen.energy * 20000 / 4096;
            }
        }
        CHECK(Raziel.HitPoints == health);
    }

    CHECK(fx_blastring == NULL && trigger_calls == 1 && done_calls == 0);
    advance(ANIMATION_DONE, 4096);
    CHECK(done_calls == 1 && Raziel.HitPoints == health);
    CHECK(far->seen.energy == 2048 && human->seen.energy == 4096 && center->seen.energy == 4096);
    CHECK(outer->seen.energy == 4096 && Raziel.HitPoints == 170000 && history_calls == 4 && sound_calls == 1);
    CHECK(outside->seen.posts == 0 && high->seen.posts == 0 && spectral->seen.posts == 0);
    CHECK(hit_times[0] < hit_times[2] && hit_times[2] < hit_times[3] && hit_times[3] < hit_times[4]);
    printf("%s %s: birth times (outer, far, human, center) %d %d %d %d; arrival %d %d %d %d\n",
           VARIANT, name, hit_times[0], hit_times[2], hit_times[3], hit_times[4],
           outer->seen.arrival, far->seen.arrival, human->seen.arrival, center->seen.arrival);

    for (i = 0; i <= 4; i++)
    {
        Target *t = &targets[i];
        if (!t->seen.hit)
        {
            continue;
        }
        CHECK(t->seen.posts == 1 && t->seen.hit == 1 && t->seen.births == 1 && t->seen.absorbed == 1);
        CHECK(t->vars.soulJuice == 0 && t->vars.soulID == 0 && t->seen.mana == 0);
        t->body.currentMainState = MONSTER_STATE_DEAD;
        if (t == human)
        {
            HUMAN_DeadEntry(&t->body);
        }
        else
        {
            MON_DeadEntry(&t->body);
        }
        CHECK(t->seen.births == 1 && t->seen.mana == 1 && t->vars.soulID == 0);
        port_uncut_spirit_body_cleanup(&t->body);
        CHECK(t->seen.mana == 1);
    }
}

static void check_pause_and_late_impact(void)
{
    reset("pause, repeated hit and exhausted flight window");
    Target *t = target(0, 2, 4096, -32768, 0);
    begin();
    advance(RING_CLOSE, 8192);
    advance(ARRIVAL, 8192);
    CHECK(t->seen.posts == 0);

    /* A delayed valid hit can arrive at the deadline. A paused update
     * still cannot move or credit it. */
    port_uncut_spirit_hit(&t->body, port_uncut_spirit_cast_id());
    port_uncut_spirit_hit(&t->body, port_uncut_spirit_cast_id());
    CHECK(t->seen.hit == 1 && t->seen.births == 1);
    player_pose[15].t[0] = 32767;
    int radius = port_uncut_spirit_radius();
    advance(ANIMATION_DONE - 1, 0);
    CHECK(t->seen.absorbed == 0 && t->soul.position.x == -32768 && Raziel.HitPoints == 100000);
    CHECK(port_uncut_spirit_radius() == radius);
    advance(ARRIVAL + 50, 2048);
    CHECK(t->seen.absorbed == 1 && t->soul.position.x == 32767 && Raziel.HitPoints == 120000);

    reset("zero distance and speed-adjusted animation crossing");
    t = target(0, 2, 4096, 0, 0);
    player.anim.section[0].speedAdjustment = 8192;
    G2AnimSection_AdvanceOverInterval(&player.anim.section[0], (TRIGGER - 40) / 2);
    CHECK(trigger_calls == 0);
    G2AnimSection_AdvanceOverInterval(&player.anim.section[0], 60);
    CHECK(trigger_calls == 1);
    _GlyphGenericProcess(&glyph, 0, 0);
    G2AnimSection_AdvanceOverInterval(&player.anim.section[0], 100);
    CHECK(trigger_calls == 1 && port_uncut_spirit_radius() > 0);
    port_uncut_spirit_hit(&t->body, port_uncut_spirit_cast_id());
    CHECK(t->seen.births == 1 && t->seen.absorbed == 0);
    G2AnimSection_AdvanceOverInterval(&player.anim.section[0], 850);
    SOUL_SoulSuck(&t->soul);
    CHECK(t->soul.position.x == 0 && t->seen.absorbed == 1 && Raziel.HitPoints == 120000);

    reset("zero cast duration");
    player.anim.section[0].keylist = &(G2AnimKeylist){.keyCount = 1};
    port_uncut_spirit_begin();
    CHECK(port_uncut_spirit_radius() == -1);
}

static void check_moving_crossing(void)
{
    reset("moving past the ring");
    Target *moves_out = target(0, 2, 4096, 4000, 0);
    Target *stays_out = target(1, 2, 4096, 11300, 0);
    begin();
    advance(TRIGGER + 100, 4096);
    moves_out->pose[0].t[0] = 10500;
    stays_out->pose[0].t[0] = 11500;
    advance(TRIGGER + 200, 4096);
    CHECK(moves_out->seen.posts == 1 && stays_out->seen.posts == 0);
    advance(TRIGGER + 300, 4096);
    CHECK(moves_out->seen.hit == 1 && moves_out->seen.births == 1);
}

static void check_dead_body_and_health_cap(void)
{
    reset("human already dead when the soul arrives at nearly full health");
    Target *t = target(0, 8, 8192, 0, 0);
    begin();
    port_uncut_spirit_hit(&t->body, port_uncut_spirit_cast_id());
    CHECK(t->soul_vars.soulJuice == 2048 && t->vars.soulJuice == 8192);
    t->body.currentMainState = MONSTER_STATE_DEAD;
    HUMAN_DeadEntry(&t->body);
    CHECK(t->seen.mana == 1 && t->seen.births == 1 && t->vars.soulJuice == 2048);
    Raziel.HitPoints = GetMaxHealth() - 50;
    advance(ARRIVAL, 8192);
    CHECK(t->seen.absorbed == 1 && t->seen.mana == 1 && t->vars.soulID == 0 && t->vars.soulJuice == 0);
    CHECK(Raziel.HitPoints == GetMaxHealth() && reaver_calls == 1 && history_calls == 1);
}

static void check_no_new_entitlement(void)
{
    reset("zero energy, existing soul and dying victims");
    Target *empty = target(0, 2, 0, 0, 0);
    Target *linked = target(1, 2, 4096, 0, 0);
    Target *dead = target(2, 2, 4096, 0, 0);
    Target *impaled = target(3, 2, 4096, 0, 0);
    linked->vars.soulID = 400;
    dead->body.currentMainState = MONSTER_STATE_DEAD;
    impaled->body.currentMainState = MONSTER_STATE_TERRAINIMPALEDEATH;
    begin();
    for (int i = 0; i < 4; i++)
    {
        port_uncut_spirit_hit(&targets[i].body, port_uncut_spirit_cast_id());
        CHECK(targets[i].seen.births == 0);
    }
    CHECK(empty->seen.hit == 1 && linked->vars.soulID == 400);
    CHECK(dead->seen.hit == 0 && impaled->seen.hit == 0 && Raziel.HitPoints == 100000);

    reset("allocation failure retries at ordinary corpse entry");
    Target *t = target(0, 2, 4096, 0, 0);
    begin();
    fail_allocation = 1;
    port_uncut_spirit_hit(&t->body, port_uncut_spirit_cast_id());
    CHECK(t->body.currentMainState == MONSTER_STATE_GENERALDEATH);
    CHECK(t->vars.soulID == 0 && t->vars.soulJuice == 4096 && t->seen.births == 0);
    fail_allocation = 0;
    t->body.currentMainState = MONSTER_STATE_DEAD;
    MON_DeadEntry(&t->body);
    CHECK(t->seen.births == 1 && t->soul.currentMainState == MONSTER_STATE_BIRTH);
    CHECK(Raziel.HitPoints == 100000);
}

static void check_interruption(void)
{
    const char *names[] = {"cast interrupted", "Spirit toggle disabled", "plane shift", "streamed-out body", "old cast serial"};
    for (int reason = 0; reason < 5; reason++)
    {
        reset(names[reason]);
        Target *t = target(0, 2, 4096, 0, 0);
        begin();
        long id = port_uncut_spirit_cast_id();
        port_uncut_spirit_hit(&t->body, id);
        CHECK(t->seen.births == 1);

        switch (reason)
        {
        case 0: port_uncut_spirit_end(); break;
        case 1: enabled = 0; break;
        case 2: gameTrackerX.gameData.asmData.MorphType = 1; break;
        case 3: t->body.flags |= 0x20; break;
        case 4:
            port_uncut_spirit_begin();
            port_uncut_spirit_hit(&target(1, 2, 4096, 0, 0)->body, id);
            CHECK(targets[1].seen.hit == 0 && port_uncut_spirit_cast_id() != id);
            break;
        }

        now = ARRIVAL;
        player.anim.section[0].elapsedTime = ARRIVAL;
        SOUL_SoulSuck(&t->soul);
        CHECK(Raziel.HitPoints == 100000 && history_calls == 0);
        CHECK(t->vars.soulJuice == 4096 && t->vars.soulID == t->soul.introUniqueID);
        if (reason == 3)
        {
            CHECK(t->soul.flags & 0x20);
        }
        else
        {
            CHECK(t->soul.currentMainState == MONSTER_STATE_IDLE && !(t->soul.flags & 0x20));
        }
    }

    reset("ordinary soul suction state");
    Target *t = target(0, 2, 4096, 0, 0);
    MON_BirthSoul(&t->body, 1);
    t->soul.currentMainState = MONSTER_STATE_GRABBED;
    SOUL_SoulSuck(&t->soul);
    CHECK(ordinary_moves == 1 && t->soul.currentMainState == MONSTER_STATE_IDLE);
    CHECK(Raziel.HitPoints == 100000);
}

static void check_long_step(void)
{
    reset("large step spans several ring crossings");
    Target *a = target(0, 2, 4096, 8800, 0);
    Target *b = target(1, 2, 4096, 7300, 0);
    begin();
    advance(TRIGGER + 600, 6 * 4096);
    CHECK(a->seen.posts == 1 && b->seen.posts == 1);
    advance(TRIGGER + 700, 4096);
    CHECK(a->seen.births == 1 && b->seen.births == 1 && Raziel.HitPoints == 100000);
    advance(ARRIVAL, 4096);
    CHECK(a->seen.absorbed == 1 && b->seen.absorbed == 1 && Raziel.HitPoints == 140000);
}

static void check_save_and_debug_gate(void)
{
    reset("save after absorption during death");
    Target *t = target(0, 2, 4096, 0, 0);
    MonsterSaveInfo info = {0};
    MonsterSubAttributes sub = {0};
    MonsterSubAttributes *sub_list[] = {&sub};

    t->attributes.subAttributesList = sub_list;
    begin();
    port_uncut_spirit_hit(&t->body, port_uncut_spirit_cast_id());
    gameTrackerX.debugFlags2 = 0;
    advance(ARRIVAL, 8192);
    CHECK(t->seen.absorbed == 1 && Raziel.HitPoints == 100000 && history_calls == 0);
    MON_SetUpSaveInfo(&t->body, &info);
    CHECK(info.soulID == 0 && info.soulJuice == 0);
    t->vars = (MonsterVars){.pathSlotID = -1};
    MON_GetSaveInfo(&t->body, &info);
    CHECK(t->body.currentMainState == MONSTER_STATE_DEAD && t->vars.soulID == 0);
    port_uncut_spirit_body_cleanup(&t->body);
    CHECK(t->seen.mana == 1 && t->seen.births == 1);
}

static void check_vanilla_glyph(void)
{
    reset("ordinary Force Glyph with Spirit disabled");
    enabled = 0;
    port_uncut_spirit_begin();
    Target *t = target(0, 2, 4096, 250, 0);

    glyph_tune.glyph_range[0] = 4096;
    Glyph_DoSpell(&glyph, 1);
    CHECK(fx_blastring != NULL && fx_blastring->radius == 4096);
    Glyph_DoFX(&glyph);
    CHECK(force_posts == 0);
    FX_ContinueBlastRing(fx_blastring, NULL);
    Glyph_DoFX(&glyph);
    CHECK(force_posts == 1 && t->seen.births == 0 && port_uncut_spirit_radius() < 0);
}

int main(void)
{
    const int fps30[] = {100};
    const int fps60[] = {50};
    const int irregular[] = {50, 100, 200, 50, 100};
    int hits30[TARGETS] = {0};
    int hits60[TARGETS] = {0};
    int mixed[TARGETS] = {0};
    int i;

    check_simulation("30 FPS", fps30, 1, hits30);
    check_simulation("60 FPS", fps60, 1, hits60);
    for (i = 0; i < TARGETS; i++)
    {
        CHECK(abs(hits30[i] - hits60[i]) <= 100);
    }
    check_simulation("mixed delta", irregular, sizeof(irregular) / sizeof(irregular[0]), mixed);
    for (i = 0; i < TARGETS; i++)
    {
        CHECK(abs(hits30[i] - mixed[i]) <= 200);
    }
    check_pause_and_late_impact();
    check_moving_crossing();
    check_dead_body_and_health_cap();
    check_no_new_entitlement();
    check_interruption();
    check_long_step();
    check_save_and_debug_gate();
    check_vanilla_glyph();
    return 0;
}

/* Unrelated branches of the linked modules resolve against fixture stubs.
 * Fail immediately if the Spirit cases enter one of those branches. */
unsigned long debugRazielFlags3;
GlobalSaveTracker *GlobalSave;

char *MEMPACK_Malloc(unsigned long size, unsigned char type)
{
    (void)type;
    return calloc(1, size);
}

void MEMPACK_Free(char *address)
{
    free(address);
}

void CriticalDampValue(long mode, short *source, short target, short *vel, short *accel, int smooth)
{
    (void)mode; (void)vel; (void)accel; (void)smooth;
    *source = target;
}

void DRAW_CreateAGlowingCircle(Vector *pos, long z, PrimPool *pool, unsigned long **ot,
                              long otz, long color, long w, long h, long angle)
{
    (void)pos; (void)z; (void)pool; (void)ot; (void)otz;
    (void)color; (void)w; (void)h; (void)angle;
    CHECK(0 && "world rendering");
}

void CAMERA_SetShake(Camera *camera, long shake, long scale)
{
    (void)camera; (void)shake; (void)scale;
    CHECK(0 && "non-Spirit spell");
}

unsigned long SndPlayVolPan(unsigned int sample, unsigned short vol, unsigned short pan, short pitch)
{
    (void)sample; (void)vol; (void)pan; (void)pitch;
    CHECK(0 && "menu navigation");
    return 0;
}

int INSTANCE_GetFadeValue(Instance *instance)
{
    CHECK(instance != NULL);
    return instance->fadeValue;
}

void LoadAverageCol(unsigned char *from, unsigned char *to, long a, long b, unsigned char *result)
{
    int i;
    for (i = 0; i < 3; i++)
    {
        result[i] = (unsigned char)((from[i] * a + to[i] * b) / 4096);
    }
}

void __wrap__FX_BuildSplinters(Instance *instance, SVECTOR *center, SVECTOR *vel, SVECTOR *accl,
                              FXSplinter *splinters, FXTracker *tracker, void (*setup)(), void (*process)(), short flags)
{
    (void)instance; (void)center; (void)vel; (void)accl; (void)splinters;
    (void)tracker; (void)setup; (void)process; (void)flags;
    CHECK(0 && "stone death");
}

void TurnOffCollisionPhysOb(Instance *instance, int coll)
{
    (void)instance; (void)coll;
    CHECK(0 && "weapon attached");
}

void ENMYPLAN_ReleasePlanningWorkspace(int slot)
{
    (void)slot;
    CHECK(0 && "AI planning slot");
}

unsigned long INSTANCE_DefaultAnimCallback(G2Anim *anim, int section, G2AnimCallbackMsg msg,
                                          long a, long b, Instance *instance)
{
    (void)anim; (void)section; (void)msg; (void)a; (void)b; (void)instance;
    CHECK(0 && "non-player animation callback");
    return 0;
}

G2AnimKeylist *G2Instance_GetKeylist(Instance *instance, int id)
{
    (void)instance; (void)id;
    CHECK(0 && "body animation assets");
    return NULL;
}

void MORPH_SetupInstanceFlags(Instance *instance)
{
    (void)instance;
    CHECK(0 && "authored spectral soul");
}

void MONAPI_AddToGenerator(Instance *instance)
{
    (void)instance;
    CHECK(0 && "generator registration");
}

void SOUND_ProcessInstanceSounds(unsigned char *data, SoundInstance *table, Position *pos,
                                 int stays, int spectral, int hidden, int burning, long *flags)
{
    (void)data; (void)table; (void)pos; (void)stays; (void)spectral; (void)hidden; (void)burning; (void)flags;
    CHECK(0 && "object sound bank");
}

MonsterIR *MONSENSE_SetEnemy(Instance *instance, Instance *enemy)
{
    (void)instance; (void)enemy;
    CHECK(0 && "monster senses");
    return NULL;
}

void MON_DefaultMessageHandler(Instance *instance, Message *message)
{
    (void)instance; (void)message;
    CHECK(0 && "ordinary soul message");
}

void PHYSICS_CheckLineInWorld(Instance *instance, PCollideInfo *info)
{
    (void)instance; (void)info;
    CHECK(0 && "world collision");
}

void COLLIDE_UpdateAllTransforms(Instance *instance, SVECTOR *offset)
{
    (void)instance; (void)offset;
    CHECK(0 && "world collision");
}

void COLLIDE_MoveAllTransforms(Instance *instance, Position *offset)
{
    (void)instance; (void)offset;
    CHECK(0 && "world collision");
}

void PhysicsMove(Instance *instance, Position *position, long delta)
{
    CHECK(instance == &targets[0].soul && position == &instance->position && delta == 4096);
    CHECK(strcmp(scenario, "ordinary soul suction state") == 0);
    ordinary_moves++;
}

/* PsyCross's library also has GUI references. The fixture never opens it. */
void port_osd_note(const char *format, ...) { (void)format; }
void PsyX_PortVideoHotkey(int scancode) { (void)scancode; }
void PsyX_PortCycleDisplay(void) {}
int port_feedback_allowed(int y) { (void)y; return 0; }
void port_save_screenshot(const unsigned char *rgba, int width, int height)
{
    (void)rgba; (void)width; (void)height;
}

int port_rcos(int angle)
{
    (void)angle;
    CHECK(0 && "menu rotation");
    return 0;
}

int port_rsin(int angle)
{
    (void)angle;
    CHECK(0 && "menu rotation");
    return 0;
}

void G2Quat_FromEuler_S(G2Quat *quat, G2EulerAngles *angles)
{
    (void)quat; (void)angles;
    CHECK(0 && "pose interpolation");
}

void G2Quat_Slerp_VM(long ratio, G2Quat *a, G2Quat *b, G2Quat *out, int spin)
{
    (void)ratio; (void)a; (void)b; (void)out; (void)spin;
    CHECK(0 && "pose interpolation");
}
