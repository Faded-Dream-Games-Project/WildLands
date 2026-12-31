#ifndef WILDLANDS_BLOCKS_H
#define WILDLANDS_BLOCKS_H

#include <stdbool.h>
#include <stdint.h>

typedef uint16_t BlockId;

enum {
    BLOCK_AIR = 0,
    BLOCK_GRASS,
    BLOCK_DIRT,
    BLOCK_STONE,
    BLOCK_COBBLESTONE,
    BLOCK_SAND,
    BLOCK_LOG,
    BLOCK_LEAVES,
    BLOCK_PLANKS,
    BLOCK_SNOW,
    BLOCK_STONE_BRICKS,
    BLOCK_GRAVEL,
    BLOCK_BEDROCK,
    BLOCK_WATER,
    /* Phase 3 blocks */
    BLOCK_GRANITE,
    BLOCK_SANDSTONE,
    BLOCK_CACTUS,
    BLOCK_COAL_ORE,
    BLOCK_IRON_ORE,
    BLOCK_GOLD_ORE,
    BLOCK_GEM_ORE,
    /* Phase 3 second pass */
    BLOCK_BIRCH_LOG,
    BLOCK_BIRCH_LEAVES,
    BLOCK_RED_SAND,
    BLOCK_TERRACOTTA,
    BLOCK_MUD,
    BLOCK_CLAY,
    BLOCK_MOSS,
    BLOCK_FLOWER,
    BLOCK_TALL_GRASS,
    BLOCK_REED,
    BLOCK_COPPER_ORE,
    BLOCK_EMBER_ORE,
    BLOCK_TORCH,
    /* M4 block roster: stone families, glass, wood variants, ores, flora */
    BLOCK_MOSSY_COBBLESTONE,
    BLOCK_CRACKED_STONE_BRICKS,
    BLOCK_CHISELED_STONE_BRICKS,
    BLOCK_BRICKS,
    BLOCK_GLASS,
    BLOCK_SPRUCE_LOG,
    BLOCK_SPRUCE_LEAVES,
    BLOCK_SPRUCE_PLANKS,
    BLOCK_JUNGLE_LOG,
    BLOCK_JUNGLE_LEAVES,
    BLOCK_JUNGLE_PLANKS,
    BLOCK_ACACIA_LOG,
    BLOCK_ACACIA_LEAVES,
    BLOCK_ACACIA_PLANKS,
    BLOCK_BIRCH_PLANKS,
    BLOCK_TIN_ORE,
    BLOCK_SILVER_ORE,
    BLOCK_AZURITE_ORE,
    BLOCK_VERDITE_ORE,
    BLOCK_STARSTONE_ORE,
    BLOCK_DEAD_BUSH,
    BLOCK_FERN,
    BLOCK_RED_MUSHROOM,
    BLOCK_BROWN_MUSHROOM,
    BLOCK_YELLOW_FLOWER,
    BLOCK_BLUE_FLOWER,
    BLOCK_CRAFTING_TABLE,
    BLOCK_WOOL,
#define MATERIAL(symbol, label, file, color, family) BLOCK_##symbol,
#include "extra_blocks.def"
#undef MATERIAL
    BLOCK_COUNT
};

/* Block texture tiles, in the order they are packed into the runtime atlas. */
typedef enum {
    TILE_GRASS_TOP = 0,
    TILE_GRASS_SIDE,
    TILE_DIRT,
    TILE_STONE,
    TILE_COBBLESTONE,
    TILE_SAND,
    TILE_LOG_SIDE,
    TILE_LOG_TOP,
    TILE_LEAVES,
    TILE_PLANKS,
    TILE_SNOW,
    TILE_STONE_BRICKS,
    TILE_GRAVEL,
    TILE_BEDROCK,
    TILE_WATER,
    /* Phase 3 tiles */
    TILE_GRANITE,
    TILE_SANDSTONE,
    TILE_CACTUS_SIDE,
    TILE_CACTUS_TOP,
    TILE_COAL_ORE,
    TILE_IRON_ORE,
    TILE_GOLD_ORE,
    TILE_GEM_ORE,
    /* Phase 3 second pass */
    TILE_BIRCH_LOG_SIDE,
    TILE_BIRCH_LOG_TOP,
    TILE_BIRCH_LEAVES,
    TILE_RED_SAND,
    TILE_TERRACOTTA,
    TILE_MUD,
    TILE_CLAY,
    TILE_MOSS,
    TILE_FLOWER,
    TILE_TALL_GRASS,
    TILE_REED,
    TILE_COPPER_ORE,
    TILE_EMBER_ORE,
    TILE_TORCH,
    /* M4 tiles */
    TILE_MOSSY_COBBLESTONE,
    TILE_CRACKED_STONE_BRICKS,
    TILE_CHISELED_STONE_BRICKS,
    TILE_BRICKS,
    TILE_GLASS,
    TILE_SPRUCE_LOG_SIDE,
    TILE_SPRUCE_LOG_TOP,
    TILE_SPRUCE_LEAVES,
    TILE_SPRUCE_PLANKS,
    TILE_JUNGLE_LOG_SIDE,
    TILE_JUNGLE_LOG_TOP,
    TILE_JUNGLE_LEAVES,
    TILE_JUNGLE_PLANKS,
    TILE_ACACIA_LOG_SIDE,
    TILE_ACACIA_LOG_TOP,
    TILE_ACACIA_LEAVES,
    TILE_ACACIA_PLANKS,
    TILE_BIRCH_PLANKS,
    TILE_TIN_ORE,
    TILE_SILVER_ORE,
    TILE_AZURITE_ORE,
    TILE_VERDITE_ORE,
    TILE_STARSTONE_ORE,
    TILE_DEAD_BUSH,
    TILE_FERN,
    TILE_RED_MUSHROOM,
    TILE_BROWN_MUSHROOM,
    TILE_YELLOW_FLOWER,
    TILE_BLUE_FLOWER,
    TILE_CRAFTING_TABLE_TOP,
    TILE_CRAFTING_TABLE_SIDE,
    TILE_CRAFTING_TABLE_FRONT,
    TILE_WOOL,
#define MATERIAL(symbol, label, file, color, family) TILE_##symbol,
#include "extra_blocks.def"
#undef MATERIAL
    TILE_COUNT
} TileId;

/* The atlas has room for 144 tiles. */
#define ATLAS_COLS 12
#define ATLAS_ROWS 12
#define TILE_PX 16

/* Face order used everywhere: +X, -X, +Y (top), -Y (bottom), +Z, -Z. */
enum {
    FACE_PX = 0,
    FACE_NX,
    FACE_PY,
    FACE_NY,
    FACE_PZ,
    FACE_NZ,
    FACE_COUNT
};

int block_face_tile(int block, int face);
static inline bool block_has_water(int b) {
    return b == BLOCK_WATER || b == BLOCK_KELP || b == BLOCK_CORAL;
}
int block_is_solid(int block);       /* blocks player movement */
int block_is_opaque(int block);      /* hides neighbouring faces */
bool block_is_flora(int block);      /* decorative plants: no collision, broken instantly */
int block_is_light(int block);       /* emits light in the mesh lighting pass */
int block_is_emissive(int block);    /* rendered full-bright on the emissive pass */
int block_is_transparent(int block); /* alpha-blended on the transparent pass */
bool block_is_replaceable(int block); /* air, water and flora can be built over */
bool block_is_targetable(int block); /* visible to the block-picking ray (not air/water) */
bool block_is_log(int block);         /* any wood log block */
bool block_is_planks(int block);      /* any wooden planks block */
bool block_is_wool(int block);        /* any wool block */
bool block_is_flower(int block);      /* any small flower */
const char *block_name(int block);
const char *tile_name(int tile);
/* Name lookups used by external data files: keys are case-insensitive and
 * normalize spaces/hyphens/underscores (e.g. "Crafting Table" -> "crafting_table"). */
int block_from_key(const char *key);   /* returns BLOCK_AIR..BLOCK_COUNT-1, or -1 */
int tile_from_name(const char *name);  /* returns TILE_* id, or -1 */

#define HOTBAR_SLOTS 9
/* Legacy block hotbar kept for reference/tests; the player now uses items. */
extern const int BLOCK_HOTBAR[HOTBAR_SLOTS];

#endif
