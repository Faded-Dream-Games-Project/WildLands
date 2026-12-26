#include "weather.h"

#include <math.h>
#include <string.h>

#define WEATHER_BOX_HALF 26.0f   /* particles live within +/- this of the player */
#define WEATHER_AREA_TOP 24.0f   /* spawn height above the player */

static uint32_t rng_next(Weather *wx) {
    uint32_t x = wx->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    wx->rng = x;
    return x;
}

static float rng_f(Weather *wx) {
    return (float)(rng_next(wx) & 0x00ffffffu) / 16777216.0f;
}

void weather_init(Weather *wx, uint32_t seed) {
    memset(wx, 0, sizeof(*wx));
    wx->rng = seed ? seed : 1u;
    wx->kind = WEATHER_CLEAR;
    wx->intensity = 0.0f;
    wx->change_timer = 30.0f + rng_f(wx) * 60.0f;
}

/* Roll the next weather: mostly clear, sometimes rain or snow. `biome_hot` and
 * `biome_cold` bias the roll (deserts stay dry, snow biomes pick snow). */
static void weather_roll(Weather *wx, bool biome_hot, bool biome_cold) {
    float r = rng_f(wx);
    if (biome_hot) {
        /* Deserts: overwhelmingly clear, occasional light dust. */
        wx->kind = WEATHER_CLEAR;
        wx->intensity = 0.0f;
        if (r > 0.92f) {
            wx->kind = WEATHER_RAIN;   /* rare desert cloudburst */
            wx->intensity = 0.15f + rng_f(wx) * 0.25f;
        }
    } else if (biome_cold) {
        /* Cold biomes: snow replaces rain. */
        if (r < 0.5f) {
            wx->kind = WEATHER_CLEAR;
            wx->intensity = 0.0f;
        } else {
            wx->kind = WEATHER_SNOW;
            wx->intensity = 0.35f + rng_f(wx) * 0.65f;
        }
    } else {
        if (r < 0.55f) {
            wx->kind = WEATHER_CLEAR;
            wx->intensity = 0.0f;
        } else if (r < 0.85f) {
            wx->kind = WEATHER_RAIN;
            wx->intensity = 0.35f + rng_f(wx) * 0.65f;
        } else {
            wx->kind = WEATHER_SNOW;
            wx->intensity = 0.30f + rng_f(wx) * 0.70f;
        }
    }
    wx->change_timer = 40.0f + rng_f(wx) * 90.0f;
}

void weather_update(Weather *wx, float dt, float px, float py, float pz, bool particles_on) {
    weather_update_biome(wx, dt, px, py, pz, particles_on, false, false);
}

void weather_update_biome(Weather *wx, float dt, float px, float py, float pz,
                           bool particles_on, bool biome_hot, bool biome_cold) {
    wx->change_timer -= dt;
    if (wx->change_timer <= 0.0f) weather_roll(wx, biome_hot, biome_cold);

    wx->dim = wx->kind == WEATHER_CLEAR ? 0.0f : wx->intensity * 0.5f;

    /* Dimming applies even with particles off. */
    if (!particles_on) return;

    int want = 0;
    if (wx->kind == WEATHER_RAIN) want = (int)(wx->intensity * (float)WEATHER_PARTICLES_MAX);
    else if (wx->kind == WEATHER_SNOW) want = (int)(wx->intensity * 0.6f * (float)WEATHER_PARTICLES_MAX);

    /* Keep the particle box centered on the player. */
    bool moved = (fabsf(px - wx->origin_x) > 4.0f || fabsf(pz - wx->origin_z) > 4.0f);
    if (moved) {
        wx->origin_x = px;
        wx->origin_z = pz;
    }

    int active_count = 0;
    for (int i = 0; i < WEATHER_PARTICLES_MAX; i++) {
        if (!wx->active[i]) {
            if (active_count < want) {
                /* Spawn above the player inside the box. */
                wx->parts[i].x = wx->origin_x + (rng_f(wx) * 2.0f - 1.0f) * WEATHER_BOX_HALF;
                wx->parts[i].y = py + 8.0f + rng_f(wx) * WEATHER_AREA_TOP;
                wx->parts[i].z = wx->origin_z + (rng_f(wx) * 2.0f - 1.0f) * WEATHER_BOX_HALF;
                if (wx->kind == WEATHER_RAIN) {
                    wx->vel[i].x = 0.6f;
                    wx->vel[i].y = -22.0f;
                    wx->vel[i].z = 0.0f;
                } else {
                    wx->vel[i].x = 0.8f + rng_f(wx) * 0.8f;
                    wx->vel[i].y = -1.8f;
                    wx->vel[i].z = 0.4f;
                }
                wx->active[i] = true;
                active_count++;
            }
            continue;
        }
        active_count++;

        wx->parts[i].x += wx->vel[i].x * dt;
        wx->parts[i].y += wx->vel[i].y * dt;
        wx->parts[i].z += wx->vel[i].z * dt;
        if (wx->kind == WEATHER_SNOW) {
            /* Slight sway. */
            wx->parts[i].x += sinf(wx->parts[i].y * 0.35f + (float)i) * 0.5f * dt;
        }
        if (wx->parts[i].y < py - 6.0f ||
            fabsf(wx->parts[i].x - wx->origin_x) > WEATHER_BOX_HALF + 6.0f ||
            fabsf(wx->parts[i].z - wx->origin_z) > WEATHER_BOX_HALF + 6.0f) {
            wx->active[i] = false;
        }
    }
}

/* Rendered as camera-facing quads (rain streaks / snow flakes). */
void weather_render(const Weather *wx, const Camera3D *cam) {
    if (wx->kind == WEATHER_CLEAR) return;

    Vector3 right = { cam->target.x - cam->position.x, 0.0f, cam->target.z - cam->position.z };
    float rl = sqrtf(right.x * right.x + right.z * right.z);
    if (rl < 1e-4f) return;
    right.x /= rl;
    right.z /= rl;
    Vector3 side = { -right.z, 0.0f, right.x };

    for (int i = 0; i < WEATHER_PARTICLES_MAX; i++) {
        if (!wx->active[i]) continue;
        Vector3 p = wx->parts[i];
        float dx = p.x - cam->position.x;
        float dz = p.z - cam->position.z;
        if (dx * dx + dz * dz > 48.0f * 48.0f) continue;

        if (wx->kind == WEATHER_RAIN) {
            /* A thin streak: two triangles via DrawCube-shaped quad. */
            float h = 0.55f;
            Vector3 a = { p.x - side.x * 0.02f, p.y, p.z - side.z * 0.02f };
            Vector3 b = { p.x + side.x * 0.02f, p.y, p.z + side.z * 0.02f };
            Vector3 c = { p.x + side.x * 0.02f, p.y + h, p.z + side.z * 0.02f };
            Vector3 d = { p.x - side.x * 0.02f, p.y + h, p.z - side.z * 0.02f };
            DrawTriangle3D(a, b, c, (Color){ 160, 190, 235, 130 });
            DrawTriangle3D(a, c, d, (Color){ 160, 190, 235, 130 });
        } else {
            DrawCube(p, 0.07f, 0.07f, 0.07f, (Color){ 240, 246, 255, 220 });
        }
    }
}

const char *weather_name(const Weather *wx) {
    switch (wx->kind) {
    case WEATHER_RAIN: return "Rain";
    case WEATHER_SNOW: return "Snow";
    default: return "Clear";
    }
}
