#include "blocks.h"

static const unsigned char FACE_TILES[BLOCK_COUNT][FACE_COUNT] = {
    /* AIR */          {0, 0, 0, 0, 0, 0},
    /* GRASS */        {TILE_GRASS_SIDE, TILE_GRASS_SIDE, TILE_GRASS_TOP, TILE_DIRT, TILE_GRASS_SIDE, TILE_GRASS_SIDE},
    /* DIRT */         {TILE_DIRT, TILE_DIRT, TILE_DIRT, TILE_DIRT, TILE_DIRT, TILE_DIRT},
    /* STONE */        {TILE_STONE, TILE_STONE, TILE_STONE, TILE_STONE, TILE_STONE, TILE_STONE},
    /* COBBLESTONE */  {TILE_COBBLESTONE, TILE_COBBLESTONE, TILE_COBBLESTONE, TILE_COBBLESTONE, TILE_COBBLESTONE, TILE_COBBLESTONE},
    /* SAND */         {TILE_SAND, TILE_SAND, TILE_SAND, TILE_SAND, TILE_SAND, TILE_SAND},
    /* LOG */          {TILE_LOG_SIDE, TILE_LOG_SIDE, TILE_LOG_TOP, TILE_LOG_TOP, TILE_LOG_SIDE, TILE_LOG_SIDE},
    /* LEAVES */       {TILE_LEAVES, TILE_LEAVES, TILE_LEAVES, TILE_LEAVES, TILE_LEAVES, TILE_LEAVES},
    /* PLANKS */       {TILE_PLANKS, TILE_PLANKS, TILE_PLANKS, TILE_PLANKS, TILE_PLANKS, TILE_PLANKS},
    /* SNOW */         {TILE_SNOW, TILE_SNOW, TILE_SNOW, TILE_SNOW, TILE_SNOW, TILE_SNOW},
    /* STONE_BRICKS */ {TILE_STONE_BRICKS, TILE_STONE_BRICKS, TILE_STONE_BRICKS, TILE_STONE_BRICKS, TILE_STONE_BRICKS, TILE_STONE_BRICKS},
    /* GRAVEL */       {TILE_GRAVEL, TILE_GRAVEL, TILE_GRAVEL, TILE_GRAVEL, TILE_GRAVEL, TILE_GRAVEL},
    /* BEDROCK */      {TILE_BEDROCK, TILE_BEDROCK, TILE_BEDROCK, TILE_BEDROCK, TILE_BEDROCK, TILE_BEDROCK},
    /* WATER */        {TILE_WATER, TILE_WATER, TILE_WATER, TILE_WATER, TILE_WATER, TILE_WATER}
};

static const char *BLOCK_NAMES[BLOCK_COUNT] = {
    "Air", "Grass", "Dirt", "Stone", "Cobblestone", "Sand", "Log",
    "Leaves", "Planks", "Snow", "Stone Bricks", "Gravel", "Bedrock", "Water"
};

static const char *TILE_NAMES[TILE_COUNT] = {
    "grass_top", "grass_side", "dirt", "stone", "cobblestone", "sand",
    "log_side", "log_top", "leaves", "planks", "snow", "stone_bricks",
    "gravel", "bedrock", "water"
};

const int BLOCK_HOTBAR[HOTBAR_SLOTS] = {
    BLOCK_GRASS, BLOCK_DIRT, BLOCK_STONE, BLOCK_COBBLESTONE, BLOCK_PLANKS,
    BLOCK_LOG, BLOCK_LEAVES, BLOCK_SAND, BLOCK_STONE_BRICKS
};

int block_face_tile(int block, int face) {
    if (block <= BLOCK_AIR || block >= BLOCK_COUNT) return 0;
    if (face < 0 || face >= FACE_COUNT) return 0;
    return (int)FACE_TILES[block][face];
}

int block_is_solid(int block) {
    return block != BLOCK_AIR && block != BLOCK_WATER;
}

int block_is_opaque(int block) {
    return block != BLOCK_AIR && block != BLOCK_WATER;
}

const char *block_name(int block) {
    if (block < 0 || block >= BLOCK_COUNT) return "Unknown";
    return BLOCK_NAMES[block];
}

const char *tile_name(int tile) {
    if (tile < 0 || tile >= TILE_COUNT) return "unknown";
    return TILE_NAMES[tile];
}
