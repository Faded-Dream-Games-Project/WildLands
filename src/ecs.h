#ifndef WILDLANDS_ECS_H
#define WILDLANDS_ECS_H

#include <stdbool.h>
#include <stdint.h>

#include "raylib.h"

/*
 * Entity system: a small component store for creatures, dropped items and
 * projectiles. An entity is a slot index with a generation so stale handles
 * are refused after reuse. Shared components (transform, physics body) live
 * here; domain components (critter mind, item stack, arrow payload) live in
 * their own modules in tables indexed by the same slot.
 *
 * Simulation runs on a fixed 20 Hz tick. Every tick first snapshots the
 * transform so rendering can interpolate between the previous and current
 * position with the leftover fraction of the tick.
 */

#define ECS_TICK_HZ 20
#define ECS_TICK_SECONDS (1.0f / ECS_TICK_HZ)
#define ECS_MAX_ENTITIES 256

typedef int Entity;
#define ECS_NONE (-1)

typedef enum Component {
    COMP_TRANSFORM = 1 << 0, /* position and yaw, with previous-tick copies */
    COMP_BODY = 1 << 1,      /* velocity, size and gravity: moved by the physics system */
    COMP_NO_GRAVITY = 1 << 2 /* body flag: unaffected by gravity */
} Component;

typedef enum BodyShape {
    BODY_CREATURE = 0, /* standing box that steps up one block */
    BODY_ITEM,         /* small box that rests on the floor */
    BODY_PROJECTILE    /* point that flies straight and reports its first hit */
} BodyShape;

typedef struct EcsTransform {
    Vector3 pos;      /* feet position in the local frame */
    Vector3 prev;     /* position at the previous tick, for interpolation */
    float yaw;
} EcsTransform;

typedef struct Body {
    Vector3 vel;
    float width, height; /* box size in blocks */
    float gravity;       /* blocks per second squared */
    BodyShape shape;
    bool on_ground;
    bool stuck;          /* projectiles: hit something this tick */
} Body;

/* World queries the physics system needs. Coordinates are local to the
 * world origin, exactly like the entity positions. */
typedef struct EcsWorldOps {
    bool (*solid)(void *ctx, int x, int y, int z);
    int (*top)(void *ctx, int x, int z); /* highest solid y in the column, or INT_MIN */
    bool (*climb)(void *ctx, int x, int y, int z); /* ladder/vine at the cell; NULL = none */
    void *ctx;
} EcsWorldOps;

/* A system runs once per tick after the physics pass. */
typedef void (*EcsSystem)(void *ctx, float dt);

typedef struct Ecs {
    EcsTransform transform[ECS_MAX_ENTITIES];
    Body body[ECS_MAX_ENTITIES];
    uint16_t mask[ECS_MAX_ENTITIES];
    uint16_t generation[ECS_MAX_ENTITIES];
    int free_slots[ECS_MAX_ENTITIES];
    int free_count;
    int alive;
    uint32_t tick;
    float accumulator; /* seconds carried towards the next tick */
} Ecs;

void ecs_init(Ecs *ecs);
/* Returns a new entity with no components, or ECS_NONE when the store is full. */
Entity ecs_create(Ecs *ecs);
void ecs_destroy(Ecs *ecs, Entity e);
bool ecs_alive(const Ecs *ecs, Entity e);
static inline int ecs_slot(Entity e) {
    return e >> 16;
}
static inline bool ecs_has(const Ecs *ecs, Entity e, Component c) {
    return ecs_alive(ecs, e) && (ecs->mask[ecs_slot(e)] & c) != 0;
}
void ecs_add(Ecs *ecs, Entity e, Component c);
void ecs_remove(Ecs *ecs, Entity e, Component c);

/* Moves every entity at once (floating-origin shift). */
void ecs_shift(Ecs *ecs, Vector3 delta);

/* Advances the simulation by dt: runs whole 20 Hz ticks (physics pass, then
 * each system in order) and keeps the remainder for interpolation. Returns
 * the number of ticks run. Systems receive ECS_TICK_SECONDS. */
int ecs_update(Ecs *ecs, const EcsWorldOps *ops, const EcsSystem *systems, void **contexts, int count, float dt);

/* Fraction of the way from the previous tick to the current one. */
float ecs_alpha(const Ecs *ecs);
/* Interpolated feet position for rendering. */
Vector3 ecs_render_pos(const Ecs *ecs, Entity e, Vector3 *out);

/* Physics for one body over one tick. Exposed for tests. */
void ecs_body_step(Ecs *ecs, Entity e, const EcsWorldOps *ops, float dt);

#endif
