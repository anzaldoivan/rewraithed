/*
 * -uncut: Turel's way to Raziel (port/src/uncut_turel_route.c).
 *
 * The fixture is a small arena. The low floor (0) and the high floor (320)
 * meet in a step at x 1000. Where y is 2000 or more a ramp joins them. From
 * y -2000 down the high floor is a narrow step that no marker sees: a wall is
 * on its other sides. A pillar stands on the low floor. From y 4000 on a bank
 * joins the floors that is too steep to walk. As in the game, a line stops only at a face
 * that it enters from the front.
 */
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "Game/COLLIDE.h"
#include "Game/STREAM.h"

#include "uncut_turel.h"

enum { UNIT = 12, STEP = 320, EDGE = 1000, RAMP = 2000, BANK = 4000, HUB = 1, FOOT, TOP, MARKERS };

static PlanMkr markers[MARKERS] =
{
    /* the shared planner's marker, which is not his */
    {{0, 0, 0}, 1},
    {{500, 2500, 160}, 0x1000 | HUB}, {{-500, 2500, 0}, 0x1000 | HUB}, {{1500, 2500, STEP}, 0x1000 | HUB}
};
static Level level = {.PlanMarkerList = markers, .NumberOfPlanMarkers = MARKERS};
static Instance turel = {.currentStreamUnitID = UNIT}, raziel;
static int hole;

static int in_pillar(int x, int y)
{
    return (abs(x + 2000) < 200) && (abs(y) < 200);
}

static int in_wall(int x, int y)
{
    return (x > EDGE) && (y > -2100) && (y < -2000);
}

static int floor_of(int x, int y)
{
    if (y >= BANK)
    {
        return (x <= 800) ? 0 : (x >= EDGE) ? STEP : ((x - 800) * STEP) / 200;
    }

    if (y >= RAMP)
    {
        return (x <= 0) ? 0 : (x >= EDGE) ? STEP : (x * STEP) / EDGE;
    }

    return (x < EDGE) ? 0 : STEP;
}

Level *STREAM_GetLevelWithID(long id)
{
    assert(id == UNIT);
    return &level;
}

void COLLIDE_PointAndWorld(PCollideInfo *info, Level *in)
{
    SVECTOR *from = info->oldPoint, *to = info->newPoint;

    assert((in == &level) && (info->collideType == 1) && (info->instance == NULL) && (info->inst == NULL));
    info->type = 0;

    if ((from->vx == to->vx) && (from->vy == to->vy))
    {
        int z = floor_of(from->vx, from->vy);

        if ((hole == 0) && (from->vz >= z) && (to->vz <= z))
        {
            info->type = 3;
            to->vz = z;
        }

        return;
    }

    for (int i = 0; i <= 200; i++)
    {
        int x = from->vx + ((to->vx - from->vx) * i) / 200, y = from->vy + ((to->vy - from->vy) * i) / 200;

        if ((in_pillar(x, y) != 0) || (in_wall(x, y) != 0))
        {
            info->type = 3;
            return;
        }
    }
}

/* his next point from one place to Raziel's, and what it is */
static int route(int x, int y, int z, int toX, int toY, int toZ, Position *next)
{
    turel.position = (Position){x, y, z};
    raziel.position = (Position){toX, toY, toZ};
    memset(next, 0x55, sizeof(*next));

    return port_uncut_turel_route(&turel, &raziel, next);
}

static int is(const Position *at, int x, int y, int z)
{
    return (at->x == x) && (at->y == y) && (at->z == z);
}

#define GOES(way, x, y, z, toX, toY, toZ, atX, atY, atZ) \
    assert((route(x, y, z, toX, toY, toZ, &next) == (way)) && is(&next, atX, atY, atZ))

int main(void)
{
    Position next;

    /* one floor, and up the ramp: straight to Raziel */
    GOES(TUREL_WAY, -500, 0, 0, 800, 100, 0, 800, 100, 0);
    GOES(TUREL_WAY, -500, 2600, 0, 1800, 2600, STEP, 1800, 2600, STEP);
    /* Raziel in the air: to the floor under him */
    GOES(TUREL_WAY, -500, 0, 0, 800, 100, 900, 800, 100, 0);

    /* The step is between them. He does not stop at the foot marker when he
     * can walk to the next one. */
    GOES(TUREL_WAY, -500, 0, 0, 1500, 0, STEP, -500, 2500, 0);
    GOES(TUREL_WAY, -500, 1500, 0, 1500, 0, STEP, 500, 2500, 160);
    GOES(TUREL_WAY, 500, 2500, 160, 1500, 0, STEP, 1500, 2500, STEP);
    GOES(TUREL_WAY, 1500, 2500, STEP, 1500, 0, STEP, 1500, 0, STEP);
    /* and down again */
    GOES(TUREL_WAY, 1500, 0, STEP, 300, 0, 0, 1500, 2500, STEP);
    GOES(TUREL_WAY, 1500, 2500, STEP, 300, 0, 0, -500, 2500, 0);
    /* at the edge itself he turns back */
    GOES(TUREL_WAY, 1010, 0, STEP, 900, 0, 0, 1500, 2500, STEP);
    /* the bank is too steep */
    GOES(TUREL_WAY, 0, 4500, 0, 1500, 4500, STEP, 500, 2500, 160);

    /* the pillar is in the way, and the foot marker sees both sides */
    GOES(TUREL_WAY, -3000, 0, 0, -1000, 0, 0, -500, 2500, 0);

    /* On the narrow step no marker is in reach. He goes down to the nearest
     * marker that is a step lower, not to the nearer one on the high floor. */
    GOES(TUREL_WAY_DOWN, 1500, -3000, STEP, 800, -3000, 0, -500, 2500, 0);
    /* Raziel is on it: as near as a marker goes */
    GOES(TUREL_WAY_NEAR, -500, 0, 0, 1500, -3000, STEP, -500, 2500, 0);

    /* no marker of his, or no floor under Raziel: the shared code decides */
    level.NumberOfPlanMarkers = 1;
    GOES(TUREL_NO_WAY, -500, 0, 0, 1500, 0, STEP, 1500, 0, STEP);
    GOES(TUREL_NO_WAY, 1500, -3000, STEP, 800, -3000, 0, 800, -3000, 0);
    GOES(TUREL_WAY, -500, 0, 0, 800, 100, 0, 800, 100, 0);
    level.NumberOfPlanMarkers = MARKERS;
    hole = 1;
    assert(route(-500, 0, 0, 800, 100, 0, &next) == TUREL_NO_WAY);

    return 0;
}
