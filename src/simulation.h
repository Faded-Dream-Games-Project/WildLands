#ifndef WILDLANDS_SIMULATION_H
#define WILDLANDS_SIMULATION_H

#include "world.h"

typedef struct Settlement {
    int64_t x, z;
    int ground;
    uint32_t faction, population, grain, crop_percent, caravan_cargo;
    float route;
    uint64_t deliveries;
} Settlement;

/* Settlements beyond this window are evaluated on demand from the same clock. */
#define SIM_SITES 128
typedef struct Simulation {
    Coord center;
    int count;
    uint64_t minute;
    Settlement sites[SIM_SITES];
    uint64_t faction_goods[4];
} Simulation;

void settlement_at(Settlement *site, uint32_t seed, uint64_t seconds);
void simulation_update(World *w, Coord player, float dt);
void simulation_draw(const World *w);
#endif
