#ifndef WILDLANDS_WORLD_H
#define WILDLANDS_WORLD_H

#include <stdbool.h>
#include <stdint.h>

#include "raylib.h"
#include "save.h"

#include "block_models.h"
#include "chunk_blocks.h"
#define SEA_LEVEL 21
#define LOAD_RADIUS_DEFAULT 5
#define UNLOAD_RADIUS (world_load_radius(w) + 2)

typedef struct Chunk {
    int cx, cz;
    ChunkBlocks blocks;
    Mesh mesh;
    bool has_mesh;
    Mesh cutout_mesh;         /* alpha-tested flora geometry */
    bool has_cutout;
    Mesh emissive_mesh;       /* full-bright unlit geometry (ember ore, torches) */
    bool has_emissive;
    Mesh transparent_mesh;    /* alpha-blended geometry (glass) */
    bool has_transparent;
    Mesh water_mesh;
    bool has_water;
    bool dirty;
    struct Chunk *next_hash;
} Chunk;

#define CHUNK_HASH_BUCKETS 256
#define MAX_CHUNKS 512

/* Terrain biomes driven by a climate map (temperature, humidity, height). */
typedef enum BiomeId {
    BIOME_PLAINS = 0,
    BIOME_FOREST,
    BIOME_DESERT,
    BIOME_TAIGA,
    BIOME_SNOWY_PLAINS,
    BIOME_MOUNTAINS,
    BIOME_BEACH,
    BIOME_OCEAN,
    /* Phase 3 second pass */
    BIOME_SAVANNA,
    BIOME_MEADOW,
    BIOME_JUNGLE,
    BIOME_SWAMP,
    BIOME_COUNT
} BiomeId;

typedef struct World {
    uint32_t seed;
    Chunk *buckets[CHUNK_HASH_BUCKETS];
    Chunk *chunks[MAX_CHUNKS];
    int chunk_count;
    int load_radius;         /* configurable render distance */
    const BlockModels *models; /* external block models, NULL = built-in defaults */
    Material opaque_material;
    Material cutout_material;
    Material emissive_material;
    Material transparent_material;
    Material water_material;
    /* Player-made block changes relative to procedural generation. */
    BlockEdit *edits;
    int edit_count;
    int edit_cap;
} World;

const char *biome_name(BiomeId b);
BiomeId world_biome_at(const World *w, int x, int z);

typedef struct BlockRayHit {
    bool hit;
    int x, y, z;      /* targeted block */
    int px, py, pz;   /* empty cell in front of the targeted face */
    BlockId block;    /* block id at (x, y, z), for shape-aware outlines */
} BlockRayHit;

void world_init(World *w, uint32_t seed, Texture2D atlas, const BlockModels *models);
void world_shutdown(World *w);
static inline int world_load_radius(const World *w) { return w->load_radius > 0 ? w->load_radius : LOAD_RADIUS_DEFAULT; }
void world_set_load_radius(World *w, int radius);

/* Deterministic land spawn near the origin (avoids water and trees). */
bool world_find_spawn(const World *w, float *spawn_x, float *spawn_y, float *spawn_z);

/* Generates and meshes every chunk within LOAD_RADIUS of the given world position. */
void world_prepare_area(World *w, float center_x, float center_z);

/* Saved block edits: set them before loading chunks, or query them when saving. */
void world_set_edits(World *w, const BlockEdit *edits, int count);
const BlockEdit *world_edits(const World *w, int *count);

BlockId world_block(const World *w, int x, int y, int z);
void world_set_block(World *w, int x, int y, int z, BlockId id);
int world_top_solid_y(const World *w, int x, int z);

void world_update(World *w, float px, float pz);
void world_render_opaque(const World *w);      /* opaque + emissive + alpha-cutout */
void world_render_water(const World *w);
void world_render_transparent(const World *w); /* glass-style alpha blend */

bool world_raycast(const World *w, Vector3 origin, Vector3 dir, float max_dist, BlockRayHit *hit);

#endif
