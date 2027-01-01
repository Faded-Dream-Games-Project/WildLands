#include "survival.h"
#include "survival_env.h"

#include <math.h>
#include <string.h>

#include "blocks.h"
#include "ecology.h"
#include "raymath.h"
#include "sky.h"
#include "weather.h"
#include "world.h"

/* Samples the world around the player into the environment the survival
 * rules run on. Pure lookups: nothing here changes the world. */

static bool opaque_at(const World *w, int x, int y, int z) {
    return block_is_opaque(world_block(w, x, y, z));
}

static bool exposed(const World *w, int x, int y, int z) {
    for (int i = 0; i < 64; i++)
        if (opaque_at(w, x, y + i, z)) return false;
    return true;
}

/* Warmth from campfires, torches, lava and other light sources nearby. */
static float warmth(const World *w, int x, int y, int z, ItemId held) {
    float warm = 0;
    for (int dy = -2; dy <= 2; dy++)
        for (int dz = -3; dz <= 3; dz++)
            for (int dx = -3; dx <= 3; dx++) {
                BlockId b = world_block(w, x + dx, y + dy, z + dz);
                float heat = b == BLOCK_LAVA         ? .15f
                             : b == BLOCK_CAMPFIRE   ? .1f
                             : b == BLOCK_TORCH      ? .05f
                             : b == BLOCK_LANTERN    ? .05f
                             : block_is_emissive(b)  ? .03f
                                                     : 0;
                warm += heat / (1 + .4f * (abs(dx) + abs(dy) + abs(dz)));
            }
    if (held == BLOCK_TORCH || held == BLOCK_CAMPFIRE || held == BLOCK_LANTERN) warm += .08f;
    return fminf(1, warm);
}

static bool thorns(const World *w, float fx, float fy, float fz) {
    int x = (int)floorf(fx), y = (int)floorf(fy), z = (int)floorf(fz);
    for (int dy = 0; dy < 2; dy++)
        for (int dz = -1; dz <= 1; dz++)
            for (int dx = -1; dx <= 1; dx++) {
                BlockId b = world_block(w, x + dx, y + dy, z + dz);
                if (b != BLOCK_CACTUS && b != BLOCK_BERRY) continue;
                /* Touching means the 0.6-wide player box overlaps the block cell. */
                if (fx + .3f > x + dx && fx - .3f < x + dx + 1 && fz + .3f > z + dz && fz - .3f < z + dz + 1)
                    return true;
            }
    return false;
}

void survival_probe(SurvivalEnv *env, const World *w, Vector3 feet, bool on_ground, bool sprinting, bool flying,
                    bool creative, ItemId held, const Sky *sky, const Weather *wx, Vector3 *last) {
    memset(env, 0, sizeof *env);
    Coord o = w->origin;
    int64_t ax = o.x * 16 + (int64_t)floorf(feet.x), az = o.z * 16 + (int64_t)floorf(feet.z);
    int64_t ay = o.y * 16 + (int64_t)floorf(feet.y);
    int x = (int)floorf(feet.x), y = (int)floorf(feet.y), z = (int)floorf(feet.z);
    int eye = (int)floorf(feet.y + 1.62f);
    Climate cl = climate_at(w->seed, ax, az);
    Realm realm = w->classic ? SURFACE : realm_at(ay);
    env->position = (Coord){ ax, ay, az };

    /* Ambient temperature: climate, altitude, season, time of day, weather and realm. */
    float t = cl.temperature + cl.humidity * .08f - .003f * (float)(ay - cl.height);
    if (w->seasons) t += w->season == SUMMER ? .13f : w->season == WINTER ? -.24f : 0;
    t += .09f * cosf((sky->time01 - .35f) * 2 * PI);
    switch (wx->kind) {
    case WEATHER_RAIN: t -= .06f * wx->intensity; break;
    case WEATHER_HEAVY_RAIN: t -= .08f * wx->intensity; break;
    case WEATHER_STORM: t -= .07f * wx->intensity; break;
    case WEATHER_SNOW: t -= .1f * wx->intensity; break;
    case WEATHER_BLIZZARD: t -= .3f * wx->intensity; break;
    case WEATHER_SAND: t += .12f * wx->intensity; break;
    case WEATHER_FOG:
    case WEATHER_OVERCAST: t -= .03f * wx->intensity; break;
    default: break;
    }
    if (realm == HOLLOW) t += .3f;
    if (realm == AETHER) t -= .25f;
    env->sky_exposed = exposed(w, x, eye + 1, z);
    if (!env->sky_exposed && ay < cl.height) t = .45f + (t - .45f) * .35f; /* caves stay cool */
    env->temperature = Clamp(t, 0, 1);
    env->warmth = warmth(w, x, y, z, held);
    if (held == BLOCK_ICE || held == BLOCK_SNOW) env->warmth -= .12f;
    static const float wet_kind[WEATHER_COUNT] = { 0, .5f, .3f, 0, 1, .8f, .7f, 0, 0, 0 };
    env->rain = wx->kind < WEATHER_COUNT ? wet_kind[wx->kind] * wx->intensity : 0;

    BlockId feet_block = world_block(w, x, y, z), chest_block = world_block(w, x, y + 1, z);
    BlockId eye_block = world_block(w, x, eye, z);
    env->head_water = block_has_water(eye_block);
    env->body_water = block_has_water(feet_block) || block_has_water(chest_block);
    env->feet_lava = feet_block == BLOCK_LAVA || chest_block == BLOCK_LAVA;
    env->in_fire = feet_block == BLOCK_CAMPFIRE;
    env->head_solid = block_is_opaque(eye_block) && block_is_solid(eye_block);
    env->on_thorns = thorns(w, feet.x, feet.y, feet.z);
    env->climbing = feet_block == BLOCK_LADDER || feet_block == BLOCK_VINE;
    env->lightning = wx->struck && Vector3DistanceSqr(wx->bolt, feet) < 36;
    env->swimming = env->body_water && !on_ground;
    env->sprinting = sprinting && !env->swimming;
    env->on_ground = on_ground;
    env->flying = flying;
    env->creative = creative;
    env->night = sky_daylight(sky) < .3f;

    /* Movement since the previous frame. A jump of more than 32 blocks is a
     * teleport or a floating-origin shift and does not count. */
    float dx = feet.x - last->x, dy = feet.y - last->y, dz = feet.z - last->z;
    if (fabsf(dx) > 32 || fabsf(dy) > 32 || fabsf(dz) > 32) {
        dx = dy = dz = 0;
    }
    env->moved = sqrtf(dx * dx + dz * dz);
    env->fall_step = fmaxf(0, -dy);
    *last = feet;
}

/* True when a bed at `bed` can still receive the player: the block is a bed
 * and the two cells above it are free. */
bool survival_bed_intact(const World *w, Coord bed) {
    uint16_t state = 0;
    if (block_info(world_get(w, bed.x, bed.y, bed.z, &state)).shape != SH_BED) return false;
    for (int i = 1; i <= 2; i++)
        if (block_is_solid(world_get(w, bed.x, bed.y + i, bed.z, &state))) return false;
    return true;
}
