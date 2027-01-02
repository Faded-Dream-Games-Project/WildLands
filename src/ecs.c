#include "ecs.h"

#include <limits.h>
#include <math.h>
#include <string.h>

#include "raymath.h"

void ecs_init(Ecs *ecs) {
    memset(ecs, 0, sizeof *ecs);
    for (int i = 0; i < ECS_MAX_ENTITIES; i++) ecs->free_slots[i] = ECS_MAX_ENTITIES - 1 - i;
    ecs->free_count = ECS_MAX_ENTITIES;
    /* Generations start at 1 so a zeroed handle is never valid. */
    for (int i = 0; i < ECS_MAX_ENTITIES; i++) ecs->generation[i] = 1;
}

static bool valid(const Ecs *ecs, Entity e) {
    int slot = ecs_slot(e);
    return e != ECS_NONE && slot >= 0 && slot < ECS_MAX_ENTITIES && (ecs->mask[slot] & COMP_TRANSFORM) != 0 &&
           (uint16_t)e == ecs->generation[slot];
}

Entity ecs_create(Ecs *ecs) {
    if (ecs->free_count == 0) return ECS_NONE;
    int slot = ecs->free_slots[--ecs->free_count];
    /* Entities start with a transform; other components are optional. */
    ecs->mask[slot] = COMP_TRANSFORM;
    ecs->transform[slot] = (EcsTransform){ 0 };
    ecs->body[slot] = (Body){ 0 };
    ecs->alive++;
    return (Entity)((slot << 16) | ecs->generation[slot]);
}

void ecs_destroy(Ecs *ecs, Entity e) {
    if (!valid(ecs, e)) return;
    int slot = ecs_slot(e);
    ecs->mask[slot] = 0;
    ecs->generation[slot] = (ecs->generation[slot] + 1) & 0xffffu;
    ecs->free_slots[ecs->free_count++] = slot;
    ecs->alive--;
}

bool ecs_alive(const Ecs *ecs, Entity e) {
    return valid(ecs, e);
}

void ecs_add(Ecs *ecs, Entity e, Component c) {
    if (!valid(ecs, e)) return;
    ecs->mask[ecs_slot(e)] |= (uint16_t)c;
}

void ecs_remove(Ecs *ecs, Entity e, Component c) {
    if (!valid(ecs, e) || c == COMP_TRANSFORM) return;
    ecs->mask[ecs_slot(e)] &= (uint16_t)~c;
}

void ecs_shift(Ecs *ecs, Vector3 delta) {
    for (int i = 0; i < ECS_MAX_ENTITIES; i++) {
        if (!ecs->mask[i]) continue;
        ecs->transform[i].pos = Vector3Add(ecs->transform[i].pos, delta);
        ecs->transform[i].prev = Vector3Add(ecs->transform[i].prev, delta);
    }
}

static bool box_solid(const EcsWorldOps *ops, float x, float y, float z, float half, float height) {
    if (!ops || !ops->solid) return false;
    int x0 = (int)floorf(x - half), x1 = (int)floorf(x + half);
    int z0 = (int)floorf(z - half), z1 = (int)floorf(z + half);
    for (int cy = (int)floorf(y); cy <= (int)floorf(y + height - .001f); cy++)
        for (int cz = z0; cz <= z1; cz++)
            for (int cx = x0; cx <= x1; cx++)
                if (ops->solid(ops->ctx, cx, cy, cz)) return true;
    return false;
}

/* Creatures keep their feet on the highest solid block of their column, step
 * up single blocks, are stopped by anything higher and fall when the ground
 * drops away (a column without a floor is a chasm: they fall into it). */
/* Height of the floor under a column, or far below the world when the
 * column has no solid block at all. */
static float ground_at(const EcsWorldOps *ops, float x, float z) {
    int top = ops && ops->top ? ops->top(ops->ctx, (int)floorf(x), (int)floorf(z)) : INT_MIN;
    return top == INT_MIN ? -1e9f : (float)(top + 1);
}

/* Highest floor under the footprint of a body, so a step that the box is
 * about to touch counts as a step rather than as a wall. */
static float ground_under(const EcsWorldOps *ops, float x, float z, float half) {
    float ground = -1e9f;
    for (int cx = (int)floorf(x - half); cx <= (int)floorf(x + half); cx++)
        for (int cz = (int)floorf(z - half); cz <= (int)floorf(z + half); cz++) {
            float g = ground_at(ops, (float)cx + .5f, (float)cz + .5f);
            if (g > ground) ground = g;
        }
    return ground;
}

/* Whether a creature with its feet at y would overlap something solid at
 * (x,z), or the floor there is more than a step above its feet. */
static bool creature_blocked(const EcsWorldOps *ops, float x, float z, float y, const Body *b) {
    float ground = ground_under(ops, x, z, b->width * .5f);
    return box_solid(ops, x, fmaxf(y, ground) + .01f, z, b->width * .5f, b->height) || ground - y > 1.05f;
}

static void step_creature(Ecs *ecs, Entity e, const EcsWorldOps *ops, float dt) {
    EcsTransform *t = ecs->transform + ecs_slot(e);
    Body *b = ecs->body + ecs_slot(e);
    Vector3 next = Vector3Add(t->pos, Vector3Scale(b->vel, dt));
    b->on_ground = false;
    /* A blocked move slides along the obstacle when one axis is free (so
     * bodies brush past wall corners); fully stuck bodies stop and let the
     * mind pick a new heading. */
    if (!creature_blocked(ops, next.x, next.z, t->pos.y, b)) {
        t->pos.x = next.x;
        t->pos.z = next.z;
    } else if (!creature_blocked(ops, next.x, t->pos.z, t->pos.y, b)) {
        t->pos.x = next.x;
        b->vel.z = 0;
    } else if (!creature_blocked(ops, t->pos.x, next.z, t->pos.y, b)) {
        t->pos.z = next.z;
        b->vel.x = 0;
    } else {
        b->vel.x = b->vel.z = 0;
    }
    float ground = ground_under(ops, t->pos.x, t->pos.z, b->width * .5f);
    if (ground > t->pos.y && ground - t->pos.y <= 1.05f) t->pos.y = ground; /* stepped up */
    /* A ladder or vine at the feet or chest holds the body: the vertical
     * velocity climbs or slides the shaft directly, gravity stays off while
     * it clings and the shaft floor still catches a descent. */
    if (ops && ops->climb &&
        (ops->climb(ops->ctx, (int)floorf(t->pos.x), (int)floorf(t->pos.y + .2f), (int)floorf(t->pos.z)) ||
         ops->climb(ops->ctx, (int)floorf(t->pos.x), (int)floorf(t->pos.y + 1.1f), (int)floorf(t->pos.z)))) {
        if (b->vel.y > 3.0f) b->vel.y = 3.0f;
        if (b->vel.y < -2.5f) b->vel.y = -2.5f;
        float ny = t->pos.y + b->vel.y * dt;
        if (b->vel.y > 0 && box_solid(ops, t->pos.x, ny + .01f, t->pos.z, b->width * .5f, b->height)) {
            b->vel.y = 0; /* a ceiling above the shaft */
        } else {
            t->pos.y = ny;
        }
        ground = ground_at(ops, t->pos.x, t->pos.z);
        if (t->pos.y <= ground) {
            t->pos.y = ground;
            if (b->vel.y < 0) b->vel.y = 0;
        }
        b->on_ground = true;
        return;
    }
    ground = ground_at(ops, t->pos.x, t->pos.z);
    if (t->pos.y > ground + .001f) {
        b->vel.y -= b->gravity * dt;
        t->pos.y += b->vel.y * dt;
        if (t->pos.y <= ground) {
            t->pos.y = ground;
            b->vel.y = 0;
            b->on_ground = true;
        }
    } else {
        b->on_ground = true;
    }
}

/* Items are small boxes: per-axis collision, resting on floors with a
 * short slide and a top falling speed. */
static void step_item(Ecs *ecs, Entity e, const EcsWorldOps *ops, float dt) {
    EcsTransform *t = ecs->transform + ecs_slot(e);
    Body *b = ecs->body + ecs_slot(e);
    Vector3 np = t->pos;
    b->on_ground = false;
    b->vel.y = fmaxf(b->vel.y - b->gravity * dt, -18);
    if (ops && ops->solid) {
        np.x += b->vel.x * dt;
        if (ops->solid(ops->ctx, (int)floorf(np.x), (int)floorf(t->pos.y), (int)floorf(t->pos.z))) {
            np.x = t->pos.x;
            b->vel.x = 0;
        }
        np.z += b->vel.z * dt;
        if (ops->solid(ops->ctx, (int)floorf(np.x), (int)floorf(t->pos.y), (int)floorf(np.z))) {
            np.z = t->pos.z;
            b->vel.z = 0;
        }
        np.y += b->vel.y * dt;
        if (b->vel.y <= 0 && ops->solid(ops->ctx, (int)floorf(np.x), (int)floorf(np.y - .15f), (int)floorf(np.z))) {
            np.y = floorf(np.y - .15f) + 1.15f;
            b->vel.y = 0;
            b->vel.x *= .6f;
            b->vel.z *= .6f;
            b->on_ground = true;
        }
    } else {
        np = Vector3Add(np, Vector3Scale(b->vel, dt));
    }
    t->pos = np;
}

/* Projectiles fly straight (with gravity when given) and stop in the first
 * solid cell they enter; the projectile system reads the flight segment. */
static void step_projectile(Ecs *ecs, Entity e, const EcsWorldOps *ops, float dt) {
    EcsTransform *t = ecs->transform + ecs_slot(e);
    Body *b = ecs->body + ecs_slot(e);
    b->stuck = false;
    /* Gravity acts over the step, so the arrow moves with its average speed. */
    float vy = b->vel.y - b->gravity * dt;
    Vector3 average = { b->vel.x, (b->vel.y + vy) * .5f, b->vel.z };
    b->vel.y = vy;
    Vector3 next = Vector3Add(t->pos, Vector3Scale(average, dt));
    Vector3 delta = Vector3Subtract(next, t->pos);
    float length = Vector3Length(delta);
    int steps = (int)ceilf(length / .25f);
    for (int s = 1; s <= steps; s++) {
        Vector3 at = Vector3Add(t->pos, Vector3Scale(delta, (float)s / steps));
        if (ops && ops->solid && ops->solid(ops->ctx, (int)floorf(at.x), (int)floorf(at.y), (int)floorf(at.z))) {
            t->pos = at;
            b->stuck = true;
            return;
        }
    }
    t->pos = next;
}

void ecs_body_step(Ecs *ecs, Entity e, const EcsWorldOps *ops, float dt) {
    if (!ecs_has(ecs, e, COMP_BODY)) return;
    switch (ecs->body[ecs_slot(e)].shape) {
    case BODY_ITEM: step_item(ecs, e, ops, dt); break;
    case BODY_PROJECTILE: step_projectile(ecs, e, ops, dt); break;
    default: step_creature(ecs, e, ops, dt); break;
    }
}

int ecs_update(Ecs *ecs, const EcsWorldOps *ops, const EcsSystem *systems, void **contexts, int count, float dt) {
    if (!(dt > 0)) return 0;
    ecs->accumulator += fminf(dt, .25f);
    /* Whole ticks only; the remainder is the interpolation fraction. Dividing
     * first keeps a frame of exactly five ticks from losing one to rounding. */
    int ticks = (int)(ecs->accumulator / ECS_TICK_SECONDS + 1e-4f);
    ecs->accumulator = fmaxf(0, ecs->accumulator - ticks * ECS_TICK_SECONDS);
    for (int n = 0; n < ticks; n++) {
        ecs->tick++;
        for (int i = 0; i < ECS_MAX_ENTITIES; i++) {
            if (!ecs->mask[i]) continue;
            ecs->transform[i].prev = ecs->transform[i].pos;
            if (ecs->mask[i] & COMP_BODY) {
                if (ecs->mask[i] & COMP_NO_GRAVITY) {
                    float gravity = ecs->body[i].gravity;
                    ecs->body[i].gravity = 0;
                    ecs_body_step(ecs, (Entity)((i << 16) | ecs->generation[i]), ops, ECS_TICK_SECONDS);
                    ecs->body[i].gravity = gravity;
                } else
                    ecs_body_step(ecs, (Entity)((i << 16) | ecs->generation[i]), ops, ECS_TICK_SECONDS);
            }
        }
        for (int s = 0; s < count; s++)
            if (systems[s]) systems[s](contexts ? contexts[s] : NULL, ECS_TICK_SECONDS);
    }
    return ticks;
}

float ecs_alpha(const Ecs *ecs) {
    return fminf(1, ecs->accumulator / ECS_TICK_SECONDS);
}

Vector3 ecs_render_pos(const Ecs *ecs, Entity e, Vector3 *out) {
    if (!valid(ecs, e)) return *out;
    const EcsTransform *t = ecs->transform + ecs_slot(e);
    return *out = Vector3Lerp(t->prev, t->pos, ecs_alpha(ecs));
}
