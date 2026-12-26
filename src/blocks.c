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
    /* WATER */        {TILE_WATER, TILE_WATER, TILE_WATER, TILE_WATER, TILE_WATER, TILE_WATER},
    /* GRANITE */      {TILE_GRANITE, TILE_GRANITE, TILE_GRANITE, TILE_GRANITE, TILE_GRANITE, TILE_GRANITE},
    /* SANDSTONE */    {TILE_SANDSTONE, TILE_SANDSTONE, TILE_SANDSTONE, TILE_SANDSTONE, TILE_SANDSTONE, TILE_SANDSTONE},
    /* CACTUS */       {TILE_CACTUS_SIDE, TILE_CACTUS_SIDE, TILE_CACTUS_TOP, TILE_CACTUS_TOP, TILE_CACTUS_SIDE, TILE_CACTUS_SIDE},
    /* COAL_ORE */     {TILE_COAL_ORE, TILE_COAL_ORE, TILE_COAL_ORE, TILE_COAL_ORE, TILE_COAL_ORE, TILE_COAL_ORE},
    /* IRON_ORE */     {TILE_IRON_ORE, TILE_IRON_ORE, TILE_IRON_ORE, TILE_IRON_ORE, TILE_IRON_ORE, TILE_IRON_ORE},
    /* GOLD_ORE */     {TILE_GOLD_ORE, TILE_GOLD_ORE, TILE_GOLD_ORE, TILE_GOLD_ORE, TILE_GOLD_ORE, TILE_GOLD_ORE},
    /* GEM_ORE */      {TILE_GEM_ORE, TILE_GEM_ORE, TILE_GEM_ORE, TILE_GEM_ORE, TILE_GEM_ORE, TILE_GEM_ORE},
    /* BIRCH_LOG */   {TILE_BIRCH_LOG_SIDE, TILE_BIRCH_LOG_SIDE, TILE_BIRCH_LOG_TOP, TILE_BIRCH_LOG_TOP, TILE_BIRCH_LOG_SIDE, TILE_BIRCH_LOG_SIDE},
    /* BIRCH_LEAVES */{TILE_BIRCH_LEAVES, TILE_BIRCH_LEAVES, TILE_BIRCH_LEAVES, TILE_BIRCH_LEAVES, TILE_BIRCH_LEAVES, TILE_BIRCH_LEAVES},
    /* RED_SAND */    {TILE_RED_SAND, TILE_RED_SAND, TILE_RED_SAND, TILE_RED_SAND, TILE_RED_SAND, TILE_RED_SAND},
    /* TERRACOTTA */  {TILE_TERRACOTTA, TILE_TERRACOTTA, TILE_TERRACOTTA, TILE_TERRACOTTA, TILE_TERRACOTTA, TILE_TERRACOTTA},
    /* MUD */         {TILE_MUD, TILE_MUD, TILE_MUD, TILE_MUD, TILE_MUD, TILE_MUD},
    /* CLAY */        {TILE_CLAY, TILE_CLAY, TILE_CLAY, TILE_CLAY, TILE_CLAY, TILE_CLAY},
    /* MOSS */        {TILE_MOSS, TILE_MOSS, TILE_MOSS, TILE_MOSS, TILE_MOSS, TILE_MOSS},
    /* FLOWER */      {TILE_FLOWER, TILE_FLOWER, TILE_FLOWER, TILE_FLOWER, TILE_FLOWER, TILE_FLOWER},
    /* TALL_GRASS */  {TILE_TALL_GRASS, TILE_TALL_GRASS, TILE_TALL_GRASS, TILE_TALL_GRASS, TILE_TALL_GRASS, TILE_TALL_GRASS},
    /* REED */        {TILE_REED, TILE_REED, TILE_REED, TILE_REED, TILE_REED, TILE_REED},
    /* COPPER_ORE */  {TILE_COPPER_ORE, TILE_COPPER_ORE, TILE_COPPER_ORE, TILE_COPPER_ORE, TILE_COPPER_ORE, TILE_COPPER_ORE},
    /* EMBER_ORE */   {TILE_EMBER_ORE, TILE_EMBER_ORE, TILE_EMBER_ORE, TILE_EMBER_ORE, TILE_EMBER_ORE, TILE_EMBER_ORE},
    /* TORCH */       {TILE_TORCH, TILE_TORCH, TILE_TORCH, TILE_TORCH, TILE_TORCH, TILE_TORCH}
};

static const char *BLOCK_NAMES[BLOCK_COUNT] = {
    "Air", "Grass", "Dirt", "Stone", "Cobblestone", "Sand", "Log",
    "Leaves", "Planks", "Snow", "Stone Bricks", "Gravel", "Bedrock", "Water",
    "Granite", "Sandstone", "Cactus", "Coal Ore", "Iron Ore", "Gold Ore", "Gemstone Ore",
    "Birch Log", "Birch Leaves", "Red Sand", "Terracotta", "Mud", "Clay", "Moss",
    "Flower", "Tall Grass", "Reed", "Copper Ore", "Ember Ore", "Torch"
};

static const char *TILE_NAMES[TILE_COUNT] = {
    "grass_top", "grass_side", "dirt", "stone", "cobblestone", "sand",
    "log_side", "log_top", "leaves", "planks", "snow", "stone_bricks",
    "gravel", "bedrock", "water",
    "granite", "sandstone", "cactus_side", "cactus_top",
    "coal_ore", "iron_ore", "gold_ore", "gem_ore",
    "birch_log_side", "birch_log_top", "birch_leaves",
    "red_sand", "terracotta", "mud", "clay", "moss",
    "flower", "tall_grass", "reed",
    "copper_ore", "ember_ore", "torch"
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
    /* Flora and torches do not block movement; water does not either. */
    switch (block) {
    case BLOCK_AIR:
    case BLOCK_WATER:
    case BLOCK_FLOWER:
    case BLOCK_TALL_GRASS:
    case BLOCK_REED:
    case BLOCK_TORCH:
        return 0;
    default:
        return 1;
    }
}

int block_is_opaque(int block) {
    /* Non-opaque blocks let neighbouring faces show through them. */
    switch (block) {
    case BLOCK_AIR:
    case BLOCK_WATER:
    case BLOCK_LEAVES:
    case BLOCK_BIRCH_LEAVES:
    case BLOCK_CACTUS:
    case BLOCK_FLOWER:
    case BLOCK_TALL_GRASS:
    case BLOCK_REED:
    case BLOCK_TORCH:
        return 0;
    default:
        return 1;
    }
}

int block_is_flora(int block) {
    switch (block) {
    case BLOCK_FLOWER:
    case BLOCK_TALL_GRASS:
    case BLOCK_REED:
        return 1;
    default:
        return 0;
    }
}

int block_is_light(int block) {
    return block == BLOCK_TORCH;
}

const char *block_name(int block) {
    if (block < 0 || block >= BLOCK_COUNT) return "Unknown";
    return BLOCK_NAMES[block];
}

const char *tile_name(int tile) {
    if (tile < 0 || tile >= TILE_COUNT) return "unknown";
    return TILE_NAMES[tile];
}
