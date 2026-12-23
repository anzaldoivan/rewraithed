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
#include "Game/PIPE3D.h"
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
#include "Overlays/aluka/aluka.h"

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
extern unsigned long debugRazielFlags3;
void Glyph_EndFX(void);
#ifdef VERSION_RETAIL
#include "Game/RAZIEL/HEALTH.c"
#else
#include "Game/RAZIEL/HEALTH-JLY14.c"
#endif

_Static_assert(sizeof(void *) == 4, "game instance ABI must be 32-bit");

/* The fixture clock counts animation units, 3 per millisecond of material
 * time. Raziel's cast animation (the Sound Glyph's keylist 179) triggers the
 * ring at 3840 and ends at 6000. The ring closes from 10752 as the other
 * glyphs' rings move: 256 units per 30 Hz tick, 0.5 slower each tick. It
 * reaches the center 1462 ms after the trigger. Souls arrive two ticks (67 ms) later,
 * after April's cast animation (keylist 117: 2868 units after its trigger)
 * ends. Two more ticks end the cast. */
enum
{
    TARGETS = 7,
    FIRST_BODY = 20,
    FIRST_SOUL = 8192,
    TRIGGER = 3840,
    ANIMATION_DONE = 6000,
    RING_MS = 1462,
    APRIL_REST = 8668 - 5800,
    RING_CLOSE = TRIGGER + 3 * RING_MS,
    ARRIVAL = TRIGGER + 3 * (RING_MS + 67),
    SPIRIT_DONE = TRIGGER + 3 * (RING_MS + 134),
};
_Static_assert(RING_MS + 67 > APRIL_REST / 3, "the souls arrive after April's cast ends");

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
    HPrim soul_primitive;
    HModel soul_collision;
    MATRIX pose[2];
    MATRIX previous[2];
    char anim_list[MONSTER_NUM_ANIMS];
    MonsterAnim anims[3];
    MonsterSubAttributes sub;
    void (*death)(Instance *instance);  /* its dying state, MON_GeneralDeath if NULL */
    Observation seen;
} Target;

static Target targets[TARGETS];
static InstanceList list;
static Instance player;
static MATRIX player_pose[16];
static Model player_model = {.numSegments = 16};
static Object player_object = {.numAnims = 231};
static Object glyph_object;
static GlyphTuneData glyph_tune;
static GlyphData glyph_data;
static Instance glyph;
static Object monster_object;
static Object soul_object;
/* Body spheres from the Retail and July 14 models. */
static HSphere soul_sphere = {.attr = 0x3000, .id = 8, .radius = 65};
static HSphere raziel_sphere = {.attr = 0x3000, .id = 8, .rank = 1, .position = {-4, 2, 90}, .radius = 108};
ObjectAccess objectAccess[10];
static int enabled;
static unsigned long abilities;  /* Raziel's (queryRazielAbilities) */
static int fail_allocation;
static int reaver_calls;
static int sound_calls;
/* the sounds a dying victim plays (port_uncut_spirit_dying) */
static struct
{
    int calls;
    int sfx;
    int pitch;
    int volume;
    int range;
    Position *at;
} heard;
static int history_calls;
static int trigger_calls;
static int done_calls;
static int ordinary_moves;
static int devour_messages;
static intptr_t devour_energy;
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
        fprintf(stderr, "%s %s, anim t=%d (%d): %s\n", VARIANT, scenario, now, __LINE__, #expr); \
        abort(); \
    } \
} while (0)

/* the ring's message data (port_uncut_spirit_broadcast) */
enum { STRIKE = 1, EXTRACT = 2 };

/* the cast serial, from the data of a body the ring passes */
static long serial(void)
{
    return port_uncut_spirit_broadcast(0, 0, 0, 1) >> 2;
}

static long ring_data(int what)
{
    return (serial() << 2) | what;
}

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

/* Raziel's cast keylists: the Sound Glyph's 179 (the fixture's keylist) and
 * keylist 230, which uncut_spirit_cast.c copies from April's keylist 117. Its
 * ring trigger is at 5800 of 8668 units. */
static struct
{
    G2AnimFxHeader header;
    ObjectEffect effect;
    G2AnimFxHeader end;
} april_key = {{0x20, 1, 58}, {8, {0, 0, 0}}, {0, -1, 0}};
static G2AnimKeylist april_keylist = {
    .sectionCount = 3, .s0TailTime = 100, .keyCount = 43, .timePerKey = 204, .fxList = &april_key.header,
};
static G2AnimKeylist *spirit_keylist;

static void reset(const char *name)
{
    gameTrackerX.playerInstance = NULL;
    port_uncut_spirit_begin();  /* ends the last scenario's cast */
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
    devour_messages = 0;
    devour_energy = 0;
    force_posts = 0;
    enabled = 1;
    abilities = 0x1FC0000;  /* glyphs 1 to 7 */
    debugRazielFlags3 = 0;
    fail_allocation = 0;
    reaver_calls = 0;
    sound_calls = 0;
    history_calls = 0;
    memset(&heard, 0, sizeof(heard));
    monster_object.soundData = NULL;
    monster_object.oflags2 = 0;
    memset(targets, 0, sizeof(targets));
    memset(player_pose, 0, sizeof(player_pose));
    list = (InstanceList){0};
    player = (Instance){.instanceID = 1, .matrix = player_pose, .object = &player_object};
    player_object.numAnims = 231;
    spirit_keylist = &april_keylist;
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
    /* on the ground: MON_GeneralDeath applies no physics */
    t->vars = (MonsterVars){.soulJuice = energy, .pathSlotID = -1, .chance = 0, .mvFlags = 0x2};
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

/* target 0, with a death that plays AGONY (1) and FALLOVER (2) */
static Target *dying_target(int what, int energy, short x)
{
    Target *t = target(0, what, energy, x, 0);

    memset(t->anim_list, -1, sizeof(t->anim_list));
    t->anim_list[MONSTER_ANIM_AGONY] = 1;
    t->anim_list[MONSTER_ANIM_FALLOVER] = 2;
    t->sub.animList = t->anim_list;
    t->attributes.animList = t->anims;
    t->vars.subAttr = &t->sub;
    return t;
}

static void advance(int clock, int delta)
{
    int index;
    G2AnimSection *section = &player.anim.section[0];

    now = clock;
    gameTrackerX.currentMaterialTime = clock / 3;
    gameTrackerX.timeMult = delta;
    if (section->keylistID == 179 && clock > section->elapsedTime && delta != 0)
    {
        int end = clock < ANIMATION_DONE ? clock : ANIMATION_DONE;
        G2AnimSection_AdvanceOverInterval(section, (short)(end - section->elapsedTime));
        if (done_calls != 0)
        {
            section->keylistID = 0;  /* Raziel leaves the cast animation */
        }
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
        /* A dying body's queue goes to MON_GeneralDeath (MONSTER.c
         * fixup), a living one's to its message handler (MONMSG.c fixup). */
        if (t->body.currentMainState == MONSTER_STATE_GENERALDEATH && !(t->body.flags & 0x20))
        {
            (t->death != NULL ? t->death : MON_GeneralDeath)(&t->body);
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
        return (query == queryWhatAmI) ? 1 : (query == queryRazielAbilities) ? abilities : 0;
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
        if (!enabled && message == 0x1000009)
        {
            CHECK(((evMonsterSoulSuckData *)data)->sender == &targets[0].soul);
            devour_messages++;
        }
        else if (!enabled && message == 0x1000016)
        {
            devour_energy += data;
        }
        else
        {
            /* the cast's cost: the Spirit Glyph's 12, the fixture's others 0 */
            CHECK(message == 0x40008 && data == ((glyph_data.selectedGlyph == 8) ? 12 : 0));
        }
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
    t->soul_vars = (MonsterVars){.pathSlotID = -1, .soulID = parent->introUniqueID, .mvFlags = 0x8000};
    t->soul_primitive = (HPrim){.hpFlags = 0x2f, .withFlags = 0x76, .type = 1, .segment = 1, .data.hsphere = &soul_sphere};
    t->soul_collision = (HModel){.numHPrims = 1, .hPrimList = &t->soul_primitive};
    *soul = (Instance){
        .object = object, .extraData = &t->soul_vars, .parent = parent,
        .introUniqueID = FIRST_SOUL + (t - targets), .flags2 = 0x20000,
        .position = parent->position, .next = list.first, .hModelList = &t->soul_collision,
    };
    list.first = soul;
    return soul;
}

/* No blood or other damage effect on a Spirit hit: the green flash only. */
static void damage(Instance *instance, evFXHitData *data)
{
    (void)instance; (void)data;
    CHECK(0 && "damage effect on a Spirit hit");
}

void *MONTABLE_GetDamageEffectFunc(Instance *instance)
{
    (void)instance;
    return damage;
}

/* The flash: the Sunlight Glyph's MON_MonsterGlow call (MONMSG.c, 0x80006)
 * in the ring's green. The engine's own glow code runs, and each of its five
 * glows is checked. A call from inside MONSTER.c (the burn of a Fire or
 * Sunlight death) is not wrapped: check_glows sees its five glows. */
void __real_MON_MonsterGlow(Instance *instance, long color, int glowtime, int glowin, int glowfade);
FXGlowEffect *__real_FX_DoInstanceTwoSegmentGlow(Instance *instance, long segment, long segmentEnd, long *color,
                                                 long numColors, long atuColorCycleRate, long height);
static FXGlowEffect *glows[16];
static int glow_count;
/* the glow a test expects: the Spirit flash, or a burn (Fire, Sunlight) */
static struct
{
    long color;
    int time;
    int in;
    int fade;
} expect_glow = {PORT_SPIRIT_COLOR, 70, 10, 20};

FXGlowEffect *__wrap_FX_DoInstanceTwoSegmentGlow(Instance *instance, long segment, long segmentEnd, long *color,
                                                 long numColors, long atuColorCycleRate, long height)
{
    FXGlowEffect *glow = __real_FX_DoInstanceTwoSegmentGlow(instance, segment, segmentEnd, color, numColors,
                                                            atuColorCycleRate, height);
    CHECK(glow != NULL && glow_count < 16);
    glows[glow_count++] = glow;
    return glow;
}

static void check_glows(const Instance *instance)
{
    long time = expect_glow.time > 0 ? expect_glow.time * 33 : expect_glow.time;

    CHECK(glow_count == 5);
    for (int i = 0; i < 5; i++)
    {
        CHECK(glows[i]->instance == instance && glows[i]->currentColor == expect_glow.color && glows[i]->numColors == 1);
        CHECK(glows[i]->lifeTime == time);
        CHECK(glows[i]->fadein_time == expect_glow.in * 33 && glows[i]->fadeout_time == expect_glow.fade * 33);
    }
}

void __wrap_MON_MonsterGlow(Instance *instance, long color, int glowtime, int glowin, int glowfade)
{
    Target *t = body_target(instance);

    glow_count = 0;
    __real_MON_MonsterGlow(instance, color, glowtime, glowin, glowfade);
    check_glows(instance);
    /* A Spirit victim does not burn: no orange glow, flames or charring. */
    CHECK(!(t->vars.mvFlags & 0x400000) && instance->perVertexColor == NULL);
    t->seen.hit++;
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
    if (id != 8)
    {
        heard.calls++;
        heard.sfx = id;
        heard.pitch = pitch;
        heard.volume = volume;
        heard.range = distance;
        heard.at = pos;
        return 0;
    }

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
    while (elapsed < SPIRIT_DONE)
    {
        int step = steps[step_index++ % count];

        elapsed += step;
        if (elapsed >= SPIRIT_DONE)
        {
            break;
        }
        player_pose[15].t[0] = elapsed - TRIGGER;
        player_pose[15].t[2] = 384;
        advance(elapsed, step * 4096 / 100);
        /* The ring outlives Raziel's cast animation: he holds its last frame. */
        CHECK((fx_blastring != NULL) == (elapsed < RING_CLOSE));
        CHECK(done_calls == (elapsed >= ANIMATION_DONE));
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
                CHECK(elapsed >= ARRIVAL && elapsed < SPIRIT_DONE);
                CHECK(t->soul.position.x == player_pose[15].t[0] && t->soul.position.z == 384);
                CHECK(t->body.currentMainState == MONSTER_STATE_GENERALDEATH);
                t->seen.energy = t->soul_vars.soulJuice;
                t->seen.arrival = elapsed;
                health += t->seen.energy * 20000 / 4096;
            }
        }
        CHECK(Raziel.HitPoints == health);
    }

    CHECK(fx_blastring == NULL && trigger_calls == 1 && done_calls == 1);
    advance(SPIRIT_DONE, 4096);
    CHECK(Raziel.HitPoints == health);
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
        /* struck by the first sweep, then extracted (the outer one both at once) */
        CHECK(t->seen.posts == (t == outer ? 1 : 2) && t->seen.hit == 1 && t->seen.births == 1 && t->seen.absorbed == 1);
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
    port_uncut_spirit_hit(&t->body, ring_data(STRIKE | EXTRACT));
    port_uncut_spirit_hit(&t->body, ring_data(STRIKE | EXTRACT));
    CHECK(t->seen.hit == 1 && t->seen.births == 1);
    player_pose[15].t[0] = 32767;
    int radius = port_uncut_spirit_radius();
    advance(ARRIVAL + 30, 0);
    CHECK(t->seen.absorbed == 0 && t->soul.position.x == -32768 && Raziel.HitPoints == 100000);
    CHECK(port_uncut_spirit_radius() == radius);
    advance(ARRIVAL + 60, 2048);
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
    port_uncut_spirit_hit(&t->body, ring_data(STRIKE | EXTRACT));
    CHECK(t->seen.births == 1 && t->seen.absorbed == 0);
    gameTrackerX.currentMaterialTime += RING_MS + 67;  /* flights use material time */
    SOUL_SoulSuck(&t->soul);
    CHECK(t->soul.position.x == 0 && t->seen.absorbed == 1 && Raziel.HitPoints == 120000);
}

/* The other glyphs' ring profile: 10752 - 256n + n(n - 1)/4 after n 30 Hz
 * ticks. Every third tick falls on a whole 100 ms, so the radius must match
 * exactly there. It closes 1462 ms after the trigger, 0.5 s after April's
 * cast animation ends. */
static void check_ring_speed(void)
{
    static const int ticks[] = {0, 3, 30, 42};
    unsigned long start;
    size_t i;

    reset("Spirit ring speed after the cast animation");
    begin();
    start = gameTrackerX.currentMaterialTime;
    player.anim.section[0].keylistID = 0;  /* Raziel left the cast animation */
    for (i = 0; i < sizeof(ticks) / sizeof(ticks[0]); i++)
    {
        int n = ticks[i];
        gameTrackerX.currentMaterialTime = start + n * 100 / 3;
        CHECK(port_uncut_spirit_radius() == (4 * 10752 - 4 * 256 * n + n * (n - 1)) * 1024);
    }
    /* each tick moves it 256 units at first, 0.5 less each tick after */
    for (int n = 0; n < 42; n += 3)
    {
        int now_radius, next_radius;
        gameTrackerX.currentMaterialTime = start + n * 100 / 3;
        now_radius = port_uncut_spirit_radius();
        gameTrackerX.currentMaterialTime = start + (n + 3) * 100 / 3;
        next_radius = port_uncut_spirit_radius();
        CHECK(now_radius - next_radius == (4 * 3 * 256 - 6 * n - 6) * 1024);
    }
    gameTrackerX.currentMaterialTime = start + RING_MS - 1;
    CHECK(port_uncut_spirit_radius() > 0);
    gameTrackerX.currentMaterialTime = start + RING_MS;
    CHECK(port_uncut_spirit_radius() == 0);
    gameTrackerX.currentMaterialTime = start + RING_MS + 134;
    CHECK(port_uncut_spirit_radius() == 0);
    gameTrackerX.currentMaterialTime = start + RING_MS + 135;
    CHECK(port_uncut_spirit_radius() == -1);
}

/* The other glyphs' rings are Retail's (Glyph_DoSpell, Retail and July
 * tune data). The test checks their start radius, speed, slowing, color and
 * range, tick by tick as FX_ContinueBlastRing plays them. */
static void check_other_glyph_rings(void)
{
    static const struct
    {
        int glyph;
        short range;
        int radius;
        int vel;
        long color;
        int ticks;
    } rings[] = {
        {1, 5120, 1, 2097152, 0xC0C0C0, 11},  /* Force */
        {2, 6400, 640, 1310720, 0xA0A0A0, 19},  /* Stone */
        {3, 5120, 1, 1048576, 0xFFFFFF, 21},  /* Sound */
        {4, 6400, 1, 1048576, 0xFF0000, 26},  /* Water */
        {5, 5120, 1, 1048576, 0x0000FF, 21},  /* Fire */
        {6, 9600, 1, 1048576, 0xFFFFFF, 39},  /* Sunlight */
    };

    for (size_t i = 0; i < sizeof(rings) / sizeof(rings[0]); i++)
    {
        FXBlastringEffect *ring;
        long long radius, vel;
        int n;

        reset("other glyphs' rings are Retail's");
        glyph_tune.glyph_range[rings[i].glyph - 1] = rings[i].range;
        Glyph_DoSpell(&glyph, rings[i].glyph);
        ring = fx_blastring;
        CHECK(ring != NULL && ring->lifeTime == -99 && ring->startColor == rings[i].color);
        CHECK(ring->radius == rings[i].radius * 4096 && ring->vel == rings[i].vel && ring->accl == -2048);
        CHECK(ring->endRadius == rings[i].range * 4096);
        for (radius = ring->radius, vel = ring->vel, n = 0; radius <= ring->endRadius; n++)
        {
            radius += vel;
            vel += ring->accl;
        }
        CHECK(n == rings[i].ticks);
        Glyph_EndFX();
        FX_ContinueBlastRing(ring, NULL);
    }
}

static void check_moving_crossing(void)
{
    reset("moving past the ring");
    Target *moves_out = target(0, 2, 4096, 4000, 0);
    Target *stays_out = target(1, 2, 4096, 11300, 0);
    begin();
    advance(TRIGGER + 100, 4096);
    moves_out->pose[0].t[0] = 11000;  /* veclen2 10571: past the 10241 ring */
    stays_out->pose[0].t[0] = 11500;
    advance(TRIGGER + 200, 4096);
    CHECK(moves_out->seen.posts == 2 && stays_out->seen.posts == 0);
    advance(TRIGGER + 300, 4096);
    CHECK(moves_out->seen.hit == 1 && moves_out->seen.births == 1);
}

static void check_dead_body_and_health_cap(void)
{
    reset("human already dead when the soul arrives at nearly full health");
    Target *t = target(0, 8, 8192, 0, 0);
    begin();
    port_uncut_spirit_hit(&t->body, ring_data(STRIKE | EXTRACT));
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
        port_uncut_spirit_hit(&targets[i].body, ring_data(STRIKE | EXTRACT));
        CHECK(targets[i].seen.births == 0);
    }
    CHECK(empty->seen.hit == 1 && linked->vars.soulID == 400);
    CHECK(dead->seen.hit == 0 && impaled->seen.hit == 0 && Raziel.HitPoints == 100000);

    reset("allocation failure retries at ordinary corpse entry");
    Target *t = target(0, 2, 4096, 0, 0);
    begin();
    fail_allocation = 1;
    port_uncut_spirit_hit(&t->body, ring_data(STRIKE | EXTRACT));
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
    const char *names[] = {"Spirit window ended", "Spirit toggle disabled", "plane shift", "streamed-out body", "old cast serial"};
    for (int reason = 0; reason < 5; reason++)
    {
        reset(names[reason]);
        Target *t = target(0, 2, 4096, 0, 0);
        begin();
        long id = serial();
        port_uncut_spirit_hit(&t->body, (id << 2) | STRIKE | EXTRACT);
        CHECK(t->seen.births == 1);

        switch (reason)
        {
        case 0: break;
        case 1: enabled = 0; break;
        case 2: gameTrackerX.gameData.asmData.MorphType = 1; break;
        case 3: t->body.flags |= 0x20; break;
        case 4:
            port_uncut_spirit_begin();
            port_uncut_spirit_hit(&target(1, 2, 4096, 0, 0)->body, (id << 2) | STRIKE | EXTRACT);
            CHECK(targets[1].seen.hit == 0 && serial() != id);
            break;
        }

        now = reason == 0 ? SPIRIT_DONE + 3 : ARRIVAL;
        gameTrackerX.currentMaterialTime = now / 3;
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
            CHECK(t->soul_primitive.hpFlags & 1);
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

/* The collision engine supplies the displacement to the player callback.
 * Keep the fixture callback limited to observing and applying that offset. */
static void apply_player_contact(Instance *instance, GameTracker *tracker)
{
    const CollideInfo *info = instance->collideInfo;
    (void)tracker;

    CHECK(instance == &player && info->type0 == 1 && info->type1 == 1);
    CHECK(info->inst1 == &targets[0].soul);
    instance->position.x += info->offset.x;
    instance->position.y += info->offset.y;
}

static void collide_soul_with_player(Instance *soul)
{
    const MATRIX identity = {.m = {{4096, 0, 0}, {0, 4096, 0}, {0, 0, 4096}}};
    MATRIX soul_matrices[2] = {identity, identity};
    HPrim primitive = {.hpFlags = 0x2f, .withFlags = 0x76, .type = 1, .segment = 1, .data.hsphere = &raziel_sphere};
    HModel collision = {.numHPrims = 1, .hPrimList = &primitive};
    soul_matrices[1].t[0] = soul->position.x;
    soul_matrices[1].t[1] = soul->position.y;
    soul_matrices[1].t[2] = soul->position.z;
    player_pose[0] = player_pose[1] = identity;
    player.oldMatrix = player_pose;
    player.hModelList = &collision;
    player.collideFunc = apply_player_contact;
    soul->matrix = soul->oldMatrix = soul_matrices;

    COLLIDE_Instance1SpheresToInstance2(soul, &player, 1);

    soul->matrix = soul->oldMatrix = NULL;
    player.oldMatrix = NULL;
    player.hModelList = NULL;
    player.collideFunc = NULL;
}

static void check_absorption_collision(void)
{
    reset("Spirit flight cannot push Raziel at close range");
    Target *t = target(0, 2, 4096, 400, 90);
    begin();
    port_uncut_spirit_hit(&t->body, ring_data(STRIKE | EXTRACT));
    CHECK(t->seen.births == 1);
    player_pose[15].t[0] = 100;
    player_pose[15].t[2] = 90;

    advance(ARRIVAL - 100, 4096);
    CHECK(t->soul.position.x > 100 && t->soul.position.x < 130 && t->soul.position.z == 90);
    CHECK(t->seen.absorbed == 0 && Raziel.HitPoints == 100000);
    collide_soul_with_player(&t->soul);
    CHECK(player.position.x == 0 && player.position.y == 0);

    advance(ARRIVAL, 4096);
    CHECK(t->seen.absorbed == 1 && Raziel.HitPoints == 120000);
    CHECK(player.position.x == 0 && player.position.y == 0);

    reset("ordinary collision and soul absorption with Spirit disabled");
    enabled = 0;
    t = target(0, 2, 4096, 100, 90);
    MON_BirthSoul(&t->body, 1);
    collide_soul_with_player(&t->soul);
    CHECK(player.position.x == -79 && player.position.y == 1);

    char anim_list[MONSTER_NUM_ANIMS] = {0};
    MonsterAnim anim = {0};
    MonsterAttributes soul_attributes = {.animList = &anim};
    MonsterSubAttributes sub = {.animList = anim_list};
    t->soul.data = &soul_attributes;
    t->soul_vars.subAttr = &sub;
    t->soul.currentMainState = MONSTER_STATE_GRABBED;
    EnMessageQueueData(&t->soul_vars.messageQueue, 0x1000009, SetMonsterSoulSuckData(&player, 2000, 0, 90));
    EnMessageQueueData(&t->soul_vars.messageQueue, 0x1000008, SetMonsterSoulSuckData(&player, 0, 0, 0));
    SOUL_SoulSuck(&t->soul);
    CHECK(ordinary_moves == 1 && t->seen.absorbed == 1);
    CHECK(devour_messages == 1 && devour_energy == 4096 && sound_calls == 1);
}

/* February 4, 1999 MON_GeneralDeathEntry (0x8008010C): damage 0x800 loops
 * AGONY with cause of death 5. The victim has no soul and knows Raziel, so
 * the ordinary death would flinch. check_fall_at_loop_point checks the fall. */
static void check_death_animation(void)
{
    reset("Spirit death entry with no soul: agony, no flinch, no burning");
    Target *t = dying_target(2, 0, 0);
    MonsterIR enemy = {.instance = &player};

    t->anim_list[MONSTER_ANIM_HIT1] = t->anim_list[MONSTER_ANIM_HIT2] = 0;
    t->vars.enemy = &enemy;
    begin();
    port_uncut_spirit_hit(&t->body, ring_data(STRIKE | EXTRACT));
    CHECK(t->body.currentMainState == MONSTER_STATE_GENERALDEATH && t->seen.births == 0);

    MON_GeneralDeathEntry(&t->body);
    CHECK(MON_AnimPlaying(&t->body, MONSTER_ANIM_AGONY));
    CHECK(t->vars.causeOfDeath == MONSTER_CAUSEOFDEATH_SPIRIT);
    CHECK(t->body.xVel == 0 && t->body.yVel == 0);
    CHECK(!(t->vars.mvFlags & 0x400000) && t->seen.hit == 1);  /* the flash only, no burning */
}

/* The Fire and Sunlight deaths share MON_GeneralDeathEntry with the Spirit
 * case (MONSTER.c fixup). They keep Retail's burn: AGONY (a human falls
 * over) and the orange 0x4960 glow with no end. Flag 0x400000 (flames and
 * fading vertices) lasts 10 s, and FALLOVER starts after 2 s. */
static void check_fire_and_sunlight_deaths(void)
{
    static const struct
    {
        const char *name;
        unsigned short damage;
        int cause;
        int human;
    } deaths[] = {
        {"Fire Glyph death keeps its burn", 0x20, MONSTER_CAUSEOFDEATH_FIRE, 0},
        {"Sunlight Glyph death keeps its burn", 0x40, MONSTER_CAUSEOFDEATH_SUN, 0},
        {"a human burnt by the Fire Glyph falls over", 0x20, MONSTER_CAUSEOFDEATH_FIRE, 1},
    };

    for (size_t i = 0; i < sizeof(deaths) / sizeof(deaths[0]); i++)
    {
        reset(deaths[i].name);
        Target *t = dying_target(deaths[i].human ? 8 : 2, 4096, 0);
        unsigned long start = gameTrackerX.currentMaterialTime;

        t->vars.damageType = deaths[i].damage;
        t->body.currentMainState = MONSTER_STATE_GENERALDEATH;
        expect_glow.color = 0x4960;
        expect_glow.time = -1;
        expect_glow.in = 0;
        expect_glow.fade = 0;
        glow_count = 0;
        MON_GeneralDeathEntry(&t->body);
        check_glows(&t->body);
        CHECK(t->vars.mvFlags & 0x400000);
        CHECK(t->vars.causeOfDeath == deaths[i].cause);
        CHECK(MON_AnimPlaying(&t->body, deaths[i].human ? MONSTER_ANIM_FALLOVER : MONSTER_ANIM_AGONY));
        CHECK(t->vars.generalTimer == start + 2000 && t->vars.effectTimer == start + 10000);
    }
    expect_glow.color = PORT_SPIRIT_COLOR;
    expect_glow.time = 70;
    expect_glow.in = 10;
    expect_glow.fade = 20;
}

static VAnim *switched[3];
static int switch_calls;
/* the Sound Glyph's cast step (string animation 4) */
static VAnim sound_pose = {.anim0 = 179, .anim1 = 179, .anim2 = 179, .frames = 15, .mode = 1};
static SAnim sound = {.anim = &sound_pose, .mode = 1, .speedAdjust = 4096};

void razSwitchVAnim(Instance *instance, int section, VAnim *vAnim, int frame, int frames)
{
    CHECK(instance == &player && section >= 0 && section < 3 && frame == -1 && frames == -1);
    switched[section] = vAnim;
    switch_calls++;
}

/* The Spirit cast (RAZIEL.c fixup): keylist 230, April's cast, with April's
 * 4 interpolation frames, then the Sunlight Glyph's last step (keylist 37,
 * with sfx 24). Raziel is switched to the first step as
 * razSwitchStringAnimation switches him. Without keylist 230, the Spirit
 * Glyph is off. */
static void check_cast_steps(void)
{
    VAnim sunlight_poses[4] = {{.anim0 = 111}, {.anim0 = 206}, {.anim0 = 208}, {.anim0 = 37, .anim1 = 37, .anim2 = 37}};
    SAnim sunlight[4] = {
        {.anim = &sunlight_poses[0], .nextAnim = &sunlight[1], .mode = 1, .speedAdjust = 4072},
        {.anim = &sunlight_poses[1], .nextAnim = &sunlight[2], .mode = 2, .data = 15, .speedAdjust = 4096},
        {.anim = &sunlight_poses[2], .nextAnim = &sunlight[3], .mode = 2, .data = 20, .speedAdjust = 4096},
        {.anim = &sunlight_poses[3], .mode = 1, .speedAdjust = 4096},
    };
    SAnim *steps;

    reset("April's Spirit cast");
    player.anim.sectionCount = 3;
    player.anim.section[0].speedAdjustment = 1000;
    switch_calls = 0;
    steps = port_uncut_spirit_cast(&player, &sound, &sunlight[0]);
    CHECK(steps != &sound && steps->mode == 1 && steps->speedAdjust == 4096);
    CHECK(steps->anim->anim0 == 230 && steps->anim->anim1 == 230 && steps->anim->anim2 == 230);
    CHECK(steps->anim->frames == 4 && steps->anim->mode == 1 && steps->anim->frame == 0);
    CHECK(switch_calls == 3 && switched[0] == steps->anim && switched[1] == steps->anim && switched[2] == steps->anim);
    CHECK(player.anim.section[0].speedAdjustment == 4096);
    CHECK(steps->nextAnim == &sunlight[3] && sound.nextAnim == NULL && sunlight[3].nextAnim == NULL);

    for (int off = 0; off < 2; off++)
    {
        reset(off ? "no keylist 230: the Spirit Glyph is off" : "ordinary Sound Glyph cast with Spirit disabled");
        if (off)
        {
            player_object.numAnims = 230;
            CHECK(port_uncut_glyphs() == 7 && port_uncut_spirit_ability() == 0);
        }
        else
        {
            enabled = 0;
        }
        switch_calls = 0;
        CHECK(port_uncut_spirit_cast(&player, &sound, &sunlight[0]) == &sound && sound.nextAnim == NULL);
        CHECK(switch_calls == 3 && switched[0] == &sound_pose && switched[2] == &sound_pose);
    }
}

/* At the ring trigger, the rest of the cast keylist slows so that it ends as
 * the souls arrive. April's last 2868 units take 1529 ms, at 2561 of 4096.
 * Raziel keeps moving, and the next step (keylist 37) gets its own speed.
 * At 30 FPS and 60 FPS, the keylist ends in the frame the souls arrive. */
static void check_cast_slowdown(void)
{
    VAnim end_pose = {.anim0 = 37, .anim1 = 37, .anim2 = 37, .mode = 1};
    SAnim end = {.anim = &end_pose, .mode = 1, .speedAdjust = 4096};
    static const struct
    {
        const char *name;
        int step;
    } casts[] = {
        {"April's cast slows after the trigger, 30 FPS", 100},
        {"April's cast slows after the trigger, 60 FPS", 50},
    };

    for (size_t c = 0; c < sizeof(casts) / sizeof(casts[0]); c++)
    {
        G2AnimKeylist *k = &april_keylist;
        G2AnimSection *section = &player.anim.section[0];
        int duration = (k->keyCount - 1) * k->timePerKey + k->s0TailTime;
        int clock;

        reset(casts[c].name);
        player.anim.sectionCount = 1;
        port_uncut_spirit_cast(&player, &sound, &end);
        section->keylistID = 230;
        section->keylist = k;
        for (clock = casts[c].step; trigger_calls == 0; clock += casts[c].step)
        {
            G2AnimSection_AdvanceOverInterval(section, (short)casts[c].step);
        }
        CHECK(clock - casts[c].step >= 5800 && clock - 2 * casts[c].step < 5800);
        gameTrackerX.currentMaterialTime = (unsigned long)(clock - casts[c].step) / 3;
        _GlyphGenericProcess(&glyph, 0, 0);
        CHECK(fx_blastring != NULL);
        CHECK(section->speedAdjustment == (duration - section->elapsedTime) * 4096 / (3 * (RING_MS + 67)));
        CHECK(section->speedAdjustment == 2561);

        /* the rest takes the souls' time, at game time from the trigger */
        for (now = 0; done_calls == 0; now += casts[c].step)
        {
            G2AnimSection_AdvanceOverInterval(section, (short)casts[c].step);
        }
        CHECK(now >= 3 * (RING_MS + 67) && now - casts[c].step < 3 * (RING_MS + 67) + casts[c].step);
        CHECK(section->elapsedTime == duration - 1);
    }
}

/* The ring's first sweep strikes every monster and human inside it: the
 * green flash and the death state at once, and no soul yet. As the ring
 * closes, it draws out the soul of each one it passes. A strike again, or a
 * pass over a body another glyph killed, does nothing. */
static void check_strike_then_extract(void)
{
    reset("the ring strikes at its start and extracts as it passes");
    Target *far = target(0, 2, 4096, 9000, 0);
    Target *near = target(1, 2, 4096, 1000, 0);
    Target *outside = target(2, 2, 4096, 11300, 0);
    Target *burnt = target(3, 2, 4096, 5000, 0);
    long strike;

    begin();
    advance(TRIGGER + 100, 4096);  /* the monsters handle the queued strikes */
    for (int i = 0; i < 2; i++)
    {
        CHECK(targets[i].seen.posts == 1 && targets[i].seen.hit == 1 && targets[i].seen.births == 0);
        CHECK(targets[i].body.currentMainState == MONSTER_STATE_GENERALDEATH && targets[i].vars.damageType == 0x800);
    }
    CHECK(outside->seen.posts == 0 && outside->body.currentMainState == MONSTER_STATE_IDLE);

    /* a body another glyph killed is struck again or passed: nothing */
    CHECK(burnt->seen.hit == 1);
    burnt->vars.damageType = 0x40;
    port_uncut_spirit_hit(&burnt->body, ring_data(STRIKE | EXTRACT));
    CHECK(burnt->seen.hit == 1 && burnt->seen.births == 0);

    /* another strike changes nothing */
    strike = ring_data(STRIKE);
    port_uncut_spirit_hit(&near->body, strike);
    CHECK(near->seen.hit == 1 && near->seen.births == 0);

    /* the ring passes the far one first (9000 at about 0.4 s) */
    advance(TRIGGER + 3 * 500, 4096);
    advance(TRIGGER + 3 * 500 + 100, 4096);  /* the monster handles the queued extraction */
    CHECK(far->seen.births == 1 && near->seen.births == 0 && far->seen.posts == 2);
    for (int clock = TRIGGER + 3 * 500 + 200; clock < ARRIVAL - 3; clock += 100)
    {
        advance(clock, 4096);
    }
    advance(ARRIVAL - 3, 4096);
    CHECK(near->seen.births == 1 && near->seen.posts == 2 && burnt->seen.births == 0);
    advance(ARRIVAL, 4096);
    CHECK(far->seen.absorbed == 1 && near->seen.absorbed == 1 && burnt->seen.absorbed == 0);
    CHECK(outside->seen.posts == 0);
}

/* The ring strikes the victim at its start: AGONY. The victim falls over
 * at the first AGONY loop point, not when its soul reaches Raziel. FALLOVER
 * turns its spheres off, and the victim is dead when FALLOVER ends. The ring
 * draws out the soul of a writhing or falling body as it passes
 * (MON_GeneralDeath's queue, MONSTER.c fixup). */
static void check_fall_at_loop_point(void)
{
    for (int early = 0; early < 2; early++)
    {
        reset(early ? "a Spirit victim falls at its loop point before the ring passes"
                    : "a Spirit victim writhes until its loop point, its soul drawn out");
        Target *t = dying_target(2, 4096, 3000);
        HSphere sphere = {.id = 8};
        HPrim primitive = {.hpFlags = 1, .type = 1, .data.hsphere = &sphere};
        HModel collision = {.numHPrims = 1, .hPrimList = &primitive};
        int clock;

        t->vars.mvFlags |= 0x8000;  /* body spheres on */
        t->body.hModelList = &collision;
        begin();
        advance(TRIGGER + 100, 4096);  /* the monster handles the queued strike */
        CHECK(t->body.currentMainState == MONSTER_STATE_GENERALDEATH && t->seen.births == 0);
        MON_GeneralDeathEntry(&t->body);
        CHECK(MON_AnimPlaying(&t->body, MONSTER_ANIM_AGONY));
        CHECK(t->vars.generalTimer == MON_GetTime(&t->body));

        advance(TRIGGER + 200, 4096);
        CHECK(MON_AnimPlaying(&t->body, MONSTER_ANIM_AGONY) && (primitive.hpFlags & 1));
        if (early)
        {
            t->body.flags2 |= 0x2;  /* the agony loop ended */
            advance(TRIGGER + 300, 4096);
            t->body.flags2 &= ~0x2;
            CHECK(MON_AnimPlaying(&t->body, MONSTER_ANIM_FALLOVER) && !(primitive.hpFlags & 1));
        }

        for (clock = TRIGGER + 400; clock < ARRIVAL - 3; clock += 100)
        {
            advance(clock, 4096);
        }
        advance(ARRIVAL - 3, 4096);
        CHECK(t->seen.posts == 2 && t->seen.births == 1 && t->seen.absorbed == 0);
        advance(ARRIVAL, 4096);
        CHECK(t->seen.absorbed == 1 && t->body.currentMainState == MONSTER_STATE_GENERALDEATH);
        if (!early)
        {
            /* no fall at the soul's arrival */
            CHECK(MON_AnimPlaying(&t->body, MONSTER_ANIM_AGONY) && (primitive.hpFlags & 1));
            t->body.flags2 |= 0x2;  /* the agony loop ended */
            advance(ARRIVAL + 30, 4096);
            t->body.flags2 &= ~0x2;
            CHECK(MON_AnimPlaying(&t->body, MONSTER_ANIM_FALLOVER) && !(primitive.hpFlags & 1));
        }

        t->body.flags2 |= 0x10;  /* FALLOVER ended */
        advance(ARRIVAL + 60, 4096);
        CHECK(t->body.currentMainState == MONSTER_STATE_DEAD);
    }
}

/* Ronin's object sounds (Retail ronin.drm): a one-shot, then three
 * burning-only periodic sounds. The flames (sfx 46) start at once and the
 * scream (sfx 111) after 10 ticks. */
static unsigned char ronin_sounds[4 + 16 + 3 * 20];

static void make_ronin_sounds(void)
{
    static const struct
    {
        int flags;
        int pitch;
        int variation;
        int volume;
        int delay;
        int sfx;
    } periodic[3] = {{0x80, -300, 40, 85, 0, 46}, {0x80, -140, 30, 115, 10, 111}, {0x80, -440, 40, 85, 0, 46}};
    unsigned char *p = ronin_sounds;
    int i;

    memset(ronin_sounds, 0, sizeof(ronin_sounds));
    *p++ = 190;
    *p++ = 239;
    *p++ = 4;
    p++;
    p[0] = 2;  /* one-shot: 14 bytes, then its sfx */
    p[1] = 1;
    p[10] = 120;
    p[14] = 111;
    p += 16;
    for (i = 0; i < 3; i++, p += 20)
    {
        ObjectPeriodicSound *sound = (ObjectPeriodicSound *)p;

        sound->numSfxIDs = 1;
        sound->flags = (unsigned char)periodic[i].flags;
        sound->minVolDistance = 13000;
        sound->pitch = (short)periodic[i].pitch;
        sound->pitchVariation = (unsigned short)periodic[i].variation;
        sound->maxVolume = (unsigned char)periodic[i].volume;
        sound->initialDelay = (unsigned char)periodic[i].delay;
        ((unsigned short *)&sound[1])[0] = (unsigned short)periodic[i].sfx;
    }
}

/* A Spirit victim screams as a burning one does, without the flames. It
 * plays its object's burning-only scream one time, 10 ticks (333 ms) after
 * the strike, with its pitch, volume and range. An object without sounds
 * does not scream. A victim that the Sunlight Glyph kills again burns and
 * screams as in Retail. */
static void check_scream(void)
{
    static const char *const names[] = {
        "a Spirit victim screams 333 ms after the strike, without the flames",
        "no scream for an object without object sounds",
        "a victim burnt during its agony gets no Spirit scream",
    };

    for (int variant = 0; variant < 3; variant++)
    {
        reset(names[variant]);
        Target *t = dying_target(2, 4096, 3000);
        unsigned long struck;

        make_ronin_sounds();
        monster_object.soundData = ronin_sounds;
        monster_object.oflags2 = (variant == 1) ? 0 : 0x4;
        begin();
        advance(TRIGGER + 100, 4096);  /* the monster handles the queued strike */
        MON_GeneralDeathEntry(&t->body);
        struck = MON_GetTime(&t->body);
        if (variant == 2)
        {
            t->vars.causeOfDeath = MONSTER_CAUSEOFDEATH_SUN;
        }

        advance(3 * (int)(struck + 333) - 3, 4096);
        CHECK(heard.calls == 0);
        advance(3 * (int)(struck + 333), 4096);
        if (variant != 0)
        {
            CHECK(heard.calls == 0);
            continue;
        }
        CHECK(heard.calls == 1 && heard.sfx == 111 && heard.at == &t->body.position);
        CHECK(heard.pitch > -170 && heard.pitch <= -110 && heard.volume == 115 && heard.range == 13000);
        for (int clock = 3 * (int)(struck + 333) + 100; clock < SPIRIT_DONE; clock += 100)
        {
            advance(clock, 4096);
        }
        CHECK(heard.calls == 1);
    }
}

/* The menu's slots put the Spirit Glyph between the Sunlight (6) and plane
 * shift (7) glyphs. The test checks the step left and right with its wrap,
 * and July's seven slots with the Spirit Glyph off. Raziel knows it once he
 * knows glyphs 1 to 7 (a cheat code's glyph counts). Until then its slot
 * shows the dot of an unknown glyph. */
static void check_menu_and_unlock(void)
{
    static const int order[8] = {1, 2, 3, 4, 5, 6, 8, 7};

    reset("the Spirit Glyph's slot is between Sunlight and plane shift");
    CHECK(port_uncut_glyphs() == 8 && port_uncut_glyph_step() == 512);
    for (int slot = 0; slot < 8; slot++)
    {
        int left = order[(slot + 1) % 8];
        int right = order[(slot + 7) % 8];

        CHECK(port_uncut_slot_glyph(slot) == order[slot] && port_uncut_glyph_rotation(order[slot]) == slot * 512);
        CHECK(port_uncut_glyph_turn(order[slot], 1) == left && port_uncut_glyph_turn(order[slot], -1) == right);
    }

    reset("July's seven slots with the Spirit Glyph off");
    enabled = 0;
    CHECK(port_uncut_glyphs() == 7 && port_uncut_glyph_step() == 585);
    for (int glyph = 1; glyph <= 7; glyph++)
    {
        CHECK(port_uncut_slot_glyph(glyph - 1) == glyph && port_uncut_glyph_rotation(glyph) == (glyph - 1) * 585);
        CHECK(port_uncut_glyph_turn(glyph, 1) == glyph % 7 + 1);
    }

    reset("the Spirit Glyph is known once glyphs 1 to 7 are");
    CHECK(port_uncut_spirit_ability() == (1 << 25));
    for (int glyph = 1; glyph <= 7; glyph++)
    {
        abilities = 0x1FC0000 & ~(1UL << (glyph + 17));
        CHECK(port_uncut_spirit_ability() == 0 && port_uncut_glyphs() == 8);
        debugRazielFlags3 = 1UL << (glyph + 17);  /* the glyph's cheat code */
        CHECK(port_uncut_spirit_ability() == (1 << 25));
        debugRazielFlags3 = 0;
    }
    abilities = 0;
    CHECK(port_uncut_spirit_ability() == 0 && port_uncut_slot_glyph(6) == 8);
}

/* A swimming Aluka (mvFlags 0x400) has its own death state
 * (ALUKA_GeneralDeathEntry, ALUKA_GeneralDeath). A Spirit victim in water
 * writhes in SWIMAGONY and screams. The ring draws out its soul as it
 * passes, and the victim plays SWIMDEATH at the first loop point. A
 * swimming Aluka that other damage kills keeps Retail's SWIMDEATH. */
static void check_swimming_aluka(void)
{
    static AlukaAttributes tune;
    static AlukaVars swim;
    static char aux[ALUKA_ANIM_SWIMDEATH + 1];

    for (int spirit = 1; spirit >= 0; spirit--)
    {
        reset(spirit ? "a swimming Aluka writhes, screams and gives its soul to the Spirit ring"
                     : "a swimming Aluka that other damage kills keeps its swim death");
        Target *t = dying_target(2, 4096, 3000);
        unsigned long struck;
        int clock;

        memset(aux, -1, sizeof(aux));
        aux[ALUKA_ANIM_SWIMAGONY] = 1;
        aux[ALUKA_ANIM_SWIMDEATH] = 2;
        t->attributes.auxAnimList = aux;
        t->attributes.tunData = &tune;
        t->vars.extraVars = &swim;
        t->vars.mvFlags |= 0x400;  /* in water */
        t->death = ALUKA_GeneralDeath;
        make_ronin_sounds();
        monster_object.soundData = ronin_sounds;
        monster_object.oflags2 = 0x4;

        if (!spirit)
        {
            t->vars.damageType = 0x10;
            t->body.currentMainState = MONSTER_STATE_GENERALDEATH;
            ALUKA_GeneralDeathEntry(&t->body);
            CHECK(MON_AnimPlayingFromList(&t->body, aux, ALUKA_ANIM_SWIMDEATH));
            CHECK(t->vars.causeOfDeath == MONSTER_CAUSEOFDEATH_DAMAGE);
            continue;
        }

        begin();
        advance(TRIGGER + 100, 4096);  /* the monster handles the queued strike */
        CHECK(t->body.currentMainState == MONSTER_STATE_GENERALDEATH && t->vars.damageType == 0x800);
        ALUKA_GeneralDeathEntry(&t->body);
        struck = MON_GetTime(&t->body);
        CHECK(MON_AnimPlayingFromList(&t->body, aux, ALUKA_ANIM_SWIMAGONY));
        CHECK(t->vars.causeOfDeath == MONSTER_CAUSEOFDEATH_SPIRIT && t->vars.generalTimer == struck);
        CHECK(!(t->vars.mvFlags & 0x400000));  /* no burning */

        for (clock = TRIGGER + 200; clock < ARRIVAL - 3; clock += 100)
        {
            advance(clock, 4096);
        }
        advance(ARRIVAL - 3, 4096);
        CHECK(heard.calls == 1 && heard.sfx == 111);
        CHECK(t->seen.posts == 2 && t->seen.births == 1 && t->seen.absorbed == 0);
        advance(ARRIVAL, 4096);
        CHECK(t->seen.absorbed == 1 && Raziel.HitPoints == 120000);
        CHECK(MON_AnimPlayingFromList(&t->body, aux, ALUKA_ANIM_SWIMAGONY));

        t->body.flags2 |= 0x2;  /* the agony loop ended */
        advance(ARRIVAL + 30, 4096);
        t->body.flags2 &= ~0x2;
        CHECK(MON_AnimPlayingFromList(&t->body, aux, ALUKA_ANIM_SWIMDEATH));
        CHECK(t->body.currentMainState == MONSTER_STATE_GENERALDEATH);

        t->body.flags2 |= 0x10;  /* SWIMDEATH ended */
        advance(ARRIVAL + 60, 4096);
        CHECK(t->body.currentMainState == MONSTER_STATE_DEAD && heard.calls == 1);
    }
}

static void check_long_step(void)
{
    reset("large step spans several ring crossings");
    Target *a = target(0, 2, 4096, 8800, 0);
    Target *b = target(1, 2, 4096, 7300, 0);
    begin();
    /* 18 ticks in one step, past the FX catch-up limit: the ring passes
     * both targets (veclen2 8457 and 7015) and closes to 6221. */
    advance(TRIGGER + 1800, 18 * 4096);
    CHECK(a->seen.posts == 2 && b->seen.posts == 2);
    advance(TRIGGER + 1900, 4096);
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
    port_uncut_spirit_hit(&t->body, ring_data(STRIKE | EXTRACT));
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
    check_ring_speed();
    check_other_glyph_rings();
    check_cast_steps();
    check_cast_slowdown();
    check_strike_then_extract();
    check_moving_crossing();
    check_dead_body_and_health_cap();
    check_no_new_entitlement();
    check_interruption();
    check_absorption_collision();
    check_death_animation();
    check_fall_at_loop_point();
    check_scream();
    check_swimming_aluka();
    check_menu_and_unlock();
    check_fire_and_sunlight_deaths();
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
    /* the Stone Glyph's cast shakes the camera */
    CHECK(camera == &theCamera && shake == 60 && scale == 2048 && strcmp(scenario, "other glyphs' rings are Retail's") == 0);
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

/* Raziel's cast keylists: 179, and 230 when his object has it. */
G2AnimKeylist *G2Instance_GetKeylist(Instance *instance, int id)
{
    CHECK(instance == &player && (id == 179 || (id == 230 && player_object.numAnims > 230)) && "body animation assets");
    return (id == 179) ? &keylist : spirit_keylist;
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
    CHECK(!enabled && instance == &targets[0].soul && enemy == &player);
    return NULL;
}

void MON_DefaultMessageHandler(Instance *instance, Message *message)
{
    CHECK(!enabled && instance == &targets[0].soul && message->ID == 0x1000008);
}

void PHYSICS_CheckLineInWorld(Instance *instance, PCollideInfo *info)
{
    (void)instance; (void)info;
    CHECK(0 && "world collision");
}

void PIPE3D_InvertTransform(MATRIX *target, MATRIX *source)
{
    (void)target; (void)source;
    CHECK(0 && "mesh collision");
}

long COLLIDE_IntersectLineAndPlane_S(SVector *point, Position *old, Position *pos, SVector *normal, long z)
{
    (void)point; (void)old; (void)pos; (void)normal; (void)z;
    CHECK(0 && "mesh collision");
    return 0;
}

void COLLIDE_NearestPointOnPlane_S(SVector *point, SVector *normal, long z, Position *pos)
{
    (void)point; (void)normal; (void)z; (void)pos;
    CHECK(0 && "mesh collision");
}

int COLLIDE_NearestPointOnLine_S(SVector *point, SVECTOR *old, SVECTOR *next, Position *pos)
{
    (void)point; (void)old; (void)next; (void)pos;
    CHECK(0 && "mesh collision");
    return 0;
}

void INSTANCE_UnlinkFromParent(Instance *instance)
{
    (void)instance;
    CHECK(0 && "victim held by Raziel");
}

int PhysicsCheckGravity(Instance *instance, intptr_t data, short mode)
{
    (void)instance; (void)data; (void)mode;
    CHECK(0 && "swimming victim");
    return 0;
}

/* The ordinary death of an aware victim flinches away from its enemy. */
long PHYSICS_FindAFromDAndT(long d, long t)
{
    (void)d; (void)t;
    CHECK(0 && "melee knockback");
    return 0;
}

long PHYSICS_FindVFromAAndD(long a, long d)
{
    (void)a; (void)d;
    CHECK(0 && "melee knockback");
    return 0;
}

void PHYSICS_SetVAndAFromRot(Instance *instance, Rotation *rot, long v, long a)
{
    (void)instance; (void)rot; (void)v; (void)a;
    CHECK(0 && "melee knockback");
}

void PhysicsMove(Instance *instance, Position *position, long delta)
{
    CHECK(instance == &targets[0].soul && position == &instance->position && delta == 4096);
    CHECK(!enabled || strcmp(scenario, "ordinary soul suction state") == 0);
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
