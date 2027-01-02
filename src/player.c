#include "player.h"
#include "fluids.h"
#include "raymath.h"

#include <math.h>
#include <string.h>

#include "blocks.h"
#include "inventory.h"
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
                if (!world_loaded(w, x, y, z)) return true;
                uint16_t state = 0;
                BlockId id =
                    world_get(w, w->origin.x * 16 + x, w->origin.y * 16 + y, w->origin.z * 16 + z, &state);
                if (!block_is_solid(id)) continue;
                BlockModel tmp;
                const BlockModel *m = block_resolve(w->models, id, state, &tmp);
                if (!m || m->kind != BLOCK_MODEL_BOXES) return true;
                for (int i = 0; i < m->box_count; i++) {
                    const BlockModelBox *b = m->boxes + i;
                    if (feet.x + PLAYER_RADIUS - e > x + b->from[0] &&
                        feet.x - PLAYER_RADIUS + e < x + b->to[0] &&
                        feet.y + PLAYER_HEIGHT - e > y + b->from[1] && feet.y + e < y + b->to[1] &&
                        feet.z + PLAYER_RADIUS - e > z + b->from[2] &&
                        feet.z - PLAYER_RADIUS + e < z + b->to[2])
                        return true;
                }
            }
        }
    }
    return false;
}

static bool step_up(Player *p, const World *w) {
    if (!player_collides(w, p->pos)) return true;
    if (!p->on_ground || p->flying) return false;
    Vector3 step = p->pos;
    step.y += .501f;
    if (player_collides(w, step)) return false;
    p->pos = step;
    return true;
}

static void move_with_collision(Player *p, const World *w, Vector3 delta, bool *landed) {
    if (delta.x != 0.0f) {
        float old = p->pos.x;
        p->pos.x += delta.x;
        if (!step_up(p, w)) p->pos.x = old;
    }
    if (delta.z != 0.0f) {
        float old = p->pos.z;
        p->pos.z += delta.z;
        if (!step_up(p, w)) p->pos.z = old;
    }
    if (delta.y != 0.0f) {
        float old = p->pos.y;
        p->pos.y += delta.y;
        if (player_collides(w, p->pos)) {
            float blocked = p->pos.y;
            for (int i = 0; i < 11; i++) {
                p->pos.y = (old + blocked) * .5f;
                if (player_collides(w, p->pos))
                    blocked = p->pos.y;
                else
                    old = p->pos.y;
            }
            p->pos.y = old;
            if (delta.y < 0) *landed = true;
            p->vel.y = 0.0f;
        }
    }
}

void player_init(Player *p, float x, float y, float z) {
    memset(p, 0, sizeof(*p));
    p->pos.x = x;
    p->pos.y = y;
    p->pos.z = z;
    p->can_sprint = true;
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
    if (s && s->view_bobbing && !s->reduce_motion && p->bob_phase > 0.0f) {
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
    cam.fovy = p->zoom ? 18 : s ? s->fov : 75.0f;
    cam.projection = CAMERA_PERSPECTIVE;
    return cam;
}

float player_dodge(Player *p, float impulse) {
    if (impulse <= 0 || p->flying) return 0;
    Vector3 dir = { p->vel.x, 0, p->vel.z };
    if (Vector2Length((Vector2){ dir.x, dir.z }) < .5f) dir = (Vector3){ sinf(p->yaw), 0, -cosf(p->yaw) };
    dir = Vector3Normalize(dir);
    p->vel.x += dir.x * impulse;
    p->vel.z += dir.z * impulse;
    p->dodge_time = .4f;
    return impulse;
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

void player_update_settings(Player *p, World *w, float dt, bool input_active, const Settings *s,
                            const Keybinds *kb) {
    bool pad = s && s->gamepad_enabled && IsGamepadAvailable(0);
    if (!input_active || !s || !s->smooth_camera) p->pending_look = (Vector2){0};
    if (input_active) {
        Vector2 md = GetMouseDelta();
        if (s && s->smooth_camera) {
            /* Apply a fraction of the remaining motion, preserving total travel. */
            float alpha = 1 - expf(-45 * dt);
            p->pending_look.x += md.x;
            p->pending_look.y += md.y;
            md.x = alpha * p->pending_look.x;
            md.y = alpha * p->pending_look.y;
            p->pending_look.x -= md.x;
            p->pending_look.y -= md.y;
        }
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

        if (s && s->fly_toggle) {
            if (IsKeyPressed(k_fly) || pad_fly) p->flying = !p->flying;
        } else { /* hold-to-fly: airborne only while the key is down */
            p->flying = IsKeyDown(k_fly) || (pad && IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT));
        }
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
        if (s && s->sprint_toggle) { /* a tap locks sprinting on until the next */
            if (IsKeyPressed(k_sprint) || (pad && IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1)))
                p->sprint_latched = !p->sprint_latched;
            sprint = p->sprint_latched && p->can_sprint;
        } else {
            p->sprint_latched = false;
            sprint = IsKeyDown(k_sprint) && p->can_sprint;
        }
        if (pad) {
            /* Analog move: left stick adds scaled direction. */
            float gx = dz(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X), s->gamepad_deadzone);
            float gy = dz(GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y), s->gamepad_deadzone);
            /* Stick up (-Y) means forward. */
            mf += -gy;
            ms += gx;
            pad_jump = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
            pad_down = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_TRIGGER_2);
            if ((!s || !s->sprint_toggle) && IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1) &&
                p->can_sprint)
                sprint = true; /* the trigger toggles instead when tap-to-sprint is on */
        }
    }
    p->jumped = false;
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
    p->sprinting = sprint && wl > 1e-4f;

    int fx = (int)floorf(p->pos.x);
    int fz = (int)floorf(p->pos.z);
    uint16_t state = 0;
    BlockId feet_id = world_get(w, w->origin.x * 16 + fx, w->origin.y * 16 + (int)floorf(p->pos.y + .4f),
                                w->origin.z * 16 + fz, &state);
    bool feet_water = block_has_water(feet_id) || (feet_id >= BLOCK_STONE_SLAB && (state & ST_WET));
    bool chest_water = block_has_water(world_block(w, fx, (int)floorf(p->pos.y + 1.0f), fz));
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
        speed *= 1 + p->speed_bonus;
        if (p->blocking) speed *= .45f;
        if (p->in_water && !p->swim) speed *= .65f;
        p->vel.x = wish.x * speed;
        p->vel.z = wish.z * speed;
        if (feet_id == BLOCK_LADDER || feet_id == BLOCK_VINE) {
            p->vel.y = input_active && (IsKeyDown(k_jump) || pad_jump || mf > 0) ? 3.6f : -1;
        } else if (p->in_water) {
            Vector3 current = fluid_current(w, fx, (int)floorf(p->pos.y + .4f), fz);
            p->vel.x += current.x;
            p->vel.z += current.z;
            p->vel.y += (current.y - 7.0f) * dt;
            if (p->vel.y < -3.2f) p->vel.y = -3.2f;
            if (input_active && (IsKeyDown(k_jump) || pad_jump)) p->vel.y = 3.4f;
        } else {
            p->vel.y -= GRAVITY * dt;
            if (p->vel.y < -55.0f) p->vel.y = -55.0f;
            if (input_active && (IsKeyDown(k_jump) || pad_jump) && p->on_ground) {
                p->vel.y = JUMP_SPEED * (1 + p->jump_bonus);
                p->jumped = true;
            }
        }
    }

    bool landed = false;
    Vector3 delta = { p->vel.x * dt, p->vel.y * dt, p->vel.z * dt };
    float maxd = fmaxf(fabsf(delta.x), fmaxf(fabsf(delta.y), fabsf(delta.z)));
    int steps = (int)ceilf(maxd / 0.3f);
    if (steps < 1) steps = 1;
    if (steps > 16) steps = 16;
    for (int step = 0; step < steps; step++) {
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
    world_raycast(w, cam.position, look, 6.0f, &hit);
    p->target = hit;

    if (p->break_cd > 0.0f) p->break_cd -= dt;
    if (p->place_cd > 0.0f) p->place_cd -= dt;
    if (p->dodge_time > 0.0f) p->dodge_time -= dt;
}
void player_render_target(const Player *p, const World *w) {
    if (!p->target.hit) return;
    Color outline = { 24, 24, 24, 200 };
    float x = (float)p->target.x;
    float y = (float)p->target.y;
    float z = (float)p->target.z;
    BlockModel tmp;
    const BlockModel *m = block_resolve(w->models, p->target.block, p->target.state, &tmp);
    if (m && m->kind == BLOCK_MODEL_BOXES) {
        for (int i = 0; i < m->box_count; i++) {
            const BlockModelBox *b = m->boxes + i;
            Vector3 center = { x + (b->from[0] + b->to[0]) / 2, y + (b->from[1] + b->to[1]) / 2,
                               z + (b->from[2] + b->to[2]) / 2 };
            DrawCubeWires(center, b->to[0] - b->from[0] + .003f, b->to[1] - b->from[1] + .003f,
                          b->to[2] - b->from[2] + .003f, outline);
        }
    } else if (p->target.block == BLOCK_TORCH) {
        /* Thin torch silhouette instead of a full-cube outline. */
        Vector3 c = { x + 0.5f, y + 0.44f, z + 0.5f };
        DrawCubeWires(c, 0.24f, 0.78f, 0.24f, outline);
    } else if (block_is_flora(p->target.block)) {
        /* Plants are cross-shaped; frame the occupied centre volume. */
        Vector3 c = { x + 0.5f, y + 0.42f, z + 0.5f };
        DrawCubeWires(c, 0.62f, 0.84f, 0.62f, outline);
    } else {
        Vector3 c = { x + 0.5f, y + 0.5f, z + 0.5f };
        DrawCubeWires(c, 1.004f, 1.004f, 1.004f, outline);
    }
}
