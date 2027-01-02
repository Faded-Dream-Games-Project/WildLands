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
    float speed_bonus, jump_bonus;
    bool can_sprint;      /* stamina and hunger allow sprinting (set by the survival rules) */
    bool sprinting;       /* sprint key held while moving */
    bool sprint_latched;  /* tap-to-sprint mode: on until the next tap */
    bool jumped;          /* a jump started this frame */
    bool blocking;        /* shield raised in the off hand (slows movement) */
    float dodge_time;     /* seconds of dodge immunity left */
    bool zoom, swim;
    int hotbar_index;
    float break_cd;
    float place_cd;
    float bob_phase;      /* view bobbing animation phase */
    BlockRayHit target;
} Player;

void player_init(Player *p, float x, float y, float z);
/* Dodges along the current movement (or facing when still): returns the impulse applied. */
float player_dodge(Player *p, float impulse);
void player_update(Player *p, World *w, float dt, bool input_active);

void player_update_settings(Player *p, World *w, float dt, bool input_active, const Settings *s,
                            const Keybinds *kb);
Camera3D player_camera(const Player *p);
Camera3D player_camera_settings(const Player *p, const Settings *s);
void player_render_target(const Player *p, const World *w);

#endif
