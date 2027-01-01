#ifndef WILDLANDS_ENTITY_H
#define WILDLANDS_ENTITY_H

#include <stdbool.h>
#include <stdint.h>

#include "raylib.h"
#include "assets.h"
#include "ecs.h"
#include "rig.h"
#include "world.h"

/* Animation states of a creature rig (see CRITTER_STATES in entity.c). */
typedef enum CritterRigState {
    CRIG_IDLE = 0,
    CRIG_WALK,
    CRIG_RUN,
    CRIG_ATTACK, /* one shot, back to idle */
    CRIG_HIT,    /* one shot, back to idle */
    CRIG_DIE     /* one shot, holds the last frame */
} CritterRigState;

#define MAX_CRITTERS 48
#define TARGET_CRITTERS 14

/* Effects a weapon can leave on a creature (see combat.h). */
typedef enum CritterAilment { AIL_NONE = 0, AIL_FIRE, AIL_FROST, AIL_VENOM, AIL_VOLT, AIL_COUNT } CritterAilment;

typedef struct Critter {
    Entity entity;        /* entity store slot holding the transform and body */
    Vector3 pos;          /* feet position, copied from the entity transform every tick */
    Vector3 knock;        /* knockback velocity, decays with friction */
    float yaw;
    float target_yaw;
    float timer;
    float speed;
    float phase;
    bool barding;
    float health;         /* hit points, 20 for wildlife, 30 for Hollow stalkers */
    float hurt;           /* seconds of red flash left */
    float stun;           /* seconds before the creature acts again */
    float burn;           /* seconds of burning (damage over time) */
    float poison;         /* seconds of venom (damage over time) */
    float chill;          /* seconds of slowed movement */
    int kind;             /* 0 = white, 1 = pink, 2 = Aether moth, 3 = Hollow stalker */
    bool active;
    RigPlayer player;     /* rig animation (kinds 0 and 1) */
    int next_state;       /* CritterRigState requested by an event, or -1 */
    float dying;          /* seconds of the death animation left; 0 while alive */
} Critter;

typedef struct Critters {
    Critter items[MAX_CRITTERS]; /* minds and health, one per entity slot */
    Ecs *ecs;
    Mesh body_mesh;
    Mesh head_mesh;
    Material mat_white;
    Material mat_pink;
    Rig rigs[2];          /* skinned models for kinds 0 and 1, with distance cards */
    bool rigged;          /* rigs loaded; otherwise the box meshes are drawn */
    float spawn_timer;
    uint32_t rng;
} Critters;

/* Applies a hit to a creature: armour unless critical, knockback away from
 * `from`, stun and an ailment. Returns true when the creature dies. */
bool critter_hurt(Critter *c, float damage, bool critical, float knockback, float stun, int ailment,
                  Vector3 from);
/* Creature hit points by kind. */
float critter_max_health(int kind);
/* World queries for the entity physics, in the world's local frame. */
EcsWorldOps critters_world_ops(const World *w);
void critters_init(Critters *cs, const Assets *assets, Ecs *ecs);
void critters_shutdown(Critters *cs);
/* Destroys every creature and clears the table (world travel, respawn). */
void critters_clear(Critters *cs);
void critters_spawn_initial(Critters *cs, const World *w, Vector3 center);
/* Places a creature of a kind at an exact position (spawners, tests).
 * Returns the creature, or NULL when the table or the store is full. */
Critter *critters_place(Critters *cs, int kind, Vector3 pos);
/* Moves a creature at once (riding, leading, teleports). */
void critter_move(Critters *cs, Critter *c, Vector3 pos);
int critters_count(const Critters *cs);
/* Mind system: runs inside the entity tick. Context is a CritterContext. */
typedef struct CritterContext {
    Critters *cs;
    const World *w;
    Vector3 player;
} CritterContext;
void critters_tick(void *ctx, float dt);
/* Advances the animations by dt and draws every creature at its interpolated
 * position: rigged kinds near the camera, distance cards far away, box
 * placeholders for the others. */
void critters_render(Critters *cs, Camera3D camera, float dt);

#endif
