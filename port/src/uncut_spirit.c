/*
 * -uncut: the Spirit Glyph, from the April 14, 1999 prototype.
 *
 * April's glyph menu has eight glyphs; the Spirit Glyph is the one July no
 * longer has. Cast, it calls up a green ring well away from Raziel that
 * closes in on him, drawing out the souls of the monsters and humans it hits.
 * With -uncut it comes back as the eighth glyph of the menu (after the plane
 * shift glyph), with April's ring and automatic soul extraction
 * (GLYPH.c, MONMSG.c and FX.c fixups):
 *
 *  - the menu turns in eighths of a circle instead of sevenths;
 *  - it is always known (the debug menu's Cut Content page can turn it
 *    off); like the other glyphs, it can only be cast in the
 *    material realm and out of water;
 *  - it costs no mana, as all of April's glyphs;
 *  - Raziel casts it with the Sound Glyph's motions, without its sound
 *    (April used one cast animation for all glyphs; July has one per
 *    glyph);
 *  - its icon is the icon sheet's eighth cell. On the July disc that is an
 *    unused swirl; tools/uncut_spirit_icon.py copies April's Spirit Glyph
 *    icon there, into the mods folder.
 *
 * Glyph numbers here are July's (1 Force ... 7 plane shift); the Spirit
 * Glyph is 8, posts 0x80008 to Raziel, and its ring 0x80008 to monsters.
 */
#include "uncut_spirit.h"
#include "Game/G2/ANMG2ILF.h"
#include "Game/INSTANCE.h"
#include "Game/MONSTER/MONLIB.h"
#include "Game/MONSTER/MONTABLE.h"
#include "Game/GAMEPAD.h"
#include "Game/RAZIEL/RAZLIB.h"
#include "Game/SAVEINFO.h"
#include "Game/SOUND.h"
#include "Game/STATE.h"

#include <stdio.h>

extern GameTracker gameTrackerX;
void GainHealth(int data);

int port_has_flag(const char *name);  /* pc_main.c */

#define SPIRIT_GLYPH    8
#define SPIRIT_ABILITY  (1 << (SPIRIT_GLYPH + 17))
#define SPIRIT_COST     0

int port_cut_spirit_on(void);  /* uncut_content.c: the debug menu's switch */

static int uncut = -1;

static int uncut_flag(void)
{
    if (uncut < 0)
    {
        uncut = port_has_flag("-uncut");

        if (uncut)
        {
            printf("[rewraithed] -uncut: the Spirit Glyph (glyph menu, after the plane shift glyph)\n");
        }
    }

    return uncut;
}

static int spirit_enabled(void)
{
    return uncut_flag() && port_cut_spirit_on();
}

/* glyphs in the menu, and the turn from one to the next */
int port_uncut_glyphs(void)
{
    return spirit_enabled() ? SPIRIT_GLYPH : 7;
}

int port_uncut_glyph_step(void)
{
    return spirit_enabled() ? (4096 / SPIRIT_GLYPH) : 585;
}

/* the Spirit Glyph's bit among Raziel's glyphs: known (_GlyphIsGlyphSet)
 * and, before the realm and water leave only the plane shift glyph, usable
 * (queryGlyphStatus) */
long port_uncut_spirit_ability(void)
{
    return spirit_enabled() ? SPIRIT_ABILITY : 0;
}

int port_uncut_spirit_cost(void)
{
    return SPIRIT_COST;
}

/* String animation 4 is a single, non-looping keylist (179) in both games.
 * Effect 8 triggers the vortex at 3840 of 6000 animation units. Close four
 * nominal simulation ticks before DONE: two for the monster message and
 * newborn soul to be processed, and two for the final flight sample. */
enum
{
    SPIRIT_CAST_ANIM = 179,
    SPIRIT_RING_MARGIN = 400,
    SPIRIT_SOUL_MARGIN = 200,
    SPIRIT_SUCTION_SEGMENT = 15,
};

/* Unused MonsterVars.auxFlags bit, only set on a body whose soul was
 * collected before corpse cleanup. It survives a save during death. */
#define SPIRIT_COLLECTED 0x04000000UL
#define SPIRIT_FLIGHT    0x02000000UL

/* Only the SOUL_SoulSuck state inspects these timers for a Spirit soul.
 * A nonzero cast serial does not survive streaming out: souls use the
 * original non-saveable flag and their bodies retain the normal fallback. */
static struct
{
    unsigned long serial;
    long player_id;
    int start;
    int ring_end;
    int soul_end;
    int feedback;
} cast;

static int spirit_cast_time(void)
{
    Instance *player = gameTrackerX.playerInstance;

    if (cast.player_id == 0 || player == NULL || player->instanceID != cast.player_id ||
        !spirit_enabled() || gameTrackerX.gameData.asmData.MorphType != 0 ||
        gameTrackerX.gameData.asmData.MorphTime != 1000 ||
        player->anim.section[0].keylistID != SPIRIT_CAST_ANIM)
    {
        return -1;
    }

    return player->anim.section[0].elapsedTime;
}

void port_uncut_spirit_begin(void)
{
    Instance *player = gameTrackerX.playerInstance;
    G2AnimSection *section;
    int duration;

    port_uncut_spirit_end();
    if (player == NULL || !spirit_enabled())
    {
        return;
    }

    section = &player->anim.section[0];
    if (section->keylistID != SPIRIT_CAST_ANIM || section->keylist == NULL)
    {
        return;
    }

    duration = G2AnimKeylist_GetDuration(section->keylist);
    cast.start = section->elapsedTime;
    cast.ring_end = duration - SPIRIT_RING_MARGIN;
    cast.soul_end = duration - SPIRIT_SOUL_MARGIN;
    if (cast.start < cast.ring_end)
    {
        if (++cast.serial == 0)
        {
            ++cast.serial;
        }

        cast.player_id = player->instanceID;
        cast.feedback = 0;
    }
}

void port_uncut_spirit_end(void)
{
    cast.player_id = 0;
}

long port_uncut_spirit_cast_id(void)
{
    return (long)cast.serial;
}

/* Fit the original ring's decelerating profile into the cast window.
 * The old ring covers its range in about 72 original ticks at -256 units
 * per tick and +3 units per tick squared. Evaluate that curve at a
 * normalized animation time, so it is independent of the FX catch-up cap. */
int port_uncut_spirit_radius(void)
{
    int elapsed = spirit_cast_time();
    int progress;
    long long swept;

    if (elapsed < cast.start)
    {
        return -1;
    }
    if (elapsed >= cast.ring_end)
    {
        return 0;
    }

    progress = ((elapsed - cast.start) * 4096) / (cast.ring_end - cast.start);
    swept = (long long)progress * (512 * 4096 - 216 * progress);
    return PORT_SPIRIT_RADIUS * 4096 - (int)((PORT_SPIRIT_RADIUS * swept) / (296 * 4096));
}

static int spirit_human(const Instance *instance)
{
    return ((const MonsterAttributes *)instance->data)->whatAmI & 0x8;
}

/* The ring reached a living monster or human. Keep the normal death state
 * and birth a linked soul before the body's death animation completes. */
void port_uncut_spirit_hit(Instance *instance, long cast_id)
{
    /* GeneralDeath reads the last hit for knockback. */
    static evMonsterHitData hit = {NULL, NULL, 100, 10, 0};
    MonsterVars *mv = (MonsterVars *)instance->extraData;
    evFXHitData data;
    void (*damageEffect)(Instance *instance, evFXHitData *data);
    Instance *soul;
    MonsterVars *soul_vars;
    int elapsed = spirit_cast_time();

    if (elapsed < cast.start || (unsigned long)cast_id != cast.serial ||
        mv == NULL || (instance->flags & 0x20) || (mv->mvFlags & 0x200) ||
        instance->currentMainState == MONSTER_STATE_GENERALDEATH ||
        instance->currentMainState == MONSTER_STATE_DEAD ||
        instance->currentMainState == MONSTER_STATE_IMPALEDEATH ||
        instance->currentMainState == MONSTER_STATE_TERRAINIMPALEDEATH)
    {
        return;
    }

    hit.sender = gameTrackerX.playerInstance;
    MON_SetFXHitData(instance, &data, 0x800, 1);
    damageEffect = (void (*)(Instance *, evFXHitData *))MONTABLE_GetDamageEffectFunc(instance);
    if (damageEffect != NULL)
    {
        damageEffect(instance, &data);
    }

    mv->damageType = 0x800;
    mv->messageData = &hit;
    MON_SwitchState(instance, MONSTER_STATE_GENERALDEATH);

    /* Scripted links and a failed allocation are left to the normal death
     * path. Use the same energy as HUMAN_DeadEntry for a human's soul. */
    if (mv->soulID != 0 || mv->soulJuice <= 0 || (spirit_human(instance) && mv->soulJuice < 4))
    {
        return;
    }

    MON_BirthSoul(instance, 1);
    if (mv->soulID == 0)
    {
        return;
    }

    soul = INSTANCE_Find(mv->soulID);
    if (soul == NULL)
    {
        mv->soulID = 0;
        return;
    }

    soul_vars = (MonsterVars *)soul->extraData;
    if (spirit_human(instance))
    {
        soul_vars->soulJuice /= 4;
        if (soul_vars->soulJuice > 4096)
        {
            soul_vars->soulJuice = 4096;
        }
    }

    MON_SwitchState(soul, MONSTER_STATE_GRABBED);
    soul_vars->auxFlags |= SPIRIT_FLIGHT;
    soul_vars->generalTimer = cast.serial;
    soul_vars->generalTimer2 = elapsed;
    soul->flags2 |= 0x80;  /* keep far souls processing during flight */
}

int port_uncut_spirit_body_collected(Instance *instance)
{
    return (((MonsterVars *)instance->extraData)->auxFlags & SPIRIT_COLLECTED) != 0;
}

void port_uncut_spirit_body_cleanup(Instance *instance)
{
    MonsterVars *mv = (MonsterVars *)instance->extraData;

    if ((mv->auxFlags & SPIRIT_COLLECTED) && (mv->mvFlags & 0x200))
    {
        mv->auxFlags &= ~SPIRIT_COLLECTED;

        /* HUMAN_DeadEntry already owns its corpse's fade and mana roll. */
        if (!spirit_human(instance))
        {
            MON_SoulSucked(instance);
        }
    }
}

static short spirit_advance_axis(short from, short to, int step, int remaining)
{
    return (short)(from + ((long long)(to - from) * step) / remaining);
}

int port_uncut_spirit_soul(Instance *instance)
{
    MonsterVars *mv = (MonsterVars *)instance->extraData;
    Instance *player = gameTrackerX.playerInstance;
    Instance *body;
    int elapsed;
    int previous;
    Position destination;

    /* The ordinary suction state also serves Sluagh. Only the newly born
     * souls marked by this glyph use the timed flight. */
    if (!(mv->auxFlags & SPIRIT_FLIGHT))
    {
        return 0;
    }

    PurgeMessageQueue(&mv->messageQueue);
    if (gameTrackerX.timeMult == 0 || gameTrackerX.gameMode == 6 || (gameTrackerX.streamFlags & 0x100000))
    {
        return 1;
    }

    elapsed = spirit_cast_time();
    previous = (int)mv->generalTimer2;
    if (mv->generalTimer != cast.serial)
    {
        elapsed = -1;
    }
    if (elapsed >= previous)
    {
        int remaining = cast.soul_end - previous;
        int step = elapsed - previous;

        destination = player->position;
        if (player->matrix != NULL && player->anim.modelData != NULL &&
            player->anim.modelData->numSegments > SPIRIT_SUCTION_SEGMENT)
        {
            const MATRIX *mouth = &player->matrix[SPIRIT_SUCTION_SEGMENT];
            destination.x = (short)mouth->t[0];
            destination.y = (short)mouth->t[1];
            destination.z = (short)mouth->t[2];
        }

        /* Move by the fraction of time spent since the previous sample.
         * Resolve the final step exactly, even after a long frame or when
         * an impact arrives with no remaining time. */
        if (remaining > step)
        {
            instance->position.x = spirit_advance_axis(instance->position.x, destination.x, step, remaining);
            instance->position.y = spirit_advance_axis(instance->position.y, destination.y, step, remaining);
            instance->position.z = spirit_advance_axis(instance->position.z, destination.z, step, remaining);
            mv->generalTimer2 = elapsed;
            return 1;
        }

        instance->position = destination;
    }

    instance->flags2 &= ~0x80;
    mv->auxFlags &= ~SPIRIT_FLIGHT;
    mv->generalTimer = 0;
    body = INSTANCE_Find(mv->soulID);
    if (body != NULL && !(body->flags & 0x20) && body->extraData != NULL &&
        ((MonsterVars *)body->extraData)->soulID == instance->introUniqueID)
    {
        MonsterVars *body_vars = (MonsterVars *)body->extraData;

        if (elapsed < previous)
        {
            /* Cast ended or changed plane. Release the ordinary linked soul. */
            MON_SwitchState(instance, MONSTER_STATE_IDLE);
            return 1;
        }

        body_vars->soulJuice = 0;
        body_vars->soulID = 0;
        body_vars->auxFlags |= SPIRIT_COLLECTED;
        port_uncut_spirit_body_cleanup(body);

        /* The ordinary devour messages change Raziel's animation and award
         * energy only in its state. Here use the same health receipt once. */
        if (gameTrackerX.debugFlags2 & 0x800)
        {
            GainHealth(mv->soulJuice);
            razSetPlayerEventHistory(0x1000);
        }

        if (!cast.feedback)
        {
            cast.feedback = 1;
            SOUND_Play3dSound(&instance->position, 8, -0x1C2, 0x50, 0xDAC);
            GAMEPAD_Shock1(0x80, 0x5000);
        }
    }

    SAVE_DeleteInstance(instance);
    MON_KillMonster(instance);
    return 1;
}
