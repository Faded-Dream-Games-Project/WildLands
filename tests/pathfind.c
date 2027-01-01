#include "pathfind.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

/* Test world: ground at y = 0 (cells below are solid), a wall along x = 5
 * with a gap at z = 7, a one-block step for x >= 10, a low tunnel at
 * x = 3, z in [12, 14] and a cliff: the ground drops to y = -3 for z >= 20. */
static bool solid(void *ctx, int x, int y, int z) {
    (void)ctx;
    int ground = z >= 20 ? -2 : 0; /* feet cell height */
    if (y < ground) return true;
    if (x == 5 && z != 7 && y >= 0 && y < 4) return true;             /* wall with a gap */
    if (x >= 10 && z < 20 && y == 0) return true;                     /* step up */
    if (x == 3 && z >= 12 && z <= 14 && y == 1) return true;          /* tunnel ceiling: one block of room */
    if (x == 4 && y == 0 && y < 1) return false;
    return false;
}

static const AiGrid GRID = { solid, NULL };

static bool on_path(const AiPoint *p, int n, int x, int y, int z) {
    for (int i = 0; i < n; i++)
        if (p[i].x == x && p[i].y == y && p[i].z == z) return true;
    return false;
}

static void test_rules(void) {
    assert(ai_fits(&GRID, 0, 0, 0, 2) && !ai_fits(&GRID, 5, 0, 0, 2) && !ai_fits(&GRID, 0, -1, 0, 2));
    assert(!ai_fits(&GRID, 3, 0, 13, 2)); /* the tunnel ceiling leaves one block of room */
    assert(ai_step_ok(&GRID, 0, 0, 0, 1, 0, 0));
    assert(!ai_step_ok(&GRID, 4, 0, 0, 5, 0, 0)); /* into the wall */
    assert(ai_step_ok(&GRID, 4, 0, 7, 5, 0, 7));  /* through the gap */
    assert(ai_step_ok(&GRID, 9, 0, 0, 10, 1, 0)); /* up the step */
    assert(!ai_step_ok(&GRID, 9, 0, 0, 10, 0, 0)); /* inside the step block */
    assert(!ai_step_ok(&GRID, 3, 0, 11, 3, 0, 12)); /* no head room in the tunnel */
    assert(ai_step_ok(&GRID, 0, 0, 19, 0, -2, 20)); /* down the cliff */
    assert(!ai_step_ok(&GRID, 0, -2, 20, 0, 0, 19)); /* a two-block climb is too high */
    assert(ai_ground_cell(&GRID, 0, 2, 0).y == 0 && ai_ground_cell(&GRID, 0, 0, 25).y == -2);
}

static void test_paths(void) {
    AiPoint path[AI_PATH_MAX];
    /* Flat ground: the shortest path, one waypoint per cell. */
    int n = ai_find_path(&GRID, (AiPoint){ 0, 0, 0 }, (AiPoint){ 4, 0, 0 }, 24, 1200, path, AI_PATH_MAX);
    assert(n == 4 && path[0].x == 1 && path[3].x == 4 && path[3].z == 0);
    /* Behind the wall: the path must pass through the gap at z = 7. */
    n = ai_find_path(&GRID, (AiPoint){ 3, 0, 3 }, (AiPoint){ 8, 0, 3 }, 24, 1200, path, AI_PATH_MAX);
    assert(n > 10 && path[n - 1].x == 8 && path[n - 1].z == 3);
    assert(on_path(path, n, 5, 0, 7));
    for (int i = 0; i < n; i++) assert(!solid(NULL, path[i].x, path[i].y, path[i].z) && solid(NULL, path[i].x, path[i].y - 1, path[i].z));
    /* The low tunnel is avoided: the route around it is longer than through it. */
    n = ai_find_path(&GRID, (AiPoint){ 3, 0, 10 }, (AiPoint){ 3, 0, 16 }, 24, 1200, path, AI_PATH_MAX);
    assert(n > 6 && !on_path(path, n, 3, 0, 13) && path[n - 1].z == 16);
    /* Over the step: the path climbs to y = 1. */
    n = ai_find_path(&GRID, (AiPoint){ 8, 0, 2 }, (AiPoint){ 12, 1, 2 }, 24, 1200, path, AI_PATH_MAX);
    assert(n == 4 && path[1].y == 1 && path[3].x == 12 && path[3].y == 1);
    /* Down the cliff. */
    n = ai_find_path(&GRID, (AiPoint){ 0, 0, 18 }, (AiPoint){ 0, -2, 22 }, 24, 1200, path, AI_PATH_MAX);
    assert(n == 4 && path[n - 1].y == -2);
    /* Limits: too far, too little budget, or an unreachable target. */
    assert(ai_find_path(&GRID, (AiPoint){ 0, 0, 0 }, (AiPoint){ 30, 0, 0 }, 24, 1200, path, AI_PATH_MAX) == 0);
    assert(ai_find_path(&GRID, (AiPoint){ 3, 0, 3 }, (AiPoint){ 8, 0, 3 }, 24, 3, path, AI_PATH_MAX) == 0);
    assert(ai_find_path(&GRID, (AiPoint){ 0, 0, 0 }, (AiPoint){ 5, 0, 0 }, 24, 1200, path, AI_PATH_MAX) == 0); /* inside the wall */
    assert(ai_find_path(&GRID, (AiPoint){ 0, 0, 0 }, (AiPoint){ 0, 0, 0 }, 24, 1200, path, AI_PATH_MAX) == 0); /* already there */
    AiPoint few[2];
    assert(ai_find_path(&GRID, (AiPoint){ 0, 0, 0 }, (AiPoint){ 4, 0, 0 }, 24, 1200, few, 2) == 0); /* does not fit */
    assert(ai_find_path(NULL, (AiPoint){ 0, 0, 0 }, (AiPoint){ 1, 0, 0 }, 24, 1200, path, AI_PATH_MAX) == 0);
}

static void test_lines(void) {
    assert(ai_line_walkable(&GRID, (Vector3){ .5f, 0, .5f }, (Vector3){ 4.5f, 0, .5f }));
    assert(!ai_line_walkable(&GRID, (Vector3){ 4.5f, 0, 3.5f }, (Vector3){ 6.5f, 0, 3.5f })); /* the wall */
    assert(ai_line_walkable(&GRID, (Vector3){ 9.5f, 0, 2.5f }, (Vector3){ 11.5f, 1, 2.5f }));  /* the step */
    assert(ai_line_of_sight(&GRID, (Vector3){ .5f, 1.5f, .5f }, (Vector3){ 4.5f, 1.5f, .5f }));
    assert(!ai_line_of_sight(&GRID, (Vector3){ 4.5f, 1.5f, 3.5f }, (Vector3){ 6.5f, 1.5f, 3.5f }));
    assert(ai_line_of_sight(&GRID, (Vector3){ 4.5f, 1.5f, 7.5f }, (Vector3){ 6.5f, 1.5f, 7.5f })); /* through the gap */
    assert(ai_line_of_sight(&GRID, (Vector3){ 4.5f, 5.5f, 3.5f }, (Vector3){ 6.5f, 5.5f, 3.5f })); /* over the wall */
}

int main(void) {
    test_rules();
    test_paths();
    test_lines();
    puts("Pathfinding tests passed");
    return 0;
}
