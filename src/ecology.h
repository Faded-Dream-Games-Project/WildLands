#ifndef WILDLANDS_ECOLOGY_H
#define WILDLANDS_ECOLOGY_H
#include "world.h"
typedef struct Climate {
    float temperature, humidity, continent, erosion, weirdness;
    int height;
    BiomeId biome;
} Climate;
#define AETHER_BASE 4096
typedef enum Realm { SURFACE, AETHER, HOLLOW, BEYOND } Realm;
typedef enum Season { SPRING, SUMMER, AUTUMN, WINTER } Season;
Climate climate_at(uint32_t seed, int64_t x, int64_t z);
BiomeId biome_at_height(const World *w, int64_t x, int64_t y, int64_t z);
int sky_island_height(uint32_t seed, int64_t x, int64_t z, int surface);
BiomeId cave_biome(uint32_t seed, int64_t x, int64_t y, int64_t z);
Realm realm_at(int64_t y);
int realm_base(Realm realm);
const char *realm_name(Realm realm);
int realm_ground(uint32_t seed, int64_t x, int64_t z, Realm realm);
void ecology_generate(const World *w, Chunk *c);
void landmarks_generate(const World *w, Chunk *c, Realm realm);
void terrain_villages(const World *w, Chunk *c);
/* Villages: one per 128-block cell with probability 1/48, at a seeded spot
 * inside the cell; up to three huts around it on flat ground. */
bool village_cell(uint32_t seed, int64_t wx, int64_t wz, int64_t *vx, int64_t *vz);
bool village_hut(const World *w, int64_t village_x, int64_t village_z, int i, Coord *position);
/* The warden arena of the 128-block cell holding (wx, wz), in the Hollow. */
bool warden_arena_at(const World *w, int64_t wx, int64_t wz, int64_t *ax, int64_t *ay, int64_t *az);
bool colossus_arena_at(const World *w, int64_t wx, int64_t wz, int64_t *ax, int64_t *ay, int64_t *az);
static inline void put(Chunk *c, int64_t x, int64_t y, int64_t z, BlockId b) {
    if (coord_equal(chunk_of(x, y, z), c->key)) chunk_set(&c->blocks, chunk_index(x, y, z), b);
}
#endif
