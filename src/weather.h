#ifndef WILDLANDS_WEATHER_H
#define WILDLANDS_WEATHER_H
#include "ecology.h"
#include "sky.h"
#define WEATHER_PARTICLES_MAX 420
typedef enum WeatherKind {
    WEATHER_CLEAR,
    WEATHER_RAIN,
    WEATHER_SNOW,
    WEATHER_OVERCAST,
    WEATHER_HEAVY_RAIN,
    WEATHER_STORM,
    WEATHER_BLIZZARD,
    WEATHER_SAND,
    WEATHER_FOG,
    WEATHER_GUST,
    WEATHER_COUNT
} WeatherKind;
typedef enum Mote { RAIN, SNOW, DUST, POLLEN, FIREFLY, LEAF, ASH, EMBER, SPORE, SPLASH, BUBBLE } Mote;
typedef struct Weather {
    WeatherKind kind;
    float intensity, change_timer, dim, flash, wind, mist, rainbow;
    Vector3 parts[WEATHER_PARTICLES_MAX], vel[WEATHER_PARTICLES_MAX];
    bool active[WEATHER_PARTICLES_MAX];
    Mote style[WEATHER_PARTICLES_MAX];
    float life[WEATHER_PARTICLES_MAX];
    Vector3 bolt;
    bool struck;
    uint32_t rng;
} Weather;
void weather_init(Weather *wx, uint32_t seed);
const char *weather_name(const Weather *wx);
void weather_force(Weather *wx, WeatherKind kind);
void weather_tick(Weather *wx, Sky *sky, const World *w, Vector3 player, float dt, bool particles, bool wet);
void weather_render(const Weather *wx);
#endif
