/* uncut_kain2.c: the aftermath of the second Kain fight. The test makes small
 * levels in the layout of the disc's chrono1, chrono18, under1, pillars1 and
 * nighta4, and small sound files for chrono1 and nighta4. They hold only the
 * intros, objects, statements and sounds the builder looks for.
 * The built files go through the game's loader (LOAD_RelocBinaryData) and
 * its level relocation (EVENT_UpdatePuzzlePointers). Their scripts run in the
 * game's event code (EVENT.c). The stubs write what the scripts do into a
 * trace. */
#include "uncut_kain2.h"
#include "../common/level_image.h"

/* the game loads the first four. nighta4 is only a file of the builder */
enum { FIGHT_INDEX, DOOR_INDEX, ELDER_INDEX, ARIEL_INDEX, UNIT_COUNT, DUMAH_INDEX = UNIT_COUNT, IMAGE_COUNT };

/* the builder's files: the first three are the levels of the same index */
enum { DUMAH_FILE = 3, SNF_FILE, SMF_FILE, DUMAH_SNF_FILE, DUMAH_SMF_FILE, FILE_COUNT };

static Image images[IMAGE_COUNT];
static const char *const unit_name[IMAGE_COUNT] = { "chrono1", "chrono18", "under1", "pillars1", "nighta4" };
static int missing_file = -1;

/* chrono1's .snf and .smf, then nighta4's */
static SoundFile sounds[FILE_COUNT - SNF_FILE];

enum
{
    KAIN_ID = 50, HOST_ID, ENTRANCE_ID, RAZIEL_ID, PATH_ID, OLD_SOUND_ID = PATH_ID + 2, SILENT_ID,  /* chrono1, with 2 camera paths */
    DOOR_A_ID = 1475, DOOR_B_ID, DOOR_SOUND_ID = 1474, START_ID = 1473,                    /* chrono18 */
    HINT_ID = 200, BRIEF_ID, ELDER_PATH_ID,                 /* under1 */
    HINT_CAMERA_ID = 210, HINT_TARGET_ID,
    DUMAH_OTHER_ID = 300, DUMAH_SOUND_ID, DUMAH_ID,         /* nighta4 */
    /* the builder's */
    SOUL_ID = 6468, FLASH_ID, STAND_ID, BLAST_ID, POSE_ID, CAMERA_ID, SOUND_ID = CAMERA_ID + 6, SPOT_ID, SPOT_CAMERA_ID,
};

/* the sfx of nighta4's marker: in both banks, only in nighta4's, in no bank */
enum { SHARED_SFX = 702, DUMAH_SFX = 701, NO_SFX = 703 };

static const short entrance_place[3] = { -9020, 410, -16100 };
static const short raziel_place[3] = { -5836, -320, -16348 };
static const short stand_place[3] = { -5836 + 546, -320 - 1380, -16348 };
static const short start_place[3] = { 1200, -3400, 500 };
static const short hint_place[3] = { 100, 200, 300 };

/* The sound data of nighta4's marker (SOUND.c): 0xBE 0xEF and the count,
 * then per sound a header of 14 bytes (type 1, the count of its sfx) and its
 * sfx IDs. */
static const unsigned char sound_data[] =
{
    0xBE, 0xEF, 2, 0,
    1, 1, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, SHARED_SFX & 255, SHARED_SFX >> 8,
    1, 2, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, NO_SFX & 255, NO_SFX >> 8, DUMAH_SFX & 255, DUMAH_SFX >> 8,
};

/* the first and the last statement of each block */
static const short dumah_blocks[][2] =
{
    { 145, 149 }, { 151, 152 }, { 182, 183 }, { 185, 188 }, { 190, 195 }, { 200, 206 }, { 208, 214 }, { 218, 239 }, { 243, 252 }
};
static const short hint_blocks[][2] = { { 1, 10 }, { 22, 27 } };

/* chrono1. Event -1 has the statements the meeting's cut looks for, with a
 * timer of its own length in each part. Event -4 opens the portal, marks
 * the fight as over and calls the ending. Event 4 calls the ending when its
 * variable 4 is set (the debug key on the disc). The level has two
 * sound markers of its own, one with no sound data. */
static void make_fight(int entrance)
{
    static const short meeting[] =
    {
        DO, TIMER(2), VOICE(393), TIMER(61),
        PLAYER, ATTR(ATTR_ANIMATE), ATTR(ATTR_HOSTINSTANCE), OBJ(1), SET,
        PLAYER, ATTR(ATTR_ANIMATE), ATTR(ATTR_ANIMATION), NUM(6), SET,
        PLAYER, ATTR(ATTR_ANIMATE), ATTR(ATTR_PLAYLOOP), END,
        GAME, ATTR(ATTR_CAMERA), ATTR(ATTR_SMOOTH), NUM(0), SET, TIMER(70),
        OBJ(0), ATTR(ATTR_LOOKAT), PLAYER, ATTR(ATTR_POSITION), SET, TIMER(41),
        VOICE(215), TIMER(8), GAME, ATTR(ATTR_WAITFORVOICEDONE), END,
        TIMER(3), VOICE(477), DONE
    };
    static const short defeat[] =
    {
        DO, OBJ(0), ATTR(ATTR_HIDE), END, VARIABLE(1, 3), NUM(2), SET, CALL(2), DONE
    };
    static const short ending[] = { DO, GAME, ATTR(ATTR_ENDGAMENOW), NUM(1), SET, DONE };
    static const short key_if[] = { IF, VARIABLE(0, 4), NUM(1), AND, ENDIF };
    static const short key_do[] = { DO, VARIABLE(0, 4), NUM(0), SET, CALL(1), DONE };
    static const int paths[2] = { 17, 35 };
    Image *im = &images[FIGHT_INDEX];
    long objects[3], codes[2], markers;

    level(im, unit_name[FIGHT_INDEX], 6);
    intro(im, "Kain", 0, KAIN_ID, 0, 0, 0);
    intro(im, "cronhstr", 0, HOST_ID, 0, 0, 0);
    intro(im, "marker", entrance, ENTRANCE_ID, entrance_place[0], entrance_place[1], entrance_place[2]);
    intro(im, "marker", 101, RAZIEL_ID, raziel_place[0], raziel_place[1], raziel_place[2]);
    for (int i = 0; i < 2; i++)
    {
        path_intro(im, "campath", paths[i], PATH_ID + i);
    }
    markers = sound_markers(im, 2);
    sound_marker(im, markers, 0, OLD_SOUND_ID, sound_data, 4);
    sound_marker(im, markers, 1, SILENT_ID, NULL, 0);

    objects[0] = object(im, EVENT_ID_INSTANCE, 0, im->unit, KAIN_ID);
    objects[1] = object(im, EVENT_ID_INSTANCE, 0, im->unit, HOST_ID);
    scene(im, -1, objects, 2, meeting, COUNT(meeting));
    objects[0] = object(im, EVENT_ID_TGROUP, 5, im->unit, 0);
    objects[1] = object(im, EVENT_ID_EVENT, 4, im->unit, 0);
    objects[2] = object(im, EVENT_ID_EVENT, -5, im->unit, 0);
    scene(im, -4, objects, 3, defeat, COUNT(defeat));
    scene(im, -5, NULL, 0, ending, COUNT(ending));
    objects[0] = object(im, EVENT_ID_EVENT, 4, im->unit, 0);
    objects[1] = object(im, EVENT_ID_EVENT, -5, im->unit, 0);
    codes[0] = script(im, key_if, COUNT(key_if));
    codes[1] = script(im, key_do, COUNT(key_do));
    event(im, 4, objects, 2, codes, 1);
    finish(im);
}

/* chrono18: the door's two halves, its sound marker and terrain group 1 as
 * objects of event 1. Raziel's start intro is in the corridor. */
static void make_door(int start)
{
    static const short open_if[] = { IF, VARIABLE(0, 1), NUM(1), AND, ENDIF };
    static const short open_do[] = { DO, OBJ(1), ATTR(ATTR_NOCOLLIDE), NUM(1), SET, VARIABLE(0, 1), NUM(0), SET, DONE };
    Image *im = &images[DOOR_INDEX];
    long objects[6], codes[2];

    level(im, unit_name[DOOR_INDEX], 2);
    intro(im, "raziel", start, START_ID, start_place[0], start_place[1], start_place[2]);
    path_intro(im, "nodoora", 0, DOOR_A_ID);
    path_intro(im, "nodoorb", 0, DOOR_B_ID);
    sound_marker(im, sound_markers(im, 1), 0, DOOR_SOUND_ID, NULL, 0);

    objects[0] = object(im, EVENT_ID_EVENT, 1, im->unit, 0);
    objects[1] = object(im, EVENT_ID_TGROUP, 1, im->unit, 0);
    objects[2] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DOOR_SOUND_ID);
    objects[3] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DOOR_A_ID);
    objects[4] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DOOR_B_ID);
    objects[5] = object(im, EVENT_ID_EVENT, 4, hash_unit(unit_name[FIGHT_INDEX]), 0);
    codes[0] = script(im, open_if, COUNT(open_if));
    codes[1] = script(im, open_do, COUNT(open_do));
    event(im, 1, objects, 6, codes, 1);
    finish(im);
}

/* the words of under1's event -16. The citadel scene takes the two blocks. */
static void make_hint(void)
{
#define BLOCKS hint_blocks, COUNT(hint_blocks)
    long_count = long_statement = 0;
    AT(0, DO);
    AT(1, PLAYER, ATTR(ATTR_STOPCONTROL), END);
    AT(3, PLAYER, ATTR(ATTR_SETPOSITION), OBJ(0), ATTR(ATTR_POSITION), SET);
    AT(5, PLAYER, ATTR(ATTR_SETROTATION), OBJ(0), ATTR(ATTR_ROTATION), SET);
    AT(8, CAMERA(ATTR_SPLINE1), OBJ(2), SET);
    AT(9, CAMERA(ATTR_SPLINE0), OBJ(1), SET);
    AT(10, CAMERA(ATTR_MODE), NUM(5), SET);
    AT(11, TIMER(6));
    AT(12, VOICE(403));
    AT(13, TIMER(90));
    AT(14, PLAYER, ATTR(ATTR_LOOKAT), OBJ(0), ATTR(ATTR_POSITION), SET);
    for (int k = 15; k < 22; k++)
    {
        AT(k, TIMER(3));
    }
    AT(22, TIMER(17));
    AT(24, GAME, ATTR(ATTR_SCREENWIPE), 7, 9, END);
    AT(27, PLAYER, ATTR(ATTR_STARTCONTROL), END);
    AT(28, DONE);
#undef BLOCKS
}

/* under1: event 2 with the briefing and the hint of count 5, and their
 * scenes (events -7 and -16, voice 403). `briefing_count` is the count of the
 * briefing. */
static void make_elder(int briefing_count)
{
    const short brief_if[] = { IF, VARIABLE(0, 1), NUM(1), AND, VARIABLE(0, 0), NUM(briefing_count), AND, ENDIF };
    static const short brief_do[] = { DO, TIMER(7), VARIABLE(0, 1), NUM(0), SET, CALL(1), DONE };
    static const short hint_if[] =
    {
        IF, VARIABLE(0, 3), NUM(0), AND, PLAYER, ATTR(ATTR_POSITION), OBJ(2), ATTR(ATTR_POSITION), AND,
        VARIABLE(0, 0), NUM(5), AND, ENDIF
    };
    static const short hint_do[] = { DO, TIMER(4), VARIABLE(0, 3), NUM(1), SET, CALL(3), DONE };
    static const short briefing[] =
    {
        DO, PLAYER, ATTR(ATTR_STOPCONTROL), END,
        CAMERA(ATTR_SPLINE0), OBJ(1), SET, TIMER(3), CAMERA(ATTR_MODE), NUM(5), SET, TIMER(2),
        VOICE(403), TIMER(33), PLAYER, ATTR(ATTR_LOOKAT), OBJ(0), ATTR(ATTR_POSITION), SET, TIMER(210),
        PLAYER, ATTR(ATTR_STARTCONTROL), END, DONE
    };
    Image *im = &images[ELDER_INDEX];
    long objects[4], codes[4];

    level(im, unit_name[ELDER_INDEX], 1);
    intro(im, "marker", 15, HINT_ID, hint_place[0], hint_place[1], hint_place[2]);
    intro(im, "marker", 9, BRIEF_ID, 0, 0, 0);
    path_intro(im, "campath", 21, ELDER_PATH_ID);
    path_intro(im, "campath", 41, HINT_CAMERA_ID);
    path_intro(im, "campath", 42, HINT_TARGET_ID);

    objects[0] = object(im, EVENT_ID_EVENT, 2, im->unit, 0);
    objects[1] = object(im, EVENT_ID_EVENT, -7, im->unit, 0);
    objects[2] = object(im, EVENT_ID_INSTANCE, 0, im->unit, HINT_ID);
    objects[3] = object(im, EVENT_ID_EVENT, -16, im->unit, 0);
    codes[0] = script(im, brief_if, COUNT(brief_if));
    codes[1] = script(im, brief_do, COUNT(brief_do));
    codes[2] = script(im, hint_if, COUNT(hint_if));
    codes[3] = script(im, hint_do, COUNT(hint_do));
    event(im, 2, objects, 4, codes, 2);
    objects[0] = object(im, EVENT_ID_INSTANCE, 0, im->unit, BRIEF_ID);
    objects[1] = object(im, EVENT_ID_INSTANCE, 0, im->unit, ELDER_PATH_ID);
    scene(im, -7, objects, 2, briefing, COUNT(briefing));
    objects[0] = object(im, EVENT_ID_INSTANCE, 0, im->unit, HINT_ID);
    objects[1] = object(im, EVENT_ID_INSTANCE, 0, im->unit, HINT_CAMERA_ID);
    objects[2] = object(im, EVENT_ID_INSTANCE, 0, im->unit, HINT_TARGET_ID);
    make_hint();
    scene(im, -16, objects, 3, long_words, long_count);
    finish(im);
}

/* pillars1: Ariel's counter is variable 2 of event 3 */
static void make_ariel(void)
{
    static const short nothing[] = { DO, DONE };
    Image *im = &images[ARIEL_INDEX];

    level(im, unit_name[ARIEL_INDEX], 1);
    scene(im, 3, NULL, 0, nothing, COUNT(nothing));
    finish(im);
}

/* The words of nighta4's event -1. The reward scene takes the nine blocks,
 * which have each object one time. Object 8 is Dumah. */
static void make_dumah_scene(int stranger)
{
#define BLOCKS dumah_blocks, COUNT(dumah_blocks)
    long_count = long_statement = 0;
    AT(0, DO);
    /* the data words have the values of script words (END and an object) */
    AT(2, CAMERA(ATTR_SHAKE), 5, 1, END);
    AT(145, GAME, ATTR(ATTR_PAD_SHOCK), 1, 2, 3, 4, END);
    AT(146, EFFECT(3, 5));
    AT(147, OBJ(2), ATTR(ATTR_UNHIDE), END);
    AT(149, EFFECT(2, 6));
    AT(151, OBJ(1), ATTR(ATTR_SOUND), 2, ATTR(ATTR_START), END);
    AT(152, OBJ(1), ATTR(ATTR_SOUND), 3, ATTR(ATTR_START), END);
    AT(182, CAMERA(ATTR_SMOOTH), NUM(0), SET);
    AT(183, CAMERA(ATTR_SPLINE0), OBJ(6), SET);
    AT(185, CAMERA(ATTR_MODE), NUM(5), SET);
    AT(188, OBJ(1), ATTR(ATTR_SOUND), 1, ATTR(ATTR_SET_PITCH), 6, 7, END);
    AT(190, EFFECT(3, 7));
    if (stranger)
    {
        AT(191, OBJ(8), ATTR(ATTR_HIDE), END);
    }
    AT(195, EFFECT(3, 8));
    AT(200, RAZIEL(ATTR_HOSTINSTANCE), OBJ(5), SET);
    AT(201, RAZIEL(ATTR_ANIMATION), NUM(7), SET);
    AT(202, RAZIEL(ATTR_START), END);
    AT(206, CAMERA(ATTR_SPLINE0), OBJ(7), SET);
    AT(208, CAMERA(ATTR_MODE), NUM(5), SET);
    AT(214, TIMER(9));
    AT(218, OBJ(2), ATTR(ATTR_HIDE), END);
    AT(221, EFFECT(4, 2));
    AT(239, TIMER(12));
    AT(243, RAZIEL(ATTR_ANIMATION), NUM(8), SET);
    AT(252, RAZIEL(ATTR_PLAYLOOP), END);
    AT(255, OBJ(8), ATTR(ATTR_HIDE), END);
    AT(256, DONE);
#undef BLOCKS
}

/* nighta4: event -1 starts sound 3 of its second sound marker. `magic` is
 * the first byte of that marker's sound data. With `stranger` a block of the
 * scene has Dumah in it. */
static void make_dumah(int magic, int stranger)
{
    static const struct { const char *name; short num; } prop[] =
    {
        { "walsoul", 4 }, { "comblst", 1 }, { "comblst", 2 }, { "boshost", 0 }, { "campath", 36 }, { "campath", 38 }, { "dumah", 0 }
    };
    Image *im = &images[DUMAH_INDEX];
    long objects[2 + COUNT(prop)], list;

    level(im, unit_name[DUMAH_INDEX], 1);
    list = sound_markers(im, 2);
    sound_marker(im, list, 0, DUMAH_OTHER_ID, NULL, 0);
    sound_marker(im, list, 1, DUMAH_SOUND_ID, sound_data, sizeof(sound_data));
    im->body[get32(im->body + list + sizeof(SFXMkr))] = (unsigned char)magic;
    objects[0] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DUMAH_OTHER_ID);
    objects[1] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DUMAH_SOUND_ID);
    for (int i = 0; i < COUNT(prop); i++)
    {
        intro(im, prop[i].name, prop[i].num, DUMAH_ID + i, 0, 0, 0);
        objects[2 + i] = object(im, EVENT_ID_INSTANCE, 0, im->unit, DUMAH_ID + i);
    }
    make_dumah_scene(stranger);
    scene(im, -1, objects, COUNT(objects), long_words, long_count);
    finish(im);
}

enum { DUMAH_RECORD = 16 + 24 + 8, DUMAH_RECORD_SIZE = 24 + 12 };   /* nighta4's record of DUMAH_SFX */

static void make_images(void)
{
    make_fight(1);
    make_door(0);
    make_elder(5);
    make_ariel();
    make_dumah(0xBE, 0);
    memset(sounds, 0, sizeof(sounds));
    snf(&sounds[SNF_FILE - SNF_FILE], 800, SHARED_SFX, 0);
    smf(&sounds[SMF_FILE - SNF_FILE], 800, 4, 0x11);
    smf(&sounds[SMF_FILE - SNF_FILE], SHARED_SFX, 8, 0x22);
    snf(&sounds[DUMAH_SNF_FILE - SNF_FILE], 900, DUMAH_SFX, SHARED_SFX);
    smf(&sounds[DUMAH_SMF_FILE - SNF_FILE], 900, 8, 0x33);
    smf(&sounds[DUMAH_SMF_FILE - SNF_FILE], DUMAH_SFX, 12, 0x44);
    smf(&sounds[DUMAH_SMF_FILE - SNF_FILE], SHARED_SFX, 4, 0x55);
    missing_file = -1;
}

/* --- the builder's files --- */

static struct
{
    unsigned char *data;
    long size;
} built[FILE_COUNT];
static int added;

static int file_number(const char *path)
{
    static const char *const paths[FILE_COUNT] =
    {
        UNCUT_KAIN2_CHRONO1, UNCUT_KAIN2_CHRONO18, UNCUT_KAIN2_UNDER1, UNCUT_KAIN2_NIGHTA4,
        UNCUT_KAIN2_CHRONO1_SNF, UNCUT_KAIN2_CHRONO1_SMF, UNCUT_KAIN2_NIGHTA4_SNF, UNCUT_KAIN2_NIGHTA4_SMF
    };
    int i = 0;

    while (i < FILE_COUNT && strcmp(path, paths[i]) != 0)
    {
        i++;
    }
    CHECK(i < FILE_COUNT);
    return i;
}

static unsigned char *read_file(void *ctx, const char *path, long *size)
{
    int i = file_number(path);
    unsigned char *file;

    CHECK(ctx == built);
    if (i == missing_file)
    {
        return NULL;
    }
    if (i < SNF_FILE)
    {
        return file_of(&images[(i == DUMAH_FILE) ? DUMAH_INDEX : i], size);
    }
    *size = sounds[i - SNF_FILE].size;
    file = malloc((size_t)*size);
    memcpy(file, sounds[i - SNF_FILE].data, (size_t)*size);
    return file;
}

static void add_file(void *ctx, const char *path, const unsigned char *data, long size)
{
    int i = file_number(path);

    CHECK(ctx == built && i != DUMAH_FILE && i <= SMF_FILE);
    free(built[i].data);
    built[i].data = malloc((size_t)size);
    memcpy(built[i].data, data, (size_t)size);
    built[i].size = size;
    added++;
}

static int build(char *report, size_t size)
{
    added = 0;
    return uncut_kain2(read_file, add_file, built, report, size);
}

/* --- the game around the event code --- */

enum { INSTANCES = 8, SOUL_PROP = 2 };

#include "../common/event_game.h"

static int voice_length(int number)
{
    (void)number;
    return 120;
}

/* The four units, loaded. Raziel is in chrono1. The builder does not change pillars1. */
static void start_game(void)
{
    static const Prop prop[INSTANCES] =
    {
        { FIGHT_INDEX, KAIN_ID }, { FIGHT_INDEX, HOST_ID }, { FIGHT_INDEX, SOUL_ID }, { FIGHT_INDEX, FLASH_ID },
        { FIGHT_INDEX, BLAST_ID }, { FIGHT_INDEX, POSE_ID }, { DOOR_INDEX, DOOR_A_ID }, { DOOR_INDEX, DOOR_B_ID },
    };
    long size;
    unsigned char *ariel = file_of(&images[ARIEL_INDEX], &size);

    for (int u = 0; u < ARIEL_INDEX; u++)
    {
        load_unit(u, built[u].data, built[u].size);
        CHECK(levels[u]->streamUnitID == images[u].unit);
    }
    load_unit(ARIEL_INDEX, ariel, size);
    free(ariel);
    start_units(prop);
}

/* the builder's files from fresh images, loaded */
static void build_and_start(const char *name)
{
    scenario = name;
    make_images();
    CHECK(build(NULL, 0) == 1);
    start_game();
}

/* --- what the builder made --- */

#define REFUSAL "the scripts or sounds of chrono1, chrono18, under1 or nighta4 aren't as expected"

static void check_build(void)
{
    char report[256];

    scenario = "the five files";
    make_images();
    CHECK(build(report, sizeof(report)) == 1 && added == 5);
    CHECK(strcmp(report, "the Shift at Will scene as chrono1's event -7 with its sounds, the citadel scene in chrono18, "
                         "the line in under1") == 0);
}

/* The new intros, as the game's loader reads them. The soul starts hidden
 * in the portal and ends over the place where Raziel stands. Each camera
 * path is a line of constant speed, so a quarter of its frames is a quarter
 * of its length. */
static void check_intros(void)
{
    static const struct
    {
        int unit;
        long id;
        const short *base;
        short from[3], to[3];
        int frames;
    } camera[] =
    {
        { FIGHT_INDEX, CAMERA_ID, raziel_place, { 5694, 905, 2500 }, { 5694, 905, 2500 }, 1 },
        { FIGHT_INDEX, CAMERA_ID + 1, raziel_place, { 4072, 68, 1300 }, { 1738, -839, 600 }, 150 },
        { FIGHT_INDEX, CAMERA_ID + 2, raziel_place, { 2403, 687, 700 }, { 3259, -1979, 700 }, 400 },
        { FIGHT_INDEX, CAMERA_ID + 3, raziel_place, { 1913, -731, 1000 }, { 1784, -982, 900 }, 120 },
        { FIGHT_INDEX, CAMERA_ID + 4, entrance_place, { -1015, -391, 551 }, { -1015, -391, 551 }, 1 },
        { FIGHT_INDEX, CAMERA_ID + 5, entrance_place, { 1854, 521, 751 }, { 1854, 521, 751 }, 1 },
        { DOOR_INDEX, SPOT_CAMERA_ID, start_place, { 747, 1454, 908 }, { 747, 1454, 908 }, 1 },
        { DOOR_INDEX, SPOT_CAMERA_ID + 1, start_place, { 0, 0, 352 }, { 0, 0, 352 }, 1 },
    };
    Intro *soul, *flash, *blast;
    char *names;

    build_and_start("the new intros");
    soul = find_intro(FIGHT_INDEX, SOUL_ID);
    flash = find_intro(FIGHT_INDEX, FLASH_ID);
    blast = find_intro(FIGHT_INDEX, BLAST_ID);
    CHECK(levels[FIGHT_INDEX]->numIntros == images[FIGHT_INDEX].introCount + 11);
    CHECK(levels[DOOR_INDEX]->numIntros == images[DOOR_INDEX].introCount + 3);
    CHECK(levels[FIGHT_INDEX]->terrain->numIntros == levels[FIGHT_INDEX]->numIntros);
    CHECK(levels[FIGHT_INDEX]->terrain->introList == levels[FIGHT_INDEX]->introList);
    CHECK(soul->flags == 0x80);
    CHECK(flash->position.x == stand_place[0] && flash->position.y == stand_place[1] &&
          flash->position.z == stand_place[2] + 54);
    CHECK(blast->position.x == raziel_place[0] + 3402 && blast->position.y == raziel_place[1] - 462 &&
          blast->position.z == raziel_place[2] + 1650);

    CHECK(soul->position.x == raziel_place[0] - 664 && soul->position.y == raziel_place[1] - 2380 &&
          soul->position.z == raziel_place[2] + 548);
    check_point(soul, 0, raziel_place, -664, -2380, 548);
    check_point(soul, 50, raziel_place, 2069, -890, 1400);      /* the first key of the circles */
    check_point(soul, 204, raziel_place, 3107, -1831, 1895);    /* the last */
    check_point(soul, 254, stand_place, 0, 0, 339);

    for (int i = 0; i < COUNT(camera); i++)
    {
        Intro *in = find_intro(camera[i].unit, camera[i].id);
        const short *from = camera[i].from, *to = camera[i].to;
        int frames = camera[i].frames;

        scenario = in->name;
        CHECK((in->flags & ~0x4000) == 0x10000);    /* start_game adds 0x4000 */
        for (int quarter = 0; quarter <= 4; quarter++)
        {
            int frame = frames * quarter / 4;

            check_point(in, frame, camera[i].base, from[0] + (to[0] - from[0]) * frame / frames,
                        from[1] + (to[1] - from[1]) * frame / frames, from[2] + (to[2] - from[2]) * frame / frames);
        }
    }

    names = levels[FIGHT_INDEX]->objectNameList;
    CHECK(strcmp(names, "raziel") == 0 && strcmp(names + 16, "walsoul") == 0 && strcmp(names + 32, "boshost") == 0 &&
          (unsigned char)names[48] == 255);
}

/* chrono1's sound marker for the scene has the sound data of nighta4's. The
 * sound files get the one sfx of that marker that only nighta4's files have. */
static void check_sounds(void)
{
    const unsigned char *snf, *smf;
    SFXMkr *marker;
    long size;

    build_and_start("the sounds");
    marker = levels[FIGHT_INDEX]->SFXMarkerList;
    CHECK(levels[FIGHT_INDEX]->NumberOfSFXMarkers == 3);
    CHECK(marker[0].uniqueID == OLD_SOUND_ID && memcmp(marker[0].soundData, sound_data, 4) == 0);
    CHECK(marker[1].uniqueID == SILENT_ID && marker[1].soundData == NULL);
    CHECK(marker[2].uniqueID == SOUND_ID && memcmp(marker[2].soundData, sound_data, sizeof(sound_data)) == 0);
    CHECK(marker[2].pos.x == stand_place[0] && marker[2].pos.y == stand_place[1] && marker[2].pos.z == stand_place[2]);

    snf = built[SNF_FILE].data;
    CHECK(built[SNF_FILE].size == 28 && get16(snf + 0x0A) == 3);
    CHECK(get16(snf + 0x14) == 800 && get16(snf + 0x16) == SHARED_SFX && get16(snf + 0x18) == DUMAH_SFX &&
          get16(snf + 0x1A) == 0);

    smf = built[SMF_FILE].data;
    size = sounds[SMF_FILE - SNF_FILE].size;
    CHECK(built[SMF_FILE].size == size + DUMAH_RECORD_SIZE && get16(smf + 8) == 3);
    CHECK(memcmp(smf + size, sounds[DUMAH_SMF_FILE - SNF_FILE].data + DUMAH_RECORD, DUMAH_RECORD_SIZE) == 0);
}

/* The fight's end, from Kain's exit (event -4): the reward scene in place
 * of the ending. Its blocks are those of the scene in nighta4. */
/* the reward's trace up to its first timer */
#define REWARD_START \
    "position raziel -5290 -1700 -16348\n" \
    "camera campath#17 campath#35\n" \
    "shock 1 8192 3 16384\n" \
    "effect comblst#3 5 shown\n" \
    "effect walsoul#1 6 shown\n" \
    "spline walsoul#1 frame 0\n" \
    "sound 6479 2 start\n" \
    "sound 6479 3 start\n" \
    "play walsoul#1 to 204\n"

static void check_reward(void)
{
    Event *elder, *ariel;
    BSPTree *portal, *door;

    build_and_start("the reward scene");
    elder = find_event(ELDER_INDEX, 2);
    ariel = find_event(ARIEL_INDEX, 3);
    portal = &levels[FIGHT_INDEX]->terrain->BSPTreeArray[5];
    door = &levels[DOOR_INDEX]->terrain->BSPTreeArray[1];
    elder->eventVariables[0] = 5;
    ariel->eventVariables[2] = 4;
    asleep = ELDER_INDEX;       /* its briefing is check_elder's */
    find_event(FIGHT_INDEX, -4)->processingPuppetShow = 1;      /* as a CALL */
    portal->flags = 0x1;        /* the disc's: a wall that is not drawn */
    run(950);       /* event -4 opens the portal (0x3), and the reward makes it solid in the same frame */
    expect(REWARD_START
           "wait 40\n"
           "rotation raziel 0 0 1227\n"
           "focus walsoul#1\n"
           "camera campath#210 -\n"
           "wait 2\n"
           "sound 6479 1 pitch 6 7\n"
           "wait 124\n"
           "effect comblst#3 7 shown\n"
           "wait 4\n"
           "effect comblst#3 8 shown\n"
           "host animation raziel boshost#0 7 frame 0 mode 1\n"
           "play walsoul#1 to 254\n"
           "wait 3\n"
           "focus raziel\n"
           "camera campath#211 -\n"
           "wait 16\n"
           "effect comblst#2 2 shown\n"
           "wait 29\n"
           "voice 430\n"
           "wait 101\n"
           "focus raziel\n"
           "camera campath#212 -\n"
           "wait 19\n"
           "focus raziel\n"
           "camera campath#213 -\n"
           "wait 8\n"
           "animation raziel 8 frames 0 mode 2\n"
           "wait 84\n"
           "camera campath#214 campath#215\n"
           "wait 50\n"
           "sound 1474 1 start\n"
           "sound 1474 0 start\n"
           "play nodoora#0 to 85\n"
           "play nodoorb#0 to 85\n"
           "wait 100\n"
           "post raziel 40015 64\n"
           "camera restore\n"
           "wait 10\n"
           "post raziel 40010 0\n"
           "post raziel 4000e 0\n");
    CHECK(gEndGameNow == 0);
    CHECK((portal->flags & 0x3) == 0x1 && (door->flags & 0x2) == 0x2);
    CHECK(props[SOUL_PROP].flags & 0x800);      /* the soul is hidden again */
    CHECK(elder->eventVariables[0] == 6 && elder->eventVariables[1] == 1 && ariel->eventVariables[2] == 5);
    CHECK(gameTrackerX.wipeType == 11 && gameTrackerX.wipeTime == 15);

    scenario = "the debug key of event 4";
    start_game();
    find_event(FIGHT_INDEX, 4)->eventVariables[4] = 1;
    run(30);
    expect(REWARD_START);
    CHECK(gEndGameNow == 0);
}

/* The meeting: the Retreat lines and their timers are gone. Raziel's pose
 * and Kain's look stay. */
static void check_meeting(void)
{
    build_and_start("the meeting");
    find_event(FIGHT_INDEX, -1)->processingPuppetShow = 1;
    run(60);
    expect("wait 1\n"
           "host animation raziel cronhstr#0 6 frame 0 mode 2\n"
           "post Kain#0 4000f\n"
           "wait 3\n"
           "voice 477\n");
}

/* chrono18: the citadel scene one time, after the fight, with Raziel in the
 * box at the corridor's marker */
static void check_citadel(void)
{
    Event *fight, *door;

    build_and_start("the citadel scene in the corridor");
    fight = find_event(FIGHT_INDEX, 4);
    door = find_event(DOOR_INDEX, 1);
    CHECK(door->numActions == 2);

    /* in a corner of the box (900, 900, 600) */
    raziel.currentStreamUnitID = images[DOOR_INDEX].unit;
    raziel.position.x = start_place[0] + 850;
    raziel.position.y = start_place[1] - 850;
    raziel.position.z = start_place[2] + 550;
    fight->eventVariables[3] = 1;       /* the fight is not over */
    run(20);
    fight->eventVariables[3] = 2;
    raziel.position.x += 100;           /* out of the box */
    run(20);
    expect("");
    raziel.position.x -= 100;
    run(200);
    expect("wait 1\n"
           "post raziel 4000e 1\n"
           "wait 1\n"
           "position raziel 1200 -3400 500\n"
           "wait 1\n"
           "rotation raziel 0 0 1739\n"
           "wait 2\n"
           "camera campath#1 campath#2\n"
           "voice 397\n"
           "wait 140\n"         /* the line, then the hint's second block */
           "post raziel 4000e 0\n");
    run(20);
    expect("");
    CHECK(door->eventVariables[0] == 1);
    CHECK(gameTrackerX.wipeType == 7 && gameTrackerX.wipeTime == 9);

    /* the disc's action is as it was */
    door->eventVariables[1] = 1;
    run(1);
    CHECK(door->eventVariables[1] == 0 && (levels[DOOR_INDEX]->terrain->BSPTreeArray[1].flags & 0x2));
}

/* under1: the briefing one time for count 6, the hint at marker 15 on each
 * visit, both with the citadel line. Count 5 has the disc's scenes. */
static void check_elder(void)
{
    static const char briefing[] =
        "wait 7\n"
        "post raziel 4000e 1\n"
        "wait 3\n"
        "camera campath#21 -\n"
        "wait 2\n"
        "voice %d\n"
        "wait 34\n"
        "post raziel 4000f\n"
        "wait 210\n"
        "post raziel 4000e 0\n";
    static const char hint[] =
        "wait 4\n"
        "post raziel 4000e 1\n"
        "wait 1\n"
        "position raziel 100 200 300\n"
        "wait 1\n"
        "rotation raziel 0 0 0\n"
        "wait 2\n"
        "camera campath#41 campath#42\n"
        "wait 6\n"
        "voice %d\n"
        "wait 91\n"
        "post raziel 4000f\n"
        "wait 41\n"
        "post raziel 4000e 0\n";
    char expected[256];
    Event *elder;

    for (int count = 5; count <= 6; count++)
    {
        int voice = (count == 6) ? 397 : 403;

        build_and_start((count == 6) ? "the Elder God, count 6" : "the Elder God, count 5");
        elder = find_event(ELDER_INDEX, 2);
        CHECK(elder->numActions == 4);
        elder->eventVariables[0] = (short)count;
        run(20);
        expect("");                     /* no new briefing waits */
        elder->eventVariables[1] = 1;
        run(500);
        snprintf(expected, sizeof(expected), briefing, voice);
        expect(expected);
        CHECK(elder->eventVariables[1] == 0 && elder->eventVariables[3] == 0);
        run(20);
        expect("");

        raziel.currentStreamUnitID = images[ELDER_INDEX].unit;
        run(20);
        expect("");                     /* Raziel is not on the marker */
        raziel.position.x = hint_place[0];
        raziel.position.y = hint_place[1];
        raziel.position.z = hint_place[2];
        run(300);
        snprintf(expected, sizeof(expected), hint, voice);
        expect(expected);
        CHECK(elder->eventVariables[3] == 1);
        run(20);
        expect("");                     /* Raziel stays on the marker */
        elder->eventVariables[3] = 0;   /* a new visit (the disc's action 14) */
        run(300);
        expect(expected);
    }
}

/* --- refusals --- */

static void no_file(int file) { missing_file = file; }
static void other_fight(int entrance) { make_fight(entrance); }
static void other_door(int start) { make_door(start); }
static void other_briefing(int count) { make_elder(count); }
static void other_magic(int magic) { make_dumah(magic, 0); }
static void stranger_in_scene(int stranger) { make_dumah(0xBE, stranger); }
static void lacking_dumah(int statement) { spoiled = statement; make_dumah(0xBE, 0); spoiled = 0; }
static void lacking_hint(int statement) { spoiled = statement; make_elder(5); spoiled = 0; }
static void no_objects(int image) { put32(images[image].body + offsetof(Level, objectNameList), 0); }
static void other_markers(int count) { put32(images[FIGHT_INDEX].body + offsetof(Level, NumberOfSFXMarkers), (unsigned long)count); }
static void short_dumah_ids(int size) { sounds[DUMAH_SNF_FILE - SNF_FILE].size = size; }

/* -1: larger than the file, and negative as a signed size */
static void other_wave(int size) { put32(sounds[DUMAH_SMF_FILE - SNF_FILE].data + DUMAH_RECORD + 0x14, (unsigned long)size); }

/* the briefing's event has fewer objects than its script names */
static void short_briefing_list(int objects) { put16(images[ELDER_INDEX].body + images[ELDER_INDEX].events[1] + 2, (unsigned int)objects); }
static void other_hint_event(int number) { put16(images[ELDER_INDEX].body + images[ELDER_INDEX].events[2], (unsigned int)number); }

/* the builder's own chrono1 as the disc's: it has event `number` */
static void built_twice(int number)
{
    static const short nothing[] = { DO, DONE };
    Image *im = &images[FIGHT_INDEX];
    long list = (long)get32(im->body + offsetof(Level, PuzzleInstances));

    scene(im, number, NULL, 0, nothing, COUNT(nothing));
    put32(im->body + list + 4 + 2 * 4, (unsigned long)im->events[im->eventCount - 1]);     /* in event -5's place, which the builder does not read */
}

static const Refusal refusals[] =
{
    { "no chrono18 on the disc", no_file, DOOR_INDEX, "\\kain2\\area\\chrono\\bin\\chrono18.drm isn't on the disc as expected" },
    { "no nighta4.smf on the disc", no_file, DUMAH_SMF_FILE, "\\kain2\\area\\nighta\\bin\\nighta4.smf isn't on the disc as expected" },
    { "no marker 1 in chrono1", other_fight, 2, REFUSAL },
    { "chrono1 has an event -7", built_twice, -7, REFUSAL },
    { "no raziel 0 in chrono18", other_door, 1, REFUSAL },
    { "under1's briefing names an object that its event lacks", short_briefing_list, 1, REFUSAL },
    { "under1 has no event -16", other_hint_event, -15, REFUSAL },
    { "under1 has no briefing of count 5", other_briefing, 4, REFUSAL },
    { "nighta4's scene has Dumah in a block", stranger_in_scene, 1, REFUSAL },
    { "nighta4's marker has no sound data", other_magic, 0, REFUSAL },
    { "chrono1 has -1 sound markers", other_markers, -1, "\\kain2\\area\\chrono\\bin\\chrono1.drm isn't on the disc as expected" },
    { "chrono1 has more sound markers than bytes", other_markers, 100000, "\\kain2\\area\\chrono\\bin\\chrono1.drm isn't on the disc as expected" },
    { "chrono1 has no object list", no_objects, FIGHT_INDEX, REFUSAL },
    { "nighta4.snf has no header", short_dumah_ids, 0x10, REFUSAL },
    { "a wave is larger than nighta4.smf", other_wave, -1, REFUSAL },
};

int main(void)
{
    check_build();
    check_intros();
    check_sounds();
    check_reward();
    check_meeting();
    check_citadel();
    check_elder();
    for (int i = 0; i < COUNT(refusals); i++)
    {
        check_refusal(&refusals[i]);
    }
    for (int i = 0; i < 2 * COUNT(dumah_blocks); i++)
    {
        check_refusal(&(Refusal){ "nighta4's scene lacks an end of a block", lacking_dumah, dumah_blocks[i / 2][i % 2], REFUSAL });
    }
    for (int i = 0; i < 2 * COUNT(hint_blocks); i++)
    {
        check_refusal(&(Refusal){ "under1's hint lacks an end of a block", lacking_hint, hint_blocks[i / 2][i % 2], REFUSAL });
    }

    free_units();
    for (int i = 0; i < FILE_COUNT; i++)
    {
        free(built[i].data);
    }
    return 0;
}
