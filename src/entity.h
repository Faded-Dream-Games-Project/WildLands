#ifndef WILDLANDS_ENTITY_H
#define WILDLANDS_ENTITY_H

#include <stdbool.h>
#include <stdint.h>

#include "raylib.h"
#include "assets.h"
#include "world.h"

#define MAX_CRITTERS 48
#define TARGET_CRITTERS 14

/* Effects a weapon can leave on a creature (see combat.h). */
typedef enum CritterAilment { AIL_NONE = 0, AIL_FIRE, AIL_FROST, AIL_VENOM, AIL_VOLT, AIL_COUNT } CritterAilment;

typedef struct Critter {
    Vector3 pos;          /* feet position */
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
} Critter;

typedef struct Critters {
    Critter items[MAX_CRITTERS];
    Mesh body_mesh;
    Mesh head_mesh;
    Material mat_white;
    Material mat_pink;
    float spawn_timer;
    uint32_t rng;
} Critters;

/* Applies a hit to a creature: armour unless critical, knockback away from
 * `from`, stun and an ailment. Returns true when the creature dies. */
bool critter_hurt(Critter *c, float damage, bool critical, float knockback, float stun, int ailment,
                  Vector3 from);
/* Creature hit points by kind. */
float critter_max_health(int kind);
void critters_init(Critters *cs, const Assets *assets);
void critters_shutdown(Critters *cs);
void critters_spawn_initial(Critters *cs, const World *w, Vector3 center);
void critters_update(Critters *cs, const World *w, Vector3 player_pos, float dt);
void critters_render(const Critters *cs);

#endif
