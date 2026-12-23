/* uncut_smokestack.c: the canyon's door, its script and its place for each
 * texture. The file is included, for its static functions and its table. */
#include "../../src/uncut_smokestack.c"
#include "../routes/small_room.h"
#include "../routes/image_moves.h"

#include <stdio.h>

static const char *scenario;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s (%d): %s\n", scenario, __LINE__, #expr); \
        abort(); \
    } \
} while (0)

/* --- the door's shape --- */

#define ROWS            5
#define COLUMNS         8       /* four on each side of the door */

/* a slab as wide as the disc's, at its angle and with its origin at a corner */
static void make_slab(Drm *d, int corners)
{
    double c = cos(DOOR_TURN * TURN), s = sin(DOOR_TURN * TURN);
    static const short along[4] = { 3, 636, 1270, 1903 }, up[ROWS] = { 0, 640, 1280, 1916, 1920 };
    long model, list;
    int i;

    memset(d, 0, sizeof(*d));
    append(d, 0x40);
    model = append(d, 0x40);
    list = append(d, 4);
    point_at(d, 0x0C, list);
    point_at(d, list, model);
    p32(d, model, corners);
    point_at(d, model + 4, append(d, ROWS * COLUMNS * 8));

    for (i = 0; i < ROWS * COLUMNS; i++)
    {
        double x = along[i % 4], y = (i % COLUMNS < 4) ? 0 : 310;
        long v = ptr(d, model + 4) + i * 8;

        p16(d, v, (int)rint(x * c + y * s));
        p16(d, v + 2, (int)rint(y * c - x * s));
        p16(d, v + 4, up[i / COLUMNS]);
    }
}

static void test_shape(void)
{
    double c = cos(DOOR_TURN * TURN), s = sin(DOOR_TURN * TURN);
    Drm d;
    int i;

    scenario = "the door has the arch's shape";
    make_slab(&d, ROWS * COLUMNS);
    CHECK(fit_arch(&d));

    for (i = 0; i < ROWS * COLUMNS; i++)
    {
        long v = ptr(&d, ptr(&d, ptr(&d, 0x0C)) + 4) + i * 8;
        int x = g16(&d, v), y = g16(&d, v + 2), z = g16(&d, v + 4), column = i % 4;
        double along = x * c - y * s - DOOR_MIDDLE, across = x * s + y * c;
        double want = (column == 1) ? 636 - DOOR_MIDDLE : (column == 2) ? 1270 - DOOR_MIDDLE : ((column == 0) ? -1 : 1) * (960 - z / 4.0);

        CHECK(fabs(along - want) <= 1.5);
        CHECK(fabs(across - ((i % COLUMNS < 4) ? 0 : 310)) <= 1.5);
    }

    drm_free(&d);
    scenario = "another model";
    make_slab(&d, ROWS * COLUMNS - 1);
    CHECK(!fit_arch(&d));
    drm_free(&d);
}

/* --- the door's script --- */

static const SmallObject lair_object[] = { { "plswtch", 0, 541, { 0 }, 0 }, { "dndoor", 3, 542, { 100, 200, 300 }, 0 } };
static const SmallObject canyon_object[] = { { "raziel", 0, 1, { 0 }, 0 }, { "", 0, 0, { 0 }, 0 }, { "", 0, 0, { 0 }, 0 } };
static const SmallRoom lair = { "lair7", 0, NULL, 0, lair_object, COUNT(lair_object), 0, 0 };
static const SmallRoom new_canyon = { "mrlock2", 0, NULL, 0, canyon_object, COUNT(canyon_object), 0, 1 };

enum { O_SWITCH, O_SCENE, O_DOOR };

static void make_lair(Drm *d)
{
    static const short pulled[] = { IF, OBJ(O_SWITCH), ATTR(ATTR_SWITCHON), NUM(1), AND, ENDIF };
    static const short open[] = { DO, VARIABLE(O_SCENE, 0), NUM(6), SET, OBJ(O_DOOR), ATTR(ATTR_SPLINE), ATTR(ATTR_PLAYTO), NUM(40), SET, DONE };
    long ev, unit = hash_unit("lair7");

    small_room(d, &lair);
    ev = add_event(d, 2);
    event_object(d, ev, EVENT_ID_INSTANCE, 0, unit, 541);
    event_object(d, ev, EVENT_ID_EVENT, 2, unit, 0);
    event_object(d, ev, EVENT_ID_INSTANCE, 0, unit, 542);
    add_action(d, ev, pulled, COUNT(pulled), open, COUNT(open), NULL);
}

static long object_of(Drm *d, int event, int i)
{
    return ptr(d, ptr(d, find_event(d, event) + E_OBJECTS) + i * 4);
}

static void test_door(void)
{
    Drm d, lair7;
    long it, keys;
    short w[64];
    int n, i;

    scenario = "the switch opens the door";
    make_lair(&lair7);
    small_room(&d, &new_canyon);
    CHECK(add_door(&d, ptr(&d, T(&d) + 0x0C) + INTRO_SIZE, &lair7));

    it = find_intro(&d, NEW_DOOR, 0);
    CHECK((it != 0) && (g32(&d, it + 0x14) == DOOR_ID) && (g16(&d, it + 0x1C) == DOOR_TURN) && (g16(&d, it + 0x24) == FLOOR_Z));
    CHECK((g16(&d, it + 0x20) + DOOR_MIDDLE == -3688) && (g16(&d, it + 0x22) > -13364) && (g16(&d, it + 0x22) + 320 < -11384));    /* in the tunnel */
    keys = ptr(&d, ptr(&d, ptr(&d, it + 0x38)));
    CHECK((g16(&d, keys) == DOOR_FRAMES) && (g16(&d, keys + 6) == FLOOR_Z) && (g16(&d, keys + 0x20 + 6) < FLOOR_Z - 1920));
    it = find_intro(&d, "plswtch", 0);
    CHECK((it != 0) && (g32(&d, it + 0x14) == SWITCH_ID) && (g16(&d, it + 0x24) == FLOOR_Z));

    CHECK(d.body[find_event(&d, 2) + 4] == 2);
    words_of(&d, 2, E_CONDITIONS, 0, w, COUNT(w));
    CHECK((g32(&d, object_of(&d, 2, w[3]) + 8) == SWITCH_ID) && (g32(&d, object_of(&d, 2, w[3]) + 4) == hash_unit("mrlock2")));
    words_of(&d, 2, E_ACTIONS, 0, w, COUNT(w));
    CHECK((g32(&d, object_of(&d, 2, w[12]) + 8) == DOOR_ID) && (w[18] == 40));

    scenario = "an open door is open after a return";
    n = words_of(&d, 2, E_ACTIONS, 1, w, COUNT(w));
    {
        const short want[] = { DO, OBJ(w[3]), ATTR(ATTR_SPLINE), ATTR(ATTR_FRAME), NUM(DOOR_FRAMES), SET, DONE };

        CHECK((n == COUNT(want)) && (memcmp(w, want, sizeof(want)) == 0) && (g32(&d, object_of(&d, 2, w[3]) + 8) == DOOR_ID));
    }
    words_of(&d, 2, E_CONDITIONS, 1, w, COUNT(w));
    CHECK((g16(&d, object_of(&d, 2, w[3]) + 2) == -4) && (g16(&d, object_of(&d, 2, w[8]) + 2) == 2) && (w[13] == 1));

    scenario = "the Smokestack's doors sink";
    CHECK(!sink_door(&lair7, 2) && sink_door(&lair7, 3));
    it = find_intro(&lair7, "dndoor", 3);
    keys = ptr(&lair7, ptr(&lair7, ptr(&lair7, it + 0x38)));
    CHECK(g32(&lair7, it + 0x14) == 542);

    for (i = 0; i < 3; i++)
    {
        CHECK((g16(&lair7, it + 0x20 + i * 2) == 100 * (i + 1)) && (g16(&lair7, keys + 2 + i * 2) == 100 * (i + 1)));
    }

    CHECK((g16(&lair7, keys + 0x26) < 300 - 1920) && !sink_door(&lair7, 3));    /* one path is enough */

    drm_free(&d);
    drm_free(&lair7);
}

/* the disc's canyon: Raziel's start, the objects that come along, and six that do not */
static void test_heights(void)
{
    enum { ALL = 1 + COUNT(contents) + MARKERS };
    static const struct { const char *name; int num, up; } want[] = { { "sluagh", 2, -640 }, { "ronin", 1, -15 }, { "ronin", 2, -355 }, { "boldasd", 1, 0 },
        { "boldasd", 6, 121 }, { "blaze", 3, -811 } };
    SmallObject all[ALL] = { { "raziel", 0, 1, { 0 }, 0 } };
    SmallRoom before = { "mrlock2", 0, NULL, 0, all, ALL, 0, 0 }, after = { "mrlock2", 9, NULL, 0, all, 1, 0, 1 };
    Drm d, disc;
    int i;

    for (i = 1; i < ALL; i++)
    {
        all[i] = (SmallObject){ (i <= COUNT(contents)) ? contents[i - 1].name : "gone", (i <= COUNT(contents)) ? contents[i - 1].num : i, 100 + i, { i, i, -5000 }, 0 };
    }

    scenario = "the objects stand on February's floor";
    small_room(&disc, &before);
    small_room(&d, &after);
    CHECK(take_place(&d, &disc, "mrlock2", &canyon, 0, 2) != 0);

    for (i = 0; i < COUNT(want); i++)
    {
        CHECK(g16(&d, find_intro(&d, want[i].name, want[i].num) + 0x24) == -5000 + want[i].up);
    }

    drm_free(&d);
    drm_free(&disc);
}

/* the places where ronin 2 walks, and the door's name */
static void test_walk_and_name(void)
{
    static const SmallRoom plan = { "mrlock2", 0, NULL, 0, NULL, 0, 0, 0 };
    static const short place[3] = { -3700, -12000, -4990 };
    Drm d, disc;
    int i;

    scenario = "ronin 2 walks on February's floor";
    small_room(&disc, &plan);
    small_room(&d, &plan);

    for (i = 0; i < 6; i++)
    {
        CHECK(!add_walk(&d, &disc));        /* the disc has six places */
        disc.bad = 0;
        add_plan_marker(&disc, place, 1 + i);
    }

    p32(&d, L_PLAN_MARKERS, 0);
    CHECK(add_walk(&d, &disc) && (g32(&d, L_PLAN_MARKERS) == 6));

    for (i = 0; i < 6; i++)
    {
        static const short z[6] = { -5574, -4590, -5239, -5298, -5173, -5230 };
        long at = ptr(&d, L_PLAN_MARKERS + 4) + i * 8;

        CHECK((g16(&d, at) == -3700) && (g16(&d, at + 2) == ((i == 0) ? -14000 : -12000)) && (g16(&d, at + 4) == z[i]) && (g16(&d, at + 6) == 1 + i));
    }

    drm_free(&d);
    drm_free(&disc);

    scenario = "the door's copy has its own name";
    memset(&d, 0, sizeof(d));
    append(&d, 24);
    CHECK(!rename_door(&d));
    memcpy(d.body + 8, "dndoor__dndoor", 14);
    CHECK(rename_door(&d) && (memcmp(d.body + 8, NEW_DOOR "_dndoor", 14) == 0));
    drm_free(&d);
}

int main(void)
{
    int r;

    test_shape();
    test_door();
    test_heights();
    test_walk_and_name();
    scenario = "each image has its own place";

    for (r = 0; r < FILES; r++)
    {
        CHECK(first_clash(moves, COUNT(moves), r) == -1);
    }

    puts("PASS smokestack");

    return 0;
}
