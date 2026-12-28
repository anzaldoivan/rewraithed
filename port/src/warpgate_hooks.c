/*
 * Warp gates: the gate frame's inner edge no longer cracks while choosing a
 * destination.
 *
 * Between destinations the gate shows its "cloud cover" (the swirl,
 * WARPGATE_UnHideCloudCoverInUnit), faded in and out through its fadeValue.
 * The model renderer fades a model by depth-cueing its colours toward the fog
 * colour (modelFadeValue into the GTE's IR0), so a part-faded swirl is a
 * darker, bluer one, still opaque. The swirl is a few large polygons lying
 * over the frame's inner edge, a bevel of small terrain faces; sorted by depth
 * they come out sometimes in front of the bevel, sometimes behind it, as the
 * camera moves by a hair. At full strength the swirl's edge is as green as the
 * bevel and nothing shows; part-faded, it shows as dark bands and gaps along
 * the frame that come and go.
 *
 * So each frame the swirl is drawn a little further from the camera
 * (WARP_COVER_PUSH, along the line from the camera to it): far enough to sort
 * behind the bevel every time, near enough to stay in front of the view of the
 * destination, which the gate draws 128 units behind its opening
 * (GetFogColor's s_zval). It looks the same, a hair smaller.
 *
 * And near enough to stay inside the gate. under3's gate is a passage with an
 * opening on each side, 56 units apart: pushed further than that (112 at
 * first), the swirl ended up out in the room behind, and as it faded out that
 * room showed through instead of the destination. 64 is the least that still
 * keeps cathy62's bevel whole (48 does not), and under3 shows the
 * destination with it.
 */
#include "common.h"
#include "Game/CAMERA.h"
#include "Game/OBTABLE.h"

#include <math.h>

extern GameTracker gameTrackerX;

#define WARP_COVER_PUSH     64
#define MAX_COVERS          8
#define OBJECT_WARP_FACE    23      /* objectAccess: the warp gates' cloud cover */

static Instance *covers[MAX_COVERS];
static long saved[MAX_COVERS][3];
static int coverCount;

/* before the frame is drawn */
static void cut_gate_emblems(void);

void port_warpgate_push_covers(void)
{
    Object *warpFace = (Object *)objectAccess[OBJECT_WARP_FACE].object;
    Instance *instance;

    coverCount = 0;

    cut_gate_emblems();

    if ((warpFace == NULL) || (gameTrackerX.instanceList == NULL))
    {
        return;
    }

    for (instance = gameTrackerX.instanceList->first; (instance != NULL) && (coverCount < MAX_COVERS);
         instance = instance->next)
    {
        double dx, dy, dz, d;
        int k;

        if ((instance->object != warpFace) || (instance->matrix == NULL) || (instance->flags & 0x800))
        {
            continue;
        }

        dx = (double)(instance->matrix[0].t[0] - theCamera.core.position.x);
        dy = (double)(instance->matrix[0].t[1] - theCamera.core.position.y);
        dz = (double)(instance->matrix[0].t[2] - theCamera.core.position.z);
        d = sqrt((dx * dx) + (dy * dy) + (dz * dz));

        if (d < 1.0)
        {
            continue;
        }

        covers[coverCount] = instance;

        for (k = 0; k < 3; k++)
        {
            saved[coverCount][k] = instance->matrix[0].t[k];
        }

        instance->matrix[0].t[0] += (long)(dx * WARP_COVER_PUSH / d);
        instance->matrix[0].t[1] += (long)(dy * WARP_COVER_PUSH / d);
        instance->matrix[0].t[2] += (long)(dz * WARP_COVER_PUSH / d);
        coverCount++;
    }
}

/* after it: where the game keeps them */
void port_warpgate_restore_covers(void)
{
    int i, k;

    for (i = 0; i < coverCount; i++)
    {
        for (k = 0; k < 3; k++)
        {
            covers[i]->matrix[0].t[k] = saved[i][k];
        }
    }

    coverCount = 0;
}

/* --- -uncut: the warp gates of the Undercity and Kain's Retreat (port/fixups.cmake) ---
 * undrct23 and retreat9, Lost Levels, are the table's last two rooms: with
 * -uncut, and the Lost Levels converted (the launcher's Load Lost Levels),
 * the gates step to them after the Chronoplast's (chrono17). */
int port_has_flag(const char *name);
int port_mod_has_file(const char *game_path);   /* mod_files.c */

#define WARP_ROOMS          14      /* the disc's */

long port_warp_count(void)
{
    return (port_has_flag("-uncut") && port_mod_has_file("\\kain2\\area\\retreat\\bin\\retreat9.drm")) ? (WARP_ROOMS + 2) : WARP_ROOMS;
}

/* The two rooms seen through another gate: the game draws a destination
 * with the textures of the room it is in, and every gate room of the disc
 * has the gate rooms' textures in the same places, but not the two emblems.
 * The launcher's converter put them where no gate room nor a unit next to
 * one has textures, listed in lost\index.txt ("gate_vram x y w h" in the
 * area's block, which starts at x 512, undrct23's first): copied there from
 * the room's .crm while it is loaded (port/shared/lost_levels.c). */
#include "lost_levels.h"

extern WarpRoom port_warp_rooms[16];
extern WarpGateLoadInformation WarpGateLoadInfo;
extern long CurrentWarpNumber;
extern STracker StreamTracker;
long WARPGATE_GetWarpRoomIndex(char *name);
int port_LoadImage(RECT16 *rect, u_long *p);   /* gpu_hooks.c */

#define EMBLEM_RECTS     6      /* a room's */
#define MAX_EMBLEM_RECTS (2 * EMBLEM_RECTS)

static int emblem_read;             /* 1 read, -1 none */
static int emblem_rects[MAX_EMBLEM_RECTS][4];
static uint16_t *emblem_words[MAX_EMBLEM_RECTS];
static int emblem_count;

static void read_emblems(void)
{
    char folder[260];
    char path[300];
    char line[128];
    FILE *f;
    int i;

    emblem_read = -1;
    lost_levels_folder(folder, sizeof(folder));
    snprintf(path, sizeof(path), "%s\\index.txt", folder);
    f = fopen(path, "r");

    while ((f != NULL) && (fgets(line, sizeof(line), f) != NULL) && (emblem_count < MAX_EMBLEM_RECTS))
    {
        int *r = emblem_rects[emblem_count];

        /* some files of this version have the room's name before the place */
        if (((sscanf(line, "gate_vram %d %d %d %d", &r[0], &r[1], &r[2], &r[3]) == 4) ||
            (sscanf(line, "gate_vram %*s %d %d %d %d", &r[0], &r[1], &r[2], &r[3]) == 4)) && (r[0] >= 0) && (r[1] >= 0) &&
            (r[2] > 0) && (r[3] > 0) && (r[0] + r[2] <= 512) && (r[1] + r[3] <= 256))
        {
            emblem_count++;
        }
    }

    if (f != NULL)
    {
        fclose(f);
    }

    for (i = 0; i < emblem_count; i++)
    {
        const char *room = port_warp_rooms[WARP_ROOMS + i / EMBLEM_RECTS].name;
        int *r = emblem_rects[i];
        int y;

        snprintf(path, sizeof(path), "%s\\kain2\\area\\%.*s\\bin\\%s.crm", folder, (int)strcspn(room, "0123456789"), room, room);
        f = fopen(path, "rb");

        if (f == NULL)
        {
            return;
        }

        emblem_words[i] = (uint16_t *)malloc((size_t)r[2] * r[3] * 2);

        for (y = 0; (emblem_words[i] != NULL) && (y < r[3]); y++)
        {
            fseek(f, 36 + ((long)(r[1] + y) * 512 + r[0]) * 2, SEEK_SET);

            if (fread(emblem_words[i] + y * r[2], 2, (size_t)r[2], f) != (size_t)r[2])
            {
                fclose(f);
                return;
            }
        }

        fclose(f);
    }

    emblem_read = 1;
}

/* With -uncut the two rooms are destinations. The log tells a fault at the
 * start, not first at a gate. */
static void load_emblems(void)
{
    if ((emblem_read != 0) || (port_warp_count() <= WARP_ROOMS))
    {
        return;
    }

    read_emblems();

    if (emblem_count != MAX_EMBLEM_RECTS)
    {
        printf("[rewraithed] -uncut: no complete emblems for the two added warp gates: lost\\index.txt has %d of %d places\n",
               emblem_count, MAX_EMBLEM_RECTS);
    }
    else if (emblem_read != 1)
    {
        printf("[rewraithed] -uncut: no emblems for the two added warp gates: undrct23.crm or retreat9.crm is missing\n");
    }
}

/* For the world map: one of the pictures of the two rooms' emblems. undrct23's are first, and
 * each has its 16 colours after it. NULL when it is missing or has another size. */
const uint16_t *port_warpgate_emblem(int which, int width, int height)
{
    load_emblems();

    return ((emblem_read == 1) && (which < emblem_count) && (emblem_rects[which][2] == width) &&
            (emblem_rects[which][3] == height)) ? emblem_words[which] : NULL;
}

static void cut_gate_emblems(void)
{
    /* The two rooms shown from another gate room: through the gate (the
     * destination chosen, or the room just left, still loaded), drawn with
     * that room's textures, which have all but their emblems */
    static uint16_t there[64 * 256];
    int loaded[2] = { 0, 0 };
    int i;

    load_emblems();

    if (WARPGATE_GetWarpRoomIndex(gameTrackerX.baseAreaName) < 0)
    {
        return;
    }

    for (i = 0; i < 16; i++)
    {
        long room = WARPGATE_GetWarpRoomIndex(StreamTracker.StreamList[i].baseAreaName) - WARP_ROOMS;

        if ((StreamTracker.StreamList[i].used == 2) && (room >= 0))
        {
            loaded[room] = 1;
        }
    }

    if ((loaded[0] == 0) && (loaded[1] == 0))
    {
        return;
    }

    /* again whenever it isn't there: the room's own .crm, loaded after the
     * warp, writes over it */
    for (i = 0; (emblem_read == 1) && (i < emblem_count); i++)
    {
        RECT16 r;

        r.x = (short)(512 + emblem_rects[i][0]);
        r.y = (short)emblem_rects[i][1];
        r.w = (short)emblem_rects[i][2];
        r.h = (short)emblem_rects[i][3];

        if ((loaded[i / EMBLEM_RECTS] == 0) || ((size_t)r.w * r.h > sizeof(there) / 2))
        {
            continue;
        }

        StoreImage(&r, (u_long *)there);

        if (memcmp(there, emblem_words[i], (size_t)r.w * r.h * 2) != 0)
        {
            port_LoadImage(&r, (u_long *)emblem_words[i]);
        }
    }
}
