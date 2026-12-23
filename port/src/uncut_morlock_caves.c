/*
 * -uncut: the two caves beside the snow canyon, as in the February prototype.
 * There mrlock1 has a third doorway, a cave mouth, to mrlock7 and mrlock8. The
 * disc's rooms with these two names are others, behind city20. This file writes
 * into copies of the rooms:
 *
 *  - The three rooms are February's. mrlock1 has the disc's monsters, objects
 *    and birds, and February's long staff. The caves are empty.
 *  - A wall closes city20's opening to the disc's mrlock7.
 *
 * The canyon beyond mrlock1 and the textures that the rooms show of each
 * other are in uncut_smokestack.c, which calls this file.
 */
#include "uncut_routes.h"
#include "uncut_script.h"

#define FIRST_ID        6589    /* UniqueIDs (lost_levels.c, NEW_UNIQUE_ID): 6589 to 6607 */
#define CAVE_IDS        9       /* the disc's objects in each of its two rooms, without Raziel's start */

/* The disc's fire is where February has the cave mouth, so it burns beside it. */
static const Content contents[] =
{
    { "sluagh", 1 }, { "ronin", 1 }, { "ronin", 2 }, { "raven", 1 }, { "portal", 1 },
    { "EAGGOT", 1 }, { "crow", 1 }, { "crow", 2 }, { "boldasd", 1 }, { "boldasd", 2 },
    { "boldasd", 3 }, { "boldasd", 4 }, { "boldasd", 5 }, { "boldasd", 6 }, { "blaze", 1, -19791, -9205 }
};

static const char *const objects[] = { "blaze", "boldasd", "crow", "portal", "raven", "ronin", "sluagh", "lSTAFF" };

static const Contents entrance =
{
    contents, COUNT(contents), objects, COUNT(objects), { -17641, -14831, -3337 }, FIRST_ID, 1
};
static const Contents cave7 = { NULL, 0, NULL, 0, { 0, 0, 0 }, FIRST_ID + 1, CAVE_IDS };
static const Contents cave8 = { NULL, 0, NULL, 0, { 0, 0, 0 }, FIRST_ID + 1 + CAVE_IDS, CAVE_IDS };

enum { LOADED, BIRDS, SNOW, CROW_1, CROW_2, RAVEN, BIRD_PARTS };

/* The script that makes the crows fly and the raven look around */
static int add_birds(Drm *d, Drm *disc)
{
    static const Part part[BIRD_PARTS] =
    {
        { EVENT_ID_SIGNAL, NULL, -4, LOADED }, { EVENT_ID_EVENT, NULL, 4, BIRDS }, { EVENT_ID_EVENT, NULL, 1, SNOW },
        { EVENT_ID_INSTANCE, "crow", 1, CROW_1 }, { EVENT_ID_INSTANCE, "crow", 2, CROW_2 }, { EVENT_ID_INSTANCE, "raven", 1, RAVEN }
    };
    long from = find_event(disc, 4), ev, unit = hash_unit("mrlock1");
    int index[BIRD_PARTS], i, ok;

    if ((from == 0) || (find_event(d, 4) != 0))
    {
        return 0;
    }

    ev = add_event(d, 4);

    for (i = 0; i < BIRD_PARTS; i++)
    {
        long bird = (part[i].name != NULL) ? find_intro(d, part[i].name, part[i].num) : 0;

        index[i] = event_object(d, ev, part[i].type, (part[i].name != NULL) ? 0 : part[i].num, unit, (bird != 0) ? g32(d, bird + 0x14) : 0);
    }

    for (i = 0, ok = 1; ok && (i < disc->body[from + 4]); i++)
    {
        /* an action with no words does nothing */
        ok = (ptr(disc, ptr(disc, from + E_ACTIONS) + i * 4) == 0) || add_disc_scene(d, ev, disc, 4, i, part, COUNT(part), index, NULL, 0);
    }

    return ok;
}

/* city20's opening is the end of a passage, two tiles wide and three high, with
 * an arch at the top. The wall is just behind it and a tile larger on each side. */
static const Wall city_wall = { { 3852, 8949, -1424 }, 4, 5, 0, 0 };
static const short city_like[3] = { 5772, 8959, -144 };

int morlock_caves(Drm *mrlock1, Drm *mrlock7, Drm *mrlock8, Drm *city20, Drm *disc1, Drm *disc7, Drm *disc8)
{
    if (!take_place(mrlock1, disc1, "mrlock1", &entrance, 1, 0) || !take_place(mrlock7, disc7, "mrlock7", &cave7, 0, 0) ||
        !take_place(mrlock8, disc8, "mrlock8", &cave8, 0, 0) || !add_birds(mrlock1, disc1))
    {
        return 0;
    }

    return link_doorway(mrlock1, 1, "hubb3", 2) && link_doorway(mrlock1, 3, "mrlock2", 4) && link_doorway(mrlock1, 10, "mrlock7", 11) &&
        link_doorway(mrlock7, 11, "mrlock1", 10) && link_doorway(mrlock7, 12, "mrlock8", 13) &&
        link_doorway(mrlock8, 13, "mrlock7", 12) &&
        close_doorway(city20, 14) && add_wall(city20, &city_wall, city_like, 7);
}
