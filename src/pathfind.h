#ifndef WILDLANDS_PATHFIND_H
#define WILDLANDS_PATHFIND_H

#include <stdbool.h>

#include "raylib.h"

/*
 * Navigation for creatures: A* over the voxel grid with the movement rules
 * of a walking body (step up one block, drop up to three, never through
 * solid cells, two blocks of head room), a per-call expansion budget and a
 * search radius. Pure logic on top of a "is this cell solid?" callback, so
 * it is tested without a world.
 */

typedef struct AiGrid {
    bool (*solid)(void *ctx, int x, int y, int z);
    bool (*climb)(void *ctx, int x, int y, int z); /* ladder at the cell; NULL = none */
    void *ctx;
} AiGrid;

typedef struct AiPoint {
    int x, y, z;
} AiPoint;

#define AI_PATH_MAX 64     /* waypoints in one path */
#define AI_PATH_NODES 1200 /* nodes A* may expand in one call */
#define AI_PATH_RADIUS 24  /* blocks around the start that are searched */
#define AI_PATH_BUDGET 1000 /* nodes expanded per route */
#define AI_BODY_HEIGHT 2   /* head room a walking creature needs, in blocks */

/* True when a body of `height` blocks fits standing with its feet in (x,y,z). */
bool ai_fits(const AiGrid *g, int x, int y, int z, int height);
/* True when a creature standing in (x,y,z) may move into the horizontally
 * adjacent cell (nx,nz) with its feet at ny: same level, one block up, or a
 * drop of up to three blocks. */
bool ai_step_ok(const AiGrid *g, int x, int y, int z, int nx, int ny, int nz);
/* A* from start to target (feet cells). Searches within `radius` blocks of
 * the start and expands at most `budget` nodes. Returns the number of
 * waypoints written to out (the start is not included; the target is, when
 * reached), or 0 when nothing was found within the budget. */
int ai_find_path(const AiGrid *g, AiPoint start, AiPoint target, int radius, int budget, AiPoint *out, int max_out);
/* The ground cell below a position: the highest solid block + 1 at (x, z)
 * not above y, or the given y when nothing is found. */
AiPoint ai_ground_cell(const AiGrid *g, int x, int y, int z);
/* Whether the straight walk from a to b (feet positions) stays on walkable
 * ground: every cell along the way has ground within a step. */
bool ai_line_walkable(const AiGrid *g, Vector3 a, Vector3 b);
/* Line of sight between two points, blocked by solid cells. */
bool ai_line_of_sight(const AiGrid *g, Vector3 from, Vector3 to);

#endif
