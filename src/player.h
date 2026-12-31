#ifndef WILDLANDS_PLAYER_H
#define WILDLANDS_PLAYER_H

#include <stdbool.h>

#include "inventory.h"
#include "raylib.h"
#include "settings.h"
#include "world.h"

typedef struct Player {
    Vector3 pos;          /* feet position */
    Vector3 vel;
    float yaw, pitch;     /* radians */
    Vector2 pending_look;
    bool on_ground;
    bool flying;
    bool in_water;
    float health, hurt, exposure;
    int hotbar_index;
    float break_cd;
    float place_cd;
    float bob_phase;      /* view bobbing animation phase */
    BlockRayHit target;
} Player;

void player_init(Player *p, float x, float y, float z);
void player_update(Player *p, World *w, float dt, bool input_active);

/* Settings-aware update: mouse sensitivity, invert Y, custom key binds,
 * view bobbing, FOV (used for the camera and raycasts). When inv is non-NULL,
 * breaking blocks writes their drop to broken_drop and placing blocks consumes
 * the selected hotbar stack. */
void player_update_settings(Player *p, World *w, float dt, bool input_active,
                            const Settings *s, const Keybinds *kb,
                            Inventory *inv, ItemDrop *broken_drop);
Camera3D player_camera(const Player *p);
Camera3D player_camera_settings(const Player *p, const Settings *s);
void player_render_target(const Player *p);

#endif
