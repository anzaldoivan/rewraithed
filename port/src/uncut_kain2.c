/*
 * -uncut: the second Kain fight does not end the game. A soul comes from the
 * time portal, the Elder God gives Raziel Shift at Will, and the door opens.
 * The time portal lets nobody through after Kain.
 *
 * The game's script code runs each scene (EVENT.c). EVENT_DoInstanceAction
 * gives the ability (ATTR_ENABLEABILITY) and RAZIEL_OkToShift (RAZLIB.c)
 * reads it. This file writes scripts, intros with their paths, a sound
 * marker and two object names into copies of the disc's chrono1, chrono18
 * and under1. The reward scene is Dumah's (nighta4 event -1) with one soul,
 * the time portal and the door. The scene and its sounds come from nighta4 on
 * the player's disc. The citadel scene and the Elder God's come from under1.
 * The meeting with Kain starts at "Eternity is relentless".
 *
 * Called from add_uncut_kain2 (mod_files.c) at start-up.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "uncut_kain2.h"
#include "uncut_script.h"

#define FIGHT_UNIT      "chrono1"
#define DOOR_UNIT       "chrono18"
#define ELDER_UNIT      "under1"
#define ARIEL_UNIT      "pillars1"

/* lost_levels.c, NEW_UNIQUE_ID: 6450 to 6467 are taken (uncut_forges.c, uncut_huba16.c).
 * The six cameras of kain2_fight have the IDs from CAMERA_ID. */
enum
{
    SOUL_ID = 6468, FLASH_ID, STAND_ID, BLAST_ID, HOST_ID, CAMERA_ID, SOUND_ID = CAMERA_ID + 6,
    SPOT_ID, SPOT_CAMERA_ID
};

/* nighta4 has its flash prop 54 over Raziel's marker and the last key of its
 * souls 339 over it */
#define FLASH_HEIGHT    54
#define SOUL_HEIGHT     339

#define VOICE_SHIFT     430     /* ELDMSC01 */
#define VOICE_CITADEL   397     /* ELDMSC04 */

/* the UniqueID of the intro `name` with number `num`, or 0 */
static long intro_id(Drm *d, const char *name, int num)
{
    long it = find_intro(d, name, num);

    return (it != 0) ? g32(d, it + 0x14) : 0;
}

/* --- chrono1: the meeting, the reward scene --- */

/* The meeting starts at "Eternity is relentless" (voice 477), as in the
 * April prototype. The cut removes retail's four Retreat lines (voices 393
 * to 215) with their camera cuts and timers. Raziel's pose and Kain's look
 * stay, because the later shots need them. */
static int cut_meeting(Drm *d, long ev)
{
    static const short first[] = { GAME, ATTR(ATTR_VOICEPLAY), NUM(393) };
    static const short pose[] = { PLAYER, ATTR(ATTR_ANIMATE), ATTR(ATTR_HOSTINSTANCE) };
    static const short camera[] = { GAME, ATTR(ATTR_CAMERA) };
    static const short look[] = { 1, ANY, ATTR(ATTR_LOOKAT) };
    static const short last[] = { GAME, ATTR(ATTR_VOICEPLAY), NUM(215) };
    static const short wait[] = { GAME, ATTR(ATTR_WAITFORVOICEDONE) };
    long code = ptr(d, ptr(d, ev + E_ACTIONS)), data = ptr(d, code + 4);
    int n, a, b, c, e, f, g, i, out = 0;
    short *w = (ev != 0) ? script_words(d, code, &n) : NULL;

    if (w == NULL)
    {
        return 0;
    }

    a = find_statement(w, n, 0, first, COUNT(first));
    b = find_statement(w, n, a, pose, COUNT(pose));
    c = find_statement(w, n, b, camera, COUNT(camera));
    e = find_statement(w, n, c, look, COUNT(look));
    f = statement_end(w, n, e);
    g = find_statement(w, n, f, last, COUNT(last));
    g = statement_end(w, n, find_statement(w, n, g, wait, COUNT(wait)));

    for (i = 0; (g >= 0) && (i < n); i++)
    {
        if ((i < a) || ((i >= b) && (i < c)) || ((i >= e) && (i < f)) || (i >= g))
        {
            p16(d, data + out++ * 2, w[i]);
        }
    }

    free(w);

    if (g < 0)
    {
        return 0;
    }

    p16(d, code, out);

    return 1;
}

/* an event's CALL of event `from` becomes a CALL of event `to`: 1, or 0 */
static int retarget_call(Drm *d, long ev, int from, int to)
{
    long list = ptr(d, ev + E_OBJECTS);
    int n = (ev != 0) ? g16(d, ev + 2) : 0, i;

    for (i = 0; i < n; i++)
    {
        long ob = ptr(d, list + i * 4);

        if ((g16(d, ob) == EVENT_ID_EVENT) && (g16(d, ob + 2) == from))
        {
            p16(d, ob + 2, to);
            return 1;
        }
    }

    return 0;
}

/* Places are from marker#101. Event -4 plays Raziel's run there, so he stops
 * in the time portal's alcove: STAND, where the scene puts him. */
#define STAND           546, -1380
#define ORBIT_END       204     /* the frame of the last circle key */
#define DASH_END        254

/* The shape of nighta4's walsoul#1 (15 keys, 250 frames): out of the portal,
 * two circles over the room's shaft, then 50 frames to Raziel. */
static const PathKey soul_path[] =
{
    { 25, { -664, -2380, 548 } }, { 25, { 1556, -1581, 800 } },
    { 14, { 2069, -890, 1400 } }, { 14, { 2365, 478, 1445 } }, { 14, { 3698, 906, 1490 } },
    { 14, { 4735, -34, 1535 } }, { 14, { 4440, -1402, 1580 } }, { 14, { 3107, -1831, 1625 } },
    { 14, { 2069, -890, 1670 } }, { 14, { 2365, 478, 1715 } }, { 14, { 3698, 906, 1760 } },
    { 14, { 4735, -34, 1805 } }, { 14, { 4440, -1402, 1850 } }, { 50, { 3107, -1831, 1895 } },
    { 0, { STAND, SOUL_HEIGHT } }
};

/* The cameras, made for this room in the proportions of nighta4's. The
 * first three look at the soul or at Raziel (SETFOCUS). The door pair is
 * from marker#1, inside the entrance. */
static const PathKey orbit_camera[] = STILL(5694, 905, 2500);                               /* campath#36 */
static const PathKey dash_camera[] = { { 150, { 4072, 68, 1300 } }, { 0, { 1738, -839, 600 } } };  /* campath#38 */
static const PathKey pan_camera[] =                                                         /* campath#40 */
{
    { 200, { 2403, 687, 700 } }, { 200, { 2831, -646, 700 } }, { 0, { 3259, -1979, 700 } }
};
static const PathKey front_camera[] = { { 120, { 1913, -731, 1000 } }, { 0, { 1784, -982, 900 } } };  /* campath#42 */
static const PathKey door_camera[] = STILL(-1015, -391, 551);
static const PathKey door_target[] = STILL(1854, 521, 751);

/* the objects of the reward scene */
enum
{
    PORTAL, PORTAL_CAMERA, PORTAL_TARGET, SOUL, STAND_MARKER, BLAST, HOST, SOUNDS, FLASH,
    ORBIT_CAMERA, DASH_CAMERA, PAN_CAMERA, FRONT_CAMERA, DOOR_CAMERA, DOOR_TARGET, DOOR_SOUND,
    DOOR_A, DOOR_B, DOOR_GROUP, BRIEFING, ARIEL, REWARD_OBJECTS
};

/* the objects of nighta4's scene. It has four souls, and the last one's part
 * is the soul here. */
static const Part dumah_parts[] =
{
    { EVENT_ID_INSTANCE, "walsoul", 4, SOUL, 0 }, { EVENT_ID_INSTANCE, "comblst", 1, BLAST, 0 },
    { EVENT_ID_INSTANCE, "comblst", 2, FLASH, 0 }, { EVENT_ID_INSTANCE, "boshost", 0, HOST, 0 },
    { EVENT_ID_INSTANCE, "campath", 36, ORBIT_CAMERA, 0 }, { EVENT_ID_INSTANCE, "campath", 38, DASH_CAMERA, 0 },
    { EVENT_ID_INSTANCE, NULL, 0, SOUNDS, 0 }
};

/* the time portal's terrain group is a wall that the level does not draw */
static const short reward_portal[] =
{
    DO,
    OBJ(PORTAL), ATTR(ATTR_NOCOLLIDE), NUM(0), SET,
    PLAYER, ATTR(ATTR_SETPOSITION), OBJ(STAND_MARKER), ATTR(ATTR_POSITION), SET,
    CAMERA_PATH(PORTAL_CAMERA), CAMERA_TARGET(PORTAL_TARGET), CAMERA_START
};

static const short reward_circles[] =
{
    OBJ(SOUL), ATTR(ATTR_SPLINE), ATTR(ATTR_FRAME), NUM(0), SET,
    OBJ(SOUL), ATTR(ATTR_SPLINE), ATTR(ATTR_PLAYTO), NUM(ORBIT_END), SET
};

/* Raziel turns to the circles */
static const short reward_turn[] = { TIMER(40), PLAYER, ATTR(ATTR_SETROTATION), OBJ(STAND_MARKER), ATTR(ATTR_ROTATION), SET };
static const short reward_watch[] = { CAMERA(ATTR_SETFOCUS), OBJ(SOUL), SET };
static const short reward_wait[] = { TIMER(ORBIT_END - 80) };
static const short reward_dash[] = { OBJ(SOUL), ATTR(ATTR_SPLINE), ATTR(ATTR_PLAYTO), NUM(DASH_END), SET };
static const short reward_raziel[] = { CAMERA(ATTR_SETFOCUS), PLAYER, SET };

/* the Elder God, and the last two shots of Raziel */
static const short reward_voice[] =
{
    VOICE(VOICE_SHIFT),
    TIMER(100),
    CAMERA_ON_RAZIEL(PAN_CAMERA),
    GAME, ATTR(ATTR_WAITFORVOICEDONE), END,
    CAMERA_ON_RAZIEL(FRONT_CAMERA)
};

/* the door opens. The Elder God's and Ariel's counters go up, as in the scene
 * of each boss. */
static const short reward_door[] =
{
    TIMER(84),
    CAMERA_PATH(DOOR_CAMERA), CAMERA_TARGET(DOOR_TARGET), CAMERA_START,
    TIMER(50),
    OBJ(DOOR_GROUP), ATTR(ATTR_NOCOLLIDE), NUM(1), SET,
    SOUND(DOOR_SOUND, 1, ATTR_START), END,
    SOUND(DOOR_SOUND, 0, ATTR_START), END,
    OBJ(DOOR_A), ATTR(ATTR_SPLINE), ATTR(ATTR_PLAYTO), NUM(85), SET,
    OBJ(DOOR_B), ATTR(ATTR_SPLINE), ATTR(ATTR_PLAYTO), NUM(85), SET,
    TIMER(100),
    PLAYER, ATTR(ATTR_ENABLEABILITY), NUM(6), SET,
    VARIABLE(BRIEFING, 1), NUM(1), SET,
    VARIABLE(BRIEFING, 0), VARIABLE(BRIEFING, 0), NUM(1), PLUS, SET,
    VARIABLE(ARIEL, 2), VARIABLE(ARIEL, 2), NUM(1), PLUS, SET,
    CAMERA(ATTR_SMOOTH), NUM(0), SET,
    CAMERA(ATTR_RESTOREMODE), END,
    TIMER(10),
    GAME, ATTR(ATTR_SCREENWIPE), 11, 15, END,
    PLAYER, ATTR(ATTR_STOPLOOKAT), END,
    PLAYER, ATTR(ATTR_STARTCONTROL), END,
    DONE
};

/* the reward scene, with the blocks of nighta4's event -1 */
static const Piece reward[] =
{
    /* a soul leaves */
    { OWN(reward_portal), 145, ATTR_PAD_SHOCK, 149, ATTR_STARTEFFECT },
    { OWN(reward_circles), 151, ATTR_SOUND, 152, ATTR_SOUND },
    /* the wide shot of the circles */
    { OWN(reward_turn), 182, ATTR_SMOOTH, 183, ATTR_SPLINE0 },
    { OWN(reward_watch), 185, ATTR_MODE, 188, ATTR_SOUND },
    /* the dash, and Raziel opens his arms */
    { OWN(reward_wait), 190, ATTR_STARTEFFECT, 195, ATTR_STARTEFFECT },
    { OWN(reward_dash), 200, ATTR_HOSTINSTANCE, 206, ATTR_SPLINE0 },
    { OWN(reward_raziel), 208, ATTR_MODE, 214, ATTR_TIMER },
    /* the soul arrives, the flash, and Raziel takes the power */
    { NO_OWN, 218, ATTR_HIDE, 239, ATTR_TIMER },
    { OWN(reward_voice), 243, ATTR_ANIMATION, 252, ATTR_PLAYLOOP },
    { OWN(reward_door), 0, 0, 0, 0 }
};

/* the number of the event's terrain group of `unit`, or -1 */
static int event_group(Drm *d, long ev, long unit)
{
    long list = ptr(d, ev + E_OBJECTS);
    int n = (ev != 0) ? g16(d, ev + 2) : 0, i;

    for (i = 0; i < n; i++)
    {
        long ob = ptr(d, list + i * 4);

        if ((g16(d, ob) == EVENT_ID_TGROUP) && (g32(d, ob + 4) == unit))
        {
            return g16(d, ob + 2);
        }
    }

    return -1;
}

/* the event's sound marker of `unit` (an instance object with no intro), or 0 */
static long event_sound(Drm *d, long ev, long unit)
{
    long list = ptr(d, ev + E_OBJECTS);
    int n = (ev != 0) ? g16(d, ev + 2) : 0, i;

    for (i = 0; i < n; i++)
    {
        long ob = ptr(d, list + i * 4), id = g32(d, ob + 8);

        if ((g16(d, ob) == EVENT_ID_INSTANCE) && (g32(d, ob + 4) == unit) && (intro_of(d, id) == 0))
        {
            return id;
        }
    }

    return 0;
}

/* --- chrono1: the reward scene's intros and its event --- */

static int kain2_fight(Drm *d, Drm *door, Drm *dumah, Bank *bank, const Bank *dumahBank)
{
    static const struct
    {
        int slot, num, base;        /* base 1: marker#1, inside the entrance */
        const PathKey *key;
        int count;
    } camera[] =
    {
        { ORBIT_CAMERA, 210, 0, orbit_camera, COUNT(orbit_camera) }, { DASH_CAMERA, 211, 0, dash_camera, COUNT(dash_camera) },
        { PAN_CAMERA, 212, 0, pan_camera, COUNT(pan_camera) }, { FRONT_CAMERA, 213, 0, front_camera, COUNT(front_camera) },
        { DOOR_CAMERA, 214, 1, door_camera, COUNT(door_camera) }, { DOOR_TARGET, 215, 1, door_target, COUNT(door_target) }
    };
    static const int prop[] = { SOUL, FLASH, STAND_MARKER, BLAST, HOST };  /* SOUL_ID to HOST_ID */
    static const short stand[3] = { STAND, 0 }, flash[3] = { STAND, FLASH_HEIGHT }, blast[3] = { 3402, -462, 1650 };
    long unit = hash_unit(FIGHT_UNIT), doorUnit = hash_unit(DOOR_UNIT), ev, intros, count, it, id;
    long portalCamera = intro_id(d, "campath", 17), portalTarget = intro_id(d, "campath", 35);
    long raziel = find_intro(d, "marker", 101), entrance = find_intro(d, "marker", 1), doorEvent = find_event(door, 1);
    long sound = event_sound(door, doorEvent, doorUnit), doorA = intro_id(door, "nodoora", 0), doorB = intro_id(door, "nodoorb", 0);
    /* event -4 (Kain's exit) opens the time portal, chrono18's event 1 the door */
    int portal = event_group(d, find_event(d, -4), unit), group = event_group(door, doorEvent, doorUnit);
    int index[REWARD_OBJECTS], i, k, n = 0, added;
    short base[2][3], at[3][3], *w;

    if ((g32(d, L_UNIT_ID) != unit) || (g32(door, L_UNIT_ID) != doorUnit) || (find_event(d, -7) != 0) ||
        (portalCamera == 0) || (portalTarget == 0) || (raziel == 0) || (entrance == 0) || (portal < 0) || (group < 0) ||
        (sound == 0) || (doorA == 0) || (doorB == 0))
    {
        return 0;
    }

    /* Event -5 is the retail ending. It stays in the file and nothing calls
     * it. Event -4 and the debug key of event 4 call the reward scene. */
    if (!retarget_call(d, find_event(d, -4), -5, -7) || !retarget_call(d, find_event(d, 4), -5, -7) ||
        !cut_meeting(d, find_event(d, -1)))
    {
        return 0;
    }

    for (i = 0; i < 3; i++)
    {
        base[0][i] = (short)g16(d, raziel + 0x20 + i * 2);
        base[1][i] = (short)g16(d, entrance + 0x20 + i * 2);
        at[0][i] = (short)(base[0][i] + stand[i]);
        at[1][i] = (short)(base[0][i] + flash[i]);
        at[2][i] = (short)(base[0][i] + blast[i]);
    }

    if (!add_sounds(d, SOUND_ID, at[0], dumah, reward_marker(dumah), bank, dumahBank))
    {
        return 0;
    }

    count = g32(d, g32(d, 0) + 0x08);
    intros = grow_intros(d, COUNT(prop) + COUNT(camera));
    add_object_name(d, "walsoul");
    add_object_name(d, "boshost");
    ev = add_event(d, -7);

    if (d->bad)
    {
        return 0;
    }

    /* The soul is hidden (0x80), as each walsoul of the disc. chrono1's
     * comblst is high over the room, so the scene has nighta4's two. */
    it = intros + count * INTRO_SIZE;
    put_path(d, it, "walsoul", 1, SOUL_ID, base[0], soul_path, COUNT(soul_path));
    p32(d, it + 0x2C, 0x80);
    put_intro(d, it += INTRO_SIZE, "comblst", 2, FLASH_ID, at[1]);
    put_intro(d, it += INTRO_SIZE, "marker", 102, STAND_ID, at[0]);
    p16(d, it + 0x1C, 1227);
    put_intro(d, it += INTRO_SIZE, "comblst", 3, BLAST_ID, at[2]);
    put_intro(d, it += INTRO_SIZE, "boshost", 0, HOST_ID, base[0]);

    for (k = 0; k < COUNT(camera); k++)
    {
        put_path(d, it += INTRO_SIZE, "campath", camera[k].num, CAMERA_ID + k, base[camera[k].base], camera[k].key, camera[k].count);
        p32(d, it + 0x2C, 0x10000);     /* as each campath of the disc */
        index[camera[k].slot] = event_object(d, ev, EVENT_ID_INSTANCE, 0, unit, CAMERA_ID + k);
    }

    index[PORTAL_CAMERA] = event_object(d, ev, EVENT_ID_INSTANCE, 0, unit, portalCamera);
    index[PORTAL_TARGET] = event_object(d, ev, EVENT_ID_INSTANCE, 0, unit, portalTarget);
    index[PORTAL] = event_object(d, ev, EVENT_ID_TGROUP, portal, unit, 0);

    for (id = SOUL_ID; id <= HOST_ID; id++)
    {
        index[prop[id - SOUL_ID]] = event_object(d, ev, EVENT_ID_INSTANCE, 0, unit, id);
    }

    index[SOUNDS] = event_object(d, ev, EVENT_ID_INSTANCE, 0, unit, SOUND_ID);
    index[DOOR_SOUND] = event_object(d, ev, EVENT_ID_INSTANCE, 0, doorUnit, sound);
    index[DOOR_A] = event_object(d, ev, EVENT_ID_INSTANCE, 0, doorUnit, doorA);
    index[DOOR_B] = event_object(d, ev, EVENT_ID_INSTANCE, 0, doorUnit, doorB);
    index[DOOR_GROUP] = event_object(d, ev, EVENT_ID_TGROUP, group, doorUnit, 0);
    index[BRIEFING] = event_object(d, ev, EVENT_ID_EVENT, 2, hash_unit(ELDER_UNIT), 0);
    index[ARIEL] = event_object(d, ev, EVENT_ID_EVENT, 3, hash_unit(ARIEL_UNIT), 0);
    w = disc_words(dumah, -1, E_ACTIONS, 0, dumah_parts, COUNT(dumah_parts), index, &n);
    added = add_pieces(d, ev, w, n, reward, COUNT(reward), index);
    free(w);

    return added && !d->bad;
}

/* --- chrono18: the citadel line, as a scene in the corridor --- */

enum { DOOR_EVENT, FIGHT_EVENT, SPOT, CITADEL_SCENE };
enum { SCENE_SPOT, SCENE_CAMERA, SCENE_TARGET };

/* the camera and its target from raziel#0, where the corridor is highest */
static const PathKey citadel_camera[] = STILL(747, 1454, 908);
static const PathKey citadel_target[] = STILL(0, 0, 352);

/* Event 4's variable 3 of chrono1 is 2 after the fight (event -4). No script
 * of the disc uses variable 0 of chrono18's event 1. */
static const short citadel_if[] =
{
    IF, VARIABLE(FIGHT_EVENT, 3), NUM(2), AND, VARIABLE(DOOR_EVENT, 0), NUM(0), AND,
    OBJ(SPOT), ATTR(ATTR_POSITION), ATTR(ATTR_BOX), 900, 900, 600, PLAYER, ATTR(ATTR_POSITION), AND, ENDIF
};

static const short citadel_do[] = { DO, TIMER(1), CALL(CITADEL_SCENE), VARIABLE(DOOR_EVENT, 0), NUM(1), SET, DONE };

/* the hint of the Elder God in under1 (event -16) has the form of the scene */
static const Part hint_parts[] =
{
    { EVENT_ID_INSTANCE, "marker", 15, SCENE_SPOT, 0 }, { EVENT_ID_INSTANCE, "campath", 41, SCENE_CAMERA, 0 },
    { EVENT_ID_INSTANCE, "campath", 42, SCENE_TARGET, 0 }
};

static const short citadel_start[] = { DO }, citadel_end[] = { DONE };
static const short citadel_voice[] = { VOICE(VOICE_CITADEL), GAME, ATTR(ATTR_WAITFORVOICEDONE), END };

static const Piece citadel_scene[] =
{
    { OWN(citadel_start), 1, ATTR_STOPCONTROL, 10, ATTR_MODE },
    { OWN(citadel_voice), 22, ATTR_TIMER, 27, ATTR_STARTCONTROL },
    { OWN(citadel_end), 0, 0, 0, 0 }
};

static int kain2_door(Drm *d, Drm *elder)
{
    long unit = hash_unit(DOOR_UNIT), ev = find_event(d, 1), start = find_intro(d, "raziel", 0), count, it, scene;
    int index[4], i, n = 0, added;
    short base[3], *w;

    if ((ev == 0) || (start == 0) || (g32(d, L_UNIT_ID) != unit) || (find_event(d, -1) != 0))
    {
        return 0;
    }

    for (i = 0; i < 3; i++)
    {
        base[i] = (short)g16(d, start + 0x20 + i * 2);
    }

    count = g32(d, g32(d, 0) + 0x08);
    it = grow_intros(d, 3) + count * INTRO_SIZE;
    scene = add_event(d, -1);

    if (d->bad)
    {
        return 0;
    }

    /* Raziel looks along the corridor, to the camera */
    put_intro(d, it, "marker", 3, SPOT_ID, base);
    p16(d, it + 0x1C, 1739);
    put_path(d, it += INTRO_SIZE, "campath", 1, SPOT_CAMERA_ID, base, citadel_camera, COUNT(citadel_camera));
    p32(d, it + 0x2C, 0x10000);
    put_path(d, it += INTRO_SIZE, "campath", 2, SPOT_CAMERA_ID + 1, base, citadel_target, COUNT(citadel_target));
    p32(d, it + 0x2C, 0x10000);

    for (i = 0; i < 3; i++)
    {
        index[SCENE_SPOT + i] = event_object(d, scene, EVENT_ID_INSTANCE, 0, unit, SPOT_ID + i);
    }

    w = disc_words(elder, -16, E_ACTIONS, 0, hint_parts, COUNT(hint_parts), index, &n);
    added = add_pieces(d, scene, w, n, citadel_scene, COUNT(citadel_scene), index);
    free(w);

    index[DOOR_EVENT] = event_object(d, ev, EVENT_ID_EVENT, 1, unit, 0);
    index[FIGHT_EVENT] = event_object(d, ev, EVENT_ID_EVENT, 4, hash_unit(FIGHT_UNIT), 0);
    index[SPOT] = event_object(d, ev, EVENT_ID_INSTANCE, 0, unit, SPOT_ID);
    index[CITADEL_SCENE] = event_object(d, ev, EVENT_ID_EVENT, -1, unit, 0);
    add_action(d, ev, citadel_if, COUNT(citadel_if), citadel_do, COUNT(citadel_do), index);

    return added && !d->bad;
}

/* --- under1: the Elder God's briefing and hint for count 6 --- */

/* a copy of the scene `from` as event `number`, with the citadel line as its
 * voice: 1, or 0 */
static int copy_scene(Drm *d, int from, int number)
{
    static const short voice[] = { GAME, ATTR(ATTR_VOICEPLAY), 12 };
    long source = find_event(d, from), list = ptr(d, source + E_OBJECTS), unit = g32(d, L_UNIT_ID), ev;
    int count = (source != 0) ? g16(d, source + 2) : 0, n = 0, at, i, ok = 0;
    int *index = (int *)malloc((size_t)(count + 1) * sizeof(int));
    short *w = NULL;

    if ((source != 0) && (index != NULL) && (d->body[source + 4] == 1) && (find_event(d, number) == 0) &&
        ((w = script_words(d, ptr(d, ptr(d, source + E_ACTIONS)), &n)) != NULL) &&
        objects_fit(w, n, count) && ((at = find_statement(w, n, 0, voice, COUNT(voice))) >= 0))
    {
        w[at + COUNT(voice)] = VOICE_CITADEL;
        ev = add_event(d, number);
        ok = 1;

        for (i = 0; (i < count) && !d->bad; i++)
        {
            long ob = ptr(d, list + i * 4);

            ok &= (g16(d, ob) == EVENT_ID_INSTANCE) && (g32(d, ob + 4) == unit);
            index[i] = event_object(d, ev, EVENT_ID_INSTANCE, 0, unit, g32(d, ob + 8));
        }

        add_action(d, ev, NULL, 0, w, n, index);
    }

    free(index);
    free(w);

    return ok && !d->bad;
}

/* One more action for event 2 (`ev`), which has the counters: the one that
 * calls the scene `from` at count 5, for the scene `to` at count 6. 1, or 0. */
static int next_count(Drm *d, long ev, int from, int to)
{
    static const short count[] = { VARIABLE(ANY, 0), NUM(5) };
    long unit = g32(d, L_UNIT_ID);
    const short call[] = { CALL(event_object(d, ev, EVENT_ID_EVENT, from, unit, 0)) };
    int scene = event_object(d, ev, EVENT_ID_EVENT, to, unit, 0), actions = d->body[ev + 4], i, n = 0, m = 0, at, k, ok = 0;

    for (i = 0; (i < actions) && !ok; i++)
    {
        long condition = ptr(d, ptr(d, ev + E_CONDITIONS) + i * 4), action = ptr(d, ptr(d, ev + E_ACTIONS) + i * 4);
        short *w = (condition != 0) ? script_words(d, condition, &n) : NULL;
        short *body = ((w != NULL) && (action != 0)) ? script_words(d, action, &m) : NULL;

        if ((body != NULL) && ((at = find_statement(body, m, 0, call, COUNT(call))) >= 0) &&
            ((k = find_statement(w, n, 0, count, COUNT(count))) >= 0))
        {
            body[at + 1] = (short)scene;
            w[k + COUNT(count) - 1] = 6;
            add_action(d, ev, w, n, body, m, NULL);
            ok = 1;
        }

        free(body);
        free(w);
    }

    return ok && !d->bad;
}

static int kain2_elder(Drm *d)
{
    long ev = find_event(d, 2);

    /* events -7 and -16 are the briefing and the hint of count 5 */
    return (ev != 0) && (g32(d, L_UNIT_ID) == hash_unit(ELDER_UNIT)) && copy_scene(d, -7, -17) && copy_scene(d, -16, -18) &&
        next_count(d, ev, -7, -17) && next_count(d, ev, -16, -18);
}

/* --- all of it --- */

int uncut_kain2(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t reportSize)
{
    enum { FIGHT, DOOR, ELDER, DUMAH, LEVELS, SNF = LEVELS, SMF, DUMAH_SNF, DUMAH_SMF, FILES };
    static const char *const path[FILES] =
    {
        UNCUT_KAIN2_CHRONO1, UNCUT_KAIN2_CHRONO18, UNCUT_KAIN2_UNDER1, UNCUT_KAIN2_NIGHTA4,
        UNCUT_KAIN2_CHRONO1_SNF, UNCUT_KAIN2_CHRONO1_SMF, UNCUT_KAIN2_NIGHTA4_SNF, UNCUT_KAIN2_NIGHTA4_SMF
    };
    unsigned char *in[FILES], *out[DUMAH] = { NULL, NULL, NULL };
    long size[FILES], outSize[DUMAH];
    Drm d[LEVELS];
    Bank bank, dumah;
    int ok = 0, i;

    memset(d, 0, sizeof(d));
    memset(in, 0, sizeof(in));

    for (i = 0; i < FILES; i++)
    {
        size[i] = 0;
        in[i] = read(ctx, path[i], &size[i]);

        if ((in[i] == NULL) || ((i < LEVELS) && !level_load(&d[i], in[i], size[i])))
        {
            snprintf(report, reportSize, "%s isn't on the disc as expected", path[i]);
            goto done;
        }
    }

    bank.snf = in[SNF];
    bank.snfSize = size[SNF];
    bank.smf = in[SMF];
    bank.smfSize = size[SMF];
    dumah.snf = in[DUMAH_SNF];
    dumah.snfSize = size[DUMAH_SNF];
    dumah.smf = in[DUMAH_SMF];
    dumah.smfSize = size[DUMAH_SMF];

    /* the first two read chrono18 and under1 as the disc has them */
    ok = kain2_fight(&d[FIGHT], &d[DOOR], &d[DUMAH], &bank, &dumah) && kain2_door(&d[DOOR], &d[ELDER]) && kain2_elder(&d[ELDER]);
    in[SNF] = bank.snf;
    in[SMF] = bank.smf;

    if (!ok)
    {
        snprintf(report, reportSize, "the scripts or sounds of chrono1, chrono18, under1 or nighta4 aren't as expected");
        goto done;
    }

    for (i = 0; i < DUMAH; i++)
    {
        if ((out[i] = drm_save(&d[i], &outSize[i])) == NULL)
        {
            snprintf(report, reportSize, "no memory");
            ok = 0;
            goto done;
        }
    }

    for (i = 0; i < DUMAH; i++)
    {
        add(ctx, path[i], out[i], outSize[i]);
    }

    add(ctx, path[SNF], bank.snf, bank.snfSize);
    add(ctx, path[SMF], bank.smf, bank.smfSize);
    snprintf(report, reportSize, "the Shift at Will scene as chrono1's event -7 with its sounds, the citadel scene in chrono18, the line in under1");

done:
    for (i = 0; i < FILES; i++)
    {
        if (i < LEVELS)
        {
            drm_free(&d[i]);
        }

        free(in[i]);

        if (i < DUMAH)
        {
            free(out[i]);
        }
    }

    return ok;
}
