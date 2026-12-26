#include "player.h"

#include <math.h>
#include <string.h>

#include "blocks.h"
#include "settings.h"

#define PLAYER_RADIUS 0.3f
#define PLAYER_HEIGHT 1.8f
#define EYE_HEIGHT 1.62f
#define WALK_SPEED 4.6f
#define SPRINT_SPEED 6.9f
#define FLY_SPEED 11.0f
#define FLY_SPRINT_SPEED 18.0f
#define JUMP_SPEED 8.4f
#define GRAVITY 26.0f
#define MOUSE_SENS 0.0022f

static bool player_collides(const World *w, Vector3 feet) {
    const float e = 0.0005f;
    int min_x = (int)floorf(feet.x - PLAYER_RADIUS + e);
    int max_x = (int)floorf(feet.x + PLAYER_RADIUS - e);
    int min_y = (int)floorf(feet.y + e);
    int max_y = (int)floorf(feet.y + PLAYER_HEIGHT - e);
    int min_z = (int)floorf(feet.z - PLAYER_RADIUS + e);
    int max_z = (int)floorf(feet.z + PLAYER_RADIUS - e);

    for (int y = min_y; y <= max_y; y++) {
        for (int z = min_z; z <= max_z; z++) {
            for (int x = min_x; x <= max_x; x++) {
                if (block_is_solid(world_block(w, x, y, z))) return true;
            }
        }
    }
    return false;
}

static bool block_hits_player(const Player *p, int bx, int by, int bz) {
    float min_x = (float)bx, max_x = (float)(bx + 1);
    float min_y = (float)by, max_y = (float)(by + 1);
    float min_z = (float)bz, max_z = (float)(bz + 1);
    return (p->pos.x + PLAYER_RADIUS > min_x && p->pos.x - PLAYER_RADIUS < max_x &&
            p->pos.y + PLAYER_HEIGHT > min_y && p->pos.y < max_y &&
            p->pos.z + PLAYER_RADIUS > min_z && p->pos.z - PLAYER_RADIUS < max_z);
}

static void move_with_collision(Player *p, const World *w, Vector3 delta, bool *landed) {
    if (delta.x != 0.0f) {
        float old = p->pos.x;
        p->pos.x += delta.x;
        if (player_collides(w, p->pos)) p->pos.x = old;
    }
    if (delta.z != 0.0f) {
        float old = p->pos.z;
        p->pos.z += delta.z;
        if (player_collides(w, p->pos)) p->pos.z = old;
    }
    if (delta.y != 0.0f) {
        float old = p->pos.y;
        p->pos.y += delta.y;
        if (player_collides(w, p->pos)) {
            if (delta.y < 0.0f) {
                p->pos.y = floorf(p->pos.y) + 1.0f;
                if (player_collides(w, p->pos)) p->pos.y = old;
                else *landed = true;
            } else {
                p->pos.y = old;
            }
            p->vel.y = 0.0f;
        }
    }
}

void player_init(Player *p, float x, float y, float z) {
    memset(p, 0, sizeof(*p));
    p->pos.x = x;
    p->pos.y = y;
    p->pos.z = z;
    p->yaw = 0.65f;
    p->pitch = -0.12f;
    p->hotbar_index = 0;
}

Camera3D player_camera(const Player *p) {
    return player_camera_settings(p, NULL);
}

Camera3D player_camera_settings(const Player *p, const Settings *s) {
    Camera3D cam;
    memset(&cam, 0, sizeof(cam));
    float bob = 0.0f;
    if (s && s->view_bobbing && p->bob_phase > 0.0f) {
        bob = sinf(p->bob_phase) * 0.05f;
    }
    cam.position.x = p->pos.x;
    cam.position.y = p->pos.y + EYE_HEIGHT + bob;
    cam.position.z = p->pos.z;
    float cp = cosf(p->pitch);
    Vector3 dir = { sinf(p->yaw) * cp, sinf(p->pitch), -cosf(p->yaw) * cp };
    cam.target.x = cam.position.x + dir.x;
    cam.target.y = cam.position.y + dir.y;
    cam.target.z = cam.position.z + dir.z;
    cam.up.x = 0.0f;
    cam.up.y = 1.0f;
    cam.up.z = 0.0f;
    cam.fovy = s ? s->fov : 75.0f;
    cam.projection = CAMERA_PERSPECTIVE;
    return cam;
}

void player_update(Player *p, World *w, float dt, bool input_active) {
    player_update_settings(p, w, dt, input_active, NULL, NULL);
}

/* Applies a gamepad analog dead-zone: returns 0 within the zone, rescaled after. */
static float dz(float v, float deadzone) {
    if (fabsf(v) < deadzone) return 0.0f;
    float sign = v > 0.0f ? 1.0f : -1.0f;
    float mag = (fabsf(v) - deadzone) / (1.0f - deadzone);
    return sign * mag;
}

void player_update_settings(Player *p, World *w, float dt, bool input_active,
                            const Settings *s, const Keybinds *kb) {
    bool pad = s && s->gamepad_enabled && IsGamepadAvailable(0);
    if (input_active) {
        Vector2 md = GetMouseDelta();
        float sens = MOUSE_SENS * (s ? s->mouse_sensitivity : 1.0f);
        p->yaw += md.x * sens;
        if (s && s->invert_y) p->pitch += md.y * sens;
        else p->pitch -= md.y * sens;

        /* Gamepad look: right stick. */
        if (pad) {
            float rx = dz(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_X), s->gamepad_deadzone);
            float ry = dz(GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_Y), s->gamepad_deadzone);
            p->yaw += rx * 2.6f * dt;
            if (s->invert_y) p->pitch += ry * 1.9f * dt;
            else p->pitch -= ry * 1.9f * dt;
        }

        const float lim = 1.5533f;
        if (p->pitch > lim) p->pitch = lim;
        if (p->pitch < -lim) p->pitch = -lim;

        int k_fly = kb ? kb->keys[BIND_TOGGLE_FLY] : KEY_F;
        int k_next = kb ? kb->keys[BIND_SLOT_NEXT] : KEY_E;

        bool pad_fly = pad && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT);
        bool pad_next = pad && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_UP);

        if (IsKeyPressed(k_fly) || pad_fly) p->flying = !p->flying;
        if (IsKeyPressed(k_next) || pad_next) {
            p->hotbar_index = (p->hotbar_index + 1) % HOTBAR_SLOTS;
        }

        for (int i = 0; i < HOTBAR_SLOTS; i++) {
            if (IsKeyPressed(KEY_ONE + i)) p->hotbar_index = i;
        }
        float wheel = GetMouseWheelMove();
        if (wheel > 0.0f) p->hotbar_index = (p->hotbar_index + HOTBAR_SLOTS - 1) % HOTBAR_SLOTS;
        else if (wheel < 0.0f) p->hotbar_index = (p->hotbar_index + 1) % HOTBAR_SLOTS;
    }

    float cp = cosf(p->pitch);
    Vector3 look = { sinf(p->yaw) * cp, sinf(p->pitch), -cosf(p->yaw) * cp };
    Vector3 fwd = { sinf(p->yaw), 0.0f, -cosf(p->yaw) };
    Vector3 right = { cosf(p->yaw), 0.0f, sinf(p->yaw) };

    int k_fwd = kb ? kb->keys[BIND_MOVE_FORWARD] : KEY_W;
    int k_back = kb ? kb->keys[BIND_MOVE_BACK] : KEY_S;
    int k_left = kb ? kb->keys[BIND_MOVE_LEFT] : KEY_A;
    int k_right = kb ? kb->keys[BIND_MOVE_RIGHT] : KEY_D;
    int k_jump = kb ? kb->keys[BIND_JUMP] : KEY_SPACE;
    int k_sprint = kb ? kb->keys[BIND_SPRINT] : KEY_LEFT_SHIFT;
    int k_down = kb ? kb->keys[BIND_CROUCH_FLY_DOWN] : KEY_LEFT_CONTROL;

    float mf = 0.0f, ms = 0.0f;
    bool sprint = false;
    bool pad_jump = false, pad_down = false;
    if (input_active) {
        if (IsKeyDown(k_fwd)) mf += 1.0f;
        if (IsKeyDown(k_back)) mf -= 1.0f;
        if (IsKeyDown(k_right)) ms += 1.0f;
        if (IsKeyDown(k_left)) ms -= 1.0f;
        sprint = IsKeyDown(k_sprint);
        if (pad) {
            /* Analog move: left stick adds scaled direction. */
            float gx = dz(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X), s->gamepad_deadzone);
            float gy = dz(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y), s->gamepad_deadzone);
            /* Stick up (-Y) means forward. */
            mf += -gy;
            ms += gx;
            pad_jump = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
            pad_down = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_TRIGGER_2);
            if (IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1)) sprint = true;
        }
    }
    if (mf > 1.0f) mf = 1.0f;
    if (mf < -1.0f) mf = -1.0f;
    if (ms > 1.0f) ms = 1.0f;
    if (ms < -1.0f) ms = -1.0f;
    Vector3 wish = { fwd.x * mf + right.x * ms, 0.0f, fwd.z * mf + right.z * ms };
    float wl = sqrtf(wish.x * wish.x + wish.z * wish.z);
    if (wl > 1e-4f) {
        wish.x /= wl;
        wish.z /= wl;
    }

    int fx = (int)floorf(p->pos.x);
    int fz = (int)floorf(p->pos.z);
    bool feet_water = world_block(w, fx, (int)floorf(p->pos.y + 0.4f), fz) == BLOCK_WATER;
    bool chest_water = world_block(w, fx, (int)floorf(p->pos.y + 1.0f), fz) == BLOCK_WATER;
    p->in_water = feet_water || chest_water;

    if (p->flying) {
        float speed = sprint ? FLY_SPRINT_SPEED : FLY_SPEED;
        p->vel.x = wish.x * speed;
        p->vel.z = wish.z * speed;
        float up = 0.0f;
        if (input_active) {
            if (IsKeyDown(k_jump) || pad_jump) up += 1.0f;
            if (IsKeyDown(k_down) || pad_down) up -= 1.0f;
        }
        p->vel.y = up * speed;
    } else {
        float speed = sprint ? SPRINT_SPEED : WALK_SPEED;
        if (p->in_water) speed *= 0.65f;
        p->vel.x = wish.x * speed;
        p->vel.z = wish.z * speed;
        if (p->in_water) {
            p->vel.y -= 7.0f * dt;
            if (p->vel.y < -3.2f) p->vel.y = -3.2f;
            if (input_active && (IsKeyDown(k_jump) || pad_jump)) p->vel.y = 3.4f;
        } else {
            p->vel.y -= GRAVITY * dt;
            if (p->vel.y < -55.0f) p->vel.y = -55.0f;
            if (input_active && (IsKeyDown(k_jump) || pad_jump) && p->on_ground) p->vel.y = JUMP_SPEED;
        }
    }

    bool landed = false;
    Vector3 delta = { p->vel.x * dt, p->vel.y * dt, p->vel.z * dt };
    float maxd = fmaxf(fabsf(delta.x), fmaxf(fabsf(delta.y), fabsf(delta.z)));
    int steps = (int)ceilf(maxd / 0.3f);
    if (steps < 1) steps = 1;
    if (steps > 16) steps = 16;
    for (int s = 0; s < steps; s++) {
        Vector3 dd = { delta.x / (float)steps, delta.y / (float)steps, delta.z / (float)steps };
        move_with_collision(p, w, dd, &landed);
    }

    Vector3 probe = { p->pos.x, p->pos.y - 0.04f, p->pos.z };
    p->on_ground = landed || player_collides(w, probe);

    /* View bobbing while walking on ground. */
    if (s && s->view_bobbing && !p->flying && p->on_ground && wl > 1e-4f) {
        p->bob_phase += dt * 9.0f * (sprint ? 1.4f : 1.0f);
        if (p->bob_phase > 2.0f * PI) p->bob_phase -= 2.0f * PI;
    } else {
        p->bob_phase = 0.0f;
    }

    /* Block targeting and editing */
    Camera3D cam = player_camera_settings(p, s);
    BlockRayHit hit;
    memset(&hit, 0, sizeof(hit));
    bool has_hit = world_raycast(w, cam.position, look, 6.0f, &hit);
    p->target = hit;

    if (p->break_cd > 0.0f) p->break_cd -= dt;
    if (p->place_cd > 0.0f) p->place_cd -= dt;

    if (input_active && has_hit) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && p->break_cd <= 0.0f) {
            uint8_t b = world_block(w, hit.x, hit.y, hit.z);
            if (b != BLOCK_AIR && b != BLOCK_WATER && b != BLOCK_BEDROCK) {
                world_set_block(w, hit.x, hit.y, hit.z, BLOCK_AIR);
                p->break_cd = 0.22f;
            }
        }
        if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT) && p->place_cd <= 0.0f) {
            int px = hit.px, py = hit.py, pz = hit.pz;
            uint8_t cur = world_block(w, px, py, pz);
            if (py >= 0 && py < CHUNK_HEIGHT && (cur == BLOCK_AIR || cur == BLOCK_WATER) &&
                !block_hits_player(p, px, py, pz)) {
                world_set_block(w, px, py, pz, (uint8_t)BLOCK_HOTBAR[p->hotbar_index]);
                p->place_cd = 0.22f;
            }
        }
    }
}

void player_render_target(const Player *p) {
    if (!p->target.hit) return;
    Vector3 c = { (float)p->target.x + 0.5f, (float)p->target.y + 0.5f, (float)p->target.z + 0.5f };
    DrawCubeWires(c, 1.004f, 1.004f, 1.004f, (Color){ 24, 24, 24, 200 });
}
