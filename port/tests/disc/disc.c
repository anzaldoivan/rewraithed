/* All start-up builders with the player's own files. REWRAITHED_TEST_FILES is
 * the folder of an install, with `disc`, `proto/february`, `proto/april`,
 * `proto/july` and `lost`. It is only read. Without one of these the test is
 * skipped. After that, a file that a builder does not find is a fault.
 *
 * It checks what must be true of any level file, and no value of the discs. The
 * files that the builders make stay in memory. */
#include "uncut_kain2.h"
#include "uncut_lair_retreat.h"
#include "uncut_lost_music.h"
#include "uncut_monster_clip.h"
#include "uncut_routes.h"
#include "uncut_spirit_cast.h"
#include "uncut_turel_scene.h"
#include "../common/check.h"
#include "../../shared/proto_disc.h"
#include "Game/LOAD3D.h"
#include "Game/STREAM.h"

#include <malloc.h>
#include <string.h>

enum { SKIPPED = 77, MAX_FILES = 400, NO_SIGNAL = 0xFFFF, SIGNAL_FACE = 0xC0 };
enum { DISC, FEBRUARY_DISC, APRIL_DISC, DISCS };

static const char *root;
static ProtoBigFile *disc[DISCS];

static int faults;

/* a fault of the scenario that the rest of the test can go on with */
static void fault(const char *what, const char *which)
{
    fprintf(stderr, "%s %s: %s %s\n", VARIANT, scenario, what, which);
    faults++;
}

static void skip(const char *what)
{
    printf("skipped: no %s in REWRAITHED_TEST_FILES\n", what);
    exit(SKIPPED);
}

/* --- the player's files, as port/src/mod_files.c reads them --- */

static unsigned char *whole_file(const char *folder, const char *path, long *size)
{
    char name[600], *c;
    unsigned char *data = NULL;
    FILE *f;

    snprintf(name, sizeof(name), "%s/lost%s%s", root, folder, path);

    for (c = name + strlen(root); *c != '\0'; c++)
    {
        *c = (*c == '\\') ? '/' : *c;
    }

    if ((f = fopen(name, "rb")) != NULL)
    {
        fseek(f, 0, SEEK_END);
        *size = ftell(f);
        rewind(f);
        data = (unsigned char *)malloc((size_t)*size);
        CHECK(fread(data, 1, (size_t)*size, f) == (size_t)*size);
        fclose(f);
    }

    return data;
}

static unsigned char *read_disc(void *ctx, const char *path, long *size)
{
    (void)ctx;

    return proto_bigfile_read(disc[DISC], path, size);
}

static unsigned char *read_april(void *ctx, const char *path, long *size)
{
    (void)ctx;

    return proto_bigfile_read(disc[APRIL_DISC], path, size);
}

static unsigned char *read_lost(void *ctx, const char *path, long *size)
{
    (void)ctx;

    return whole_file("", path, size);
}

static unsigned char *read_both(void *ctx, const char *path, long *size)
{
    unsigned char *data = read_lost(ctx, path, size);

    return (data != NULL) ? data : read_disc(ctx, path, size);
}

static unsigned char *read_sunlight(void *ctx, const char *path, long *size)
{
    static const char forge[] = "\\kain2\\area\\forge\\bin\\";

    return (strncmp(path, forge, sizeof(forge) - 1) != 0) ? read_disc(ctx, path, size) :
        whole_file("/sunlight/", path + sizeof(forge) - 1, size);
}

static unsigned char *read_route(void *ctx, const char *build, const char *path, long *size)
{
    unsigned char *data = proto_bigfile_read(disc[(build == NULL) ? DISC : (strcmp(build, APRIL) == 0) ? APRIL_DISC : FEBRUARY_DISC], path, size);

    (void)ctx;

    return ((data != NULL) || (build != NULL)) ? data : whole_file("", path, size);
}

/* --- the builders, in the game's order: the first file with a path is the one that it loads --- */

static int routes(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t size)
{
    (void)read;

    return uncut_routes(read_route, add, ctx, report, size);
}

static int spirit_cast(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t size)
{
    return uncut_spirit_cast_anim(read, read_april, add, ctx, report, size);
}

static int monster_clip(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t size)
{
    return uncut_monster_clip(read, read_april, add, ctx, report, size);
}

static int lost_music(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t size)
{
    (void)ctx;
    report[0] = '\0';
    uncut_lost_music(read, add);

    return 1;
}

static const struct
{
    const char *name;
    int (*build)(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t size);
    UncutReadFile read;
} builder[] =
{
    { "the Fire Forge", uncut_fire_forge, read_disc },
    { "the Sunlight Forge", uncut_sunlight_forge, read_sunlight },
    { "huba16's health upgrade", uncut_huba16, read_disc },
    { "the second Kain fight", uncut_kain2, read_disc },
    { "the ways to the Smokestack and the Oracle's Cave", routes, NULL },
    { "Turel's fight", uncut_turel_scene, read_both },
    { "the way to the Retreat", uncut_lair_retreat, read_both },
    { "the Lost Levels' music", lost_music, read_lost },
    { "the Spirit Glyph's cast", spirit_cast, read_disc },
    { "a possessed Turelim's arms", monster_clip, read_disc }
};

typedef struct
{
    char path[64];
    unsigned char *data;
    long size;
    UncutReadFile read;         /* of its builder */
    Level *level;               /* a room, loaded by the game's code */
} Made;

static Made made[MAX_FILES];
static int count, again;        /* the files, and those that the second run made */
static UncutReadFile reader;

static void add_file(void *ctx, const char *path, const unsigned char *data, long size)
{
    Made *m = &made[count];

    (void)ctx;
    CHECK((count < MAX_FILES) && (strlen(path) < sizeof(m->path)) && (size > 0));
    strcpy(m->path, path);
    m->data = (unsigned char *)malloc((size_t)size);
    memcpy(m->data, data, (size_t)size);
    m->size = size;
    m->read = reader;
    count++;
}

static void add_again(void *ctx, const char *path, const unsigned char *data, long size)
{
    const Made *m = &made[again];

    (void)ctx;
    CHECK((again < count) && (strcmp(path, m->path) == 0));
    CHECK((size == m->size) && (memcmp(data, m->data, (size_t)size) == 0));
    again++;
}

/* Each builder runs two times. The memory that malloc gives has other bytes in the second run, so data that was never set differs. */
static void test_builders(void)
{
    char report[700];
    int i, before;

    for (i = 0; i < COUNT(builder); i++)
    {
        scenario = builder[i].name;
        reader = builder[i].read;
        before = again = count;
        mallopt(M_PERTURB, 0x35);

        if (!builder[i].build(reader, add_file, NULL, report, sizeof(report)))
        {
            fault("the builder refuses:", report);
            continue;
        }

        CHECK(count > before);
        mallopt(M_PERTURB, 0xCA);
        CHECK(builder[i].build(reader, add_again, NULL, report, sizeof(report)) && (again == count));
    }

    mallopt(M_PERTURB, 0);
}

/* --- the rooms that they make --- */

static int ends_with(const char *path, const char *end)
{
    return (strlen(path) >= strlen(end)) && (strcmp(path + strlen(path) - strlen(end), end) == 0);
}

/* the file in the memory as the game loads it. Each pointer is in the body. */
static void *load(unsigned char *file, long size)
{
    long pointers = *(long *)file, table = ((pointers + 512) / 512) * 512 * 4, end = size - table, i;
    long *place = (long *)malloc((size_t)(pointers + 1) * sizeof(long));

    CHECK((pointers > 0) && (table < size));
    memcpy(place, file + 4, (size_t)pointers * sizeof(long));
    CHECK(LOAD_RelocBinaryData((intptr_t *)file, size) == table);

    for (i = 0; i < pointers; i++)
    {
        CHECK((place[i] >= 0) && (place[i] <= end - 4) && ((place[i] & 3) == 0));
        CHECK((*(unsigned char **)(file + place[i]) >= file) && (*(unsigned char **)(file + place[i]) <= file + end));
    }

    free(place);

    return file;
}

/* the room `name` ("lair33") as the game would load it, or NULL for one that nobody made */
static Level *made_room(const char *name, int length)
{
    int i;

    for (i = 0; i < count; i++)
    {
        const char *file = strrchr(made[i].path, '\\') + 1;

        if ((made[i].level != NULL) && (_strnicmp(file, name, (size_t)length) == 0) && (file[length] == '.'))
        {
            return made[i].level;
        }
    }

    return NULL;
}

static int portals(Level *level, StreamUnitPortal **list)
{
    *list = (StreamUnitPortal *)((long *)level->terrain->StreamUnits + 1);

    return (int)*(long *)level->terrain->StreamUnits;
}

/* a face of the terrain starts the signals with this number */
static int has_trigger(Level *level, long num)
{
    Terrain *t = level->terrain;
    int i;

    for (i = 0; i < t->numFaces; i++)
    {
        TFace *face = &t->faceList[i];

        if ((face->attr & SIGNAL_FACE) && (face->textoff != NO_SIGNAL) && (((MultiSignal *)((char *)t->signals + face->textoff))->signalNum == num))
        {
            return 1;
        }
    }

    return 0;
}

/* Each doorway has its trigger. If the room behind it is made too, that one has the doorway back, with these numbers. */
static void check_doorways(Level *level, const char *room, int length)
{
    StreamUnitPortal *portal, *back;
    int n = portals(level, &portal), i, k;

    for (i = 0; i < n; i++)
    {
        const char *comma = strchr(portal[i].tolevelname, ',');
        Level *other = (comma != NULL) ? made_room(portal[i].tolevelname, (int)(comma - portal[i].tolevelname)) : NULL;
        int there = (comma != NULL) ? atoi(comma + 1) : 0, matches = 0;

        if ((comma == NULL) || !has_trigger(level, portal[i].MSignalID))
        {
            fault("no trigger for the doorway to", portal[i].tolevelname);
        }

        for (k = (other != NULL) ? portals(other, &back) - 1 : -1; k >= 0; k--)
        {
            const char *name = back[k].tolevelname;

            matches |= (back[k].MSignalID == there) && (_strnicmp(name, room, (size_t)length) == 0) && (name[length] == ',') &&
                (atoi(name + length + 1) == portal[i].MSignalID);
        }

        /* lair35 is another lair33 that no room leads to: its own way in, lair34, does not exist */
        if ((other != NULL) && !matches && (strncmp(room, "lair35", (size_t)length) != 0))
        {
            fault("no way back from", portal[i].tolevelname);
        }
    }
}

/* the picture and its colours are in the room's block, which is 512 x 256 words at (512, 0) */
static int in_block(const TextureFT3 *t)
{
    int depth = (t->tpage >> 7) & 3, x = (t->tpage & 15) * 64, y = (t->tpage & 16) * 16, clut = (t->clut & 63) * 16;
    int u = (t->u0 > t->u1) ? t->u0 : t->u1;

    u = (t->u2 > u) ? t->u2 : u;

    return (x >= 512) && (x + (u >> (2 - ((depth > 2) ? 2 : depth))) < 1024) && (y == 0) &&
        ((depth >= 2) || ((clut >= 512) && (clut + ((depth == 0) ? 16 : 256) <= 1024) && ((t->clut >> 6) < 256)));
}

static void check_faces(Level *level)
{
    Terrain *t = level->terrain;
    int i;

    for (i = 0; i < t->numFaces; i++)
    {
        TFace *face = &t->faceList[i];

        CHECK((face->face.v0 < t->numVertices) && (face->face.v1 < t->numVertices) && (face->face.v2 < t->numVertices));
        CHECK(abs((short)face->normal) < t->numNormals);

        if (face->textoff == NO_SIGNAL)
        {
            continue;
        }

        if (face->attr & SIGNAL_FACE)
        {
            CHECK((char *)t->signals + face->textoff < (char *)level->SignalListEnd);
        }
        else
        {
            TextureFT3 *texture = (TextureFT3 *)((char *)t->StartTextureList + face->textoff);

            CHECK((texture < (TextureFT3 *)t->EndTextureList) && in_block(texture));
        }
    }
}

/* an object that the builder added is in the room's list. The game loads no other ones (LoadLevelObjects). */
static void check_objects(Level *level, Level *before)
{
    int i, k;

    for (i = 0; i < level->numIntros; i++)
    {
        const Intro *intro = &level->introList[i];
        const char *name;
        int old = 0;

        for (k = 0; (before != NULL) && (k < before->numIntros); k++)
        {
            old |= (before->introList[k].UniqueID == intro->UniqueID) && (strcmp(before->introList[k].name, intro->name) == 0);
        }

        /* a place, a camera's path and Raziel's start have no object */
        if (old || (strcmp(intro->name, "marker") == 0) || (strcmp(intro->name, "campath") == 0) || (strcmp(intro->name, "raziel") == 0))
        {
            continue;
        }

        for (name = level->objectNameList; ((unsigned char)*name != 255) && (strcmp(name, intro->name) != 0); name += 16)
        {
        }

        if ((unsigned char)*name == 255)
        {
            fault("the object list lacks", intro->name);
        }
    }
}

static void test_files(void)
{
    int i, k, rooms = 0;

    for (i = 0; i < count; i++)
    {
        Made *m = &made[i];

        scenario = m->path;

        if (ends_with(m->path, ".crm"))
        {
            CHECK(m->size == CRM_SIZE);
        }
        else if (ends_with(m->path, ".drm"))
        {
            void *body = load(m->data, m->size);

            m->level = (strstr(m->path, "\\area\\") != NULL) ? (Level *)body : NULL;

            for (k = 0; k < i; k++)
            {
                m->level = (strcmp(made[k].path, m->path) == 0) ? NULL : m->level;      /* the game loads the first one */
            }
        }
    }

    for (i = 0; i < count; i++)
    {
        const char *room = strrchr(made[i].path, '\\') + 1;
        long size = 0;
        unsigned char *file;

        if (made[i].level == NULL)
        {
            continue;
        }

        scenario = made[i].path;
        rooms++;
        check_faces(made[i].level);
        check_doorways(made[i].level, room, (int)strcspn(room, "."));
        file = (made[i].read != NULL) ? made[i].read(NULL, made[i].path, &size) : read_route(NULL, NULL, made[i].path, &size);
        check_objects(made[i].level, (file != NULL) ? (Level *)load(file, size) : NULL);
        free(file);
    }

    printf("disc: %d files, %d rooms, %d faults\n", count, rooms, faults);
}

int main(void)
{
#ifdef VERSION_RETAIL
    static const char *const folder[DISCS] = { "disc", "proto/february", "proto/april" };
#else
    static const char *const folder[DISCS] = { "proto/july", "proto/february", "proto/april" };
#endif
    char path[600], image[600];
    unsigned char *file;
    long size;
    int i;

    scenario = "the player's discs";
    root = getenv("REWRAITHED_TEST_FILES");

    for (i = 0; i < DISCS; i++)
    {
        snprintf(path, sizeof(path), "%s/%s", (root != NULL) ? root : "", folder[i]);

        if ((root == NULL) || !proto_disc_image_in(path, image, sizeof(image)) || ((disc[i] = proto_bigfile_open(image)) == NULL))
        {
            skip(folder[i]);
        }
    }

    if ((file = whole_file("", "/index.txt", &size)) == NULL)
    {
        skip("lost");
    }

    free(file);

    test_builders();
    test_files();

    for (i = 0; i < count; i++)
    {
        free(made[i].data);
    }

    for (i = 0; i < DISCS; i++)
    {
        proto_bigfile_close(disc[i]);
    }

    return faults != 0;
}
