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

/* A grid with a ladder column above a shaft: ground at y = 40 (cells below
 * are solid), the shaft (10, *, 10) is open and ladders fill it from 40
 * to 45, so climbing needs neither floors nor the solid-ground rule. */
static bool ladder_solid(void *ctx, int x, int y, int z) {
    (void)ctx;
    return y < 40 && !(x == 10 && z == 10);
}
static bool ladder_climb(void *ctx, int x, int y, int z) {
    (void)ctx;
    return x == 10 && z == 10 && y >= 40 && y < 46;
}
/* The same world with a block lodged inside the shaft at y = 42. */
static bool blocked_solid(void *ctx, int x, int y, int z) {
    (void)ctx;
    if (x == 10 && z == 10 && y == 42) return true;
    return ladder_solid(ctx, x, y, z);
}
static void test_ladders(void) {
    AiGrid g = { ladder_solid, ladder_climb, NULL };
    /* Straight up and down the shaft: no solid ground anywhere in it. */
    assert(ai_step_ok(&g, 10, 40, 10, 10, 41, 10));
    assert(ai_step_ok(&g, 10, 44, 10, 10, 45, 10));
    assert(ai_step_ok(&g, 10, 45, 10, 10, 44, 10));
    assert(ai_step_ok(&g, 10, 42, 10, 10, 42, 10)); /* holding level */
    /* Into the shaft from the ground beside it, and off it again. */
    assert(ai_step_ok(&g, 11, 40, 10, 10, 40, 10));
    assert(ai_step_ok(&g, 10, 42, 10, 11, 42, 10));
    /* Drops deeper than three blocks stay refused, ladder or not. */
    assert(!ai_step_ok(&g, 10, 45, 10, 10, 41, 10));
    /* Without the climb callback the same moves need ground and fail. */
    AiGrid plain = { ladder_solid, NULL, NULL };
    assert(!ai_step_ok(&plain, 10, 40, 10, 10, 41, 10));
    assert(!ai_step_ok(&plain, 11, 40, 10, 10, 40, 10));
    /* A block inside the shaft blocks the climb and the descent past it. */
    AiGrid blocked = { blocked_solid, ladder_climb, NULL };
    assert(!ai_step_ok(&blocked, 10, 41, 10, 10, 42, 10)); /* the blocked cell */
    assert(!ai_step_ok(&blocked, 10, 43, 10, 10, 40, 10)); /* the drop would pass through it */
    /* Whole routes: up the shaft from the ground and back down to it. */
    AiPoint path[AI_PATH_MAX];
    int n = ai_find_path(&g, (AiPoint){ 11, 40, 10 }, (AiPoint){ 10, 45, 10 }, 24, 1200, path, AI_PATH_MAX);
    assert(n == 5 && path[0].y == 41 && path[n - 1].y == 45);
    for (int i = 0; i < n; i++) assert(path[i].x == 10 && path[i].z == 10 && path[i].y == 41 + i);
    n = ai_find_path(&g, (AiPoint){ 10, 45, 10 }, (AiPoint){ 11, 40, 10 }, 24, 1200, path, AI_PATH_MAX);
    assert(n >= 3 && path[0].y == 44 && path[n - 1].x == 11 && path[n - 1].y == 40 && path[n - 1].z == 10);
    for (int i = 0; i < n; i++) assert(path[i].y <= 45 && path[i].y >= 40); /* no wandering */
    /* Without ladders (or with a blocked shaft) the top is unreachable. */
    assert(ai_find_path(&plain, (AiPoint){ 11, 40, 10 }, (AiPoint){ 10, 45, 10 }, 24, 1200, path, AI_PATH_MAX) == 0);
    assert(ai_find_path(&blocked, (AiPoint){ 11, 40, 10 }, (AiPoint){ 10, 45, 10 }, 24, 1200, path, AI_PATH_MAX) == 0);
}

int main(void) {
    test_rules();
    test_paths();
    test_lines();
    test_ladders();
    puts("Pathfinding tests passed");
    return 0;
}
