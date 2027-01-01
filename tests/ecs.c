#include "ecs.h"

#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* Flat ground: everything below y = 0 is solid. */
static bool flat(void *ctx, int x, int y, int z) {
    (void)ctx;
    (void)x;
    (void)z;
    return y < 0;
}
static int flat_top(void *ctx, int x, int z) {
    (void)ctx;
    (void)x;
    (void)z;
    return -1;
}
/* Flat ground with a wall at x >= 5, three blocks high. */
static bool walled(void *ctx, int x, int y, int z) {
    (void)ctx;
    (void)z;
    return y < 0 || (x >= 5 && y >= 0 && y < 3);
}
/* Flat ground with a one-block step for x >= 2. */
static bool stepped(void *ctx, int x, int y, int z) {
    (void)ctx;
    (void)z;
    return y < 0 || (x >= 2 && y == 0);
}
static int stepped_top(void *ctx, int x, int z) {
    (void)ctx;
    (void)z;
    return x >= 2 ? 0 : -1;
}
static bool nothing(void *ctx, int x, int y, int z) {
    (void)ctx;
    (void)x;
    (void)y;
    (void)z;
    return false;
}
static int no_top(void *ctx, int x, int z) {
    (void)ctx;
    (void)x;
    (void)z;
    return INT_MIN;
}

static Entity spawn(Ecs *ecs, BodyShape shape, Vector3 pos, Vector3 vel, float gravity) {
    Entity e = ecs_create(ecs);
    assert(e != ECS_NONE);
    ecs_add(ecs, e, COMP_BODY);
    int slot = ecs_slot(e);
    ecs->transform[slot].pos = pos;
    ecs->transform[slot].prev = pos;
    ecs->body[slot] = (Body){ .vel = vel, .width = .6f, .height = .9f, .gravity = gravity, .shape = shape };
    return e;
}

static void test_handles(void) {
    Ecs ecs;
    ecs_init(&ecs);
    assert(ecs.alive == 0 && ecs.free_count == ECS_MAX_ENTITIES && ecs.tick == 0);
    Entity zero = 0;
    assert(!ecs_alive(&ecs, zero) && !ecs_alive(&ecs, ECS_NONE));
    Entity a = ecs_create(&ecs);
    assert(a == (0 << 16 | 1) && ecs_alive(&ecs, a) && ecs.alive == 1);
    assert(ecs_has(&ecs, a, COMP_TRANSFORM) && !ecs_has(&ecs, a, COMP_BODY));
    ecs_destroy(&ecs, a);
    assert(!ecs_alive(&ecs, a) && ecs.alive == 0);
    /* The slot is reused with a new generation, so the old handle stays dead. */
    Entity b = ecs_create(&ecs);
    assert(ecs_slot(b) == ecs_slot(a) && b != a && ecs_alive(&ecs, b) && !ecs_alive(&ecs, a));
    ecs_destroy(&ecs, a); /* stale handle: ignored */
    assert(ecs_alive(&ecs, b) && ecs.alive == 1);
    ecs_destroy(&ecs, b);
    /* The store holds ECS_MAX_ENTITIES entities and refuses one more. */
    for (int i = 0; i < ECS_MAX_ENTITIES; i++) assert(ecs_create(&ecs) != ECS_NONE);
    assert(ecs_create(&ecs) == ECS_NONE && ecs.alive == ECS_MAX_ENTITIES);
    for (int i = 0; i < ECS_MAX_ENTITIES; i++) ecs_destroy(&ecs, (Entity)((i << 16) | ecs.generation[i]));
    assert(ecs.alive == 0 && ecs.free_count == ECS_MAX_ENTITIES);
    /* A bad index is refused too. */
    assert(!ecs_alive(&ecs, (Entity)((ECS_MAX_ENTITIES << 16) | 1)) && !ecs_alive(&ecs, (Entity)-5));
}

static void test_components(void) {
    Ecs ecs;
    ecs_init(&ecs);
    Entity e = ecs_create(&ecs);
    ecs_add(&ecs, e, COMP_BODY);
    ecs_add(&ecs, e, COMP_NO_GRAVITY);
    assert(ecs_has(&ecs, e, COMP_BODY) && ecs_has(&ecs, e, COMP_NO_GRAVITY) && ecs_has(&ecs, e, COMP_TRANSFORM));
    ecs_remove(&ecs, e, COMP_NO_GRAVITY);
    assert(!ecs_has(&ecs, e, COMP_NO_GRAVITY) && ecs_has(&ecs, e, COMP_BODY));
    /* The transform is what makes an entity; it cannot be removed. */
    ecs_remove(&ecs, e, COMP_TRANSFORM);
    assert(ecs_has(&ecs, e, COMP_TRANSFORM) && ecs_alive(&ecs, e));
    ecs_destroy(&ecs, e);
    ecs_add(&ecs, e, COMP_BODY);
    ecs_remove(&ecs, e, COMP_BODY);
    assert(!ecs_has(&ecs, e, COMP_BODY));
}

static float system_dt;
static void counter(void *ctx, float dt) {
    (*(int *)ctx)++;
    system_dt = dt;
}

static void test_tick(void) {
    Ecs ecs;
    ecs_init(&ecs);
    int calls = 0;
    EcsSystem systems[] = { counter, counter };
    void *contexts[] = { &calls, &calls };
    assert(ecs_update(&ecs, NULL, systems, contexts, 2, 0) == 0 && calls == 0);
    /* Ten frames of a sixtieth of a second make three whole ticks and keep
     * a third of a tick towards the next one. */
    for (int i = 0; i < 10; i++) ecs_update(&ecs, NULL, systems, contexts, 2, 1 / 60.f);
    assert(ecs.tick == 3 && calls == 6 && fabsf(system_dt - ECS_TICK_SECONDS) < 1e-6f);
    assert(fabsf(ecs_alpha(&ecs) - 1.f / 3) < 1e-4f);
    calls = 0;
    assert(ecs_update(&ecs, NULL, systems, contexts, 2, .1f) == 2 && calls == 4 && ecs.tick == 5);
    calls = 0;
    assert(ecs_update(&ecs, NULL, systems, contexts, 2, .01f) == 0 && calls == 0);
    assert(ecs_update(&ecs, NULL, systems, contexts, 2, .04f) == 1 && calls == 2 && ecs.tick == 6);
    assert(fabsf(ecs.accumulator - 1.f / 60) < 1e-5f);
    /* A stalled frame catches up by at most a quarter of a second. */
    assert(ecs_update(&ecs, NULL, systems, contexts, 1, 5) == 5 && ecs.tick == 11);
}

static void test_interpolation(void) {
    Ecs ecs;
    ecs_init(&ecs);
    EcsWorldOps ops = { nothing, no_top, NULL };
    EcsSystem systems[] = { NULL };
    Entity e = spawn(&ecs, BODY_PROJECTILE, (Vector3){ 0, 0, 0 }, (Vector3){ 2, 0, 0 }, 0);
    Vector3 p = { -1, -1, -1 };
    ecs_update(&ecs, &ops, systems, NULL, 1, .05f);
    assert(ecs.tick == 1 && fabsf(ecs.transform[0].pos.x - .1f) < 1e-6f && ecs.transform[0].prev.x == 0);
    assert(ecs_alpha(&ecs) == 0);
    ecs_render_pos(&ecs, e, &p);
    assert(p.x == 0 && p.y == 0 && p.z == 0);
    /* Half way to the next tick the arrow is drawn half way along. */
    ecs_update(&ecs, &ops, systems, NULL, 1, .025f);
    assert(ecs.tick == 1 && fabsf(ecs_alpha(&ecs) - .5f) < 1e-5f);
    ecs_render_pos(&ecs, e, &p);
    assert(fabsf(p.x - .05f) < 1e-5f);
    ecs_update(&ecs, &ops, systems, NULL, 1, .025f);
    assert(ecs.tick == 2 && fabsf(ecs.transform[0].pos.x - .2f) < 1e-5f);
    ecs_render_pos(&ecs, e, &p);
    assert(fabsf(p.x - .1f) < 1e-5f);
    /* A dead entity leaves the caller's position alone. */
    ecs_destroy(&ecs, e);
    p = (Vector3){ 7, 7, 7 };
    ecs_render_pos(&ecs, e, &p);
    assert(p.x == 7 && p.y == 7 && p.z == 7);
}

static void test_creature_physics(void) {
    Ecs ecs;
    ecs_init(&ecs);
    EcsSystem systems[] = { NULL };
    EcsWorldOps flat_ops = { flat, flat_top, NULL };
    EcsWorldOps wall_ops = { walled, flat_top, NULL };
    spawn(&ecs, BODY_CREATURE, (Vector3){ .5f, 0, .5f }, (Vector3){ 2, 0, 0 }, 24);
    for (int i = 0; i < 10; i++) ecs_update(&ecs, &flat_ops, systems, NULL, 1, .05f);
    assert(fabsf(ecs.transform[0].pos.x - 1.5f) < 1e-5f && ecs.transform[0].pos.y == 0 && ecs.body[0].on_ground);
    /* A wall stops the walker without lifting it. */
    Entity blocked = spawn(&ecs, BODY_CREATURE, (Vector3){ 3.5f, 0, .5f }, (Vector3){ 4, 0, 0 }, 24);
    int slot = ecs_slot(blocked);
    for (int i = 0; i < 10; i++) ecs_update(&ecs, &wall_ops, systems, NULL, 1, .05f);
    assert(ecs.transform[slot].pos.x > 4.4f && ecs.transform[slot].pos.x <= 4.7f + 1e-5f && ecs.body[slot].vel.x == 0);
    /* Falling: the body lands on the floor and reports ground contact. */
    Entity faller = spawn(&ecs, BODY_CREATURE, (Vector3){ 20.5f, 5, .5f }, (Vector3){ 0 }, 24);
    slot = ecs_slot(faller);
    ecs_update(&ecs, &flat_ops, systems, NULL, 1, .05f);
    assert(ecs.transform[slot].pos.y < 5 && ecs.transform[slot].pos.y > 4.9f && !ecs.body[slot].on_ground);
    for (int i = 0; i < 19; i++) ecs_update(&ecs, &flat_ops, systems, NULL, 1, .05f);
    assert(ecs.transform[slot].pos.y == 0 && ecs.body[slot].vel.y == 0 && ecs.body[slot].on_ground);
    /* A single block is stepped up, not blocked. */
    EcsWorldOps step_ops = { stepped, stepped_top, NULL };
    Entity climber = spawn(&ecs, BODY_CREATURE, (Vector3){ .5f, 0, 20.5f }, (Vector3){ 2, 0, 0 }, 24);
    slot = ecs_slot(climber);
    for (int i = 0; i < 10; i++) ecs_update(&ecs, &step_ops, systems, NULL, 1, .05f);
    assert(fabsf(ecs.transform[slot].pos.x - 1.5f) < 1e-5f && ecs.transform[slot].pos.y == 0);
    /* The box reaches the step at x = 1.7 and climbs it without stopping. */
    for (int i = 0; i < 5; i++) ecs_update(&ecs, &step_ops, systems, NULL, 1, .05f);
    assert(fabsf(ecs.transform[slot].pos.x - 2.f) < 1e-5f && ecs.transform[slot].pos.y == 1 && ecs.body[slot].vel.x == 2);
    /* Walking off the far side (x < 2 is lower again) is a short fall. */
    ecs.body[slot].vel.x = -2;
    for (int i = 0; i < 12; i++) ecs_update(&ecs, &step_ops, systems, NULL, 1, .05f);
    assert(ecs.transform[slot].pos.x < 1.5f && ecs.transform[slot].pos.y == 0 && ecs.body[slot].on_ground);
    /* No gravity when the flag is set: the body keeps its height. */
    Entity floater = spawn(&ecs, BODY_CREATURE, (Vector3){ 40.5f, 5, .5f }, (Vector3){ 0 }, 24);
    ecs_add(&ecs, floater, COMP_NO_GRAVITY);
    slot = ecs_slot(floater);
    for (int i = 0; i < 10; i++) ecs_update(&ecs, &flat_ops, systems, NULL, 1, .05f);
    assert(ecs.transform[slot].pos.y == 5);
    /* Without a world query nothing blocks the body; it still falls. */
    EcsWorldOps empty = { NULL, NULL, NULL };
    Entity drifter = spawn(&ecs, BODY_CREATURE, (Vector3){ 60.5f, 5, .5f }, (Vector3){ 1, 0, 0 }, 24);
    slot = ecs_slot(drifter);
    for (int i = 0; i < 10; i++) ecs_update(&ecs, &empty, systems, NULL, 1, .05f);
    assert(fabsf(ecs.transform[slot].pos.x - 61.f) < 1e-5f && ecs.transform[slot].pos.y < 5 && ecs.transform[slot].pos.y > 1);
}

static void test_item_and_projectile_physics(void) {
    Ecs ecs;
    ecs_init(&ecs);
    EcsSystem systems[] = { NULL };
    EcsWorldOps flat_ops = { flat, flat_top, NULL };
    EcsWorldOps wall_ops = { walled, flat_top, NULL };
    EcsWorldOps empty = { NULL, NULL, NULL };
    /* Items fall, rest just above the floor and slide to a stop. */
    Entity item = spawn(&ecs, BODY_ITEM, (Vector3){ .5f, 3, .5f }, (Vector3){ 2, 0, 0 }, 18);
    int slot = ecs_slot(item);
    for (int i = 0; i < 60; i++) ecs_update(&ecs, &flat_ops, systems, NULL, 1, .05f);
    assert(fabsf(ecs.transform[slot].pos.y - .15f) < 1e-5f && ecs.body[slot].vel.y == 0 && ecs.body[slot].on_ground);
    assert(ecs.transform[slot].pos.x > 1 && ecs.transform[slot].pos.x < 2 && fabsf(ecs.body[slot].vel.x) < .01f);
    /* A wall stops an item thrown at it (thrown through the air, since items
     * on the floor lose speed quickly). */
    Entity thrown = spawn(&ecs, BODY_ITEM, (Vector3){ 4.5f, 2.15f, .5f }, (Vector3){ 6, 0, 0 }, 18);
    slot = ecs_slot(thrown);
    for (int i = 0; i < 10; i++) ecs_update(&ecs, &wall_ops, systems, NULL, 1, .05f);
    assert(ecs.transform[slot].pos.x < 5 && ecs.body[slot].vel.x == 0);
    /* Items fall no faster than 18 blocks per second. */
    Entity dropped = spawn(&ecs, BODY_ITEM, (Vector3){ 30.5f, 100, .5f }, (Vector3){ 0 }, 18);
    slot = ecs_slot(dropped);
    for (int i = 0; i < 60; i++) ecs_update(&ecs, &empty, systems, NULL, 1, .05f);
    assert(ecs.body[slot].vel.y == -18);
    /* An arrow stops inside the first solid cell it enters. */
    Entity arrow = spawn(&ecs, BODY_PROJECTILE, (Vector3){ .5f, .5f, .5f }, (Vector3){ 10, 0, 0 }, 0);
    slot = ecs_slot(arrow);
    ecs.body[slot].stuck = false;
    for (int i = 0; i < 10 && !ecs.body[slot].stuck; i++) ecs_update(&ecs, &wall_ops, systems, NULL, 1, .05f);
    assert(ecs.body[slot].stuck && fabsf(ecs.transform[slot].pos.x - 5.f) < 1e-5f && ecs.transform[slot].pos.y == .5f);
    /* A fast arrow cannot skip the wall: half-block steps are sampled. */
    Entity fast = spawn(&ecs, BODY_PROJECTILE, (Vector3){ .5f, 1.5f, 20.5f }, (Vector3){ 100, 0, 0 }, 0);
    slot = ecs_slot(fast);
    ecs_update(&ecs, &wall_ops, systems, NULL, 1, .05f);
    assert(ecs.body[slot].stuck && fabsf(ecs.transform[slot].pos.x - 5.f) < .26f);
    /* Gravity bends a shot upwards into a fall. */
    Entity lob = spawn(&ecs, BODY_PROJECTILE, (Vector3){ 50.5f, 10, .5f }, (Vector3){ 0, 10, 0 }, 20);
    slot = ecs_slot(lob);
    for (int i = 0; i < 10; i++) ecs_update(&ecs, &empty, systems, NULL, 1, .05f);
    assert(fabsf(ecs.body[slot].vel.y) < 1e-4f && fabsf(ecs.transform[slot].pos.y - 12.5f) < 1e-4f);
    /* Bodies without the body component never move. */
    Entity ghost = ecs_create(&ecs);
    slot = ecs_slot(ghost);
    ecs.transform[slot].pos = (Vector3){ 1, 1, 1 };
    ecs_body_step(&ecs, ghost, &flat_ops, .05f);
    assert(ecs.transform[slot].pos.x == 1 && ecs.transform[slot].pos.y == 1);
}

static void test_shift(void) {
    Ecs ecs;
    ecs_init(&ecs);
    EcsWorldOps empty = { NULL, NULL, NULL };
    EcsSystem systems[] = { NULL };
    Entity a = spawn(&ecs, BODY_ITEM, (Vector3){ 100, 2, -50 }, (Vector3){ 0, -1, 0 }, 18);
    ecs_update(&ecs, &empty, systems, NULL, 1, .05f);
    ecs_shift(&ecs, (Vector3){ -100, 0, 50 });
    int slot = ecs_slot(a);
    assert(ecs.transform[slot].pos.x == 0 && ecs.transform[slot].pos.y < 2 && ecs.transform[slot].pos.z == 0);
    assert(ecs.transform[slot].prev.x == 0 && ecs.transform[slot].prev.z == 0);
    ecs_update(&ecs, &empty, systems, NULL, 1, .05f);
    assert(ecs.transform[slot].pos.x == 0 && ecs.transform[slot].pos.z == 0 && ecs.transform[slot].pos.y < 2);
}

int main(void) {
    test_handles();
    test_components();
    test_tick();
    test_interpolation();
    test_creature_physics();
    test_item_and_projectile_physics();
    test_shift();
    puts("Entity system tests passed");
    return 0;
}
