#ifndef WILDLANDS_WEATHER_H
#define WILDLANDS_WEATHER_H

#include <stdbool.h>
#include <stdint.h>

#include "raylib.h"

#define WEATHER_PARTICLES_MAX 420

typedef enum WeatherKind {
    WEATHER_CLEAR = 0,
    WEATHER_RAIN,
    WEATHER_SNOW
} WeatherKind;

/* Ambient weather: rain/snow particles around the player plus a cloudiness
 * value that dims the sky slightly. Weather changes on a slow timer. */
typedef struct Weather {
    WeatherKind kind;
    float intensity;          /* 0..1 (drives particle count + dimming) */
    float change_timer;       /* seconds until the next weather roll */
    float dim;                /* cached dimming factor for rendering */

    /* Particle pool, positions relative to a player-following origin. */
    Vector3 parts[WEATHER_PARTICLES_MAX];
    Vector3 vel[WEATHER_PARTICLES_MAX];
    bool active[WEATHER_PARTICLES_MAX];
    float origin_x, origin_z;   /* particle box center */
    uint32_t rng;
} Weather;

void weather_init(Weather *wx, uint32_t seed);
void weather_update(Weather *wx, float dt, float px, float py, float pz, bool particles_on);

/* Same update with climate hints from the current biome: hot biomes roll
 * mostly clear weather, cold biomes roll snow instead of rain. */
void weather_update_biome(Weather *wx, float dt, float px, float py, float pz,
                          bool particles_on, bool biome_hot, bool biome_cold);
void weather_render(const Weather *wx, const Camera3D *cam);

const char *weather_name(const Weather *wx);

#endif
