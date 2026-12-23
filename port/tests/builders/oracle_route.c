/* uncut_oracle_route.c: the wall around the wide entrance, the two monsters,
 * the health upgrade and the table of textures. The file is included, for its
 * static functions. */
#include "../../src/uncut_oracle_route.c"
#include "../common/check.h"
#include "../common/small_room.h"
#include "../common/image_moves.h"

#include <math.h>

/* --- the wall around the entrance --- */

static void test_frame(void)
{
    static const Piece4 side[] = { { { { -1968, -10636, 3040 }, { -1968, -11276, 3040 }, { -1968, -11276, 3680 }, { -1968, -10636, 3680 } }, 0, NULL } };
    static const SmallRoom entrance = { "adda1", 0, side, COUNT(side), NULL, 0, 0, 0 };
    Drm d;
    int x, z;

    scenario = "a wall goes around nightb5's doorway";
    small_room(&d, &entrance);
    CHECK(add_wall(&d, &frame, frame_like, 1));

    for (x = -1967; x < 1872; x += 74)      /* x is odd and z is even, so no point is on an edge */
    {
        for (z = 1762; z < 5600; z += 72)
        {
            /* nightb5's doorway, here: 2560 wide and high */
            int open = (x > -1328) && (x < 1232) && (z < 4320);

            CHECK(walls_at(&d, COUNT(side) * 2, x, z) == !open);
        }
    }

    drm_free(&d);
}

/* --- the monsters --- */

static const SmallObject dead_end_object[] =
{
    { "morlock", 1, 5683, { 100, 200, 300 }, 0 }, { "morlock", 2, 5684, { 500, 200, 300 }, 0 }, { "healthu", 1, 90, { 1000, 2000, 700 }, 0 },
    { "marker", 1, 91, { 1000, 1700, 400 }, 0 }, { "marker", 2, 92, { 1400, 2000, 900 }, 0 }, { "marker", 3, 93, { 600, 2000, 900 }, 0 },
    { "campath", 1, 94, { 1000, 1200, 900 }, 0 }, { "campath", 2, 95, { 1000, 2100, 900 }, 0 }, { "campath", 3, 96, { 1300, -900, 1200 }, 0 }
};
static const SmallRoom dead_end = { "nightb11", 0, NULL, 0, dead_end_object, COUNT(dead_end_object), 0, 0 };
static const SmallObject start[] = { { "raziel", 0, 1, { 0 }, 0 } };
static const SmallRoom new_room = { "adda1", 0, NULL, 0, start, 1, 0, 0 }, altar_room = { "adda2", 0, NULL, 0, NULL, 0, 0, 0 };

static void make_dead_end(Drm *d)
{
    static const short near[] = { 100, 100, 300 }, far[] = { 900, 900, 300 };
    int i;

    small_room(d, &dead_end);

    for (i = 0; i < 2; i++)         /* one command each: the unit that it can be in */
    {
        long data = append(d, 12);

        p16(d, data, INI_VALID_UNITS);
        p16(d, data + 2, 1);
        p32(d, data + 4, hash_unit("nightb11"));
        point_at(d, ptr(d, T(d) + 0x0C) + i * INTRO_SIZE + 0x30, data);
    }

    add_plan_marker(d, near, 1);
    add_plan_marker(d, far, 2);
}

/* the game loads the objects of the room's list only */
static int has_object(Drm *d, const char *name)
{
    long at;

    for (at = ptr(d, offsetof(Level, objectNameList)); (d->body[at] != 255) && (strcmp((const char *)d->body + at, name) != 0); at += 16)
    {
    }

    return d->body[at] != 255;
}

/* nightb5's event waits for a monster of nightb10 and for `n` of nightb11 */
static void make_gate(Drm *d, int n)
{
    static const SmallRoom gate_room = { "nightb5", 0, NULL, 0, NULL, 0, 0, 0 };
    long ev;
    int i;

    small_room(d, &gate_room);
    ev = add_event(d, 4);
    event_object(d, ev, EVENT_ID_INSTANCE, 0, hash_unit("nightb10"), 5681);

    for (i = 0; i < n; i++)
    {
        event_object(d, ev, EVENT_ID_INSTANCE, 0, hash_unit("nightb11"), 5683 + i);
    }
}

static void test_monsters(void)
{
    Drm from, d, gate;
    long marker;
    int i, k;

    scenario = "the two monsters can be in adda1";
    make_dead_end(&from);
    small_room(&d, &new_room);
    make_gate(&gate, 2);
    CHECK(move_monsters(&d, &from, &gate) && !d.bad && (g32(&d, T(&d) + 0x08) == 3) && has_object(&d, "morlock"));

    for (i = 0; i < 2; i++)
    {
        long it = find_intro(&d, "morlock", i + 1);

        CHECK((it != 0) && (g32(&d, it + 0x14) == 5683 + i) && (g32(&d, ptr(&d, it + 0x30) + 4) == hash_unit("adda1")));

        for (k = 0; k < 3; k++)
        {
            CHECK(g16(&d, it + 0x20 + k * 2) == monsters[i].at[k]);
        }
    }

    CHECK(g32(&from, ptr(&from, find_intro(&from, "morlock", 1) + 0x30) + 4) == hash_unit("nightb11"));

    scenario = "the place where they jump is as far from them";
    CHECK(g32(&d, L_PLAN_MARKERS) == 1);
    marker = ptr(&d, L_PLAN_MARKERS + 4);
    CHECK((g16(&d, marker) == monsters[0].at[0]) && (g16(&d, marker + 2) == monsters[0].at[1] - 100) && (g16(&d, marker + 4) == monsters[0].at[2]) &&
          (g16(&d, marker + 6) == 1));
    drm_free(&d);
    drm_free(&gate);

    scenario = "a command list that has no end";
    p16(&from, ptr(&from, find_intro(&from, "morlock", 2) + 0x30) + 2, -1);
    small_room(&d, &new_room);
    make_gate(&gate, 2);
    CHECK(!move_monsters(&d, &from, &gate));
    drm_free(&d);
    drm_free(&gate);
    from.bad = 0;

    scenario = "a monster that has no unit";
    cut_pointer(&from, find_intro(&from, "morlock", 2) + 0x30);
    small_room(&d, &new_room);
    make_gate(&gate, 2);
    CHECK(!move_monsters(&d, &from, &gate));
    drm_free(&d);
    drm_free(&gate);
    drm_free(&from);
}

static void test_gate(void)
{
    Drm from, d, gate;
    int n, i;

    scenario = "the gate waits for the two monsters in adda1";

    for (n = 0; n < 4; n++)
    {
        make_dead_end(&from);
        small_room(&d, &new_room);
        make_gate(&gate, n);
        CHECK(move_monsters(&d, &from, &gate) == (n == 2));

        for (i = 0; (n == 2) && (i < 3); i++)
        {
            long ob = ptr(&gate, ptr(&gate, find_event(&gate, 4) + E_OBJECTS) + i * 4);

            CHECK((g32(&gate, ob + 4) == hash_unit((i == 0) ? "nightb10" : "adda1")) && (g32(&gate, ob + 8) == ((i == 0) ? 5681 : 5682 + i)));
        }

        drm_free(&from);
        drm_free(&d);
        drm_free(&gate);
    }
}

/* --- the health upgrade --- */

static void test_upgrade(void)
{
    static const short near[] = { IF, OBJ(0), ATTR(ATTR_POSITION), PLAYER, ATTR(ATTR_POSITION), AND, ENDIF };
    static const short scene[] = { DO, PLAYER, ATTR(ATTR_SETPOSITION), OBJ(1), ATTR(ATTR_POSITION), SET, CAMERA_TARGET(5), VARIABLE(7, 0), NUM(8), SET, CAMERA(ATTR_SPLINE0), OBJ(4), SET,
        PLAYER, OBJ(2), OBJ(3), CAMERA_TARGET(6), OBJ(0), DONE };
    static const int altar[3] = ALTAR;
    Drm from, d;
    short w[96];
    long ev, unit = hash_unit("nightb11"), it, ob;
    int i;

    scenario = "the upgrade's scene is on the altar";
    make_dead_end(&from);
    ev = add_event(&from, 1);

    for (i = 0; i < 7; i++)
    {
        event_object(&from, ev, EVENT_ID_INSTANCE, 0, unit, 90 + i);
    }

    event_object(&from, ev, EVENT_ID_EVENT, 1, hash_unit("under2"), 0);
    add_action(&from, ev, near, COUNT(near), scene, COUNT(scene), NULL);
    small_room(&d, &altar_room);
    CHECK(move_upgrade(&d, &from) && !d.bad && (g32(&d, T(&d) + 0x08) == SCENE_INTROS));

    for (i = 2; i < COUNT(dead_end_object); i++)
    {
        const SmallObject *o = &dead_end_object[i];
        int dx = o->at[0] - 1000, dy = o->at[1] - 2000, stands = (strcmp(o->name, "marker") == 0) && (o->num == 1);

        /* a quarter turn to the left: +y becomes -x */
        it = find_intro(&d, o->name, o->num);
        CHECK((it != 0) && (g32(&d, it + 0x14) == o->id));
        CHECK((abs(g16(&d, it + 0x20) - altar[0] + dy) <= 1) && (abs(g16(&d, it + 0x22) - altar[1] - dx) <= 1));
        CHECK(g16(&d, it + 0x24) == (stands ? ALTAR_FLOOR : altar[2] + o->at[2] - 700));
    }

    words_of(&d, 1, E_ACTIONS, 0, w, COUNT(w));
    ob = ptr(&d, ptr(&d, find_event(&d, 1) + E_OBJECTS) + w[6] * 4);
    CHECK((g32(&d, ob + 8) == 91) && (g32(&d, ob + 4) == hash_unit("adda2")));

    for (i = 0; i < g16(&d, find_event(&d, 1) + 2); i++)        /* the game's one variable stays that of under2 */
    {
        ob = ptr(&d, ptr(&d, find_event(&d, 1) + E_OBJECTS) + i * 4);
        CHECK(g32(&d, ob + 4) == hash_unit((g16(&d, ob) == EVENT_ID_EVENT) ? "under2" : "adda2"));
    }

    scenario = "the scene is there one time";
    CHECK(!move_upgrade(&d, &from));
    drm_free(&d);
    drm_free(&from);
}

int main(void)
{
    int r;

    test_frame();
    test_monsters();
    test_gate();
    test_upgrade();
    scenario = "each image has its own place";

    for (r = 0; r < FILES; r++)
    {
        CHECK(first_clash(moves, COUNT(moves), r) == -1);
    }

    puts("PASS oracle route");

    return 0;
}
