/* uncut_image.c: which levels it loads. uncut_link.c: doorways that get another room's shape, and uncut_routes.c,
 * which is included with two small ways of the test's own. */
#include "../../src/uncut_routes.c"
#include "../common/check.h"
#include "../common/small_room.h"

#include <math.h>

/* --- doorways --- */

/* A doorway along x with a wall under it, whose upper corners are its rim. The
 * other room's is 40 narrower on each side. The rooms are 5000 apart. */
#define WAY(x0, x1, y, z, num)  { { { x0, y, z }, { x1, y, z }, { x1, y, (z) + 900 }, { x0, y, (z) + 900 } }, num, NULL }
#define SILL(x0, x1, y, z)      { { { x0, y, (z) - 300 }, { x1, y, (z) - 300 }, { x1, y, z }, { x0, y, z } }, 0, NULL }

static const Piece4 wide_piece[] = { SILL(100, 1100, 700, 0), WAY(100, 1100, 700, 0, 5), WAY(100, 1100, 3000, 0, 6) };
static const Piece4 narrow_piece[] = { SILL(5140, 6060, 900, 10), WAY(5140, 6060, 900, 10, 8) };
static const SmallRoom wide = { "wide", 1, wide_piece, COUNT(wide_piece), NULL, 0, 0, 0 };
static const SmallRoom narrow = { "narrow", 2, narrow_piece, COUNT(narrow_piece), NULL, 0, 0, 0 };
static const short shift[3] = { -5000, -200, -10 };

static void corner(Drm *d, long face, int k, int at[3])
{
    long v = ptr(d, T(d) + T_VERTICES) + g16(d, face + k * 2) * VERTEX_SIZE;
    int i;

    for (i = 0; i < 3; i++)
    {
        at[i] = g16(d, v + i * 2);
    }
}

/* the direction of a face along y: its corners' and its normal's */
static void looks(Drm *d, long face, int *corners, int *normal)
{
    int at[3][3], k, index = g16(d, face + 8);

    for (k = 0; k < 3; k++)
    {
        corner(d, face, k, at[k]);
    }

    *corners = ((long)(at[1][2] - at[0][2]) * (at[2][0] - at[0][0]) - (long)(at[1][0] - at[0][0]) * (at[2][2] - at[0][2]) > 0) ? 1 : -1;
    k = g16(d, ptr(d, T(d) + T_NORMALS) + abs(index) * 6 + 2);
    *normal = (abs(k) < 4000) ? 0 : ((k > 0) == (index > 0)) ? 1 : -1;
}

static void test_doorways(void)
{
    Drm d, from;
    long face, leaf, portal;
    int at[3], i, k, a, b, c;

    scenario = "the rim goes to the other room's";
    small_room(&d, &wide);
    small_room(&from, &narrow);
    CHECK(!fit_rim(&d, 7, &from, shift, 60) && !fit_rim(&d, 5, &from, shift, 30));      /* no such doorway, too far */
    CHECK(fit_rim(&d, 5, &from, shift, 60));

    for (i = 0; i < 6; i++)
    {
        corner(&d, ptr(&d, T(&d) + T_FACES) + (i / 3) * FACE_SIZE, i % 3, at);
        CHECK((at[2] == 0) ? ((at[0] == 140) || (at[0] == 1060)) : ((at[2] == -300) && ((at[0] == 100) || (at[0] == 1100))));
    }

    looks(&d, ptr(&d, T(&d) + T_FACES), &a, &b);
    CHECK((b != 0) && (a == b));
    p16(&d, ptr(&d, T(&d) + T_FACES), 30000);       /* a corner that is not there */
    fit_rim(&d, 5, &from, shift, 60);
    drm_free(&d);

    scenario = "the doorway gets the other one's shape";
    small_room(&d, &wide);
    CHECK(!fit_doorway(&d, 7, 9, &from, 8, shift) && !fit_doorway(&d, 5, 9, &from, 7, shift));
    CHECK(fit_doorway(&d, 5, 9, &from, 8, shift) && !d.bad);
    CHECK((signal_face(&d, 5) == 0) && (signal_face(&d, 6) != 0) && ((face = signal_face(&d, 9)) != 0));
    leaf = signal_leaf(&d);

    for (i = 0; i < 6; i++)
    {
        corner(&d, face + (i / 3) * FACE_SIZE, i % 3, at);
        CHECK(((at[0] == 140) || (at[0] == 1060)) && (at[1] == 700) && ((at[2] == 0) || (at[2] == 900)));

        for (k = 0; k < 3; k++)
        {
            CHECK((g16(&d, leaf + 0x10 + k * 2) <= at[k]) && (g16(&d, leaf + 0x16 + k * 2) >= at[k]));
        }
    }

    for (i = 0; i < 2; i++)                         /* it is seen from this side */
    {
        looks(&d, face + i * FACE_SIZE, &a, &b);
        looks(&from, signal_face(&from, 8) + i * FACE_SIZE, &c, &k);
        CHECK((a == -c) && (a == b));
    }

    portal = ptr(&d, T(&d) + T_PORTALS) + 4;
    CHECK((g32(&d, portal + 0x10) == 9) && (g16(&d, portal + 0x18) == 140) && (g16(&d, portal + 0x20) == 1060) &&
          (g16(&d, portal + 0x1A) == 700) && (g16(&d, portal + 0x24) == 900));
    CHECK(g32(&d, ptr(&d, T(&d) + T_SIGNALS) + g16(&d, face + 10) + 12) == 9);
    drm_free(&d);

    scenario = "a dead trigger gets a number";
    {
        static const short there[3] = { 1100, 3000, 900 }, nowhere[3] = { 1100, 3000, 901 };

        small_room(&d, &wide);
        face = signal_face(&d, 6);
        p16(&d, face + 10, -1);
        p16(&d, face + FACE_SIZE + 10, -1);
        CHECK((signal_face(&d, 6) == 0) && !number_trigger(&d, nowhere, 6) && number_trigger(&d, there, 77));
        CHECK((signal_face(&d, 77) == ptr(&d, T(&d) + T_FACES) + 4 * FACE_SIZE) && (signal_face(&d, 5) != 0));
        CHECK(link_doorway(&d, 77, "narrow", 8) && (g32(&d, ptr(&d, T(&d) + T_PORTALS)) == 3));
        CHECK(!number_trigger(&d, there, 78));      /* it has one now */
    }

    drm_free(&d);
    drm_free(&from);
}

/* The IDs of the disc's rooms. The fixtures ask hash_unit too, so a fault there shows only here. */
static void test_unit_ids(void)
{
    static const struct { const char *name; long id; } unit[] = { { "cathy8", -4791 }, { "cathy15", -4784 }, { "lair33", -4575 }, { "retreat6", -29623 } };
    int i;

    for (i = 0; i < COUNT(unit); i++)
    {
        scenario = unit[i].name;
        CHECK(hash_unit(unit[i].name) == unit[i].id);
    }
}

/* the box (low, high) and the sphere of a leaf, in both realms */
static void check_bounds(Drm *d, long leaf, const int box[6], int radius)
{
    int i, k;

    for (i = 0; i < 2; i++)
    {
        for (k = 0; k < 6; k++)
        {
            CHECK(g16(d, leaf + 0x10 + i * 0x0C + k * 2) == box[k]);
        }

        for (k = 0; k < 4; k++)
        {
            CHECK(g16(d, leaf + i * 0x28 + k * 2) == ((k < 3) ? (box[k] + box[3 + k]) / 2 : radius));
        }
    }
}

/* The rim moves by at most 40, so all that the game asks before it draws or hits a face reaches 40 further. */
static void test_moved_bounds(void)
{
    static const int moved[6] = { -40, -40, -40, 40, 40, 40 };
    Drm d, from;
    long node, tree;
    int i;

    scenario = "the bounds follow the rim";
    small_room(&d, &wide);
    small_room(&from, &narrow);
    node = append(&d, NODE_SIZE + LEAF_SIZE);       /* a plane in front of a leaf */
    tree = ptr(&d, T(&d) + T_TREES);
    memcpy(d.body + node + NODE_SIZE, d.body + ptr(&d, tree), LEAF_SIZE);
    add_reloc(&d, node + NODE_SIZE + 8);

    for (i = 0; i < 3; i++)
    {
        p32(&d, tree + i * 4, node + ((i > 0) ? NODE_SIZE : 0) + ((i > 1) ? LEAF_SIZE : 0));
    }

    CHECK(fit_rim(&d, 5, &from, shift, 60) && !d.bad);
    check_bounds(&d, node + NODE_SIZE, moved, 40);
    CHECK((g16(&d, node + 6) == 40) && (g16(&d, node + 0x22) == 40));

    for (i = 0; i < 4; i++)
    {
        CHECK(g16(&d, node + 0x24 + i * 2) == ((i & 1) ? -40 : 40));
    }

    drm_free(&d);
    drm_free(&from);
}

/* a new wall: its normals look to +y, its picture stands upright, and its group has it in its bounds */
static void test_wall(void)
{
    static const Wall wall = { { 2000, 500, 100 }, 3, 2, 1, 1 };
    static const short like[3] = { 100, 700, -300 };
    static const int box[6] = { 2000, 500, 100, 2000 + 3 * TILE, 500, 100 + 2 * TILE };
    Drm d;
    long face, first, tree;
    int at[3][3], k, corners, normal;

    scenario = "a new wall";
    small_room(&d, &wide);
    first = g32(&d, T(&d) + T_NUMFACES);
    CHECK(add_wall(&d, &wall, like, 4) && !d.bad && (g32(&d, T(&d) + T_NUMFACES) == first + 5 * 2));

    for (face = ptr(&d, T(&d) + T_FACES) + first * FACE_SIZE; face < ptr(&d, T(&d) + T_FACES) + (first + 5 * 2) * FACE_SIZE; face += FACE_SIZE)
    {
        const unsigned char *image = d.body + ptr(&d, T(&d) + T_TEXSTART) + g16(&d, face + 10);
        int low = 30000, high = -30000;

        looks(&d, face, &corners, &normal);
        CHECK((corners == 1) && (normal == 1));

        for (k = 0; k < 3; k++)
        {
            corner(&d, face, k, at[k]);
            low = (at[k][0] < low) ? at[k][0] : low;
            high = (at[k][2] > high) ? at[k][2] : high;
        }

        for (k = 0; k < 3; k++)         /* its left edge is +x for the one who sees it, and its first line is at the top */
        {
            CHECK((image[k * 4] == ((at[k][0] == low) ? 63 : 0)) && (image[k * 4 + 1] == ((at[k][2] == high) ? 0 : 63)));
        }
    }

    tree = find_tree(&d, 4);
    CHECK((tree != 0) && (g16(&d, ptr(&d, tree) + 0xC) == 5 * 2) && (ptr(&d, ptr(&d, tree) + 8) == ptr(&d, T(&d) + T_FACES) + first * FACE_SIZE));
    check_bounds(&d, ptr(&d, tree), box, 1156);
    drm_free(&d);
}

/* A room's block starts as another one's. Its own picture goes to a new place there. */
static void test_base(void)
{
    static unsigned char image[2][CRM_SIZE];
    static const ImageMove move[] = { { 0, 0, 64, 64, 0, 0, 100, 64, 32, 16, 101, 2, 2 } };
    const unsigned short *block = (const unsigned short *)(image[1] + CRM_HEADER);
    LinkRoom room[2] = { { NULL, image[0], 0, 0, NULL }, { NULL, image[1], 0, 1, image[0] } };
    unsigned char *entry, first[ENTRY_SIZE];
    Drm d;
    int x, y;

    scenario = "a block starts as another room's";
    small_room(&d, &wide);

    for (entry = d.body + ptr(&d, T(&d) + T_TEXSTART); entry < d.body + ptr(&d, T(&d) + T_TEXEND); entry += ENTRY_SIZE)
    {
        entry[2] = BLOCK_W >> 4;                /* its colours at (0, 100), its picture at (0, 0) */
        entry[3] = 100 >> 2;
        entry[6] = 8;
    }

    room[1].level = &d;
    memset(image[0], 0x11, CRM_SIZE);
    memset(image[1], 0x22, CRM_SIZE);
    memcpy(first, d.body + ptr(&d, T(&d) + T_TEXSTART), ENTRY_SIZE);
    CHECK(move_images(room, 2, move, 1));

    for (y = 0; y < BLOCK_H; y++)
    {
        for (x = 0; x < BLOCK_W; x++)
        {
            int word = block[y * BLOCK_W + x], moved = (x >= 64) && (x < 80) && (y >= 32) && (y < 96);

            CHECK(moved ? (block[101 * BLOCK_W + 16 + (word & 15)] == 0x2222) : ((word == 0x1111) || ((y == 101) && (x >= 16) && (x < 32))));
        }
    }

    CHECK((image[1][0] == 0x22) && (image[0][CRM_HEADER + (32 * BLOCK_W + 64) * 2] == 0x11));
    memcpy(d.body + ptr(&d, T(&d) + T_TEXSTART), first, ENTRY_SIZE);
    CHECK(!move_images(room, 2, move, 1));      /* the other two pictures are not in the table now, and would be lost */
    drm_free(&d);
}

/* --- the two ways --- */

static const char *lost, *wrong;                    /* a file that is not there, and a way that refuses */
static int served;

static const char *change(Drm *level, LinkRoom *room, const char *name)
{
    if ((wrong != NULL) && (strcmp(wrong, name) == 0))
    {
        return "a door is not as expected";
    }

    CHECK((room[0].level == &level[0]) && (room[0].image != NULL) && (room[1].level == NULL) && (room[1].image != NULL));
    p32(&level[0], L_UNIT_ID, 1234);

    if (strcmp(name, "second") == 0)
    {
        name_music(&level[0], "own");
    }

    return NULL;
}

static const char *change_first(Drm *level, LinkRoom *room, Bank *sounds) { (void)sounds; return change(level, room, "first"); }
static const char *change_second(Drm *level, LinkRoom *room, Bank *sounds) { (void)sounds; return change(level, room, "second"); }

const Route oracle_route =
{
    { { "one1", NULL, NULL, NEW_LEVEL | NEW_BLOCK, "uw" }, { "two1", NULL, NULL, NEW_BLOCK }, { "three1", NULL, NULL, READ_LEVEL } }, 3, change_first
};
const Route smokestack_route =
{
    { { "four1", NULL, NULL, NEW_LEVEL | NEW_BLOCK, "ml" }, { "five1", NULL, NULL, NEW_BLOCK }, { "door", "door2", NULL, NEW_LEVEL } }, 3, change_second
};

static unsigned char *give(void *ctx, const char *build, const char *path, long *size)
{
    unsigned char *data = NULL;
    Drm d;

    (void)ctx;
    CHECK(build == NULL);

    if ((lost != NULL) && (strstr(path, lost) != NULL))
    {
        return NULL;
    }

    if (strstr(path, ".crm") != NULL)
    {
        *size = CRM_SIZE;
        return (unsigned char *)calloc(1, CRM_SIZE);
    }

    small_room(&d, &wide);
    data = drm_save(&d, size);
    drm_free(&d);

    return data;
}

static void take(void *ctx, const char *path, const unsigned char *data, long size)
{
    static const char *const want[] =
    {
        "\\kain2\\area\\one\\bin\\one1.drm", "\\kain2\\area\\one\\bin\\one1.crm", "\\kain2\\area\\two\\bin\\two1.crm",
        "\\kain2\\area\\four\\bin\\four1.drm", "\\kain2\\area\\four\\bin\\four1.crm", "\\kain2\\area\\five\\bin\\five1.crm",
        "\\kain2\\object\\door2\\door2.drm"
    };
    Drm d;

    (void)ctx;
    CHECK((served < COUNT(want)) && (strcmp(path, want[served]) == 0));

    if ((strstr(path, "one1.drm") != NULL) || (strstr(path, "four1.drm") != NULL))
    {
        CHECK(drm_load(&d, data, size) && (g32(&d, L_UNIT_ID) == 1234));
        CHECK(strcmp((char *)d.body + ptr(&d, 0xF4), (served == 0) ? "uw" : "ow") == 0);     /* a room's own music stays */
        drm_free(&d);
    }

    served++;
}

static void test_routes(void)
{
    static const char *const file[] = { "one1.drm", "two1.crm", "three1.drm", "four1.crm", "five1.crm", "door.drm" };
    char report[200];
    int i;

    scenario = "both ways are served";
    CHECK(uncut_routes(give, take, NULL, report, sizeof(report)) && (served == 7));

    for (i = 0; i < COUNT(file); i++)
    {
        char name[16];

        scenario = file[i];         /* it is missing: nothing is served, also of the way that has all of its files */
        served = 0;
        lost = file[i];
        snprintf(name, sizeof(name), "%.*s", (int)strcspn(file[i], "."), file[i]);
        CHECK(!uncut_routes(give, take, NULL, report, sizeof(report)) && (served == 0));
        CHECK((strncmp(report, name, strlen(name)) == 0) && (strstr(report, "is missing") != NULL));
    }

    lost = NULL;
    scenario = "the second way refuses";
    wrong = "second";
    CHECK(!uncut_routes(give, take, NULL, report, sizeof(report)) && (served == 0));
    CHECK(strcmp(report, "a door is not as expected") == 0);
    wrong = NULL;
}

/* --- the check of a level at its load --- */

enum { LEVEL, TERRAIN, FACES, LEAF, NODE, PORTALS, PICTURES, PICTURE, EVENTS, EVENT, SCRIPTS, SCRIPT, FILE_END, PLACES, ZEROS = 256 };

/* A room with each list that level_load reads. Its first group has a node over
 * two leaves. The moving pictures are those of the level or of its terrain. The
 * file ends with zeros, which are an empty thing of each kind. */
static void whole_room(Drm *d, int ofLevel, long place[PLACES])
{
    static const SmallObject object[] = { { "marker", 1, 1, { 1, 2, 3 }, 0 } };
    static const SmallRoom room = { "wide", 1, wide_piece, COUNT(wide_piece), object, 1, 0, 1 };
    long tree, leaves;
    int k;

    small_room(d, &room);
    place[LEVEL] = 0;
    place[TERRAIN] = T(d);
    place[FACES] = ptr(d, T(d) + T_FACES);
    tree = ptr(d, T(d) + T_TREES);
    point_at(d, T(d) + T_MORPHCOLOR, append(d, g32(d, T(d) + T_NUMVERTICES) * 2));
    point_at(d, T(d) + T_MORPHNORMALS, append(d, g32(d, T(d) + T_NUMFACES) * 2));
    place[NODE] = append(d, NODE_SIZE);
    place[LEAF] = leaves = append(d, 2 * LEAF_SIZE);

    for (k = 0; k < 2; k++)
    {
        point_at(d, leaves + k * LEAF_SIZE + 8, ptr(d, T(d) + T_FACES) + k * 2 * FACE_SIZE);
        p16(d, leaves + k * LEAF_SIZE + 0xC, 2 + 2 * k);        /* up to the last face */
        point_at(d, place[NODE] + 0x14 + k * 4, leaves + k * LEAF_SIZE);
    }

    p32(d, tree, place[NODE]);
    p32(d, tree + 4, leaves);
    p32(d, tree + 8, leaves + 2 * LEAF_SIZE);
    place[PORTALS] = ptr(d, T(d) + T_PORTALS);
    place[EVENTS] = ptr(d, L_EVENTS);
    place[EVENT] = ptr(d, place[EVENTS] + 4);
    place[SCRIPTS] = ptr(d, place[EVENT] + E_ACTIONS);
    place[SCRIPT] = ptr(d, place[SCRIPTS]);
    point_at(d, L_PLAN_MARKERS + 4, append(d, 8));
    p32(d, L_PLAN_MARKERS, 1);
    point_at(d, L_SOUNDS + 4, append(d, SFXMKR_SIZE));
    p32(d, L_SOUNDS, 1);
    point_at(d, 0x0C, append(d, 0x3C));
    p32(d, 0x08, 1);
    place[PICTURES] = append(d, 4 + 4);
    p32(d, place[PICTURES], 1);
    point_at(d, ofLevel ? 0x80 : T(d) + T_ANIMATED, place[PICTURES]);
    place[PICTURE] = append(d, ANI_SIZE + 2 * FRAME_SIZE);
    p32(d, place[PICTURE] + ANI_FRAMES, 2);
    point_at(d, place[PICTURES] + 4, place[PICTURE]);
    append(d, ZEROS);
    place[FILE_END] = d->size;
}

/* the room as a file, and its load after `value` is at `field` */
static int loads(Drm *d, long field, long value)
{
    long size, old = g32(d, field);
    unsigned char *file;
    Drm level;
    int ok;

    p32(d, field, value);
    file = drm_save(d, &size);
    ok = level_load(&level, file, size);
    p32(d, field, old);
    drm_free(&level);
    free(file);

    return ok;
}

/* the table of pointers before the level: their count, and their places */
static void test_table(void)
{
    static const struct { const char *name; int word; long value; int ok; } table[] =
    {
        { "the last word is a pointer", 1, -4, 1 }, { "a pointer over the end", 1, 0, 0 }, { "a pointer between two words", 1, -6, 0 },
        { "a place before the start", 1, -100000, 0 }, { "no pointers", 0, 0, 0 }, { "fewer pointers than none", 0, -1, 0 },
        { "more pointers than words", 0, 0x7FFFFFFF, 0 },
    };
    long size, body, i;
    unsigned char *file;
    Drm d;

    small_room(&d, &wide);
    append(&d, 4);          /* the last word: 0 */
    body = d.size;
    file = drm_save(&d, &size);
    drm_free(&d);

    for (i = 0; i < COUNT(table); i++)
    {
        long *word = (long *)file + table[i].word, old = *word;

        scenario = table[i].name;
        *word = table[i].value + ((table[i].word == 1) ? body : 0);
        CHECK(drm_load(&d, file, size) == table[i].ok);
        drm_free(&d);
        *word = old;
    }

    scenario = "a file that ends in its table";
    CHECK(!drm_load(&d, file, 3) && !drm_load(&d, file, 2044));
    drm_free(&d);
    free(file);
}

/* a word of the room and its value, which is counted from the place `from` (LEVEL: a number) */
typedef struct
{
    const char *name;
    int place, field, from;
    long value;
} Word;

static void test_load(void)
{
    enum { MUCH = 0x7FFFFFFF };
    /* the last value that is right: the thing ends with the file, or with its list */
    static const Word last[] =
    {
        { "a pointer to the end", LEVEL, 0x8C, FILE_END, 0 },
        { "the objects", TERRAIN, 0x0C, FILE_END, -INTRO_SIZE },
        { "the vertices", TERRAIN, T_VERTICES, FILE_END, -12 * VERTEX_SIZE },
        { "their colours", TERRAIN, T_MORPHCOLOR, FILE_END, -12 * 2 },
        { "the spectral normals", TERRAIN, T_MORPHNORMALS, FILE_END, -6 * 2 },
        { "the normals", TERRAIN, T_NORMALS, FILE_END, -3 * 6 },
        { "the groups", TERRAIN, T_TREES, FILE_END, -2 * TREE_SIZE },
        { "the moving things", LEVEL, 0x0C, FILE_END, -0x3C },
        { "the places", LEVEL, L_PLAN_MARKERS + 4, FILE_END, -8 },
        { "the sounds", LEVEL, L_SOUNDS + 4, FILE_END, -SFXMKR_SIZE },
        { "the count of doorways", TERRAIN, T_PORTALS, FILE_END, -4 },
        { "a picture", PICTURES, 4, FILE_END, -ANI_SIZE },
        { "the frames", PICTURE, ANI_FRAMES, LEVEL, 2 + ZEROS / FRAME_SIZE },
        { "the faces of a leaf", LEAF, LEAF_SIZE + 0xC, LEVEL, 4 },
        { "the count of events", LEVEL, L_EVENTS, FILE_END, -4 },
        { "an event", EVENTS, 4, FILE_END, -EVENT_SIZE },
        { "an event's objects", EVENT, E_OBJECTS, FILE_END, -4 },
        { "an event's scripts", EVENT, E_ACTIONS, FILE_END, -4 },
        { "a script", SCRIPTS, 0, FILE_END, -8 },
        { "a script's words", SCRIPT, 4, FILE_END, -8 * 2 },
    };
    static const Word spoiled[] =
    {
        { "a pointer before the start", LEVEL, 0x8C, LEVEL, -4 },
        { "no terrain", LEVEL, 0, LEVEL, 0 },
        { "no vertices", TERRAIN, T_VERTICES, LEVEL, 0 },
        { "too many objects", TERRAIN, 0x08, LEVEL, MUCH },
        { "fewer objects than none", TERRAIN, 0x08, LEVEL, -1 },
        { "too many vertices", TERRAIN, T_NUMVERTICES, LEVEL, MUCH },
        { "too many faces", TERRAIN, T_NUMFACES, LEVEL, MUCH },
        { "too many normals", TERRAIN, T_NUMNORMALS, LEVEL, MUCH },
        { "too many groups", TERRAIN, T_NUMTREES, LEVEL, MUCH },
        { "too many moving things", LEVEL, 0x08, LEVEL, MUCH },
        { "too many places", LEVEL, L_PLAN_MARKERS, LEVEL, MUCH },
        { "too many sounds", LEVEL, L_SOUNDS, LEVEL, MUCH },
        { "too many doorways", PORTALS, 0, LEVEL, MUCH },
        { "the textures end before they start", TERRAIN, T_TEXEND, LEVEL, 4 },
        { "the signals end before they start", LEVEL, 0xD4, LEVEL, 4 },
        { "too many pictures", PICTURES, 0, LEVEL, MUCH },
        { "a node that leads to itself", NODE, 0x14, NODE, 0 },
        { "a node that leads into a leaf", NODE, 0x18, LEAF, 4 },
        { "a node that leads past its group", NODE, 0x18, LEAF, 2 * LEAF_SIZE },
        { "a leaf with fewer faces than none", LEAF, 0xC, LEVEL, 0xFFFF },
        { "a leaf that starts inside a face", LEAF, 8, FACES, 4 },
        { "too many events", EVENTS, 0, LEVEL, MUCH },
        { "an event with too many objects", EVENT, 0, LEVEL, 0x7FFF0000 },
        { "a script with too many words", SCRIPT, 0, LEVEL, 0xFFFF },
    };
    long place[PLACES];
    Drm d;
    int i, k;

    for (k = 0; k < 2; k++)
    {
        whole_room(&d, k, place);
        scenario = "a whole room";
        CHECK(!d.bad && loads(&d, 0x08, 1));

        for (i = 0; i < COUNT(last); i++)
        {
            long field = place[last[i].place] + last[i].field, value = place[last[i].from] + last[i].value;

            scenario = last[i].name;
            CHECK(loads(&d, field, value) && !loads(&d, field, value + 1));
        }

        for (i = 0; i < COUNT(spoiled); i++)
        {
            scenario = spoiled[i].name;
            CHECK(!loads(&d, place[spoiled[i].place] + spoiled[i].field, place[spoiled[i].from] + spoiled[i].value));
        }

        drm_free(&d);
    }
}

/* a February block has fewer columns */
static void test_block(void)
{
    enum { COLUMNS = 480 };
    File block;
    int i, x;

    scenario = "a narrow block becomes a whole one";

    for (i = 0; i < 2; i++)
    {
        block.size = CRM_HEADER + COLUMNS * BLOCK_H * 2 - i * 2;
        block.data = (unsigned char *)calloc(1, block.size + 2);
        block.data[28] = COLUMNS & 255;
        block.data[29] = COLUMNS >> 8;
        block.data[33] = BLOCK_H >> 8;

        for (x = 0; x < COLUMNS * BLOCK_H; x++)
        {
            block.data[CRM_HEADER + x * 2] = 1 + x % COLUMNS % 100;
            block.data[CRM_HEADER + x * 2 + 1 - ((i == 1) && (x == COLUMNS * BLOCK_H - 1))] = 1 + x / COLUMNS % 100;
        }

        CHECK(widen_block(&block) == (i == 0));     /* the second one is cut */
        free((i == 1) ? block.data : NULL);

        for (x = 0; (i == 0) && (x < BLOCK_W * BLOCK_H); x++)
        {
            int column = x % BLOCK_W, line = x / BLOCK_W;

            CHECK(block.data[CRM_HEADER + x * 2] == ((column < COLUMNS) ? 1 + column % 100 : 0));
            CHECK(block.data[CRM_HEADER + x * 2 + 1] == ((column < COLUMNS) ? 1 + line % 100 : 0));
        }

        if (i == 0)
        {
            CHECK((block.size == CRM_SIZE) && (header_word(&block, 28) == BLOCK_W));
            free(block.data);
        }
    }
}

int main(void)
{
    test_unit_ids();
    test_doorways();
    test_moved_bounds();
    test_wall();
    test_base();
    test_routes();
    test_block();
    test_table();
    test_load();
    puts("PASS link");

    return 0;
}
