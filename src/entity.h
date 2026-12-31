#ifndef WILDLANDS_ENTITY_H
#define WILDLANDS_ENTITY_H

#include <stdbool.h>
#include <stdint.h>

#include "raylib.h"
#include "assets.h"
#include "world.h"

#define MAX_CRITTERS 48
#define TARGET_CRITTERS 14

typedef struct Critter {
    Vector3 pos;          /* feet position */
    float yaw;
    float target_yaw;
    float timer;
    float speed;
    float phase;
    bool barding;
    float injuries;
    int kind;             /* 0 = white, 1 = pink */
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

void critters_init(Critters *cs, const Assets *assets);
void critters_shutdown(Critters *cs);
void critters_spawn_initial(Critters *cs, const World *w, Vector3 center);
void critters_update(Critters *cs, const World *w, Vector3 player_pos, float dt);
void critters_render(const Critters *cs);

#endif
