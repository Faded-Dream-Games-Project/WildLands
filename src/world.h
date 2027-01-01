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

typedef struct Chunk {
    Coord key;
    uint64_t revision, mesh_token;
    size_t bytes, mesh_bytes;
    bool generating, meshing, visible, in_view;
    uint8_t links[6], exits;
    ChunkBlocks blocks;
    Mesh mesh;
    bool has_mesh;
    Mesh cutout_mesh; /* alpha-tested flora geometry */
    bool has_cutout;
    Mesh emissive_mesh; /* full-bright unlit geometry (ember ore, torches) */
    bool has_emissive;
    Mesh transparent_mesh; /* alpha-blended geometry (glass) */
    bool has_transparent;
    Mesh water_mesh;
    bool has_water;
    bool dirty;
    struct Chunk *next_hash;
} Chunk;

#define WORLD_CACHE_BYTES (192u * 1024 * 1024)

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
    BIOME_SUNFLOWER_FIELDS,
    BIOME_BIRCH_FOREST,
    BIOME_AUTUMN_FOREST,
    BIOME_DARK_FOREST,
    BIOME_BAMBOO_JUNGLE,
    BIOME_SHRUBLAND,
    BIOME_BADLANDS,
    BIOME_STONY_SHORE,
    BIOME_RIVER,
    BIOME_COLD_OCEAN,
    BIOME_WARM_OCEAN,
    BIOME_FROZEN_OCEAN,
    BIOME_DEEP_SEA,
    BIOME_CORAL_REEF,
    BIOME_MANGROVE_SWAMP,
    BIOME_SNOWY_TAIGA,
    BIOME_ICE_SPIKES,
    BIOME_TUNDRA,
    BIOME_ALPINE_PEAKS,
    BIOME_SNOWY_SLOPES,
    BIOME_HIGHLANDS,
    BIOME_VOLCANIC_WASTES,
    BIOME_BASALT_DELTA,
    BIOME_CRYSTAL_FIELDS,
    BIOME_MUSHROOM_ISLAND,
    BIOME_ENCHANTED_GROVE,
    BIOME_CORRUPTED_LANDS,
    BIOME_SKY_ISLANDS,
    BIOME_LUSH_CAVES,
    BIOME_DRIPSTONE_CAVES,
    BIOME_DEEP_DARK,
    BIOME_CRYSTAL_HOLLOWS,
    BIOME_FROZEN_CAVERNS,
    BIOME_MAGMA_CHAMBERS,
    BIOME_FORGOTTEN_CATACOMBS,
    BIOME_THE_AETHER,
    BIOME_THE_HOLLOW,
    BIOME_THE_BEYOND,
    BIOME_COUNT
} BiomeId;

typedef struct World {
    uint32_t seed;
    Coord origin; /* chunk shared by all nearby entity offsets */
    bool legacy_terrain, region_error, classic, seasons;
    int season;
    const struct RegionIndex *regions;
    Chunk **buckets, **chunks, **visible_queue;
    int visibility_capacity;
    size_t capacity, resident_bytes, byte_limit;
    uint64_t serial;
    struct Stream *stream;
    struct Fluids *fluids;
    struct Horizon *horizon;
    struct Simulation *simulation;
    double sim_time;
    int chunk_count;
    int load_radius;           /* configurable render distance */
    bool night_vision;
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
    int *edit_heads, *edit_next;
} World;

const char *biome_name(BiomeId b);
BiomeId world_biome_at(const World *w, int64_t x, int64_t z);
int terrain_height(const World *w, int64_t x, int64_t z);
bool village_cell(uint32_t seed, int64_t x, int64_t z, int64_t *vx, int64_t *vz);
bool village_hut(const World *w, int64_t village_x, int64_t village_z, int i, Coord *position);
void terrain_generate(const World *w, Chunk *c);

typedef struct BlockRayHit {
    bool hit;
    int x, y, z;    /* targeted block */
    int px, py, pz; /* empty cell in front of the targeted face */
    uint16_t state;
    float distance;
    BlockId block;  /* block id at (x, y, z), for shape-aware outlines */
} BlockRayHit;

void world_init(World *w, uint32_t seed, Texture2D atlas, const BlockModels *models);
void world_shutdown(World *w);
static inline int world_load_radius(const World *w) {
    return w->load_radius > 0 ? w->load_radius : LOAD_RADIUS_DEFAULT;
}
void world_set_load_radius(World *w, int radius);

/* Deterministic land spawn near the origin (avoids water and trees). */
bool world_find_spawn(const World *w, float *spawn_x, float *spawn_y, float *spawn_z);

/* Prewarm the collision neighborhood when entering a world or teleporting. */
void world_prepare_area(World *w, Vector3 center);
Vector3 world_rebase(World *w, Vector3 *position);

/* Saved block edits: set them before loading chunks, or query them when saving. */
bool world_set_edits(World *w, const BlockEdit *edits, int count);
const BlockEdit *world_edits(const World *w, int *count);
/* The same list without the const qualifier, for a SaveData view that
 * aliases it (nothing is written through it). */
BlockEdit *world_edit_list(World *w, int *count);

/* Absolute integer access, including unloaded edits. */
void world_invalidate(World *w, Coord key);
bool world_edit(World *w, BlockEdit edit);
BlockId world_get(const World *w, int64_t x, int64_t y, int64_t z, uint16_t *state);
/* Physics, rays and rendering share the small coordinate frame at w->origin. */
BlockId world_block(const World *w, int x, int y, int z);
bool world_loaded(const World *w, int x, int y, int z);
bool world_set_block(World *w, int x, int y, int z, BlockId id);
int world_top_solid_y(const World *w, int x, int z);

void world_update(World *w, Vector3 position, Vector3 view, Vector3 velocity, float dt);
void world_render_opaque(const World *w); /* opaque + emissive + alpha-cutout */
void world_render_water(const World *w);
void world_render_transparent(const World *w); /* glass-style alpha blend */

bool world_raycast(const World *w, Vector3 origin, Vector3 dir, float max_dist, BlockRayHit *hit);

#endif
