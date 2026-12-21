#ifndef WILDLANDS_PLAYER_H
#define WILDLANDS_PLAYER_H

#include <stdbool.h>

#include "raylib.h"
#include "world.h"

typedef struct Player {
    Vector3 pos;          /* feet position */
    Vector3 vel;
    float yaw, pitch;     /* radians */
    bool on_ground;
    bool flying;
    bool in_water;
    int hotbar_index;
    float break_cd;
    float place_cd;
    BlockRayHit target;
} Player;

void player_init(Player *p, float x, float y, float z);
void player_update(Player *p, World *w, float dt, bool input_active);
Camera3D player_camera(const Player *p);
void player_render_target(const Player *p);

#endif
