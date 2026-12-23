/* The game around the event code (EVENT.c), for the tests that load built level
 * files and run their scripts. The stubs of the game's functions write what a
 * script does into a trace, one line each, with the frames between them.
 *
 * The include comes after the test's builder: UNIT_COUNT, INSTANCES, make_images(),
 * build(), which counts the files in `added`. The test also has voice_length(). */
#ifndef REWRAITHED_TEST_EVENT_GAME_H
#define REWRAITHED_TEST_EVENT_GAME_H

#include "level_image.h"
#include "Game/CAMERA.h"
#include "Game/GAMELOOP.h"
#include "Game/LOAD3D.h"
#include "Game/SAVEINFO.h"
#include "Game/SCRIPT.h"
#include "Game/SOUND.h"
#include "Game/SPLINE.h"

#include <stdarg.h>

short gEndGameNow;                  /* GAMELOOP.c */
GlobalSaveTracker *GlobalSave;      /* SAVEINFO.c */

enum { EFFECTS = 16 };

/* an instance of the scripts, by its intro */
typedef struct { int unit; long id; } Prop;

static int voice_length(int number);        /* the frames of a voice line */

static Level *levels[UNIT_COUNT];
static void *buffers[UNIT_COUNT];
static void *old_buffers[UNIT_COUNT];
static Instance raziel;
static Instance props[INSTANCES];
static Object prop_object;
static ObjectEffect effects[EFFECTS];
static G2AnimKeylist *no_keylist;
static InstanceList instance_list;
static SplineDef spline_def;
static int asleep = -1;         /* a unit whose events do not run */
static int voice_frames;
static int waited;
static int place[3];            /* the last SetPositionData */
static const char *(*place_note)(void);     /* what a test adds to the line of a new position */
static char trace[8192];

/* one line of the trace, after the frames that passed since the last one */
static void note(const char *format, ...)
{
    size_t used = strlen(trace);
    va_list args;

    if (waited > 0)
    {
        used += (size_t)snprintf(trace + used, sizeof(trace) - used, "wait %d\n", waited);
        waited = 0;
    }
    va_start(args, format);
    used += (size_t)vsnprintf(trace + used, sizeof(trace) - used, format, args);
    va_end(args);
    CHECK(used + 2 < sizeof(trace));
    strcat(trace, "\n");
}

static const char *name_of(Instance *instance)
{
    static char name[32];

    if (instance == &raziel)
    {
        return "raziel";
    }
    snprintf(name, sizeof(name), "%s#%ld", instance->intro->name, instance->intro->intronum);
    return name;
}

/* the intro that owns a camera path's MultiSpline */
static const char *path_of(MultiSpline *multi)
{
    static char name[2][32];
    static int turn;

    turn ^= 1;
    strcpy(name[turn], "-");
    for (int u = 0; u < UNIT_COUNT && multi != NULL; u++)
    {
        for (int i = 0; levels[u] != NULL && i < levels[u]->numIntros; i++)
        {
            if (levels[u]->introList[i].multiSpline == multi)
            {
                snprintf(name[turn], sizeof(name[turn]), "%s#%ld", levels[u]->introList[i].name, levels[u]->introList[i].intronum);
            }
        }
    }
    return name[turn];
}

/* the marker of a sound, and the sound's number */
static const char *sound_of(SoundInstance *soundInst)
{
    static char name[32];

    for (int u = 0; u < UNIT_COUNT; u++)
    {
        for (int i = 0; i < levels[u]->NumberOfSFXMarkers; i++)
        {
            SFXMkr *marker = &levels[u]->SFXMarkerList[i];

            if (soundInst >= marker->sfxTbl && soundInst < marker->sfxTbl + 4)
            {
                snprintf(name, sizeof(name), "%ld %d", marker->uniqueID, (int)(soundInst - marker->sfxTbl));
                return name;
            }
        }
    }
    CHECK(!"a sound of no marker");
    return NULL;
}

static Intro *find_intro(int unit, long id)
{
    for (int i = 0; i < levels[unit]->numIntros; i++)
    {
        if (levels[unit]->introList[i].UniqueID == id)
        {
            return &levels[unit]->introList[i];
        }
    }
    return NULL;
}

static Event *find_event(int unit, int number)
{
    EventPointers *events = levels[unit]->PuzzleInstances;

    for (int i = 0; i < events->numPuzzles; i++)
    {
        if (events->eventInstances[i]->eventNumber == number)
        {
            return events->eventInstances[i];
        }
    }
    return NULL;
}

/* A built file, loaded as the game loads a level: relocated in place, the
 * body moved to the start. Every pointer the loader resolved must land in
 * the level. */
static void load_unit(int unit, const unsigned char *file, long size)
{
    long table, count, offset;
    intptr_t *data, *moved;

    count = (long)get32(file);
    data = malloc((size_t)size);
    memcpy(data, file, (size_t)size);
    table = LOAD_RelocBinaryData(data, size);
    CHECK(table == ((count + 512) / 512) * 512 * 4);
    for (long i = 0; i < count; i++)
    {
        uintptr_t target = *(uintptr_t *)((char *)data + get32(file + 4 + 4 * i));
        CHECK(target >= (uintptr_t)data && target <= (uintptr_t)data + (uintptr_t)(size - table));
    }
    /* The level's events move to a copy, as MEMPACK_RelocateAreaType moves a
     * level. A list, an object or a script that two events share moves two
     * times, and the scripts then fail. */
    moved = malloc((size_t)size);
    memcpy(moved, data, (size_t)size);
    offset = (long)((char *)moved - (char *)data);
    levels[unit] = (Level *)moved;
    if (levels[unit]->PuzzleInstances != NULL)
    {
        levels[unit]->PuzzleInstances = (EventPointers *)((char *)levels[unit]->PuzzleInstances + offset);
        EVENT_UpdatePuzzlePointers(levels[unit]->PuzzleInstances, offset);
        for (int i = 0; i < ((Level *)data)->PuzzleInstances->numPuzzles; i++)
        {
            memset(((Level *)data)->PuzzleInstances->eventInstances[i], 0xEE, sizeof(Event));     /* the old events */
        }
    }
    free(buffers[unit]);
    free(old_buffers[unit]);
    buffers[unit] = moved;
    old_buffers[unit] = data;       /* the intros and the terrain stay here */
}

/* The loaded units (load_unit) as stream units, with an instance for each prop of
 * the scripts. Raziel is in the first unit. */
static void start_units(const Prop *prop)
{
    memset(&StreamTracker, 0, sizeof(StreamTracker));
    memset(&gameTrackerX, 0, sizeof(gameTrackerX));
    memset(&theCamera, 0, sizeof(theCamera));
    memset(&raziel, 0, sizeof(raziel));
    memset(props, 0, sizeof(props));
    memset(&instance_list, 0, sizeof(instance_list));
    trace[0] = 0;
    voice_frames = 0;
    waited = 0;
    asleep = -1;
    gEndGameNow = 0;
    prop_object.numberOfEffects = EFFECTS;
    prop_object.effectList = effects;
    prop_object.animList = &no_keylist;     /* an object with animations */
    gameTrackerX.playerInstance = &raziel;
    gameTrackerX.instanceList = &instance_list;
    gameTrackerX.timeMult = 4096;
    gameTrackerX.debugFlags = 0x80000;      /* voices on */
    raziel.currentStreamUnitID = levels[0]->streamUnitID;
    raziel.object = &prop_object;
    EVENT_Init();

    for (int u = 0; u < UNIT_COUNT; u++)
    {
        StreamTracker.StreamList[u].used = 2;
        StreamTracker.StreamList[u].StreamUnitID = levels[u]->streamUnitID;
        StreamTracker.StreamList[u].level = levels[u];
        /* an intro with no object, as LoadLevelObjects (STREAM.c) marks the
         * markers and the camera paths (the props lose the mark below) */
        for (int i = 0; i < levels[u]->numIntros; i++)
        {
            levels[u]->introList[i].flags |= 0x4000;
        }
    }
    for (int i = 0; i < INSTANCES; i++)
    {
        Intro *in = find_intro(prop[i].unit, prop[i].id);

        CHECK(in != NULL);
        in->flags &= ~0x4000;
        props[i].intro = in;
        props[i].introUniqueID = in->UniqueID;
        props[i].object = &prop_object;
        props[i].currentStreamUnitID = levels[prop[i].unit]->streamUnitID;
        props[i].flags = (in->flags & 0x80) ? 0x800 : 0;      /* INSTANCE_IntroduceInstance */
        props[i].next = (i + 1 < INSTANCES) ? &props[i + 1] : NULL;
    }
    instance_list.first = props;
    for (int u = 0; u < UNIT_COUNT; u++)
    {
        if (levels[u]->PuzzleInstances != NULL)
        {
            EVENT_AddStreamToInstanceList(&StreamTracker.StreamList[u]);
        }
    }
}

/* `frames` of the game's event processing. The game moves the water before the
 * scripts (GAMELOOP_Process), so its first step comes one frame later there. */
static void run(int frames)
{
    for (int f = 0; f < frames; f++)
    {
        for (int u = 0; u < UNIT_COUNT; u++)
        {
            if (u != asleep && levels[u]->PuzzleInstances != NULL)
            {
                EVENT_ProcessEvents(levels[u]->PuzzleInstances, levels[u]);
            }
        }
        EVENT_DoProcess();
        /* PLAYTO gives an instance its last frame. The line comes after the
         * frame's other lines. */
        for (int i = 0; i < INSTANCES; i++)
        {
            if (props[i].targetFrame != 0)
            {
                note("play %s to %d", name_of(&props[i]), props[i].targetFrame);
                props[i].targetFrame = 0;
            }
        }
        voice_frames -= (voice_frames > 0);
        waited++;
    }
}

static void expect(const char *expected)
{
    if (strcmp(trace, expected) != 0)
    {
        fprintf(stderr, "%s %s: the trace is\n%s", VARIANT, scenario, trace);
    }
    CHECK(strcmp(trace, expected) == 0);
    trace[0] = 0;
    waited = 0;
}

/* a point of an intro's path from `base`, as the game's spline code reads it */
static void check_point(Intro *in, int frame, const short *base, int x, int y, int z)
{
    Spline *path = in->multiSpline->positional;
    SVector point;

    CHECK(SplineSetDef2FrameNumber(path, &spline_def, frame) == 0 && SplineGetData(path, &spline_def, &point) != 0);
    CHECK(abs(point.x - base[0] - x) <= 1 && abs(point.y - base[1] - y) <= 1 && abs(point.z - base[2] - z) <= 1);
}

/* a disc that is not as expected: `change` spoils the fresh images. No file is made, and the report says why */
typedef struct
{
    const char *name;
    void (*change)(int value);
    int value;
    const char *why;
} Refusal;

static void check_refusal(const Refusal *r)
{
    char report[256];

    scenario = r->name;
    make_images();
    r->change(r->value);
    CHECK(build(report, sizeof(report)) == 0 && added == 0);
    if (strcmp(report, r->why) != 0)
    {
        fprintf(stderr, "%s %s: \"%s\"\n", VARIANT, r->name, report);
    }
    CHECK(strcmp(report, r->why) == 0);
}

static void free_units(void)
{
    for (int u = 0; u < UNIT_COUNT; u++)
    {
        free(buffers[u]);
        free(old_buffers[u]);
    }
}

/* --- the game's functions the event code calls --- */

StreamUnit *STREAM_GetStreamUnitWithID(long id)
{
    for (int u = 0; u < UNIT_COUNT; u++)
    {
        if (StreamTracker.StreamList[u].used == 2 && StreamTracker.StreamList[u].StreamUnitID == id)
        {
            return &StreamTracker.StreamList[u];
        }
    }
    return NULL;
}

Level *STREAM_GetLevelWithID(long id)
{
    StreamUnit *unit = STREAM_GetStreamUnitWithID(id);

    return (unit != NULL) ? unit->level : NULL;
}

/* the unit of an intro */
StreamUnit *STREAM_WhichUnitPointerIsIn(void *pointer)
{
    for (int u = 0; u < UNIT_COUNT; u++)
    {
        if ((Intro *)pointer >= levels[u]->introList && (Intro *)pointer < levels[u]->introList + levels[u]->numIntros)
        {
            return &StreamTracker.StreamList[u];
        }
    }
    CHECK(!"an intro of no unit");
    return NULL;
}

Intro *INSTANCE_FindIntro(long areaID, long introUniqueID)
{
    for (int u = 0; u < UNIT_COUNT; u++)
    {
        if (levels[u] != NULL && levels[u]->streamUnitID == areaID)
        {
            return find_intro(u, introUniqueID);
        }
    }
    return NULL;
}

/* Raziel's handler of 0x40015 adds its data to Raziel.Abilities (RAZIEL.c) */
void INSTANCE_Post(Instance *Inst, int Message, intptr_t Data)
{
    if (Message == 0x8000008 || Message == 0x40003)     /* an animation: its stub wrote the line */
    {
        return;
    }
    if (Message == 0x4000F)                             /* a look: Data is SetPositionData's */
    {
        note("post %s %x", name_of(Inst), Message);
        return;
    }
    if (Message == 0x4000A || Message == 0x4000B || Message == 0x40016)
    {
        note("%s %s %d %d %d%s", (Message == 0x4000A) ? "position" : (Message == 0x4000B) ? "rotation" : "walk", name_of(Inst), place[0], place[1], place[2],
             (Message == 0x4000A && place_note != NULL) ? place_note() : "");
        return;
    }
    note("post %s %x %ld", name_of(Inst), Message, (long)Data);
}

void INSTANCE_Broadcast(Instance *sender, long whatAmIMask, int Message, intptr_t Data)
{
    CHECK(sender == NULL);
    note("broadcast %ld %x %ld", whatAmIMask, Message, (long)Data);
}

void ScriptKillInstance(Instance *instance, int effect)
{
    note("kill %s %d", name_of(instance), effect);
}

void SOUND_SetMusicModifier(long modifier)
{
    note("music %ld", modifier);
}

void FX_StartInstanceEffect(Instance *instance, ObjectEffect *effect, int InitFlag)
{
    CHECK(InitFlag == 0);
    note("effect %s %d %s", name_of(instance), (int)(effect - effects), (instance->flags & 0x800) ? "hidden" : "shown");
}

void CAMERA_SetMode(Camera *camera, long mode)
{
    CHECK(camera == &theCamera);
    if (mode != 5)
    {
        note("camera mode %ld", mode);
        return;
    }
    note("camera %s %s", path_of(camera->Spline00), path_of(camera->Spline01));
    camera->Spline00 = camera->Spline01 = NULL;
}

void CAMERA_SetSmoothValue(Camera *camera, long smooth)
{
    (void)camera;
    if (smooth != 0)
    {
        note("camera smooth %ld", smooth);
    }
}

void CAMERA_Adjust_distance(Camera *camera, long dist)
{
    (void)camera;
    note("camera distance %ld", dist);
}

void CAMERA_SetInstanceFocus(Camera *camera, Instance *instance)
{
    (void)camera;
    note("focus %s", name_of(instance));
}

void CAMERA_SetShake(Camera *camera, long shake, long scale)
{
    CHECK(camera == &theCamera);
    note("shake %ld %ld", shake, scale);
}

void CAMERA_RestoreMode(Camera *camera)
{
    (void)camera;
    note("camera restore");
}

void LOAD_PlayXA(int number)
{
    note("voice %d", number);
    voice_frames = voice_length(number);
}

int LOAD_IsXAInQueue(void)
{
    return voice_frames > 0;
}

int VOICEXA_IsPlaying(void)
{
    return (voice_frames > 0) ? 2 : 0;
}

void GAMEPAD_Shock(int motor0_speed, int motor0_time, int motor1_speed, int motor1_time)
{
    note("shock %d %d %d %d", motor0_speed, motor0_time, motor1_speed, motor1_time);
}

int SOUND_IsInstanceSoundLoaded(unsigned char *sfxFileData, long soundNumber)
{
    (void)sfxFileData;
    (void)soundNumber;
    return 1;
}

void SOUND_StartInstanceSound(SoundInstance *soundInst)
{
    note("sound %s start", sound_of(soundInst));
}

void SOUND_StopInstanceSound(SoundInstance *soundInst)
{
    note("sound %s stop", sound_of(soundInst));
}

void SOUND_SetInstanceSoundVolume(SoundInstance *soundInst, long volumeChangeAmt, long time)
{
    note("sound %s volume %ld %ld", sound_of(soundInst), volumeChangeAmt, time);
}

void SOUND_SetInstanceSoundPitch(SoundInstance *soundInst, long pitchChangeAmt, long time)
{
    note("sound %s pitch %ld %ld", sound_of(soundInst), pitchChangeAmt, time);
}

intptr_t SetAnimationInstanceSwitchData(Instance *instance, int anim, int frame, int frames, int mode)
{
    CHECK(frame == 0);
    note("animation %s %d frames %d mode %d", name_of(instance), anim, frames, mode);
    return 0;
}

intptr_t SetActionPlayHostAnimationData(Instance *instance, Instance *host, int newAnim, int newFrame, int frames, int mode)
{
    CHECK(instance == &raziel && frames == 0);
    note("host animation raziel %s %d frame %d mode %d", name_of(host), newAnim, newFrame, mode);
    return 0;
}

MultiSpline *SCRIPT_GetMultiSpline(Instance *instance, unsigned long *isParent, unsigned long *isClass)
{
    *isParent = *isClass = 0;
    return instance->intro->multiSpline;
}

SplineDef *SCRIPT_GetPosSplineDef(Instance *instance, MultiSpline *multi, unsigned long isParent, unsigned long isClass)
{
    (void)instance;
    (void)multi;
    (void)isParent;
    (void)isClass;
    return &spline_def;
}

void SCRIPT_InstanceSplineSet(Instance *instance, short frameNum, SplineDef *splineDef, SplineDef *rsplineDef, SplineDef *ssplineDef)
{
    (void)splineDef;
    (void)rsplineDef;
    (void)ssplineDef;
    note("spline %s frame %d", name_of(instance), frameNum);
}

int SCRIPT_GetSplineFrameNumber(Instance *instance, SplineDef *splineDef)
{
    (void)instance;
    (void)splineDef;
    return 0;
}

/* the doors have no keys in the test's levels */
short SCRIPTCountFramesInSpline(Instance *instance)
{
    Spline *path = instance->intro->multiSpline->positional;
    short frames = (path != NULL) ? 0 : 100;

    for (int i = 0; path != NULL && i < path->numkeys; i++)
    {
        frames += path->key[i].count;
    }
    return frames;
}

uintptr_t INSTANCE_Query(Instance *Inst, int Query)
{
    (void)Inst;
    (void)Query;
    return 0;
}

intptr_t SetPositionData(int x, int y, int z)
{
    place[0] = x;
    place[1] = y;
    place[2] = z;
    return 0;
}

long port_uncut_forge_voice(long number)
{
    return number;
}

/* Not reached by these scripts. The function of a module that a test links takes the place of its stub.
 * (prefix.h removes the other spelling of the attribute.) */
#define UNUSED(signature) __attribute((weak)) signature { CHECK(!"called"); }
#define UNUSED_VALUE(signature) __attribute((weak)) signature { CHECK(!"called"); return 0; }

UNUSED_VALUE(int port_rcos(int a))
UNUSED_VALUE(MATRIX *RotMatrixZYX(SVECTOR *r, MATRIX *m))
UNUSED(void G2Quat_Slerp_VM(long ratio, G2Quat *quatA, G2Quat *quatB, G2Quat *quatOut, int spin))
UNUSED(void G2Quat_ToEuler(G2Quat *quat, G2EulerAngles *euler, int order))
UNUSED(void CAMERA_Adjust_roll(long roll_degrees, int frames))
UNUSED(void CAMERA_Adjust_rotation(Camera *camera, long rotation))
UNUSED(void CAMERA_Adjust_tilt(Camera *camera, long tilt))
UNUSED(void CINE_PlayIngame(int number))
UNUSED(void COLLIDE_HandleSignal(Instance *instance, Signal *signal, long numSignals, int dontForceDoSignal))
UNUSED(void COLLIDE_UpdateAllTransforms(Instance *instance, SVECTOR *offset))
UNUSED(void DisplayHintBox(int len, int y))
UNUSED(void FONT_FontPrintCentered(char *text, long y))
UNUSED_VALUE(int FONT_GetStringWidth(char *str))
UNUSED(void FX_Start_Rain(int percent))
UNUSED(void FX_Start_Snow(int percent))
UNUSED_VALUE(int GAMELOOP_GetTimeOfDay(void))
UNUSED(void GAMELOOP_SetGameTime(long timeOfDay))
UNUSED_VALUE(char *localstr_get(localstr_t id))
UNUSED_VALUE(int PHYSOBS_CheckObjectAxisAlignment(MATRIX *m0, MATRIX *m1, SVector *axis))
UNUSED(void SAVE_DeleteSavedEvent(long areaID, long eventNumber))
UNUSED_VALUE(void *SAVE_GetSavedBlock(long saveType, long extraSize))
UNUSED_VALUE(SavedBasic *SAVE_GetSavedEvent(long areaID, long eventNumber))
UNUSED_VALUE(SavedBasic *SAVE_GetSavedNextEvent(long areaID, SavedBasic *curSave))
UNUSED(void SAVE_SetDeadDeadBit(int uniqueID, long set))
UNUSED(void SAVE_UndestroyInstance(Instance *instance))
UNUSED_VALUE(intptr_t SetMonsterAlarmData(Instance *sender, Position *position, int type))
UNUSED_VALUE(intptr_t SetObjectData(int x, int y, int PathNumber, Instance *Force, int node))
UNUSED_VALUE(MultiSignal *SIGNAL_FindSignal(Level *level, long id))
UNUSED(void SOUND_ResetMusicModifier(long modifier))
UNUSED(void SOUND_SetVoiceVolume(int newVolume))
UNUSED_VALUE(int STREAM_IsMorphInProgress(void))
UNUSED(void VM_ProcessVMObjectSetColor_S(Level *level, VMObject *vmobject))
UNUSED(void VM_VMObjectSetTable(Level *level, VMObject *vmobject, int table))
UNUSED_VALUE(Instance *INSTANCE_FindWithName(long areaID, char *instanceName, Instance *startInstance))
UNUSED_VALUE(Instance *INSTANCE_IntroduceInstance(Intro *intro, short streamUnitID))

/* PsyCross's library also has GUI references. The fixture never opens it. */
void port_osd_note(const char *format, ...) { (void)format; }
void PsyX_PortVideoHotkey(int scancode) { (void)scancode; }
void PsyX_PortCycleDisplay(void) {}
int port_feedback_allowed(int y) { (void)y; return 0; }
void port_save_screenshot(const unsigned char *rgba, int width, int height)
{
    (void)rgba; (void)width; (void)height;
}

#endif
