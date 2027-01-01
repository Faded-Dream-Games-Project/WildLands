#include "weather.h"
#include "raymath.h"
#include <math.h>
#include <string.h>

static float sample(Weather *w) {
    uint32_t x = w->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    w->rng = x;
    return (x & 0xffffff) / 16777216.f;
}
void weather_init(Weather *w, uint32_t seed) {
    memset(w, 0, sizeof *w);
    w->rng = seed ? seed : 1;
    w->change_timer = 32 + sample(w) * 32;
}
const char *weather_name(const Weather *w) {
    static const char *names[] = { "Clear",        "Rain",     "Snow",      "Overcast", "Heavy rain",
                                   "Thunderstorm", "Blizzard", "Sandstorm", "Fog",      "Gusts" };
    return names[w->kind];
}
static bool rainy(WeatherKind kind) {
    return kind == WEATHER_RAIN || kind == WEATHER_HEAVY_RAIN || kind == WEATHER_STORM;
}
void weather_force(Weather *w, WeatherKind kind) {
    if (rainy(w->kind) && kind == WEATHER_CLEAR) w->rainbow = 32;
    w->kind = kind;
    w->change_timer = 35 + sample(w) * 58;
    w->intensity = kind == WEATHER_CLEAR ? 0 : kind == WEATHER_SNOW || kind == WEATHER_RAIN ? .52f : .92f;
    if (kind == WEATHER_STORM) w->flash = 1;
}
static WeatherKind roll(Weather *w, Climate p) {
    float r = sample(w);
    if (r < .34f) return WEATHER_CLEAR;
    if (r < .46f) return WEATHER_OVERCAST;
    if (r < .55f) return WEATHER_GUST;
    if (r < .63f) return WEATHER_FOG;
    if (p.temperature < .32f) return r > .9f ? WEATHER_BLIZZARD : WEATHER_SNOW;
    if (p.temperature > .6f && p.humidity < .43f) return r > .78f ? WEATHER_SAND : WEATHER_CLEAR;
    return r < .82f ? WEATHER_RAIN : r < .91f ? WEATHER_HEAVY_RAIN : WEATHER_STORM;
}
static void spawn(Weather *w, int i, Vector3 p, Mote kind) {
    float r = kind == SPLASH || kind == BUBBLE ? 1.5f : kind <= DUST ? 18 : 10;
    float dx = (sample(w) * 2 - 1) * r, dz = (sample(w) * 2 - 1) * r;
    float y = kind == BUBBLE ? 0 : kind == SPLASH ? .6f : kind <= DUST ? sample(w) * 15 : sample(w) * 6;
    w->parts[i] = (Vector3){ p.x + dx, p.y + y, p.z + dz };
    w->style[i] = kind;
    w->active[i] = true;
    w->life[i] = kind == SPLASH ? .42f : 2 + sample(w) * 3;
    float fall = kind == RAIN     ? -22
                 : kind == SNOW   ? -2
                 : kind == SPLASH ? 2
                 : kind == BUBBLE ? 1.2f
                 : kind == LEAF   ? -1.5f
                 : kind == EMBER  ? .9f
                                  : -.24f;
    w->vel[i] = (Vector3){ kind == BUBBLE ? 0 : w->wind, fall, sample(w) - .5f };
}
void weather_tick(Weather *w, Sky *sky, const World *world, Vector3 p, float dt, bool particles, bool wet) {
    int64_t x = world->origin.x * 16 + (int)floorf(p.x), z = world->origin.z * 16 + (int)floorf(p.z);
    int64_t y = world->origin.y * 16 + (int)floorf(p.y);
    Climate cl = climate_at(world->seed, x, z);
    Realm realm = world->classic ? SURFACE : realm_at(y);
    bool sheltered = realm != SURFACE || y < cl.height - 3 || y > 220;
    if (world->seasons)
        cl.temperature += world->season == SUMMER ? .13f : world->season == WINTER ? -.30f : 0;
    if ((w->change_timer -= dt) <= 0) weather_force(w, roll(w, cl));
    float strength = sheltered ? 0 : w->intensity;
    w->flash = fmaxf(0, w->flash - 3.8f * dt);
    if (w->kind == WEATHER_STORM && sample(w) < dt * .27f) w->flash = 1;
    w->rainbow = fmaxf(0, w->rainbow - dt);
    w->wind = (w->kind >= WEATHER_BLIZZARD || w->kind == WEATHER_STORM ? 5.f : 1.f) *
              (.9f + .65f * sinf(sky->seconds * .67f));
    w->dim += (strength * .7f - w->dim) * fminf(1, dt * 1.6f);
    w->mist =
        strength *
        (w->kind == WEATHER_FOG || w->kind == WEATHER_BLIZZARD || w->kind == WEATHER_SAND ? .038f : .006f);
    sky->cloudiness = w->dim;
    if (sheltered) w->flash = 0;
    if (w->flash > .4f && !w->struck) {
        /* Most bolts strike the horizon; about one in eight lands close enough to hurt. */
        float az = sample(w) * 2 * PI, dist = sample(w) < .12f ? 3 + sample(w) * 8 : 65;
        w->bolt = Vector3Add(p, (Vector3){ dist * sinf(az), 82, dist * cosf(az) });
    }
    w->struck = w->flash > .4f;
    sky->flash = w->flash * .6f;
    sky->rainbow = w->rainbow / 32;
    sky->realm = realm;
    if (!particles) {
        memset(w->active, 0, sizeof w->active);
        return;
    }
    bool snow = w->kind == WEATHER_SNOW || w->kind == WEATHER_BLIZZARD;
    int count = (rainy(w->kind) || snow || w->kind == WEATHER_SAND) ? strength * 370 : 0;
    Mote ambient = sky_daylight(sky) < .15f ? FIREFLY : POLLEN;
    if (world->seasons && world->season == AUTUMN) ambient = LEAF;
    if (cl.biome == BIOME_DESERT || cl.biome == BIOME_BADLANDS) ambient = DUST;
    if (cl.biome == BIOME_VOLCANIC_WASTES || realm == HOLLOW) ambient = ASH;
    if (y < cl.height - 5 || cl.biome == BIOME_ENCHANTED_GROVE || realm == BEYOND) ambient = SPORE;
    if (realm == HOLLOW) ambient = EMBER;
    if (wet) ambient = BUBBLE;
    for (int i = 0; i < WEATHER_PARTICLES_MAX; i++) {
        if (w->active[i]) {
            w->parts[i] = Vector3Add(w->parts[i], Vector3Scale(w->vel[i], dt));
            if (w->style[i] == SPLASH) w->vel[i].y -= 10 * dt;
            if (w->style[i] == SNOW || w->style[i] == LEAF) w->parts[i].x += sinf(i + sky->seconds * 4) * dt;
            if ((w->life[i] -= dt) < 0 || w->parts[i].y < p.y - 3 ||
                Vector3DistanceSqr(p, w->parts[i]) > 1050)
                w->active[i] = false;
        } else if (i < count)
            spawn(w, i, p, snow ? SNOW : w->kind == WEATHER_SAND ? DUST : RAIN);
        else if (i >= 390 && y < realm_base(realm) + 200)
            spawn(w, i, p, wet && i % 3 == 0 ? SPLASH : ambient == ASH && i % 4 == 0 ? EMBER : ambient);
    }
}
void weather_render(const Weather *w) {
    static const Color colors[] = { { 142, 186, 246, 150 }, { 239, 249, 255, 225 }, { 221, 171, 104, 200 },
                                    { 246, 223, 131, 160 }, { 221, 255, 85, 240 },  { 233, 124, 44, 220 },
                                    { 99, 97, 96, 185 },    { 255, 106, 38, 235 },  { 241, 124, 246, 210 },
                                    { 106, 180, 254, 182 }, { 189, 233, 255, 160 } };
    if (w->flash > .4f) {
        Vector3 p = w->bolt;
        for (int i = 0; i < 17; i++) {
            Vector3 end = Vector3Add(p, (Vector3){ sinf(i * 33) * 6, -6, 0 });
            DrawCylinderEx(p, end, .15f, .23f, 4, WHITE);
            p = end;
        }
    }
    for (int i = 0; i < WEATHER_PARTICLES_MAX; i++)
        if (w->active[i]) {
            Mote m = w->style[i];
            Vector3 p = w->parts[i];
            if (m == RAIN)
                DrawLine3D(p, Vector3Add(p, Vector3Scale(w->vel[i], -.028f)), colors[m]);
            else if (m == BUBBLE)
                DrawSphereWires(p, .04f, 3, 4, colors[m]);
            else
                DrawCube(p, .055f, m == LEAF ? .12f : .055f, .05f, colors[m]);
        }
}
