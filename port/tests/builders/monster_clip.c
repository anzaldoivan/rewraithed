/* uncut_monster_clip.c: a clip of another build's object joins the disc's. The
 * two objects are small ones of the test's own. The result goes through the
 * game's loader (RESOLVE.c), and the game's code takes the clip from the role
 * (MONLIB.c, MON_GetAnim). */
#include "common.h"
#include "Game/INSTANCE.h"
#include "Game/LOAD3D.h"
#include "Game/MONSTER/MONLIB.h"

#include "uncut_monster_clip.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *scenario;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s (%d): %s\n", scenario, __LINE__, #expr); \
        abort(); \
    } \
} while (0)

enum { SEGMENTS = 37, CLIPS = 4, ROWS = 5, EMPTY_ROW = 3, DATA = 40 };
enum { APRIL_CLIP = 2, APRIL_ROW = 1 };

static unsigned char *file[2], *served;         /* the disc's and April's */
static long size[2], servedSize;

static void point_at(Drm *d, long at, long target)
{
    p32(d, at, target);
    add_reloc(d, at);
}

/* April's MonsterAttributes have a number more in front of the lists. */
static void make_object(int april, int segments, int fx)
{
    Drm d = { 0 };
    long models, model, list, attributes, more = april ? 4 : 0, subs, sub, roles, rows, k, i;

    append(&d, sizeof(Object));
    models = append(&d, 4);
    model = append(&d, sizeof(Model));
    point_at(&d, offsetof(Object, modelList), models);
    point_at(&d, models, model);
    p16(&d, offsetof(Object, numModels), 1);
    p32(&d, model + offsetof(Model, numSegments), segments);
    list = append(&d, CLIPS * 4);
    point_at(&d, offsetof(Object, animList), list);
    p16(&d, offsetof(Object, numAnims), CLIPS);

    for (i = 0; i < CLIPS; i++)
    {
        long events = fx ? append(&d, 4) : 0, clip = append(&d, sizeof(G2AnimKeylist) + 2 * 4 + DATA);

        d.body[clip] = 2;
        p16(&d, clip + offsetof(G2AnimKeylist, keyCount), 5 + i);
        point_at(&d, clip + sizeof(G2AnimKeylist), clip + sizeof(G2AnimKeylist) + 8);
        point_at(&d, clip + sizeof(G2AnimKeylist) + 4, clip + sizeof(G2AnimKeylist) + 8 + DATA / 2);
        memset(d.body + clip + sizeof(G2AnimKeylist) + 8, (april ? 100 : 10) + i, DATA);
        point_at(&d, list + i * 4, clip);

        if (fx)
        {
            point_at(&d, clip + offsetof(G2AnimKeylist, fxList), events);
        }
    }

    attributes = append(&d, sizeof(MonsterAttributes) + more);
    point_at(&d, offsetof(Object, data), attributes);
    d.body[attributes + offsetof(MonsterAttributes, numAnims) + (april ? 3 : 0)] = ROWS;
    subs = append(&d, 4);
    sub = append(&d, sizeof(MonsterSubAttributes));
    roles = append(&d, 48);
    rows = append(&d, ROWS * sizeof(MonsterAnim));
    point_at(&d, attributes + offsetof(MonsterAttributes, subAttributesList) + more, subs);
    point_at(&d, subs, sub);
    point_at(&d, sub, roles);
    point_at(&d, attributes + offsetof(MonsterAttributes, animList) + more, rows);
    memset(d.body + roles, -1, 48);
    d.body[roles + MONSTER_ANIM_SHOVE] = april ? APRIL_ROW : (unsigned char)-1;
    d.body[roles + MONSTER_ANIM_WALK] = 0;
    d.body[roles + 48 - sizeof(MonsterAnim) + offsetof(MonsterAnim, index)] = 1;        /* the row in front of the first looks like one */

    for (k = 0; k < ROWS; k++)
    {
        MonsterAnim *row = (MonsterAnim *)(d.body + rows) + k;

        row->playSpeed = 4096;
        row->interpFrames = (unsigned char)(april ? 6 : 3);
        row->index[0] = (char)((!april && (k == EMPTY_ROW)) ? -1 : (april && (k == APRIL_ROW)) ? APRIL_CLIP : k % CLIPS);
        row->index[1] = row->index[2] = -1;
    }

    CHECK(!d.bad);
    free(file[april]);
    file[april] = drm_save(&d, &size[april]);
    drm_free(&d);
}

static unsigned char *copy_of(int which, const char *path, long *length)
{
    unsigned char *copy;

    CHECK(strcmp(path, UNCUT_MORLOCK_DRM) == 0);

    if (file[which] == NULL)
    {
        return NULL;
    }

    copy = malloc((size_t)size[which]);
    memcpy(copy, file[which], (size_t)size[which]);
    *length = size[which];

    return copy;
}

static unsigned char *read_main(void *ctx, const char *path, long *length) { (void)ctx; return copy_of(0, path, length); }
static unsigned char *read_april(void *ctx, const char *path, long *length) { (void)ctx; return copy_of(1, path, length); }

static void add_file(void *ctx, const char *path, const unsigned char *data, long length)
{
    (void)ctx;
    CHECK((served == NULL) && (strcmp(path, UNCUT_MORLOCK_DRM) == 0));
    served = malloc((size_t)length);
    memcpy(served, data, (size_t)length);
    servedSize = length;
}

static int build(void)
{
    char report[200] = "";
    int ok;

    free(served);
    served = NULL;
    ok = uncut_monster_clip(read_main, read_april, add_file, NULL, report, sizeof(report));
    CHECK((ok == (served != NULL)) && (report[0] != '\0'));

    return ok;
}

static void test_clip(void)
{
    MonsterVars vars = { 0 };
    Instance monster = { 0 };
    MonsterAttributes *attributes;
    MonsterAnim *row;
    G2AnimKeylist *clip;
    Object *object;
    int i;

    scenario = "the clip joins the disc's object";
    make_object(0, SEGMENTS, 0);
    make_object(1, SEGMENTS, 0);
    CHECK(build());
    object = (Object *)served;
    LOAD_RelocBinaryData((intptr_t *)served, servedSize);
    CHECK(object->numAnims == CLIPS + 1);
    attributes = (MonsterAttributes *)object->data;
    monster.data = attributes;
    monster.extraData = &vars;
    monster.object = object;
    vars.subAttr = attributes->subAttributesList[0];
    row = MON_GetAnim(&monster, vars.subAttr->animList, MONSTER_ANIM_FLIPSWITCH);
    CHECK((row == &attributes->animList[EMPTY_ROW]) && (row->index[0] == CLIPS) && (row->index[1] == -1) && (row->interpFrames == 6) && (row->playSpeed == 4096));
    clip = object->animList[CLIPS];
    CHECK((clip->sectionCount == 2) && (clip->keyCount == 5 + APRIL_CLIP) && (clip->fxList == NULL));
    CHECK((*(unsigned char *)clip->sectionData[0] == 100 + APRIL_CLIP) && (((unsigned char *)clip->sectionData[1])[DATA / 2 - 1] == 100 + APRIL_CLIP));

    scenario = "the rest of the object stays";
    CHECK(MON_GetAnim(&monster, vars.subAttr->animList, MONSTER_ANIM_SHOVE) == NULL);
    CHECK(MON_GetAnim(&monster, vars.subAttr->animList, MONSTER_ANIM_WALK) == &attributes->animList[0]);

    for (i = 0; i < CLIPS; i++)
    {
        CHECK((object->animList[i]->keyCount == 5 + i) && (*(unsigned char *)object->animList[i]->sectionData[0] == 10 + i));
    }
}

/* a file that is not as expected: nothing is served */
static void test_refusals(void)
{
    Drm d = { 0 };
    long attributes, roles, rows;
    int i;

    scenario = "another skeleton";
    make_object(1, SEGMENTS - 1, 0);
    CHECK(!build());

    scenario = "April's clip has events";
    make_object(1, SEGMENTS, 1);
    CHECK(!build());

    for (i = 0; i < 3; i++)
    {
        static const char *const what[] = { "the disc has a clip for a switch", "no empty row", "April has no clip" };

        scenario = what[i];
        make_object(0, SEGMENTS, 0);
        make_object(1, SEGMENTS, 0);
        CHECK(drm_load(&d, file[i == 2], size[i == 2]));
        attributes = ptr(&d, offsetof(Object, data));
        roles = ptr(&d, ptr(&d, ptr(&d, attributes + offsetof(MonsterAttributes, subAttributesList) + ((i == 2) ? 4 : 0))));
        rows = ptr(&d, attributes + offsetof(MonsterAttributes, animList) + ((i == 2) ? 4 : 0));

        if (i == 1)
        {
            d.body[rows + EMPTY_ROW * sizeof(MonsterAnim) + offsetof(MonsterAnim, index)] = 1;
        }
        else
        {
            d.body[roles + ((i == 0) ? MONSTER_ANIM_FLIPSWITCH : MONSTER_ANIM_SHOVE)] = (unsigned char)((i == 0) ? 1 : -1);
        }

        free(file[i == 2]);
        file[i == 2] = drm_save(&d, &size[i == 2]);
        drm_free(&d);
        CHECK(!build());
    }

    scenario = "a count that is negative";
    make_object(0, SEGMENTS, 0);
    make_object(1, SEGMENTS, 0);
    CHECK(drm_load(&d, file[0], size[0]));
    p16(&d, offsetof(Object, numAnims), -32768);
    append(&d, 200000);
    free(file[0]);
    file[0] = drm_save(&d, &size[0]);
    drm_free(&d);
    CHECK(!build());

    scenario = "a pointer's place outside the file";
    make_object(0, SEGMENTS, 0);
    ((unsigned long *)file[1])[1] = 0x80000000UL;
    CHECK(!build());

    scenario = "a count of pointers that overflows";
    make_object(1, SEGMENTS, 0);
    *(unsigned long *)file[1] = 0x40000000UL;
    CHECK(!build());

    for (i = 0; i < 2; i++)
    {
        scenario = "a file is cut short, or missing";
        make_object(0, SEGMENTS, 0);
        make_object(1, SEGMENTS, 0);
        size[i] -= 60;
        CHECK(!build());
        free(file[i]);
        file[i] = NULL;
        CHECK(!build());
    }
}

int main(void)
{
    test_clip();
    test_refusals();
    free(served);
    free(file[0]);
    free(file[1]);
    puts("PASS monster clip");

    return 0;
}
