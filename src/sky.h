#ifndef WILDLANDS_SKY_H
#define WILDLANDS_SKY_H

#include <stdbool.h>

#include "raylib.h"
#include "coords.h"

/* Sky state: time of day, colors, celestial bodies, cloud layer.
 * time01 runs 0..1 over one full day; 0 = dawn, 0.25 = noon,
 * 0.5 = dusk, 0.75 = midnight. */
typedef struct Sky {
    Coord origin;
    float seconds, cloudiness, flash, rainbow;
    int realm;
    float time01;
    float day_length;         /* seconds for a full cycle */
    bool clouds_on;
    float cloud_offset;       /* scrolling cloud layer offset */
    float cloud_x, cloud_z;   /* cloud plane follows the player */
    float day_count;          /* whole days elapsed since world start */
} Sky;

void sky_init(Sky *sky, float day_length_seconds);
void sky_set_day_length(Sky *sky, float seconds);
void sky_update(Sky *sky, float dt, float px, float pz, bool clouds_on);
float sky_daylight(const Sky *sky);      /* 0 night .. 1 full day */
float sky_day_index(const Sky *sky);     /* days elapsed since start, incl. fraction */

/* Colors for the current time of day (fill before drawing the sky gradient). */
Color sky_color_top(const Sky *sky);
Color sky_color_horizon(const Sky *sky);

Vector3 sky_sun_direction(float day);
void sky_renderer_init(const char *root);
void sky_renderer_close(void);
void sky_draw(const Sky *sky, Camera3D camera, int width, int height);

/* Draw the drifting, world-space 3D cloud layer. Must be called inside
 * BeginMode3D() after opaque terrain so clouds depth-test against the world
 * and track the player via sky->cloud_x/cloud_z. */
void sky_draw_clouds(const Sky *sky);

/* Fog color matching the horizon, for blending distant terrain. */
Color sky_fog_color(const Sky *sky);

#endif
