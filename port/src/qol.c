/*
 * Quality-of-life options (the launcher's QoLs window).
 *
 * "Disable respawning enemies in block puzzles": the Zephonim (wallcr)
 * of the block puzzle rooms cathy13, cathy59 and cathy60 come back a few
 * minutes after being killed (their intro data holds command 9, with 130
 * to 200 seconds, MON_ProcessIntro), which makes pushing the blocks around
 * a chore. With the option on, their intros get flag 0x400 as they are
 * brought in, as the editor's levelpatch.py --no-regen writes into a level:
 * MON_KillMonster then marks them dead for good and the regenerator drops
 * them (MONAPI.c). Called at the start of MON_ProcessIntro (fixup).
 */
#include "common.h"
#include "Game/FX.h"
#include "Game/INSTANCE.h"
#include "Game/OBTABLE.h"
#include "Game/PHYSOBS.h"
#include "Game/REAVER.h"
#include "Game/STREAM.h"

#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "port/terrain_light.h"
#include "settings.h"

int port_earlier_areas_on(void);   /* port/src/mod_files.c */
void PHYSOB_EndLighting(Instance *instance, PhysObLight *pLight);
long INSTANCE_Introduced(Intro *intro, short streamUnitID);   /* INSTANCE.c */

static const char *const port_puzzle_units[] = { "cathy13", "cathy59", "cathy60" };

static int port_is_puzzle_unit(long streamUnitID)
{
    Level *level = STREAM_GetLevelWithID(streamUnitID);
    int i;

    if ((level == NULL) || (level->worldName == NULL))
    {
        return 0;
    }

    for (i = 0; i < (int)(sizeof(port_puzzle_units) / sizeof(port_puzzle_units[0])); i++)
    {
        if (_stricmp(level->worldName, port_puzzle_units[i]) == 0)
        {
            return 1;
        }
    }

    return 0;
}

void port_qol_monster_intro(Instance *instance)
{
    if (!port_settings.noPuzzleRespawn || (instance == NULL) || (instance->intro == NULL))
    {
        return;
    }

    if ((_strnicmp(instance->introName, "wallcr", 6) == 0) && port_is_puzzle_unit(instance->birthStreamUnitID))
    {
        instance->intro->flags |= 0x400;
    }
}

/*
 * "Add health and energy rechargers in Underworld": with the option on, a
 * healthr and an eaggotr are placed in under1, the disc's own (nothing is
 * needed in the mods folder): their objects are the same ones pillars1
 * uses, loaded when wanted (STREAM_GetObjectTracker), and their intros are
 * the port's (port_qol_place_chargers), brought in as a level's own are.
 * Like pillars1's own pair, they stay hidden
 * until Kain's scene in pillars1 shows them: that scene (event -6) shows
 * pillars1's pair and adds 1 to variable 2 of pillars1's event 3, which
 * keeps them shown from then on. The Underworld's pair follows that variable,
 * read from pillars1 when it is loaded, else from its saved events.
 */
#include "Game/SAVEINFO.h"
#include "Game/GAMELOOP.h"

#define PILLARS1_AREA       31442   /* pillars1's streamUnitID, its events' areaID */
#define PILLARS1_EVENT      3
#define PILLARS1_EVENT_VAR  2

static int port_is_charger(const char *name)
{
    return (_strnicmp(name, "healthr", 7) == 0) || (_strnicmp(name, "eaggotr", 7) == 0);
}

static int port_in_under1(long streamUnitID)
{
    Level *level = STREAM_GetLevelWithID(streamUnitID);

    return (level != NULL) && (level->worldName != NULL) && (_stricmp(level->worldName, "under1") == 0);
}

/* The two rechargers, as placed in under1 (its own coordinates): beside the
 * hint at (-2807, 729, 100), turned a quarter. The unique IDs are far above
 * the game's (those of a level, and 8192 up for the instances it makes), so
 * no other instance has them; above 8191, a saved one is kept with its own
 * position and flags (SAVE_SaveableInstance) and brought back from there. */
static const struct
{
    const char *name;
    long uniqueID;
    short x, y, z;
} port_chargers[] = {
    { "eaggotr", 32512, -2800, -200, 0 },
    { "healthr", 32513, -2800, -1000, 0 },
};

#define PORT_CHARGERS ((int)(sizeof(port_chargers) / sizeof(port_chargers[0])))

static Intro port_charger_intros[PORT_CHARGERS];
static long port_chargers_unit = -1;    /* under1's unit the intros were made for */
static Level *port_chargers_level;

/* under1, if it is loaded */
static StreamUnit *port_find_under1(void)
{
    int i;

    for (i = 0; i < 16; i++)
    {
        StreamUnit *unit = &StreamTracker.StreamList[i];

        if ((unit->used == 2) && (unit->level != NULL) && (unit->level->worldName != NULL) &&
            (_stricmp(unit->level->worldName, "under1") == 0))
        {
            return unit;
        }
    }

    return NULL;
}

/* where under1's own coordinates are in the world: its hint intro (UniqueID
 * 60, at (-2807, 729, 100) in under1) moved with it; 0 if it is not there */
static int port_under1_offset(Level *level, Position *offset)
{
    long i;

    for (i = 0; i < level->numIntros; i++)
    {
        Intro *intro = &level->introList[i];

        if ((intro->UniqueID == 60) && (_strnicmp(intro->name, "hint", 4) == 0))
        {
            offset->x = intro->position.x + 2807;
            offset->y = intro->position.y - 729;
            offset->z = intro->position.z - 100;
            return 1;
        }
    }

    return 0;
}

/* each frame with the option on: the rechargers are brought into under1
 * while it is loaded, once their objects have loaded */
static void port_qol_place_chargers(void)
{
    StreamUnit *unit = port_find_under1();
    long i;
    int c;

    if (unit == NULL)
    {
        port_chargers_unit = -1;
        port_chargers_level = NULL;
        return;
    }

    /* a level that places its own (a modded under1) is left as it is */
    for (i = 0; i < unit->level->numIntros; i++)
    {
        if (port_is_charger(unit->level->introList[i].name) && (unit->level->introList[i].UniqueID < 8192))
        {
            return;
        }
    }

    if ((port_chargers_unit != unit->StreamUnitID) || (port_chargers_level != unit->level))
    {
        Position offset;

        if (!port_under1_offset(unit->level, &offset))
        {
            return;
        }

        memset(port_charger_intros, 0, sizeof(port_charger_intros));

        for (c = 0; c < PORT_CHARGERS; c++)
        {
            Intro *intro = &port_charger_intros[c];

            snprintf(intro->name, sizeof(intro->name), "%s", port_chargers[c].name);
            intro->UniqueID = port_chargers[c].uniqueID;
            intro->rotation.z = 1024;
            intro->position.x = port_chargers[c].x + offset.x;
            intro->position.y = port_chargers[c].y + offset.y;
            intro->position.z = port_chargers[c].z + offset.z;
            intro->maxRad = 302;
            intro->maxRadSq = 302 * 302;
        }

        port_chargers_unit = unit->StreamUnitID;
        port_chargers_level = unit->level;
    }

    for (c = 0; c < PORT_CHARGERS; c++)
    {
        Intro *intro = &port_charger_intros[c];
        ObjectTracker *tracker;

        if (INSTANCE_Introduced(intro, (short)unit->StreamUnitID))
        {
            continue;
        }

        /* starts loading the object if it is not loaded */
        tracker = STREAM_GetObjectTracker(intro->name);

        if ((tracker != NULL) && (tracker->objectStatus == OBJECTTRACKER_USED) &&
            (INSTANCE_IntroduceInstance(intro, (short)unit->StreamUnitID) != NULL))
        {
            printf("[rewraithed] QoLs: %s placed in under1 at (%d, %d, %d)\n", intro->name,
                intro->position.x, intro->position.y, intro->position.z);
        }
    }
}

/* a variable of an event, of the unit while it is loaded, else as it is saved */
int port_event_variable(long area, int number, int variable)
{
    Level *level = STREAM_GetLevelWithID(area);
    SavedBasic *saved;
    long i;

    if ((level != NULL) && (level->PuzzleInstances != NULL))
    {
        for (i = 0; i < level->PuzzleInstances->numPuzzles; i++)
        {
            Event *event = level->PuzzleInstances->eventInstances[i];

            if (event->eventNumber == number)
            {
                return event->eventVariables[variable];
            }
        }
    }

    saved = SAVE_GetSavedEvent(area, number);

    if (saved == NULL)
    {
        return 0;
    }

    if (saved->savedID == SAVED_ID_EVENT)
    {
        return ((SavedEvent *)saved)->eventVariables[variable];
    }

    return ((SavedEventSmallVars *)saved)->eventVariables[variable];
}

/* Kain's scene in pillars1 has shown its rechargers */
static int port_chargers_shown(void)
{
    return port_event_variable(PILLARS1_AREA, PILLARS1_EVENT, PILLARS1_EVENT_VAR) >= 1;
}

/* the start of INSTANCE_IntroduceInstance (fixup): the Underworld's
 * rechargers come in hidden (intro flag 0x80) until they are to be shown */
void port_qol_introduce(Intro *intro, short streamUnitID)
{
    if (!port_settings.underChargers || port_earlier_areas_on() || (intro == NULL) || !port_is_charger(intro->name) || !port_in_under1(streamUnitID))
    {
        return;
    }

    if (port_chargers_shown())
    {
        intro->flags &= ~0x80;
    }
    else
    {
        intro->flags |= 0x80;
    }
}

/* the rechargers already set, with the state they were given: each is set
 * once, and again only when the state changes, so that whatever they do
 * themselves afterwards is left alone */
#define MAX_CHARGERS 8

static struct
{
    Instance *instance;
    long uniqueID;
    int shown;
} port_chargers_set[MAX_CHARGERS];

static int port_charger_needs_set(Instance *instance, int shown)
{
    int i;
    int free_slot = -1;

    for (i = 0; i < MAX_CHARGERS; i++)
    {
        if ((port_chargers_set[i].instance == instance) && (port_chargers_set[i].uniqueID == instance->introUniqueID))
        {
            if (port_chargers_set[i].shown == shown)
            {
                return 0;
            }

            port_chargers_set[i].shown = shown;
            return 1;
        }

        if ((free_slot < 0) && (port_chargers_set[i].instance == NULL))
        {
            free_slot = i;
        }
    }

    if (free_slot < 0)
    {
        free_slot = (int)(instance->introUniqueID % MAX_CHARGERS);
    }

    port_chargers_set[free_slot].instance = instance;
    port_chargers_set[free_slot].uniqueID = instance->introUniqueID;
    port_chargers_set[free_slot].shown = shown;

    return 1;
}

/* each frame of the game loop (fixup): the Underworld's rechargers shown or
 * hidden as the event script's attributes 10 and 11 do, should a saved
 * state disagree with their intro or the state change while they are there */
void port_qol_frame(void)
{
    Instance *instance;
    int shown = 0;
    int checked = 0;

    if (!port_settings.underChargers || port_earlier_areas_on() || (gameTrackerX.instanceList == NULL))
    {
        return;
    }

    port_qol_place_chargers();

    for (instance = gameTrackerX.instanceList->first; instance != NULL; instance = instance->next)
    {
        int hidden;

        if ((instance->object == NULL) || (instance->object->name == NULL) || !port_is_charger(instance->object->name) ||
            !port_in_under1(instance->birthStreamUnitID))
        {
            continue;
        }

        if (!checked)
        {
            shown = port_chargers_shown();
            checked = 1;
        }

        if (!port_charger_needs_set(instance, shown))
        {
            continue;
        }

        hidden = (instance->flags & 0x800) != 0;

        printf("[rewraithed] QoLs: Underworld %s %s, at (%d, %d, %d)\n", instance->object->name, shown ? "shown" : "hidden",
            instance->position.x, instance->position.y, instance->position.z);

        if (shown && hidden)
        {
            instance->flags &= ~(0x800 | 0x40000);
            instance->flags2 &= ~0x20000000;

            if (instance->object->oflags2 & 0x80000)
            {
                instance->flags2 &= ~0x10000000;
            }
        }
        else if (!shown && !hidden)
        {
            instance->flags |= 0x800 | 0x40000;
            instance->flags2 |= 0x20000000;

            if (instance->object->oflags2 & 0x80000)
            {
                instance->flags2 |= 0x10000000;
            }
        }
    }
}

enum
{
    MATERIAL_REAVER = 2,
    FIRE_REAVER = 6,
    OBJECT_REAVER = 22,             /* objectAccess: sreavr__ */
    PROJECTILE_END_MODE = 0x80000,
    REAVER_BLADE_SEGMENT = 1,
    REAVER_LIGHT_SPEED = 1024,
    FIRE_EMBER_COLOR = 0x2080FC     /* 0xBBGGRR, the Fire Reaver's own sprites */
};

/* The blade, projectile and ember share a flicker, tinted for each reaver. */
static LightTableEntry reaver_light_table[] =
{
    { 192, 192, 192, 900 },
    { 224, 224, 224, 1000 },
    { 200, 200, 200, 940 },
    { 176, 176, 176, 840 },
};
static PhysObLight reaver_blade_light = { ARRAY_COUNT(reaver_light_table), REAVER_BLADE_SEGMENT, REAVER_LIGHT_SPEED, reaver_light_table };
static PhysObLight reaver_projectile_light = { ARRAY_COUNT(reaver_light_table), 0, REAVER_LIGHT_SPEED, reaver_light_table };
enum { PROJECTILE_LIGHT, EMBER_LIGHT, PROJECTILE_LIGHT_COUNT };
static LightInstance projectile_lights[PROJECTILE_LIGHT_COUNT];
static FX_PRIM *reaver_ember;

/* The glow REAVER_GetGlowColor returns, for any reaver. */
static unsigned long reaver_color(int reaver)
{
    const Object *object = objectAccess[OBJECT_REAVER].object;
    const ReaverTuneData *tune = object->data;

    return (reaver == FIRE_REAVER) ? FIRE_EMBER_COLOR : (&tune->spectralGlowColor)[reaver - 1];
}

static int brightest_channel(unsigned long color)
{
    int r = color & 0xFF;
    int g = (color >> 8) & 0xFF;
    int b = (color >> 16) & 0xFF;
    int brightest = (r > g) ? r : g;

    brightest = (b > brightest) ? b : brightest;
    return (brightest > 0) ? brightest : 1;
}

/* Some glows are very dark, so only their hue tints the light. */
static void set_reaver_light(PhysObLight *table, LightInstance *li, long amplitude, unsigned long color)
{
    int brightest = brightest_channel(color);

    PHYSOB_SetLightTable(table, li, (short)amplitude);
    li->r = li->r * (long)(color & 0xFF) / brightest;
    li->g = li->g * (long)((color >> 8) & 0xFF) / brightest;
    li->b = li->b * (long)((color >> 16) & 0xFF) / brightest;
}

/* Called after _SoulReaverAnimate, which hides a blade that is off or scaled
 * to nothing (flag 0x800). Hidden instances are still processed. */
void port_qol_reaver_light(Instance *instance)
{
    const ReaverData *data = instance->extraData;
    LightInstance *li = &gameTrackerX.gameData.asmData.lightInstances[0];
    long amplitude;

    /* Torches keep the native light. */
    if (!port_settings.fireReaverLight || ((li->lightInstance != NULL) && (li->lightInstance != instance)))
    {
        return;
    }

    amplitude = ((long)data->ReaverSize * data->ReaverScale) >> 12;
    if ((amplitude <= 0) || (data->CurrentReaver <= 0) || !data->ReaverPickedUp ||
        (instance->LinkParent == NULL) || (instance->flags & 0x800) || (instance->matrix == NULL) ||
        (instance->object->modelList[instance->currentModel]->numSegments <= REAVER_BLADE_SEGMENT))
    {
        PHYSOB_EndLighting(instance, &reaver_blade_light);
        return;
    }
    if (amplitude > 4096)
    {
        amplitude = 4096;
    }

    li->lightInstance = instance;
    set_reaver_light(&reaver_blade_light, li, amplitude, reaver_color(data->CurrentReaver));
}

void port_qol_clear_projectile_light(Instance *instance)
{
    LightInstance *light = &projectile_lights[PROJECTILE_LIGHT];

    /* Only a pool reset invalidates sprites already emitted by a shot. */
    if (instance == NULL)
    {
        reaver_ember = NULL;
    }

    if ((instance == NULL) || (light->lightInstance == instance))
    {
        light->lightInstance = NULL;
    }
}

/* Returns the reaver that fired the projectile, or 0 for anything else. */
static int projectile_reaver(const Instance *instance)
{
    const evObjectBirthProjectileData *projectile = instance->extraData;

    if ((instance->collideFunc != CollideReaverProjectile) || (projectile == NULL))
    {
        return 0;
    }

    /* BirthProjectilePhysOb stores the projectile index, the reaver + 2, in joint. */
    return projectile->joint - 2;
}

void port_qol_reaver_projectile_light(Instance *instance)
{
    const PhysObData *data = instance->extraData;
    LightInstance *li = &projectile_lights[PROJECTILE_LIGHT];
    int reaver = projectile_reaver(instance);

    if (!port_settings.fireReaverLight || (reaver <= 0))
    {
        return;
    }

    /* The thrown mode can persist while the end animation plays. */
    if (!(data->Mode & 0x10) || (data->Mode & PROJECTILE_END_MODE) ||
        (instance->flags & (0x20 | 0x800)) || (instance->matrix == NULL) ||
        (instance->object->modelList[instance->currentModel]->numSegments <= reaver_projectile_light.segment))
    {
        port_qol_clear_projectile_light(instance);
        return;
    }

    if ((li->lightInstance != NULL) && (li->lightInstance != instance))
    {
        return;
    }

    li->lightInstance = instance;
    set_reaver_light(&reaver_projectile_light, li, 4096, reaver_color(reaver));
}

static void update_reaver_ember_light(const FX_PRIM *prim)
{
    LightInstance *li = &projectile_lights[EMBER_LIGHT];
    long strength = 4096 - prim->fadeValue[0];

    set_reaver_light(&reaver_projectile_light, li, strength, prim->startColor);
    li->r = (li->r * strength) >> 12;
    li->g = (li->g * strength) >> 12;
    li->b = (li->b * strength) >> 12;
}

static void process_reaver_ember(FX_PRIM *prim, FXTracker *tracker)
{
    FX_StandardFXPrimProcess(prim, tracker);
    if (prim == reaver_ember)
    {
        update_reaver_ember_light(prim);
    }
}

static void start_reaver_ember(FX_PRIM *prim, Instance *instance, FXParticle *emitter, FXTracker *tracker)
{
    (void)instance;
    (void)emitter;
    (void)tracker;

    /* The newest ember takes the light, so an impact fades only once. */
    reaver_ember = prim;
    update_reaver_ember_light(prim);
}

static int live_reaver_ember(const FX_PRIM *prim)
{
    /* FX_Die marks dead sprites and FX_GetPrim clears the callback on reuse. */
    return (prim != NULL) && (prim->process == process_reaver_ember) &&
           !(prim->flags & 0x10) && (prim->timeToLive > 0) && (prim->fadeValue[0] < 4096);
}

void port_qol_bind_reaver_ember(Instance *instance, FXParticle *emitter)
{
    const PhysObData *data = instance->extraData;
    int reaver = projectile_reaver(instance);

    if (!port_settings.fireReaverLight || (reaver <= 0))
    {
        return;
    }

    /* The prototype reavers borrow other reavers' sprites: give them their own
     * glow at full brightness, and keep the texture's blend bits. */
    if ((reaver > MATERIAL_REAVER) && (reaver != FIRE_REAVER))
    {
        unsigned long color = reaver_color(reaver);
        int brightest = brightest_channel(color);

        emitter->startColor = (emitter->startColor & 0x3000000) |
                              ((color & 0xFF) * 255 / brightest) |
                              ((((color >> 8) & 0xFF) * 255 / brightest) << 8) |
                              ((((color >> 16) & 0xFF) * 255 / brightest) << 16);
    }

    /* Impact sprites that float free. Attached ones have their own callback. */
    if ((emitter->fxprim_process == NULL) && (data->Mode & PROJECTILE_END_MODE))
    {
        /* FX_ContinueParticle installs the process before the birth callback. */
        emitter->fxprim_process = process_reaver_ember;
        emitter->fxprim_modify_process = start_reaver_ember;
    }
}

static int light_position(const LightInstance *light, const Instance *receiver, Vector *position)
{
    const Instance *owner = light->lightInstance;
    const MATRIX *matrix;

    if (light == &projectile_lights[EMBER_LIGHT])
    {
        if (!live_reaver_ember(reaver_ember))
        {
            return 0;
        }

        position->x = reaver_ember->position.x;
        position->y = reaver_ember->position.y;
        position->z = reaver_ember->position.z;
        return 1;
    }

    if ((owner == NULL) || (owner == receiver) || (owner->matrix == NULL))
    {
        return 0;
    }

    matrix = &owner->matrix[light->segment];
    position->x = matrix->t[0];
    position->y = matrix->t[1];
    position->z = matrix->t[2];
    return 1;
}

/* The game measures light distance along the longest axis. */
static long light_distance(const Vector *a, const Vector *b)
{
    long x = labs(a->x - b->x);
    long y = labs(a->y - b->y);
    long z = labs(a->z - b->z);
    long distance = (x > y) ? x : y;

    return (z > distance) ? z : distance;
}

/* Returns a projectile or ember light nearer than "distance", or "light".
 * "position" is only written along with a new light. */
static LightInstance *nearest_light(const Instance *receiver, const Vector *center, long margin,
                                    LightInstance *light, long *distance, Vector *position)
{
    int i;

    for (i = 0; i < PROJECTILE_LIGHT_COUNT; i++)
    {
        LightInstance *candidate = &projectile_lights[i];
        Vector origin;
        long d;

        if (!light_position(candidate, receiver, &origin))
        {
            continue;
        }

        d = light_distance(&origin, center);
        if ((d < candidate->radius + margin) && (d < *distance))
        {
            light = candidate;
            *distance = d;
            *position = origin;
        }
    }

    return light;
}

/* Objects: called after the game's own search (LIGHT3D.c). */
LightInstance *port_qol_nearest_light(Instance *instance, LightInstance *light, long *distance)
{
    Vector center = { instance->position.x, instance->position.y, instance->position.z };
    Vector position;

    return nearest_light(instance, &center, 0, light, distance, &position);
}

/* Called by DRAW_DisplayPolytopeList_S (port/src/hasm/hasm_terrain.c). */
LightInstance *port_qol_projectile_terrain_light(const BSPLeaf *leaf, const Position *offset, TerrainLight *terrain_light)
{
    /* The renderer is always given its tree's globalOffset (GAMELOOP.c). */
    const BSPTree *bsp = (const BSPTree *)((const char *)offset - offsetof(BSPTree, globalOffset));
    const Position *local = &leaf->sphere.position;
    Vector center = { local->x, local->y, local->z };
    Vector position;
    LightInstance *light;
    long distance = LONG_MAX;

    /* This flag also turns off the game's light for the tree. */
    if (bsp->flags & 0x40)
    {
        return terrain_light->light;
    }

    if (terrain_light->light != NULL)
    {
        distance = light_distance(&terrain_light->position, &center);
    }

    center.x += offset->x;
    center.y += offset->y;
    center.z += offset->z;
    light = nearest_light(NULL, &center, leaf->sphere.radius, terrain_light->light, &distance, &position);
    if (light != terrain_light->light)
    {
        terrain_light->light = light;
        terrain_light->position.x = position.x - offset->x;
        terrain_light->position.y = position.y - offset->y;
        terrain_light->position.z = position.z - offset->z;
    }

    return light;
}
