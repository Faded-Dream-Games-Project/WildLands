#include "blocks.h"

#include <ctype.h>
#include <stddef.h>
#include <string.h>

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
    /* TORCH */       {TILE_TORCH, TILE_TORCH, TILE_TORCH, TILE_TORCH, TILE_TORCH, TILE_TORCH},
    /* MOSSY_COBBLESTONE */ {TILE_MOSSY_COBBLESTONE, TILE_MOSSY_COBBLESTONE, TILE_MOSSY_COBBLESTONE, TILE_MOSSY_COBBLESTONE, TILE_MOSSY_COBBLESTONE, TILE_MOSSY_COBBLESTONE},
    /* CRACKED_STONE_BRICKS */ {TILE_CRACKED_STONE_BRICKS, TILE_CRACKED_STONE_BRICKS, TILE_CRACKED_STONE_BRICKS, TILE_CRACKED_STONE_BRICKS, TILE_CRACKED_STONE_BRICKS, TILE_CRACKED_STONE_BRICKS},
    /* CHISELED_STONE_BRICKS */ {TILE_CHISELED_STONE_BRICKS, TILE_CHISELED_STONE_BRICKS, TILE_CHISELED_STONE_BRICKS, TILE_CHISELED_STONE_BRICKS, TILE_CHISELED_STONE_BRICKS, TILE_CHISELED_STONE_BRICKS},
    /* BRICKS */      {TILE_BRICKS, TILE_BRICKS, TILE_BRICKS, TILE_BRICKS, TILE_BRICKS, TILE_BRICKS},
    /* GLASS */       {TILE_GLASS, TILE_GLASS, TILE_GLASS, TILE_GLASS, TILE_GLASS, TILE_GLASS},
    /* SPRUCE_LOG */  {TILE_SPRUCE_LOG_SIDE, TILE_SPRUCE_LOG_SIDE, TILE_SPRUCE_LOG_TOP, TILE_SPRUCE_LOG_TOP, TILE_SPRUCE_LOG_SIDE, TILE_SPRUCE_LOG_SIDE},
    /* SPRUCE_LEAVES */ {TILE_SPRUCE_LEAVES, TILE_SPRUCE_LEAVES, TILE_SPRUCE_LEAVES, TILE_SPRUCE_LEAVES, TILE_SPRUCE_LEAVES, TILE_SPRUCE_LEAVES},
    /* SPRUCE_PLANKS */ {TILE_SPRUCE_PLANKS, TILE_SPRUCE_PLANKS, TILE_SPRUCE_PLANKS, TILE_SPRUCE_PLANKS, TILE_SPRUCE_PLANKS, TILE_SPRUCE_PLANKS},
    /* JUNGLE_LOG */  {TILE_JUNGLE_LOG_SIDE, TILE_JUNGLE_LOG_SIDE, TILE_JUNGLE_LOG_TOP, TILE_JUNGLE_LOG_TOP, TILE_JUNGLE_LOG_SIDE, TILE_JUNGLE_LOG_SIDE},
    /* JUNGLE_LEAVES */ {TILE_JUNGLE_LEAVES, TILE_JUNGLE_LEAVES, TILE_JUNGLE_LEAVES, TILE_JUNGLE_LEAVES, TILE_JUNGLE_LEAVES, TILE_JUNGLE_LEAVES},
    /* JUNGLE_PLANKS */ {TILE_JUNGLE_PLANKS, TILE_JUNGLE_PLANKS, TILE_JUNGLE_PLANKS, TILE_JUNGLE_PLANKS, TILE_JUNGLE_PLANKS, TILE_JUNGLE_PLANKS},
    /* ACACIA_LOG */  {TILE_ACACIA_LOG_SIDE, TILE_ACACIA_LOG_SIDE, TILE_ACACIA_LOG_TOP, TILE_ACACIA_LOG_TOP, TILE_ACACIA_LOG_SIDE, TILE_ACACIA_LOG_SIDE},
    /* ACACIA_LEAVES */ {TILE_ACACIA_LEAVES, TILE_ACACIA_LEAVES, TILE_ACACIA_LEAVES, TILE_ACACIA_LEAVES, TILE_ACACIA_LEAVES, TILE_ACACIA_LEAVES},
    /* ACACIA_PLANKS */ {TILE_ACACIA_PLANKS, TILE_ACACIA_PLANKS, TILE_ACACIA_PLANKS, TILE_ACACIA_PLANKS, TILE_ACACIA_PLANKS, TILE_ACACIA_PLANKS},
    /* BIRCH_PLANKS */ {TILE_BIRCH_PLANKS, TILE_BIRCH_PLANKS, TILE_BIRCH_PLANKS, TILE_BIRCH_PLANKS, TILE_BIRCH_PLANKS, TILE_BIRCH_PLANKS},
    /* TIN_ORE */     {TILE_TIN_ORE, TILE_TIN_ORE, TILE_TIN_ORE, TILE_TIN_ORE, TILE_TIN_ORE, TILE_TIN_ORE},
    /* SILVER_ORE */  {TILE_SILVER_ORE, TILE_SILVER_ORE, TILE_SILVER_ORE, TILE_SILVER_ORE, TILE_SILVER_ORE, TILE_SILVER_ORE},
    /* AZURITE_ORE */ {TILE_AZURITE_ORE, TILE_AZURITE_ORE, TILE_AZURITE_ORE, TILE_AZURITE_ORE, TILE_AZURITE_ORE, TILE_AZURITE_ORE},
    /* VERDITE_ORE */ {TILE_VERDITE_ORE, TILE_VERDITE_ORE, TILE_VERDITE_ORE, TILE_VERDITE_ORE, TILE_VERDITE_ORE, TILE_VERDITE_ORE},
    /* STARSTONE_ORE */ {TILE_STARSTONE_ORE, TILE_STARSTONE_ORE, TILE_STARSTONE_ORE, TILE_STARSTONE_ORE, TILE_STARSTONE_ORE, TILE_STARSTONE_ORE},
    /* DEAD_BUSH */   {TILE_DEAD_BUSH, TILE_DEAD_BUSH, TILE_DEAD_BUSH, TILE_DEAD_BUSH, TILE_DEAD_BUSH, TILE_DEAD_BUSH},
    /* FERN */        {TILE_FERN, TILE_FERN, TILE_FERN, TILE_FERN, TILE_FERN, TILE_FERN},
    /* RED_MUSHROOM */ {TILE_RED_MUSHROOM, TILE_RED_MUSHROOM, TILE_RED_MUSHROOM, TILE_RED_MUSHROOM, TILE_RED_MUSHROOM, TILE_RED_MUSHROOM},
    /* BROWN_MUSHROOM */ {TILE_BROWN_MUSHROOM, TILE_BROWN_MUSHROOM, TILE_BROWN_MUSHROOM, TILE_BROWN_MUSHROOM, TILE_BROWN_MUSHROOM, TILE_BROWN_MUSHROOM},
    /* YELLOW_FLOWER */ {TILE_YELLOW_FLOWER, TILE_YELLOW_FLOWER, TILE_YELLOW_FLOWER, TILE_YELLOW_FLOWER, TILE_YELLOW_FLOWER, TILE_YELLOW_FLOWER},
    /* BLUE_FLOWER */ {TILE_BLUE_FLOWER, TILE_BLUE_FLOWER, TILE_BLUE_FLOWER, TILE_BLUE_FLOWER, TILE_BLUE_FLOWER, TILE_BLUE_FLOWER},
    /* CRAFTING_TABLE */ {TILE_CRAFTING_TABLE_SIDE, TILE_CRAFTING_TABLE_SIDE, TILE_CRAFTING_TABLE_TOP, TILE_CRAFTING_TABLE_SIDE, TILE_CRAFTING_TABLE_FRONT, TILE_CRAFTING_TABLE_FRONT},
    /* WOOL */        {TILE_WOOL, TILE_WOOL, TILE_WOOL, TILE_WOOL, TILE_WOOL, TILE_WOOL},
#define MATERIAL(symbol, label, file, color, family)                                                         \
    { TILE_##symbol, TILE_##symbol, TILE_##symbol, TILE_##symbol, TILE_##symbol, TILE_##symbol },
#include "extra_blocks.def"
#undef MATERIAL
};

static const char *BLOCK_NAMES[BLOCK_COUNT] = {
    "Air", "Grass", "Dirt", "Stone", "Cobblestone", "Sand", "Log",
    "Leaves", "Planks", "Snow", "Stone Bricks", "Gravel", "Bedrock", "Water",
    "Granite", "Sandstone", "Cactus", "Coal Ore", "Iron Ore", "Gold Ore", "Gemstone Ore",
    "Birch Log", "Birch Leaves", "Red Sand", "Terracotta", "Mud", "Clay", "Moss",
    "Flower", "Tall Grass", "Reed", "Copper Ore", "Ember Ore", "Torch",
    "Mossy Cobblestone", "Cracked Stone Bricks", "Chiseled Stone Bricks", "Bricks",
    "Glass", "Spruce Log", "Spruce Leaves", "Spruce Planks",
    "Jungle Log", "Jungle Leaves", "Jungle Planks",
    "Acacia Log", "Acacia Leaves", "Acacia Planks", "Birch Planks",
    "Tin Ore", "Silver Ore", "Azurite Ore", "Verdite Ore", "Starstone Ore",
    "Dead Bush", "Fern", "Red Mushroom", "Brown Mushroom",
    "Yellow Flower", "Blue Flower", "Crafting Table", "Wool",
#define MATERIAL(symbol, label, file, color, family) label,
#include "extra_blocks.def"
#undef MATERIAL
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
    "copper_ore", "ember_ore", "torch",
    "mossy_cobblestone", "cracked_stone_bricks", "chiseled_stone_bricks",
    "bricks", "glass",
    "spruce_log_side", "spruce_log_top", "spruce_leaves", "spruce_planks",
    "jungle_log_side", "jungle_log_top", "jungle_leaves", "jungle_planks",
    "acacia_log_side", "acacia_log_top", "acacia_leaves", "acacia_planks",
    "birch_planks",
    "tin_ore", "silver_ore", "azurite_ore", "verdite_ore", "starstone_ore",
    "dead_bush", "fern", "red_mushroom", "brown_mushroom",
    "yellow_flower", "blue_flower",
    "crafting_table_top", "crafting_table_side", "crafting_table_front", "wool",
#define MATERIAL(symbol, label, file, color, family) #file,
#include "extra_blocks.def"
#undef MATERIAL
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

bool block_is_flora(int block) {
    if ((block >= BLOCK_SUNFLOWER && block < BLOCK_COUNT) || block == BLOCK_DRIPSTONE) return true;
    switch (block) {
    case BLOCK_FLOWER:
    case BLOCK_TALL_GRASS:
    case BLOCK_REED:
    case BLOCK_DEAD_BUSH:
    case BLOCK_FERN:
    case BLOCK_RED_MUSHROOM:
    case BLOCK_BROWN_MUSHROOM:
    case BLOCK_YELLOW_FLOWER:
    case BLOCK_BLUE_FLOWER:
        return true;
    default:
        return false;
    }
}

int block_is_solid(int block) {
    /* Flora and torches do not block movement; water does not either. */
    if (block == BLOCK_AIR || block == BLOCK_WATER || block == BLOCK_LAVA || block == BLOCK_PORTAL ||
        block == BLOCK_TORCH)
        return 0;
    if (block_is_flora(block)) return 0;
    return 1;
}

int block_is_opaque(int block) {
    /* Non-opaque blocks let neighbouring faces show through them. */
    switch (block) {
    case BLOCK_AIR:
    case BLOCK_WATER:
    case BLOCK_LAVA:
    case BLOCK_ICE:
    case BLOCK_PORTAL:
    case BLOCK_SKY_LEAVES:
    case BLOCK_DARK_LEAVES:
    case BLOCK_AUTUMN_LEAVES:
    case BLOCK_FRUIT_LEAVES:
    case BLOCK_BLOSSOM:
    case BLOCK_LEAVES:
    case BLOCK_BIRCH_LEAVES:
    case BLOCK_SPRUCE_LEAVES:
    case BLOCK_JUNGLE_LEAVES:
    case BLOCK_ACACIA_LEAVES:
    case BLOCK_CACTUS:
    case BLOCK_GLASS:
    case BLOCK_TORCH:
        return 0;
    default:
        return block_is_flora(block) ? 0 : 1;
    }
}

int block_is_light(int block) {
    return block == BLOCK_TORCH || block == BLOCK_LANTERN || block == BLOCK_PORTAL ||
           block == BLOCK_CRYSTAL || block == BLOCK_LAVA || block == BLOCK_EMBER_ORE ||
           block == BLOCK_VOLTAIC_ORE || block == BLOCK_SKY_FLOWER;
}

int block_is_emissive(int block) {
    /* Full-bright geometry rendered on the unlit emissive pass. */
    return block_is_light(block);
}

int block_is_transparent(int block) {
    /* Solid blocks that alpha-blend on the transparent pass. */
    return block == BLOCK_GLASS || block == BLOCK_ICE;
}

bool block_is_replaceable(int block) {
    return block == BLOCK_AIR || block == BLOCK_WATER || block == BLOCK_LAVA || block_is_flora(block);
}

bool block_is_targetable(int block) {
    return block != BLOCK_AIR && block != BLOCK_WATER && block != BLOCK_LAVA;
}

bool block_is_log(int block) {
    switch (block) {
    case BLOCK_LOG:
    case BLOCK_BIRCH_LOG:
    case BLOCK_SPRUCE_LOG:
    case BLOCK_JUNGLE_LOG:
    case BLOCK_ACACIA_LOG:
        return true;
    default:
        return false;
    }
}

bool block_is_planks(int block) {
    switch (block) {
    case BLOCK_PLANKS:
    case BLOCK_SPRUCE_PLANKS:
    case BLOCK_JUNGLE_PLANKS:
    case BLOCK_ACACIA_PLANKS:
    case BLOCK_BIRCH_PLANKS:
        return true;
    default:
        return false;
    }
}

bool block_is_wool(int block) {
    return block == BLOCK_WOOL;
}

bool block_is_flower(int block) {
    return block == BLOCK_FLOWER || block == BLOCK_YELLOW_FLOWER || block == BLOCK_BLUE_FLOWER;
}

const char *block_name(int block) {
    if (block < 0 || block >= BLOCK_COUNT) return "Unknown";
    return BLOCK_NAMES[block];
}

const char *tile_name(int tile) {
    if (tile < 0 || tile >= TILE_COUNT) return "unknown";
    return TILE_NAMES[tile];
}

static void normalize_key(const char *src, char *dst, size_t dst_size) {
    size_t j = 0;
    bool pending_sep = false;
    if (!dst || dst_size == 0) return;
    for (; src && *src; src++) {
        unsigned char c = (unsigned char)*src;
        if (isalnum(c)) {
            if (pending_sep && j > 0 && j + 1 < dst_size) dst[j++] = '_';
            pending_sep = false;
            if (j + 1 < dst_size) dst[j++] = (char)tolower(c);
        } else if (j > 0) {
            pending_sep = true;
        }
    }
    dst[j] = '\0';
}

int block_from_key(const char *key) {
    char want[64];
    normalize_key(key, want, sizeof want);
    if (want[0] == '\0') return -1;
    for (int i = 0; i < BLOCK_COUNT; i++) {
        char have[64];
        normalize_key(BLOCK_NAMES[i], have, sizeof have);
        if (strcmp(want, have) == 0) return i;
    }
    return -1;
}

int tile_from_name(const char *name) {
    char want[64];
    normalize_key(name, want, sizeof want);
    if (want[0] == '\0') return -1;
    for (int i = 0; i < TILE_COUNT; i++) {
        char have[64];
        normalize_key(TILE_NAMES[i], have, sizeof have);
        if (strcmp(want, have) == 0) return i;
    }
    return -1;
}
