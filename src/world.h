#ifndef WILDLANDS_WORLD_H
#define WILDLANDS_WORLD_H

#include <stdbool.h>
#include <stdint.h>

#include "raylib.h"
#include "save.h"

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
    /* Player-made block changes relative to procedural generation. */
    BlockEdit *edits;
    int edit_count;
    int edit_cap;
} World;

typedef struct BlockRayHit {
    bool hit;
    int x, y, z;      /* targeted block */
    int px, py, pz;   /* empty cell in front of the targeted face */
} BlockRayHit;

void world_init(World *w, uint32_t seed, Texture2D atlas);
void world_shutdown(World *w);

/* Deterministic land spawn near the origin (avoids water and trees). */
bool world_find_spawn(const World *w, float *spawn_x, float *spawn_y, float *spawn_z);

/* Generates and meshes every chunk within LOAD_RADIUS of the given world position. */
void world_prepare_area(World *w, float center_x, float center_z);

/* Saved block edits: set them before loading chunks, or query them when saving. */
void world_set_edits(World *w, const BlockEdit *edits, int count);
const BlockEdit *world_edits(const World *w, int *count);

uint8_t world_block(const World *w, int x, int y, int z);
void world_set_block(World *w, int x, int y, int z, uint8_t id);
int world_top_solid_y(const World *w, int x, int z);

void world_update(World *w, float px, float pz);
void world_render_opaque(const World *w);
void world_render_water(const World *w);

bool world_raycast(const World *w, Vector3 origin, Vector3 dir, float max_dist, BlockRayHit *hit);

#endif
