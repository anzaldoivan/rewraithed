/* uncut_morlock_caves.c and the parts of uncut_link.c that put a prototype's
 * room in the place of the disc's. The rooms are small ones of the test's own,
 * with the doorways and objects that the builder looks for. */
#include "uncut_routes.h"
#include "../common/small_room.h"

#include <stdio.h>
#include <stdlib.h>

static const char *scenario;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s (%d): %s\n", scenario, __LINE__, #expr); \
        abort(); \
    } \
} while (0)

enum { M1, M7, M8, CITY, DISC1, DISC7, DISC8, ROOMS };

#define FLOOR_AT(x0, y0, x1, y1, z)     { { { x0, y0, z }, { x1, y0, z }, { x1, y1, z }, { x0, y1, z } }, 0, NULL }
#define DOOR(y0, y1, z, num, to)        { { { 0, y0, z }, { 0, y1, z }, { 0, y1, (z) + 2000 }, { 0, y0, (z) + 2000 } }, num, to }

#define FLOOR           -8637

static const Piece4 m1_piece[] =
{
    FLOOR_AT(-24000, -21000, -11000, -9000, FLOOR),
    DOOR(-15520, -10880, -8640, 1, "hubb3,02"), DOOR(-21280, -16320, -8640, 3, "mrlock2,04"), DOOR(-10720, -8720, -8720, 10, "mrlock7,11")
};
static const Piece4 m7_piece[] = { FLOOR_AT(-4000, -6000, 5000, 4000, 0), DOOR(-6480, -4480, -400, 11, "mrlock1,10"), DOOR(2872, 4400, 2400, 12, "mrlock8,13") };
static const Piece4 m8_piece[] = { FLOOR_AT(-9000, 3000, -3000, 9000, 2560), DOOR(2872, 4400, 2400, 13, "mrlock7,12") };
static const Piece4 disc1_piece[] = { FLOOR_AT(-7000, -7000, 7000, 7000, -5300), DOOR(0, 4000, -5300, 1, "hubb3,02") };
static const Piece4 disc7_piece[] = { FLOOR_AT(0, 0, 100, 100, 0), DOOR(0, 100, 0, 15, "city20,14") };
static const Piece4 disc8_piece[] = { FLOOR_AT(0, 0, 100, 100, 0), DOOR(0, 100, 0, 17, "mrlock7,16") };
/* city20: the side of the passage has the corner that the wall's tile comes from */
static const Piece4 city_piece[] =
{
    DOOR(8959, 9000, -784, 14, "mrlock7,15"),
    { { { 5772, 9600, -784 }, { 5772, 8959, -784 }, { 5772, 8959, -144 }, { 5772, 9600, -144 } }, 0, NULL },
    DOOR(10240, 12000, -1918, 13, "city19,12")
};

static const SmallObject m1_object[] = { { "raziel", 0, 207, { -20868, -17022, -8320 }, 0 }, { "lSTAFF", 0, 2266, { -20840, -18724, -8011 }, 0 } };
static const SmallObject m7_object[] = { { "raziel", 0, 238, { 3910, -4884, 0 }, 0 } };
static const SmallObject m8_object[] = { { "raziel", 0, 383, { -4553, 5373, 2560 }, 0 } };
static const SmallObject disc1_object[] =
{
    { "sluagh", 1, 11, { -900, -2000, -5250 }, 0 }, { "ronin", 2, 12, { 2600, -4400, -4990 }, 0 }, { "ronin", 1, 13, { -4900, -700, -5200 }, 0 },
    { "raziel", 0, 14, { -3200, -2100, -4900 }, 0 }, { "raven", 1, 15, { 1400, -2100, -3070 }, 0 }, { "portal", 1, 16, { -200, 400, -4960 }, 0 },
    { "EAGGOT", 1, 17, { 3300, -3600, -4970 }, 0 }, { "crow", 2, 18, { -500, 2500, -2050 }, 1 }, { "crow", 1, 19, { 1700, -1000, -3040 }, 1 },
    { "boldasd", 6, 20, { -1100, 2800, -4890 }, 0 }, { "boldasd", 5, 21, { -900, 2300, -4890 }, 0 }, { "boldasd", 4, 22, { -1500, 2800, -4960 }, 0 },
    { "boldasd", 3, 23, { -5200, 2700, -4890 }, 0 }, { "boldasd", 2, 24, { -3900, 2200, -4890 }, 0 }, { "boldasd", 1, 25, { -4500, 2600, -4960 }, 0 },
    { "blaze", 1, 26, { 200, 5600, -5290 }, 0 }
};
static const SmallObject disc7_object[] =
{
    { "a", 1, 31, { 0 }, 0 }, { "b", 1, 32, { 0 }, 0 }, { "c", 1, 33, { 0 }, 0 }, { "raziel", 0, 34, { 0 }, 0 }, { "d", 1, 35, { 0 }, 0 },
    { "e", 1, 36, { 0 }, 0 }, { "f", 1, 37, { 0 }, 0 }, { "g", 1, 38, { 0 }, 0 }, { "h", 1, 39, { 0 }, 0 }, { "i", 1, 40, { 0 }, 1 }
};
static const SmallObject disc8_object[] =
{
    { "a", 1, 41, { 0 }, 0 }, { "raziel", 0, 42, { 0 }, 0 }, { "b", 1, 43, { 0 }, 0 }, { "c", 1, 44, { 0 }, 0 }, { "d", 1, 45, { 0 }, 0 },
    { "e", 1, 46, { 0 }, 0 }, { "f", 1, 47, { 0 }, 0 }, { "g", 1, 48, { 0 }, 0 }, { "h", 1, 49, { 0 }, 0 }, { "i", 1, 50, { 0 }, 1 }
};

static SmallRoom plan[ROOMS] =
{
    { "mrlock1", 43, m1_piece, COUNT(m1_piece), m1_object, COUNT(m1_object), 1, 1 },
    { "mrlock7", 60, m7_piece, COUNT(m7_piece), m7_object, COUNT(m7_object), 0, 1 },
    { "mrlock8", 70, m8_piece, COUNT(m8_piece), m8_object, COUNT(m8_object), 0, 1 },
    { "city20", 0, city_piece, COUNT(city_piece), NULL, 0, 4, 0 },
    { "mrlock1", 0, disc1_piece, COUNT(disc1_piece), disc1_object, COUNT(disc1_object), 3, 0 },
    { "mrlock7", 0, disc7_piece, COUNT(disc7_piece), disc7_object, COUNT(disc7_object), 3, 0 },
    { "mrlock8", 0, disc8_piece, COUNT(disc8_piece), disc8_object, COUNT(disc8_object), 3, 0 }
};

static Drm room[ROOMS];

enum { SIGNAL, SELF, CROW_1, CROW_2, RAVEN, OTHER };

/* The birds' event. One action starts the crows, and one has no words. One is for
 * the raven, and also sets a variable of event 1. */
static void add_flight(Drm *d)
{
    static const short loaded[] = { IF, OBJ(SIGNAL), ATTR(ATTR_CROSSED), END, ENDIF };
    static const short fly[] = { DO, OBJ(CROW_1), ATTR(ATTR_SPLINE), 21, END, OBJ(CROW_2), ATTR(ATTR_SPLINE), 21, END, DONE };
    static const short look[] = { DO, OBJ(RAVEN), ATTR(ATTR_SPLINE), 22, END, VARIABLE(OTHER, 1), NUM(6), SET, VARIABLE(SELF, 2), NUM(7), SET, DONE };
    long ev = add_event(d, 4), unit = hash_unit("mrlock1");

    event_object(d, ev, EVENT_ID_SIGNAL, -4, unit, 0);
    event_object(d, ev, EVENT_ID_EVENT, 4, unit, 0);
    event_object(d, ev, EVENT_ID_INSTANCE, 0, unit, 19);
    event_object(d, ev, EVENT_ID_INSTANCE, 0, unit, 18);
    event_object(d, ev, EVENT_ID_INSTANCE, 0, unit, 15);
    event_object(d, ev, EVENT_ID_EVENT, 1, unit, 0);
    add_action(d, ev, loaded, COUNT(loaded), fly, COUNT(fly), NULL);
    add_action(d, ev, loaded, COUNT(loaded), look, COUNT(look), NULL);
    add_action(d, ev, loaded, COUNT(loaded), look, COUNT(look), NULL);
    cut_pointer(d, ptr(d, ev + E_ACTIONS) + 4);     /* the second */
}

static void make_rooms(void)
{
    int i;

    for (i = 0; i < ROOMS; i++)
    {
        drm_free(&room[i]);
        small_room(&room[i], &plan[i]);
        p32(&room[i], 0xCC, 0x1000 + i);        /* Level.unitFlags */
        p32(&room[i], 0x13C, 0x2000 + i);       /* the colours of the times of day */
        p32(&room[i], 0x17C, 0x3000 + i);
    }

    add_flight(&room[DISC1]);
}

static int build(void)
{
    return morlock_caves(&room[M1], &room[M7], &room[M8], &room[CITY], &room[DISC1], &room[DISC7], &room[DISC8]);
}

static long intro_at(Drm *d, int i)
{
    return ptr(d, T(d) + 0x0C) + i * INTRO_SIZE;
}

/* A save finds a room's objects and groups by their places in its lists. */
static void test_lists(void)
{
    long seen[64];
    int r, i, k, n = 0;

    scenario = "the lists keep the disc's order";
    make_rooms();
    CHECK(build());

    for (r = M1; r <= M8; r++)
    {
        Drm *d = &room[r], *disc = &room[DISC1 + r - M1];
        const SmallRoom *p = &plan[DISC1 + r - M1];
        int own = plan[r].objects - 1;

        CHECK(!d->bad && !disc->bad && (g32(d, T(d) + 0x08) == p->objects + own) && (g32(d, 0x78) == p->objects + own));
        CHECK((g32(d, L_UNIT_ID) == hash_unit(p->name)) && (g32(d, 0xCC) == 0x1000 + DISC1 + r) && (g32(d, 0x13C) == 0x2000 + DISC1 + r) &&
              (g32(d, 0x17C) == 0x3000 + DISC1 + r));

        for (i = 0; i < p->objects + own; i++)
        {
            long it = intro_at(d, i);
            const char *name = (const char *)d->body + it;

            if ((i < p->objects) && ((r == M1) || (strcmp(p->object[i].name, "raziel") == 0)))
            {
                CHECK((strcmp(name, p->object[i].name) == 0) && (g32(d, it + 0x10) == p->object[i].num) && (g32(d, it + 0x14) == p->object[i].id));
            }
            else
            {
                CHECK(strcmp(name, (i < p->objects) ? "marker" : "lSTAFF") == 0);
                CHECK((g32(d, it + 0x14) >= 6589) && (g32(d, it + 0x14) <= 6607));
            }

            for (k = 0; k < n; k++)
            {
                CHECK(seen[k] != g32(d, it + 0x14));
            }

            seen[n++] = g32(d, it + 0x14);
        }

        CHECK(g32(d, T(d) + T_NUMTREES) == g32(disc, T(disc) + T_NUMTREES));

        for (i = 0; i < g32(d, T(d) + T_NUMTREES); i++)
        {
            long tree = ptr(d, T(d) + T_TREES) + i * TREE_SIZE, last = g32(d, T(d) + T_NUMTREES) - 1;

            CHECK(g16(d, tree + 0x1A) == ((i == last) ? -1 : i));
            CHECK((g16(d, ptr(d, tree + 4) + 0xC) != 0) == ((i == last) || (i < plan[r].groups + 1)));
        }
    }
}

/* the disc's mrlock1 is at another place than February's */
static void test_places(void)
{
    Drm *d = &room[M1];
    long it, multi, keys;
    int i, k;

    scenario = "the objects are at their places";

    for (i = 0; i < COUNT(disc1_object); i++)
    {
        const SmallObject *o = &disc1_object[i];

        it = find_intro(d, o->name, o->num);

        if (strcmp(o->name, "raziel") == 0)
        {
            CHECK((g16(d, it + 0x20) == -20868) && (g16(d, it + 0x24) == -8320));
            continue;
        }

        CHECK(g16(d, it + 0x24) == o->at[2] - 3337);

        if (strcmp(o->name, "blaze") != 0)
        {
            CHECK((g16(d, it + 0x20) == o->at[0] - 17641) && (g16(d, it + 0x22) == o->at[1] - 14831));
        }
        else
        {
            CHECK((g16(d, it + 0x20) < -19000) && (g16(d, it + 0x22) == -9205));    /* outside the cave mouth */
        }
    }

    scenario = "a crow's path comes along";
    it = find_intro(d, "crow", 1);
    multi = ptr(d, it + 0x38);
    keys = ptr(d, ptr(d, multi));

    for (k = 0; k < 3; k++)
    {
        CHECK((g16(d, keys + 2 + k * 2) == g16(d, it + 0x20 + k * 2)) && (g16(d, keys + 0x22 + k * 2) == g16(d, it + 0x20 + k * 2) + 100));
    }

    CHECK(g16(d, ptr(d, multi + 4) + 4) == 3);

    for (k = 0; k < 15; k++)
    {
        CHECK(g16(d, ptr(d, ptr(d, multi + 4)) + k * 2) == 100 + k);
    }

    it = find_intro(d, "lSTAFF", 0);
    CHECK((g16(d, it + 0x20) == -20840) && (g16(d, it + 0x24) == -8011));
}

static void test_scripts(void)
{
    Drm *d = &room[M1];
    long ev = find_event(d, 4), ob;
    short w[64], old[64];
    int i, n;

    scenario = "the birds' script finds them";
    CHECK((ev != 0) && (d->body[ev + 4] == 2));     /* not the one without words */

    for (i = 0; i < 2; i++)
    {
        n = words_of(d, 4, E_ACTIONS, i, w, COUNT(w));
        CHECK((n > 0) && (n == words_of(&room[DISC1], 4, E_ACTIONS, i * 2, old, COUNT(old))));
    }

    words_of(d, 4, E_ACTIONS, 0, w, COUNT(w));
    ob = ptr(d, ptr(d, ev + E_OBJECTS) + w[3] * 4);     /* DO, END, OBJ, its number */
    CHECK((g16(d, ob) == EVENT_ID_INSTANCE) && (g32(d, ob + 4) == hash_unit("mrlock1")) && (g32(d, ob + 8) == 19));
    words_of(d, 4, E_ACTIONS, 1, w, COUNT(w));
    ob = ptr(d, ptr(d, ev + E_OBJECTS) + w[3] * 4);
    CHECK(g32(d, ob + 8) == 15);
    ob = ptr(d, ptr(d, ev + E_OBJECTS) + w[9] * 4);
    CHECK((g16(d, ob) == EVENT_ID_EVENT) && (g16(d, ob + 2) == 1));
}

static void check_link(int r, int num, const char *to, const char *unit)
{
    Drm *d = &room[r];
    long signal = ptr(d, T(d) + T_SIGNALS) + g16(d, signal_face(d, num) + 10), units = ptr(d, T(d) + T_PORTALS), i;
    int found = 0;

    for (i = 0; i < g32(d, units); i++)
    {
        long p = units + 4 + i * PORTAL_SIZE;

        if (g32(d, p + 0x10) == num)
        {
            CHECK((strcmp((char *)d->body + p, to) == 0) && (g32(d, p + 0x14) == hash_unit(unit)));
            found++;
        }
    }

    CHECK((found == 1) && (strcmp((char *)d->body + signal + 20, to) == 0) && (g32(d, signal + 16) == hash_unit(unit)));
}

static void test_doorways(void)
{
    Drm *d = &room[CITY];
    int x, z;

    scenario = "the doorways lead on";
    check_link(M1, 1, "hubb3,2", "hubb3");
    check_link(M1, 3, "mrlock2,4", "mrlock2");
    check_link(M1, 10, "mrlock7,11", "mrlock7");
    check_link(M7, 11, "mrlock1,10", "mrlock1");
    check_link(M7, 12, "mrlock8,13", "mrlock8");
    check_link(M8, 13, "mrlock7,12", "mrlock7");

    scenario = "a wall closes city20";
    CHECK((signal_face(d, 14) == 0) && (signal_face(d, 13) != 0) && (g32(d, ptr(d, T(d) + T_PORTALS)) == 1));
    CHECK(strcmp((char *)d->body + ptr(d, T(d) + T_PORTALS) + 4, "city19,12") == 0);

    for (x = 4401; x <= 5860; x += 74)      /* x is odd and z is even, so no point is on an edge */
    {
        for (z = -870; z <= 1240; z += 72)
        {
            CHECK(walls_at(d, COUNT(city_piece) * 2, x, z) == 1);
        }
    }

    CHECK(g16(d, ptr(d, T(d) + T_TREES) + (g32(d, T(d) + T_NUMTREES) - 1) * TREE_SIZE + 0x1A) == 7);

    for (x = g32(d, T(d) + T_NUMVERTICES) - 80; x < g32(d, T(d) + T_NUMVERTICES); x++)      /* just behind the opening */
    {
        z = g16(d, ptr(d, T(d) + T_VERTICES) + x * VERTEX_SIZE + 2);
        CHECK((z < 8959) && (z > 8900));
    }
}

/* a room that is not as expected gives 0 */
static void test_refusals(void)
{
    static const SmallObject no_start[] =
    {
        { "a", 1, 41, { 0 }, 0 }, { "j", 1, 42, { 0 }, 0 }, { "b", 1, 43, { 0 }, 0 }, { "c", 1, 44, { 0 }, 0 }, { "d", 1, 45, { 0 }, 0 },
        { "e", 1, 46, { 0 }, 0 }, { "f", 1, 47, { 0 }, 0 }, { "g", 1, 48, { 0 }, 0 }, { "h", 1, 49, { 0 }, 0 }, { "i", 1, 50, { 0 }, 0 }
    };
    static const SmallObject two[] = { { "raziel", 0, 207, { 0 }, 0 }, { "lSTAFF", 0, 2266, { 0 }, 1 } };
    SmallRoom old;
    int i;

    static const struct
    {
        const char *what;
        int room;
        SmallRoom change;       /* a field that is not 0 replaces the plan's */
    } fault[] =
    {
        { "another number of objects", DISC7, { .objects = COUNT(disc7_object) - 1 } },
        { "the disc's room has no start", DISC8, { .object = no_start } },
        { "no cave mouth", M1, { .pieces = COUNT(m1_piece) - 1 } },
        { "the prototype's object has a path", M1, { .object = two } },
        { "fewer groups than February", DISC1, { .groups = -1 } },
        { "no tile for the wall", CITY, { .pieces = 1 } },
        { "city20 has no such doorway", CITY, { .piece = city_piece + 1, .pieces = COUNT(city_piece) - 1 } }
    };

    for (i = 0; i < COUNT(fault); i++)
    {
        SmallRoom *p = &plan[fault[i].room];

        scenario = fault[i].what;
        old = *p;
        p->object = (fault[i].change.object != NULL) ? fault[i].change.object : p->object;
        p->objects = (fault[i].change.objects != 0) ? fault[i].change.objects : p->objects;
        p->piece = (fault[i].change.piece != NULL) ? fault[i].change.piece : p->piece;
        p->pieces = (fault[i].change.pieces != 0) ? fault[i].change.pieces : p->pieces;
        p->groups += fault[i].change.groups * 3;
        make_rooms();
        CHECK(!build());
        *p = old;
    }

    scenario = "another object in the place of one";
    make_rooms();
    p32(&room[DISC1], find_intro(&room[DISC1], "boldasd", 1) + 0x10, 9);
    CHECK(!build());

    scenario = "an event that also waits for another room";
    make_rooms();
    event_object(&room[M7], find_event(&room[M7], 1), EVENT_ID_SIGNAL, -5, 61, 0);
    CHECK(!build());

    scenario = "a room without events";
    make_rooms();
    cut_pointer(&room[M7], L_EVENTS);
    CHECK(!build());
}

int main(void)
{
    int i;

    test_lists();
    test_places();
    test_scripts();
    test_doorways();
    test_refusals();

    for (i = 0; i < ROOMS; i++)
    {
        drm_free(&room[i]);
    }

    puts("PASS morlock caves");

    return 0;
}
