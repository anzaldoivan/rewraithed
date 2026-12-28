/* All start-up builders with the player's own files. REWRAITHED_TEST_FILES is
 * the folder of an install, with `disc` (retail, which -uncut needs),
 * `proto/february`, `proto/february-16`, `proto/april`, `proto/may` and `lost`. It is
 * only read. Without one of these the test is skipped. After that, a file that a
 * builder does not find is a fault.
 *
 * It checks what must be true of any level file, and no value of the discs. Then
 * it walks through all doorways of the game. The next room must already be
 * right in the texture block of the room before it. The files that the builders
 * make stay in memory. */
#include "uncut_boss_music.h"
#include "uncut_forges.h"
#include "uncut_huba16.h"
#include "uncut_ids.h"
#include "uncut_kain2.h"
#include "uncut_lair_retreat.h"
#include "uncut_lost_music.h"
#include "uncut_monster_clip.h"
#include "uncut_priestess_object.h"
#include "uncut_ramp_clips.h"
#include "uncut_reaver_icons.h"
#include "uncut_routes.h"
#include "uncut_spirit_cast.h"
#include "uncut_turel_scene.h"
#include "world_map.h"
#include "../common/check.h"
#include "../../shared/proto_disc.h"
#include "Game/DRAW.h"
#include "Game/EVENT.h"
#include "Game/FONT.h"
#include "Game/INSTANCE.h"
#include "Game/LOAD3D.h"
#include "Game/MENU/MENU.h"
#include "Game/MENU/MENUUTIL.h"
#include "Game/OBTABLE.h"
#include "Game/SAVEINFO.h"
#include "Game/STREAM.h"

#include <malloc.h>
#include <math.h>
#include <string.h>

enum { SKIPPED = 77, MAX_FILES = 400, NO_SIGNAL = 0xFFFF, SIGNAL_FACE = 0xC0 };
enum { DISC = PROTO_DISC_COUNT, DISCS };      /* the prototypes' have the numbers of ProtoDisc */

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

    return proto_bigfile_read(disc[PROTO_DISC_APRIL], path, size);
}

static unsigned char *read_may(void *ctx, const char *path, long *size)
{
    (void)ctx;

    return proto_bigfile_read(disc[PROTO_DISC_MAY], path, size);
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
    int lost = (build != NULL) && (strcmp(build, LOST) == 0);
    unsigned char *data = lost ? NULL : proto_bigfile_read(disc[(build == NULL) ? DISC : proto_disc_by_date(build)], path, size);

    (void)ctx;

    return ((data != NULL) || ((build != NULL) && !lost)) ? data : whole_file("", path, size);
}

/* --- the builders, in the game's order: the first file with a path is the one that it loads --- */

static int spirit_cast(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t size)
{
    return uncut_spirit_cast_anim(read, read_april, add, ctx, report, size);
}

static int monster_clip(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t size)
{
    return uncut_monster_clip(read, read_april, add, ctx, report, size);
}

static int worshipper_clip(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t size)
{
    return uncut_worshipper_clip(read, read_april, add, ctx, report, size);
}

static int reaver_icons(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t size)
{
    return uncut_reaver_icons(read, read_april, add, ctx, report, size);
}

static int ramp_clips(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t size)
{
    return uncut_ramp_clips(read, read_april, add, ctx, report, size);
}

static int boss_music(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t size)
{
    return uncut_boss_music(read, read_may, add, ctx, report, size);
}

static int lost_music(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t size)
{
    (void)ctx;
    report[0] = '\0';
    uncut_lost_music(read, add);

    return 1;
}

/* a builder with its own rooms, or a way of uncut_routes.c */
static const struct
{
    const char *name;
    int (*build)(UncutReadFile read, UncutAddFile add, void *ctx, char *report, size_t size);
    UncutReadFile read;
    UncutWay way;               /* without `build` */
} builder[] =
{
    { "the Fire Forge", uncut_fire_forge, read_disc },
    { "the Sunlight Forge", uncut_sunlight_forge, read_sunlight },
    { "huba16's health upgrade", uncut_huba16, read_disc },
    { "the way into the Pillars", NULL, NULL, WAY_PILLARS },
    { "the ways to the Smokestack and the Oracle's Cave", NULL, NULL, WAY_SMOKESTACK },
    { "the way to the Sound Glyph", NULL, NULL, WAY_SOUND_GLYPH },
    { "the way to the Sunlight Glyph", NULL, NULL, WAY_SUNLIGHT_GLYPH },
    { "the way to the Force Glyph", NULL, NULL, WAY_FORCE_GLYPH },
    { "the Sound Forge", NULL, NULL, WAY_SOUND_FORGE },
    { "the second Kain fight", uncut_kain2, read_disc },
    { "Turel's fight", uncut_turel_scene, read_both },
    { "the themes of Turel and Dumah", boss_music, read_disc },
    { "the Priestess' object", uncut_priestess_object, read_both },
    { "the way to the Retreat", uncut_lair_retreat, read_both },
    { "the Undercity", NULL, NULL, WAY_UNDERCITY },
    { "the Spirit Forge", NULL, NULL, WAY_SPIRIT_FORGE },
    { "the Lost Levels' music", lost_music, read_lost },
    { "the Spirit Glyph's cast", spirit_cast, read_disc },
    { "a possessed Turelim's arms", monster_clip, read_disc },
    { "a possessed worshipper's arms", worshipper_clip, read_disc },
    { "April's pictures of the Reavers", reaver_icons, read_disc },
    { "a block on a ramp", ramp_clips, read_disc }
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

static int build(int i, UncutAddFile add, char *report, size_t size)
{
    return (builder[i].build != NULL) ? builder[i].build(builder[i].read, add, NULL, report, size) :
        uncut_way(builder[i].way, read_route, add, NULL, report, size);
}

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

        if (!build(i, add_file, report, sizeof(report)))
        {
            fault("the builder refuses:", report);
            continue;
        }

        CHECK(count > before);
        mallopt(M_PERTURB, 0xCA);
        CHECK(build(i, add_again, report, sizeof(report)) && (again == count));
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
            CHECK((m->size == CRM_SIZE) || (strstr(m->path, "\\object\\") != NULL));
        }
        else if (ends_with(m->path, ".drm"))
        {
            void *body;

            if (uncut_new_ids(m->path, m->data, m->size) < 0)
            {
                fault("no new UniqueIDs in", m->path);
            }

            body = load(m->data, m->size);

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

/* --- each room of the game, with the files that it loads --- */

enum { MAX_ROOMS = 500, WORDS = 512, LINES = 256, DISC_ONLY = 0, UNCUT = 1 };

typedef struct
{
    char name[16];
    Level *level;               /* NULL: no such room */
    const unsigned short *block;
    unsigned char *file[2];     /* what this list has read */
    unsigned char *old;         /* the .crm before any builder, for test_objects */
} Room;

typedef struct
{
    Room room[MAX_ROOMS];
    int rooms, uncut;
} World;

static World worlds[2];

/* the file that the game loads: with -uncut a builder's comes first, and the Lost Levels come last */
static unsigned char *game_file(World *w, Room *room, int block)
{
    char path[64];
    unsigned char *data;
    long size;
    int i;

    area_path(room->name, block ? "crm" : "drm", path, sizeof(path));

    for (i = 0; w->uncut && (i < count); i++)
    {
        if (strcmp(made[i].path, path) == 0)
        {
            return block ? made[i].data : (unsigned char *)made[i].level;
        }
    }

    data = proto_bigfile_read(disc[DISC], path, &size);

    if ((data == NULL) && w->uncut && ((data = whole_file("", path, &size)) != NULL))
    {
        CHECK(uncut_new_ids(path, data, size) >= 0);
    }

    room->file[block] = data;

    if ((data == NULL) || (block && (size != CRM_SIZE)))
    {
        return NULL;
    }

    return block ? data : (unsigned char *)load(data, size);
}

static Room *find_room(World *w, const char *name, int length)
{
    Room *room = w->room;
    unsigned char *block;

    for (; room < &w->room[w->rooms]; room++)
    {
        if ((_strnicmp(room->name, name, (size_t)length) == 0) && (room->name[length] == '\0'))
        {
            return room;
        }
    }

    CHECK((w->rooms < MAX_ROOMS) && (length < (int)sizeof(room->name)));
    w->rooms++;
    memcpy(room->name, name, (size_t)length);
    _strlwr(room->name);
    room->level = (Level *)game_file(w, room, 0);
    block = game_file(w, room, 1);
    room->block = (block != NULL) ? (const unsigned short *)(block + CRM_HEADER) : NULL;
    room->level = (block != NULL) ? room->level : NULL;

    return room;
}

/* the room behind doorway `i`, or NULL for a gate and for a room that does not exist */
static Room *next_room(World *w, const Room *room, int i)
{
    StreamUnitPortal *portal;
    const char *name = (portals(room->level, &portal) > i) ? portal[i].tolevelname : "";
    Room *next = (strchr(name, ',') != NULL) ? find_room(w, name, (int)strcspn(name, ",")) : NULL;

    return ((next != NULL) && (next->level != NULL) && (next != room)) ? next : NULL;
}

/* --- the texture blocks --- */

/* a texture entry's picture, in words of the block */
typedef struct
{
    int depth;                  /* 0: 16 colours, 1: 256, 2: the words are colours */
    int x, u0, u1, v0, v1;      /* the page, and the texels in it */
    int clutX, clutY;
} Picture;

static Picture picture_of(const TextureFT3 *t)
{
    Picture p = { (t->tpage >> 7) & 3, (t->tpage & 15) * 64 - 512, t->u0, t->u0, t->v0, t->v0, (t->clut & 63) * 16 - 512, t->clut >> 6 };
    const int u[2] = { t->u1, t->u2 }, v[2] = { t->v1, t->v2 };
    int i;

    p.depth = (p.depth > 2) ? 2 : p.depth;

    for (i = 0; i < 2; i++)
    {
        p.u0 = (u[i] < p.u0) ? u[i] : p.u0;
        p.u1 = (u[i] > p.u1) ? u[i] : p.u1;
        p.v0 = (v[i] < p.v0) ? v[i] : p.v0;
        p.v1 = (v[i] > p.v1) ? v[i] : p.v1;
    }

    return p;
}

static int texel(const unsigned short *block, const Picture *p, int u, int v)
{
    int word = block[v * WORDS + p->x + (u >> (2 - p->depth))], bits = 4 << p->depth;

    return (p->depth == 2) ? word : block[p->clutY * WORDS + p->clutX + ((word >> ((u & ((16 / bits) - 1)) * bits)) & ((1 << bits) - 1))];
}

/* 1 if the two blocks show another picture: more than 1.5 of 31 for a colour, on
 * average. The conversion of a picture to 16 colours changes less. */
static int shows_other(const TextureFT3 *t, const unsigned short *a, const unsigned short *b)
{
    Picture p = picture_of(t);
    long sum = 0, n = 0;
    int u, v, k;

    CHECK(in_block(t));

    for (v = p.v0; v <= p.v1; v += 2)
    {
        for (u = p.u0; u <= p.u1; u += 2)
        {
            int c = texel(a, &p, u, v), d = texel(b, &p, u, v);

            for (k = 0; k < 15; k += 5, n++)
            {
                sum += abs(((c >> k) & 31) - ((d >> k) & 31));
            }
        }
    }

    return 2 * sum > 3 * n;
}

static double area(const Terrain *t, const TFace *face)
{
    const Position *p[3] = { (const Position *)&t->vertexList[face->face.v0].vertex, (const Position *)&t->vertexList[face->face.v1].vertex,
        (const Position *)&t->vertexList[face->face.v2].vertex };
    double a[3] = { p[1]->x - p[0]->x, p[1]->y - p[0]->y, p[1]->z - p[0]->z }, b[3] = { p[2]->x - p[0]->x, p[2]->y - p[0]->y, p[2]->z - p[0]->z };
    double x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0];

    return sqrt(x * x + y * y + z * z);
}

/* the face's picture, or NULL. pillars10 has faces and no pictures. */
static const TextureFT3 *texture_of(const Terrain *t, const TFace *face)
{
    const TextureFT3 *texture = (const TextureFT3 *)((char *)t->StartTextureList + face->textoff);

    return ((face->attr & SIGNAL_FACE) || (texture >= (TextureFT3 *)t->EndTextureList)) ? NULL : texture;
}

/* The percent of the faces of `next` that show another picture in the block of
 * `room`, rounded up. The game draws them so when it cannot wait for the block of
 * `next` (port_block_wait). */
static int wrong_share(const Room *room, const Room *next)
{
    const Terrain *t = next->level->terrain;
    int entries = (int)((TextureFT3 *)t->EndTextureList - (TextureFT3 *)t->StartTextureList), i;
    signed char *seen = (signed char *)calloc((size_t)entries + 1, 1);
    double all = 0, wrong = 0;

    for (i = 0; i < t->numFaces; i++)
    {
        const TextureFT3 *texture = texture_of(t, &t->faceList[i]);
        double size = area(t, &t->faceList[i]);
        int k = (texture != NULL) ? (int)(texture - (TextureFT3 *)t->StartTextureList) : 0;

        if (texture != NULL)
        {
            seen[k] = seen[k] ? seen[k] : (signed char)(shows_other(texture, next->block, room->block) ? 1 : -1);
            all += size;
            wrong += (seen[k] == 1) ? size : 0;
        }
    }

    free(seen);

    return (wrong > 0) ? (int)ceil(100 * wrong / all) : 0;
}

/* The doorways whose next room does not fit into the block, with the percent that
 * is wrong. A limit can only go down, unless faces with a right picture go (the ramps
 * of undrct12). */
static const struct
{
    const char *next, *room;
    int limit;
} known[] =
{
    { "mrlock5", "mrlock6", 66 }, { "mrlock2", "mrlock3", 38 }, { "lair12", "lair4", 36 }, { "adda1", "oracle2", 28 },
    { "mrlock12", "lair11", 28 }, { "lair11", "lair4", 24 }, { "lair31", "lair9", 22 }, { "lair7", "lair9", 14 },
    { "lair9", "lair20", 14 }, { "lair17", "lair9", 14 }, { "lair21", "lair9", 14 }, { "lair9", "lair6", 11 },
    { "lair9", "lair7", 11 }, { "lair9", "lair16", 11 }, { "lair9", "lair17", 11 }, { "lair9", "lair21", 11 },
    { "lair9", "lair31", 11 }, { "nightb5", "adda1", 10 }, { "undrct12", "undrct11", 7 }, { "lair2", "lair24", 4 },
    { "mrlock2", "mrlock1", 4 }, { "oracle1", "oracle23", 4 }, { "mrlock9", "lair4", 3 }, { "oracle2", "adda1", 3 },
    { "adda1", "nightb5", 2 }, { "lair2", "lair23", 2 }, { "lair2", "lair25", 2 }, { "mrlock3", "lair9", 2 },
    { "mrlock7", "mrlock1", 6 }, { "treat11", "retreat1", 2 }, { "lair4", "lair11", 1 }, { "lair4", "lair12", 1 },
    { "mrlock6", "mrlock5", 1 }, { "mrlock7", "mrlock8", 1 }, { "oracle5", "oracle3", 1 },
    { "retreat1", "treat11", 1 }, { "undrct3", "undrct26", 1 }, { "undrct15", "undrct16", 1 }
};

static int limit_of(const Room *next, const Room *room)
{
    int i;

    for (i = 0; i < COUNT(known); i++)
    {
        if ((strcmp(known[i].next, next->name) == 0) && (strcmp(known[i].room, room->name) == 0))
        {
            return known[i].limit;
        }
    }

    return 0;
}

/* The first rooms are the ones that the list has. The walk adds the rooms behind their doorways. */
static void test_blocks(World *w)
{
    char what[80];
    int i, k, n, doorways = 0, limits = 0;

    find_room(w, "under1", 6);

    for (i = 0; i < w->rooms; i++)
    {
        const Room *room = &w->room[i];
        StreamUnitPortal *portal;

        n = (room->level != NULL) ? portals(room->level, &portal) : 0;

        for (k = 0; k < n; k++)
        {
            Room *next = next_room(w, room, k);
            int wrong, limit, before;

            for (before = 0; (next != NULL) && (before < k); before++)
            {
                next = (next_room(w, room, before) == next) ? NULL : next;      /* a second doorway to the same room */
            }

            if (next == NULL)
            {
                continue;
            }

            wrong = wrong_share(room, next);
            limit = w->uncut ? limit_of(next, room) : 0;
            doorways++;
            limits += limit > 0;

            if (wrong != limit)
            {
                snprintf(what, sizeof(what), "%d %% (limit %d) of %s is wrong in the block of", wrong, limit, next->name);
                fault(what, room->name);
            }
        }
    }

    CHECK((doorways > 700) && (limits == (w->uncut ? COUNT(known) : 0)));
    printf("blocks: %d rooms, %d doorways, %d with a limit\n", w->rooms, doorways, limits);
}

/* --- objects that draw from the block of their room --- */

typedef struct
{
    char name[17];
    Object *object;             /* NULL: it has a place of its own in the video memory */
    unsigned char *file;
    const Room *checked;        /* a room has many of one object */
} Prop;

enum { MAX_PROPS = 800 };

static Prop props[MAX_PROPS];
static int prop_count;

static Prop *find_prop(const char *name)
{
    Prop *prop = props;
    char path[64];
    long size;
    int i;

    for (; prop < &props[prop_count]; prop++)
    {
        if (_stricmp(prop->name, name) == 0)
        {
            return prop;
        }
    }

    CHECK(prop_count < MAX_PROPS);
    prop_count++;
    snprintf(prop->name, sizeof(prop->name), "%s", name);
    snprintf(path, sizeof(path), "\\kain2\\object\\%s\\%s.drm", name, name);
    prop->file = read_disc(NULL, path, &size);
    prop->file = (prop->file != NULL) ? prop->file : read_lost(NULL, path, &size);

    if (prop->file != NULL)
    {
        prop->file = (unsigned char *)realloc(prop->file, (size_t)(size + 3) & ~3);     /* the game copies whole words */
        prop->object = (Object *)load(prop->file, size);

        for (i = 0; i < prop->object->numModels; i++)
        {
            CHECK(prop->object->modelList[i] != NULL);
        }

        /* its pictures are in the room's block, and the game draws it (INSTANCE_IntroduceInstance) */
        prop->object = ((prop->object->vramSize.x == -1) && !(prop->object->oflags2 & 0x80)) ? prop->object : NULL;
    }

    return prop;
}

/* the block of a room before any builder */
static const unsigned short *old_block(Room *room)
{
    char path[64];
    long size = 0;

    if (room->old == NULL)
    {
        area_path(room->name, "crm", path, sizeof(path));
        room->old = read_lost(NULL, path, &size);
        room->old = (room->old != NULL) ? room->old : read_disc(NULL, path, &size);
    }

    return (room->old != NULL) ? (const unsigned short *)(room->old + CRM_HEADER) : NULL;
}

/* The pictures of an object of `home` that the block of `room` had and has no more */
static int lost_pictures(const Object *object, Room *home, Room *room)
{
    const unsigned short *own = old_block(home), *before = old_block(room);
    int i, lost = 0;

    for (i = 0; (own != NULL) && (before != NULL) && (i < object->numModels); i++)
    {
        const TextureMT3 *t = object->modelList[i]->startTextures;

        for (; t < object->modelList[i]->endTextures; t++)
        {
            const TextureFT3 entry = { .u0 = t->u0, .v0 = t->v0, .clut = t->clut, .u1 = t->u1, .v1 = t->v1, .tpage = t->tpage, .u2 = t->u2, .v2 = t->v2 };

            lost += in_block(&entry) && !shows_other(&entry, own, before) && shows_other(&entry, own, room->block);
        }
    }

    return lost;
}

static void check_object(World *w, Room *home, const char *name)
{
    Prop *prop = find_prop(name);
    char what[80];
    int i, lost, doors;
    StreamUnitPortal *portal;

    doors = ((prop->object != NULL) && (prop->checked != home)) ? portals(home->level, &portal) : -1;

    for (i = -1; (doors >= 0) && (i < doors); i++)
    {
        Room *room = (i < 0) ? home : next_room(w, home, i);

        /* undrct26's block has no place for the bubbles of undrct3 */
        if ((room != NULL) && ((lost = lost_pictures(prop->object, home, room)) > 0) &&
            ((strcmp(prop->name, "dumbub") != 0) || (strcmp(room->name, "undrct26") != 0)))
        {
            snprintf(what, sizeof(what), "%d pictures of %s from %s are gone in the block of", lost, prop->name, home->name);
            fault(what, room->name);
        }
    }

    prop->checked = home;
}

static void test_objects(World *w)
{
    char name[17] = "";
    int i, k;

    for (i = 0; i < w->rooms; i++)
    {
        Room *room = &w->room[i];
        const char *list = (room->level != NULL) ? room->level->objectNameList : NULL;

        for (; (list != NULL) && ((unsigned char)*list != 255); list += 16)
        {
            memcpy(name, list, 16);
            check_object(w, room, name);
        }

        for (k = 0; (room->level != NULL) && (k < room->level->numIntros); k++)
        {
            memcpy(name, room->level->introList[k].name, 16);
            check_object(w, room, name);
        }
    }

    check_object(w, find_room(w, "mrlock6", 7), "morboss");        /* he comes in from mrlock13 */

    for (i = 0; i < prop_count; i++)
    {
        free(props[i].file);
    }
}

/* --- the UniqueIDs --- */

static const PhysObProperties *physical(const Object *object)
{
    const PhysObProperties *p = (const PhysObProperties *)object->data;

    return ((p != NULL) && (p->ID == 0xB00B)) ? p : NULL;
}

/* A save can have a record of the object that changes one with the same ID: it
 * died, or it was somewhere (SAVE_SaveableInstance, InitPhysicalObject). The bytes
 * of a switch go to another physical object only. */
static int changes(const Object *object, const Object *other)
{
    const PhysObProperties *p = physical(object);

    if ((p == NULL) || (object->oflags2 & 0x80000))
    {
        return (object->oflags2 & 0x80000) != 0;
    }

    return (object->oflags2 & 0x40000) && (p->family != 6) && !((p->family == 3) && (((const PhysObInteractProperties *)p)->newType & 0x80)) &&
        (!(p->Type & 0x40) || (physical(other) != NULL));
}

/* No object of a room goes missing in a late save, also not Raziel's start
 * (GAMELOOP_LevelLoadAndInit). The same object can be in two
 * rooms, as one of them took the place of the other. */
static void test_ids(World *w)
{
    char what[80];
    int a, b, i, k;

    for (a = 0; a < w->rooms; a++)
    {
        for (b = 0; (w->room[a].level != NULL) && (b < a); b++)
        {
            const Level *one = w->room[a].level, *two = w->room[b].level;

            for (i = 0; (two != NULL) && (i < one->numIntros * two->numIntros); i++)
            {
                const Intro *x = &one->introList[i / two->numIntros], *y = &two->introList[i % two->numIntros];
                const Object *object[2] = { NULL, NULL };

                if ((x->UniqueID != y->UniqueID) || (x->UniqueID == 0) || ((x->intronum == y->intronum) && (_stricmp(x->name, y->name) == 0)))
                {
                    continue;
                }

                for (k = 0; k < 2; k++)
                {
                    object[k] = (const Object *)find_prop(k ? y->name : x->name)->file;
                }

                if ((object[0] != NULL) && (object[1] != NULL) && (changes(object[0], object[1]) || changes(object[1], object[0])))
                {
                    snprintf(what, sizeof(what), "%s of %s has the UniqueID %d of %s in", x->name, w->room[a].name, (int)x->UniqueID, y->name);
                    fault(what, w->room[b].name);
                }
            }
        }
    }
}

/* --- the emblems of the two added warp gates, through the game's reader (warpgate_hooks.c) --- */

enum { GATES = 16, ADDED = 14, EMBLEMS = 12 };

extern WarpRoom port_warp_rooms[GATES];
void port_warpgate_push_covers(void);

GameTracker gameTrackerX;
Camera theCamera;
ObjectAccess objectAccess[28];

static RECT16 emblem[EMBLEMS];
static int emblems;

void __wrap_lost_levels_folder(char *out, size_t size)
{
    snprintf(out, size, "%s/lost", root);
}

static int retail;                  /* the game without -uncut, for the world map */

int port_has_flag(const char *name)
{
    return !retail && (strcmp(name, "-uncut") == 0);
}

int port_mod_has_file(const char *path)
{
    (void)path;

    return 1;
}

int port_StoreImage(RECT16 *rect, u_long *p)
{
    memset(p, 0, (size_t)rect->w * rect->h * 2);

    return 0;
}

int port_LoadImage(RECT16 *rect, u_long *p)
{
    const unsigned short *word = (const unsigned short *)p;
    int i, blank = 1;

    for (i = 0; i < rect->w * rect->h; i++)
    {
        blank &= (word[i] == word[0]);
    }

    CHECK((emblems < EMBLEMS) && !blank);
    emblem[emblems++] = *rect;

    return 0;
}

static int meets(const RECT16 *r, int x, int y, int w, int h)
{
    return (r->x - 512 < x + w) && (x < r->x - 512 + r->w) && (r->y < y + h) && (y < r->y + r->h);
}

/* a room that is drawn from the block of gate `gate` needs none of the places of
 * another gate's emblem */
static void check_emblem_places(const Room *room, const char *gate)
{
    const Terrain *t = room->level->terrain;
    int i, k, bad = 0;

    for (i = 0; i < t->numFaces; i++)
    {
        const TextureFT3 *texture = texture_of(t, &t->faceList[i]);

        for (k = 0; (texture != NULL) && (k < emblems); k++)
        {
            Picture p = picture_of(texture);
            int x = p.x + (p.u0 >> (2 - p.depth)), w = p.x + (p.u1 >> (2 - p.depth)) - x + 1;

            bad |= (strcmp(room->name, port_warp_rooms[ADDED + k / (EMBLEMS / 2)].name) != 0) &&
                (meets(&emblem[k], x, p.v0, w, p.v1 - p.v0 + 1) || ((p.depth < 2) && meets(&emblem[k], p.clutX, p.clutY, 16 << (4 * p.depth), 1)));
        }
    }

    if (bad)
    {
        scenario = room->name;
        fault("draws from the places of an emblem, beside the gate", gate);
    }
}

static void test_gates(World *w)
{
    char number[20];
    int i, k, n;

    scenario = "the gates";
    strcpy(gameTrackerX.baseAreaName, port_warp_rooms[0].name);

    for (i = ADDED; i < GATES; i++)
    {
        strcpy(StreamTracker.StreamList[i].baseAreaName, port_warp_rooms[i].name);
        StreamTracker.StreamList[i].used = 2;
    }

    port_warpgate_push_covers();

    if (emblems != EMBLEMS)
    {
        snprintf(number, sizeof(number), "%d of %d", emblems, EMBLEMS);
        fault("the places of the emblems:", number);
    }

    for (i = 0; i < GATES; i++)
    {
        const char *name = port_warp_rooms[i].name;
        const Room *room = find_room(w, name, (int)strlen(name));
        StreamUnitPortal *portal;

        CHECK(room->level != NULL);
        check_emblem_places(room, name);
        n = portals(room->level, &portal);

        for (k = 0; k < n; k++)
        {
            const Room *next = next_room(w, room, k);

            if (next != NULL)
            {
                check_emblem_places(next, name);
            }
        }
    }
}

/* --- the world map: its tables against the rooms --- */

static long taken;                  /* the only upgrade that he has */
static char printed[32][40];
static int prints;
static const World *story;         /* its rooms have the events that the map asks for */

void menu_format(menu_t *menu, int center, int xpos, int ypos, int width, int lineskip, int itemskip, int border)
{
    (void)menu, (void)center, (void)xpos, (void)ypos, (void)width, (void)lineskip, (void)itemskip, (void)border;
}

void menu_item(menu_t *menu, int (*fn)(), long parameter, char *format, ...) { (void)menu, (void)fn, (void)parameter, (void)format; }
void FONT_SetColorIndexCol(int color, int r, int g, int b) { (void)color, (void)r, (void)g, (void)b; }
int FONT_GetStringWidth(char *str) { return 8 * (int)strlen(str); }
uintptr_t INSTANCE_Query(Instance *instance, int query) { (void)instance, (void)query; return 0; }
SavedBasic *SAVE_GetSavedEvent(long areaID, long eventNumber) { (void)areaID, (void)eventNumber; return NULL; }
SavedBasic *SAVE_GetSavedNextEvent(long areaID, SavedBasic *curSave) { (void)areaID, (void)curSave; return NULL; }
SavedLevel *SAVE_HasSavedLevel(long areaID) { (void)areaID; return NULL; }
long SAVE_SizeOfFreeSpace(void) { return 0; }
long SAVE_IsUniqueIDDeadDead(long uniqueID) { return uniqueID == taken; }
int rcos(int angle) { (void)angle; return 0; }

void DRAW_FlatQuad(CVECTOR *color, short x0, short y0, short x1, short y1, short x2, short y2, short x3, short y3, PrimPool *primPool, unsigned long **ot)
{
    (void)color, (void)x0, (void)y0, (void)x1, (void)y1, (void)x2, (void)y2, (void)x3, (void)y3, (void)primPool, (void)ot;
}

void menu_print(int xpos, int ypos, char *text, int color)
{
    (void)xpos, (void)ypos, (void)color;
    CHECK(prints < COUNT(printed));
    snprintf(printed[prints++], sizeof(printed[0]), "%s", text);
}

/* 0: no step of the story is done, so the map asks for all of them */
int port_event_variable(long area, int number, int variable)
{
    int i, k;

    for (i = 0; (story != NULL) && (area != 0) && (i < story->rooms); i++)
    {
        const Level *level = story->room[i].level;

        for (k = 0; (level != NULL) && (level->streamUnitID == area) && (k < level->PuzzleInstances->numPuzzles); k++)
        {
            if (level->PuzzleInstances->eventInstances[k]->eventNumber == number)
            {
                CHECK(variable < COUNT(level->PuzzleInstances->eventInstances[k]->eventVariables));
                return 0;
            }
        }
    }

    if ((story != NULL) && (area != 0))
    {
        char step[40];

        snprintf(step, sizeof(step), "unit %ld, event %d", area, number);
        fault("a step of the map's story has no event:", step);
    }

    return 0;
}

/* Each room has a place, but for the ten where the game starts. A glyph is in the place
 * with its name, and each upgrade counts for the place that it is in. */
static void test_map(World *w, int places)
{
    static const struct { const char *pickup; int place; } glyphs[] =
    {
        { "gforce", PLACE_FORCE }, { "gstone", PLACE_STONE }, { "gsound", PLACE_SOUND }, { "gwater", PLACE_WATER },
        { "gfire", PLACE_FIRE }, { "gsnlght", PLACE_SUNLIGHT }, { "ispirit", PLACE_SPIRIT }
    };
    static PrimPool pool;
    static unsigned long *table[2];
    static Instance raziel;
    int seen = 0, none = 0, found = 0, kinds = 0;
    int i, k, n;

    retail = !w->uncut;
    gameTrackerX.playerInstance = &raziel;
    gameTrackerX.primPool = &pool;
    gameTrackerX.drawOT = table;

    for (i = 0; i < w->rooms; i++)
    {
        const Level *level = w->room[i].level;
        int place = (level != NULL) ? port_world_map_place(level->streamUnitID) : -1;

        if (level == NULL)
        {
            continue;
        }

        if (place < 0)
        {
            none++;

            if ((strncmp(w->room[i].name, "under", 5) != 0) && (strncmp(w->room[i].name, "train", 5) != 0))
            {
                fault("has no place on the map:", w->room[i].name);
            }

            continue;
        }

        seen |= 1 << place;

        for (k = 0; k < level->numIntros; k++)
        {
            const Intro *intro = &level->introList[k];

            for (n = 0; n < COUNT(glyphs); n++)
            {
                if (_stricmp(intro->name, glyphs[n].pickup) == 0)
                {
                    kinds |= 1 << n;

                    if (place != glyphs[n].place)
                    {
                        fault("a glyph is in another place of the map:", w->room[i].name);
                    }
                }
            }

            if ((_stricmp(intro->name, "healthu") == 0) || (_stricmp(intro->name, "eaggotu") == 0))
            {
                raziel.currentStreamUnitID = level->streamUnitID;
                taken = intro->UniqueID;
                prints = 0;
                pool.nextPrim = pool.prim;
                pool.lastPrim = &pool.prim[COUNT(pool.prim)];
                port_world_map_page(&gameTrackerX, -1);
                found++;

                /* the last words are "health", "1/2", "energy", "0/1" */
                if (strncmp(printed[prints - ((_stricmp(intro->name, "healthu") == 0) ? 3 : 1)], "1/", 2) != 0)
                {
                    fault("the map does not count the upgrade of", w->room[i].name);
                }
            }
        }
    }

    story = w;
    prints = 0;
    port_world_map_page(&gameTrackerX, -1);
    story = NULL;

    CHECK((none == 10) && (seen == (1 << places) - 1) && (kinds == (retail ? 63 : 127)) && (found >= 20));
    retail = 0;
}

int main(void)
{
    static const char *const folder[DISCS] =
    {
        [PROTO_DISC_FEBRUARY] = "proto/february", [PROTO_DISC_FEBRUARY_16] = "proto/february-16", [PROTO_DISC_APRIL] = "proto/april",
        [PROTO_DISC_MAY] = "proto/may", [DISC] = "disc"
    };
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
    scenario = "retail";
    test_blocks(&worlds[DISC_ONLY]);
    test_map(&worlds[DISC_ONLY], PLACES_OF_RETAIL);
    scenario = "-uncut";
    worlds[UNCUT].uncut = 1;
    test_blocks(&worlds[UNCUT]);
    test_ids(&worlds[UNCUT]);
    test_objects(&worlds[UNCUT]);
    test_gates(&worlds[UNCUT]);
    test_map(&worlds[UNCUT], PLACES);

    for (i = 0; i < 2 * MAX_ROOMS; i++)
    {
        Room *room = &worlds[i / MAX_ROOMS].room[i % MAX_ROOMS];

        free(room->file[0]);
        free(room->file[1]);
        free(room->old);
    }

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
