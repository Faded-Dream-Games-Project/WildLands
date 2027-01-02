#include "blocks.h"

#include <ctype.h>
#include <stddef.h>
#include <string.h>

#include "mods.h"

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
#define BUILD(n,label,t,s,k,g,b) {TILE_##t,TILE_##t,TILE_##t,TILE_##t,TILE_##t,TILE_##t},
#include "build_blocks.def"
#undef BUILD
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
#define BUILD(n,label,t,s,k,g,b) label,
#include "build_blocks.def"
#undef BUILD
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
#define ART(n,f) #f,
#include "workshop_tiles.def"
#undef ART
};

const int BLOCK_HOTBAR[HOTBAR_SLOTS] = {
    BLOCK_GRASS, BLOCK_DIRT, BLOCK_STONE, BLOCK_COBBLESTONE, BLOCK_PLANKS,
    BLOCK_LOG, BLOCK_LEAVES, BLOCK_SAND, BLOCK_STONE_BRICKS
};

/* Sound material: name classes first, then the tool (an axe means wood, a
 * shovel means loose ground), stone as the fallback. */
BlockMaterial block_material(BlockId b) {
    if (b >= BLOCK_COUNT) { /* a mod block sounds like its base */
        const ModBlock *m = mods_block((int)b);
        return m ? block_material((BlockId)m->base) : MAT_STONE;
    }
    if (b <= BLOCK_AIR || b >= BLOCK_COUNT) return MAT_STONE;
    const char *n = BLOCK_NAMES[b];
    if (strstr(n, "Glass") || strstr(n, "Ice") || strstr(n, "Crystal") || strstr(n, "Quartz"))
        return MAT_GLASS;
    if (strstr(n, "Grass") || strstr(n, "Leaves") || strstr(n, "Moss") || strstr(n, "Wool") ||
        strstr(n, "Snow") || strstr(n, "Mushroom") || strstr(n, "Vine") || strstr(n, "Hay"))
        return MAT_GRASS;
    if (strstr(n, "Sand") || strstr(n, "Gravel") || strstr(n, "Clay") || strstr(n, "Dirt") ||
        strstr(n, "Mud"))
        return MAT_SAND;
    if (block_info((int)b).tool == TK_AXE) return MAT_WOOD;
    return MAT_STONE;
}

const char *block_material_name(BlockMaterial m) {
    static const char *NAMES[MAT_COUNT] = { "stone", "wood", "grass", "sand", "glass" };
    return m >= 0 && m < MAT_COUNT ? NAMES[m] : "stone";
}

int block_face_tile(int block, int face) {
    if (block <= BLOCK_AIR || face < 0 || face >= FACE_COUNT) return 0;
    if (block >= BLOCK_COUNT) {
        /* a mod block shows its base's tile (or stone when its mod is gone) */
        const ModBlock *b = mods_block(block);
        return b ? block_face_tile(b->base, face) : 0;
    }
    return (int)FACE_TILES[block][face];
}

static const BlockInfo BUILD_INFO[BLOCK_COUNT]={
#define BUILD(n,label,t,s,k,g,b) [BLOCK_##n]={SH_##s,TK_##k,CAT_##g,BLOCK_##b},
#include "build_blocks.def"
#undef BUILD
};
BlockInfo block_info(int id) {
    if (id >= BLOCK_COUNT) { /* a mod block: it reuses its base's behaviour */
        const ModBlock *b = mods_block(id);
        return b ? block_info(b->base) : BUILD_INFO[BLOCK_STONE];
    }
    if (id >= BLOCK_STONE_SLAB && id < BLOCK_COUNT) return BUILD_INFO[id];
    BlockInfo info = { SH_CUBE, TK_PICK, CAT_BUILD, BLOCK_STONE };
    if (block_is_log(id) || block_is_planks(id) || id == BLOCK_CRAFTING_TABLE || id == BLOCK_BOOKS) {
        info.tool = TK_AXE;
        info.base = BLOCK_PLANKS;
        if (block_is_log(id)) info.shape = SH_LOG;
    }
    if (id == BLOCK_CRAFTING_TABLE) info.shelf = CAT_STATION;
    if (id == BLOCK_LANTERN) info.shape = SH_CHEST;
    if (id == BLOCK_GRASS || id == BLOCK_SAND || id == BLOCK_RED_SAND || id == BLOCK_CLAY ||
        id == BLOCK_GRAVEL || id == BLOCK_SILT || id == BLOCK_DIRT || id == BLOCK_SNOW || id == BLOCK_MUD)
        info.tool = TK_SHOVEL;
    if (id == BLOCK_WOOL || id == BLOCK_LEAVES || id == BLOCK_BIRCH_LEAVES || id == BLOCK_SPRUCE_LEAVES ||
        id == BLOCK_JUNGLE_LEAVES || id == BLOCK_ACACIA_LEAVES ||
        (id >= BLOCK_AUTUMN_LEAVES && id <= BLOCK_SKY_LEAVES))
        info.tool = TK_SHEARS;
    if ((id >= BLOCK_SUNFLOWER && id <= BLOCK_WHEAT) || id == BLOCK_TALL_GRASS || id == BLOCK_FLOWER ||
        id == BLOCK_FERN)
        info.tool = TK_HOE;
    return info;
}
int block_color(int id) {
    return id >= BLOCK_WOOL_WHITE && id <= BLOCK_PANE_BLACK ? (id - BLOCK_WOOL_WHITE) / 9 : -1;
}
bool block_rail(BlockId b) {
    return b >= BLOCK_RAIL && b <= BLOCK_ACTIVATOR;
}
bool block_vehicle(BlockId b) {
    return b >= BLOCK_CART && b <= BLOCK_RAFT;
}
bool block_door(BlockId b) {
    Shape s = block_info(b).shape;
    return s == SH_GATE || s == SH_DOOR || s == SH_HATCH || s == SH_BRIDGE;
}
bool block_container(BlockId b) {
    return (b >= BLOCK_CHEST && b <= BLOCK_SAFE) || b == BLOCK_ITEM_FRAME || b == BLOCK_DISPENSER ||
           b == BLOCK_DROPPER || b == BLOCK_HOPPER || (b >= BLOCK_CHEST_CART && b <= BLOCK_HOPPER_CART) ||
           (b >= BLOCK_CHUTE && b <= BLOCK_TERMINAL) || b == BLOCK_BELT || b == BLOCK_GRAVESTONE;
}
bool block_device(BlockId b) {
    if (b < BLOCK_STONE_SLAB || b >= BLOCK_COUNT) return false;
    Shelf g = BUILD_INFO[b].shelf;
    return g == CAT_RUNE || g == CAT_TRANSIT || block_door(b) || g == CAT_FARM || b == BLOCK_BEACON ||
           b == BLOCK_SPAWNER;
}
bool block_bright(BlockId b, uint16_t state) {
    return block_is_light(b) ||
           ((state & ST_POWER) && (b == BLOCK_LAMP || b == BLOCK_RUNE_DUST || b == BLOCK_POWER_RAIL));
}
bool block_is_flora(int block) {
    if ((block >= BLOCK_SUNFLOWER && block <= BLOCK_WHEAT) || block == BLOCK_DRIPSTONE) return true;
    switch (block) {
    case BLOCK_FLOWER:
    case BLOCK_TALL_GRASS:
    case BLOCK_REED:
    case BLOCK_DEAD_BUSH:
    case BLOCK_FERN:
    case BLOCK_RED_MUSHROOM:
    case BLOCK_BROWN_MUSHROOM:
    case BLOCK_YELLOW_FLOWER:
    case BLOCK_BLUE_FLOWER: return true;
    default: return false;
    }
}

int block_is_solid(int block) {
    /* Flora and torches do not block movement; water does not either. */
    if (block == BLOCK_AIR || block == BLOCK_WATER || block == BLOCK_LAVA || block == BLOCK_PORTAL ||
        block == BLOCK_TORCH)
        return 0;
    Shape sh = block_info(block).shape;
    if (block_is_flora(block) || sh == SH_CROP || sh == SH_LADDER || sh == SH_WIRE || sh == SH_TRIP ||
        sh == SH_BUTTON || sh == SH_LEVER || sh == SH_RAIL || sh == SH_PLATE || sh == SH_CARPET ||
        sh == SH_BANNER || sh == SH_CANDLE || sh == SH_FRAME || sh == SH_SIGN)
        return 0;
    return 1;
}

int block_is_opaque(int block) {
    if (block_is_transparent(block) ||
        (block_info(block).shape != SH_CUBE && block_info(block).shape != SH_LOG))
        return 0;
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
    case BLOCK_TORCH: return 0;
    default: return block_is_flora(block) ? 0 : 1;
    }
}

int block_is_light(int block) {
    return block == BLOCK_CAMPFIRE || block == BLOCK_BEACON || block_info(block).shape == SH_CANDLE ||
           block == BLOCK_TORCH || block == BLOCK_LANTERN || block == BLOCK_PORTAL ||
           block == BLOCK_CRYSTAL || block == BLOCK_LAVA || block == BLOCK_EMBER_ORE ||
           block == BLOCK_VOLTAIC_ORE || block == BLOCK_SKY_FLOWER;
}

bool block_is_ladder(int block) { return block_info(block).shape == SH_LADDER; }

int block_is_emissive(int block) {
    /* Full-bright geometry rendered on the unlit emissive pass. */
    return block_is_light(block);
}

int block_is_transparent(int block) {
    if (block >= BLOCK_STONE_BRICK_SLAB && block < BLOCK_COUNT) {
        int base = BUILD_INFO[block].base;
        if (base == BLOCK_ICE || (block_color(base) >= 0 && (base - BLOCK_WOOL_WHITE) % 9 == 2)) return true;
    }
    return block == BLOCK_GLASS || block == BLOCK_ICE ||
           (block >= BLOCK_GLASS_SLAB && block <= BLOCK_GLASS_PLATE) || block == BLOCK_GLASS_PANE ||
           (block_color(block) >= 0 &&
            ((block - BLOCK_WOOL_WHITE) % 9 == 2 || (block - BLOCK_WOOL_WHITE) % 9 == 8));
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
    case BLOCK_ACACIA_LOG: return true;
    default: return false;
    }
}

bool block_is_planks(int block) {
    switch (block) {
    case BLOCK_PLANKS:
    case BLOCK_SPRUCE_PLANKS:
    case BLOCK_JUNGLE_PLANKS:
    case BLOCK_ACACIA_PLANKS:
    case BLOCK_BIRCH_PLANKS: return true;
    default: return false;
    }
}

bool block_is_wool(int block) {
    return block == BLOCK_WOOL || (block_color(block) >= 0 && (block - BLOCK_WOOL_WHITE) % 9 == 0);
}

bool block_is_flower(int block) {
    return block == BLOCK_FLOWER || block == BLOCK_YELLOW_FLOWER || block == BLOCK_BLUE_FLOWER;
}

const char *block_name(int block) {
    if (block >= BLOCK_COUNT) { /* a mod block, or one whose mod is gone */
        const ModBlock *b = mods_block(block);
        return b ? b->label : "Missing block";
    }
    if (block < 0) return "Unknown";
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
    /* a mod block key names the block appended after the built-ins */
    const Mods *mods = mods_active();
    for (int i = 0; mods && i < mods->block_count; i++) {
        char have[64];
        normalize_key(mods->blocks[i].key, have, sizeof have);
        if (strcmp(want, have) == 0) return MOD_BLOCK_FIRST + i;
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
