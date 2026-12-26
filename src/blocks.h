#ifndef WILDLANDS_BLOCKS_H
#define WILDLANDS_BLOCKS_H

typedef enum {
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
    BLOCK_COUNT
} BlockId;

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
    TILE_COUNT
} TileId;

/* 37 tiles need a 7x7=49-cell atlas (6x6=36 would overflow by one). */
#define ATLAS_COLS 7
#define ATLAS_ROWS 7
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
int block_is_solid(int block);   /* blocks player movement */
int block_is_opaque(int block);  /* hides neighbouring faces */
int block_is_flora(int block);   /* decorative plants: no collision, broken instantly */
int block_is_light(int block);   /* emits light in the mesh lighting pass */
const char *block_name(int block);
const char *tile_name(int tile);

#define HOTBAR_SLOTS 9
extern const int BLOCK_HOTBAR[HOTBAR_SLOTS];

#endif
