#include "simulation.h"
#include <limits.h>
#include "noise.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Every farm yields food each minute. A family consumes part of each
   harvest. Every fourth harvest dispatches the surplus on a round trip
   to the faction depot. Computing totals from the epoch makes unloading,
   offline catch-up and repeated visits independent of tick frequency. */
void settlement_at(Settlement *s, uint32_t seed, uint64_t seconds) {
    uint32_t roll = (uint32_t)coord_hash((Coord){ s->x, seed, s->z });
    s->faction = (uint32_t)coord_hash((Coord){ floor_div(s->x, 1024), seed, floor_div(s->z, 1024) }) % 4;
    s->population = 6 + roll % 15;
    uint32_t surplus = 2 + (roll >> 8) % 6;
    uint64_t harvests = seconds / 60;
    s->crop_percent = (seconds % 60) * 100 / 60;
    s->grain = s->population * 2 + (harvests % 4) * surplus;
    uint32_t phase = seconds % 240;
    s->route = 1.0f - fabsf(phase / 120.f - 1.f);
    s->caravan_cargo = harvests >= 4 && phase < 120 ? surplus * 4 : 0;
    s->deliveries = harvests / 4;
    if (s->caravan_cargo) s->deliveries--;
    s->deliveries *= surplus * 4;
}

void simulation_update(World *w, Coord player, float dt) {
    if (dt > 0) w->sim_time += dt;
    if (!w->simulation) {
        w->simulation = calloc(1, sizeof(Simulation));
        if (!w->simulation) return;
        w->simulation->minute = UINT64_MAX;
    }
    Simulation *sim = w->simulation;
    uint64_t now = (uint64_t)w->sim_time;
    Coord center = { floor_div(player.x, 8), 0, floor_div(player.z, 8) };
    bool moved = !coord_equal(sim->center, center) || sim->minute == UINT64_MAX;
    if (moved) {
        sim->center = center;
        sim->count = 0;
        for (int r = 0; r <= 24; r++)
            for (int dx = -r; dx <= r; dx++)
                for (int dz = -r; dz <= r; dz++) {
                    if (abs(dx) != r && abs(dz) != r) continue;
                    int64_t x, z;
                    if (sim->count == SIM_SITES ||
                        !village_cell(w->seed, (center.x + dx) * 128, (center.z + dz) * 128, &x, &z))
                        continue;
                    int ground = terrain_height(w, x + 10, z + 10);
                    if (ground <= SEA_LEVEL + 1) continue;
                    sim->sites[sim->count++] = (Settlement){ .x = x + 10, .z = z + 10, .ground = ground };
                }
    }
    bool coarse = moved || sim->minute != now / 60;
    if (coarse) {
        sim->minute = now / 60;
        memset(sim->faction_goods, 0, sizeof sim->faction_goods);
    }
    for (int i = 0; i < sim->count; i++) {
        Settlement *s = &sim->sites[i];
        if (coarse || (llabs(s->x - player.x * 16) < 160 && llabs(s->z - player.z * 16) < 160))
            settlement_at(s, w->seed, now);
        if (coarse) sim->faction_goods[s->faction] += s->deliveries;
    }
}

void simulation_draw(const World *w) {
    if (!w->simulation) return;
    const Color colors[4] = {
        { 199, 62, 47, 255 }, { 38, 115, 180, 255 }, { 210, 150, 46, 255 }, { 89, 149, 75, 255 }
    };
    for (int i = 0; i < w->simulation->count; i++) {
        const Settlement *s = &w->simulation->sites[i];
        float x = s->x - w->origin.x * 16, z = s->z - w->origin.z * 16;
        float y = s->ground - w->origin.y * 16;
        if (fabsf(y) > 180 || fabsf(x) > 140 || fabsf(z) > 140) continue;
        /* Coarse caravans become visible as a wagon on the village trail. */
        if (w->sim_time < 240) continue;
        float phase = fmod(w->sim_time, 240.) / 120.;
        float dx = 4 + 96 * (1 - fabsf(phase - 1));
        int top = world_top_solid_y(w, (int)floorf(x + dx), (int)z);
        if (top == INT_MIN || world_block(w, (int)floorf(x + dx), top + 1, (int)z) != BLOCK_AIR) continue;
        Vector3 p = { x + dx, top + 1.6f, z + .5f };
        DrawCube(p, 1.8f, .55f, 1.0f, (Color){ 114, 76, 45, 255 });
        if (s->caravan_cargo) DrawCube((Vector3){ p.x, p.y + .5f, p.z }, 1.6f, .6f, .95f, colors[s->faction]);
        for (int side = -1; side <= 1; side += 2)
            for (int axle = -1; axle <= 1; axle += 2)
                DrawCube((Vector3){ p.x + axle * .6f, p.y - .32f, p.z + side * .51f }, .55f, .55f, .12f,
                         DARKBROWN);
    }
}
