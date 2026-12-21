#ifndef WILDLANDS_WORLD_H
#define WILDLANDS_WORLD_H

#include <stdbool.h>
#include <stdint.h>

#include "raylib.h"

#define CHUNK_SIZE 16
#define CHUNK_HEIGHT 64
#define SEA_LEVEL 21
#define LOAD_RADIUS 5
#define UNLOAD_RADIUS (LOAD_RADIUS + 2)

typedef struct Chunk {
    int cx, cz;
    uint8_t blocks[CHUNK_SIZE * CHUNK_SIZE * CHUNK_HEIGHT];
    Mesh mesh;
    bool has_mesh;
    Mesh water_mesh;
    bool has_water;
    bool dirty;
    struct Chunk *next_hash;
} Chunk;

#define CHUNK_HASH_BUCKETS 256
#define MAX_CHUNKS 512

typedef struct World {
    uint32_t seed;
    Chunk *buckets[CHUNK_HASH_BUCKETS];
    Chunk *chunks[MAX_CHUNKS];
    int chunk_count;
    Material opaque_material;
    Material water_material;
} World;

typedef struct BlockRayHit {
    bool hit;
    int x, y, z;      /* targeted block */
    int px, py, pz;   /* empty cell in front of the targeted face */
} BlockRayHit;

void world_init(World *w, uint32_t seed, Texture2D atlas);
void world_shutdown(World *w);

/* Finds a dry spawn column, loads the chunks around it and returns the spawn point. */
void world_prepare_spawn(World *w, float *spawn_x, float *spawn_y, float *spawn_z);

uint8_t world_block(const World *w, int x, int y, int z);
void world_set_block(World *w, int x, int y, int z, uint8_t id);
int world_top_solid_y(const World *w, int x, int z);

void world_update(World *w, float px, float pz);
void world_render_opaque(const World *w);
void world_render_water(const World *w);

bool world_raycast(const World *w, Vector3 origin, Vector3 dir, float max_dist, BlockRayHit *hit);

#endif
