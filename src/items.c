#include "items.h"

#include <ctype.h>
#include <stddef.h>
#include <stdlib.h>

typedef struct NonBlockDef {
    const char *name;
    int max_stack;
    int icon;
    Tool tool;
    int tier;
} NonBlockDef;

static const NonBlockDef NON_BLOCK_ITEMS[] = {
    /* ITEM_STICK */ { "Stick", 64, ITEM_ICON_STICK },
    /* ITEM_COAL */ { "Coal", 64, ITEM_ICON_COAL },
    /* ITEM_COPPER_INGOT */ { "Copper Ingot", 64, ITEM_ICON_COPPER_INGOT },
    /* ITEM_IRON_INGOT */ { "Iron Ingot", 64, ITEM_ICON_IRON_INGOT },
    /* ITEM_GOLD_INGOT */ { "Gold Ingot", 64, ITEM_ICON_GOLD_INGOT },
    /* ITEM_TIN_INGOT */ { "Tin Ingot", 64, ITEM_ICON_TIN_INGOT },
    /* ITEM_SILVER_INGOT */ { "Silver Ingot", 64, ITEM_ICON_SILVER_INGOT },
    /* ITEM_AZURITE */ { "Azurite", 64, ITEM_ICON_AZURITE },
    /* ITEM_VERDITE_SHARD */ { "Verdite Shard", 64, ITEM_ICON_VERDITE_SHARD },
    /* ITEM_STARSTONE_SHARD */ { "Starstone Shard", 64, ITEM_ICON_STARSTONE_SHARD },
    /* ITEM_EMBER_SHARD */ { "Ember Shard", 64, ITEM_ICON_EMBER_SHARD },
    /* ITEM_PLANT_FIBER */ { "Plant Fiber", 64, ITEM_ICON_PLANT_FIBER },
#define GEAR(n, label, icon, k, r, m) { label, m, ITEM_ICON_##icon, TK_##k, r },
#include "gear.def"
#undef GEAR
};

static const char *ITEM_ICON_NAMES[ITEM_ICON_COUNT] = {
    "none",         "stick",   "coal",          "copper_ingot",    "iron_ingot",  "gold_ingot",  "tin_ingot",
    "silver_ingot", "azurite", "verdite_shard", "starstone_shard", "ember_shard", "plant_fiber",
#define ART(n, f) #f,
#include "workshop_icons.def"
#undef ART
};

ItemDef item_def(ItemId id) {
    ItemDef def = { "Unknown", 1, -1, BLOCK_AIR };
    if (id == ITEM_NONE) return def;
    if (id < ITEM_BLOCK_END) {
        def.name = block_name((int)id);
        def.max_stack = 64;
        def.icon = -1;
        def.block = (BlockId)id;
        def.shelf = block_info(id).shelf;
        return def;
    }
    size_t idx = (size_t)(id - ITEM_BLOCK_END);
    if (idx < sizeof(NON_BLOCK_ITEMS) / sizeof(NON_BLOCK_ITEMS[0])) {
        def.name = NON_BLOCK_ITEMS[idx].name;
        def.max_stack = NON_BLOCK_ITEMS[idx].max_stack;
        def.icon = NON_BLOCK_ITEMS[idx].icon;
        def.tool = NON_BLOCK_ITEMS[idx].tool;
        def.tier = NON_BLOCK_ITEMS[idx].tier;
        if (def.tier) def.durability = 32 * def.tier * def.tier;
        def.shelf = def.tier || def.tool == TK_UTILITY || def.tool == TK_BAG || def.tool == TK_BUCKET
                        ? CAT_GEAR
                        : CAT_GOODS;
        def.block = BLOCK_AIR;
    }
    return def;
}

const char *item_name(ItemId id) {
    if (id == ITEM_NONE) return "Empty";
    return item_def(id).name;
}

/* Item by name (case-insensitive) or "#id"; ITEM_NONE when unknown. */
ItemId item_from_name(const char *name) {
    if (!name || !*name) return ITEM_NONE;
    if (*name == '#') {
        int id = atoi(name + 1);
        return id > 0 && id < ITEM_COUNT ? (ItemId)id : ITEM_NONE;
    }
    for (int id = 1; id < ITEM_COUNT; id++) {
        const char *a = item_def(id).name;
        if (!a) continue;
        size_t n = 0;
        while (a[n] && name[n] && tolower((unsigned char)a[n]) == tolower((unsigned char)name[n])) n++;
        if (n && !a[n] && !name[n]) return (ItemId)id;
    }
    return ITEM_NONE;
}

int item_max_stack(ItemId id) {
    if (id == ITEM_NONE) return 0;
    return item_def(id).max_stack;
}

bool item_is_block(ItemId id) {
    return id > ITEM_NONE && id < ITEM_BLOCK_END;
}

BlockId item_block(ItemId id) {
    return item_is_block(id) ? (BlockId)id : BLOCK_AIR;
}

ItemId item_from_block(BlockId b) {
    if (b == BLOCK_AIR || b >= BLOCK_COUNT) return ITEM_NONE;
    return (ItemId)b;
}

int item_icon(ItemId id) {
    if (id == ITEM_NONE) return ITEM_ICON_NONE;
    return item_def(id).icon;
}

const char *item_icon_name(int icon) {
    if (icon <= ITEM_ICON_NONE || icon >= ITEM_ICON_COUNT) return "none";
    return ITEM_ICON_NAMES[icon];
}

int item_icon_count(void) {
    return ITEM_ICON_COUNT - 1;
}

ItemDrop block_drop(BlockId b) {
    ItemDrop d = { ITEM_NONE, 0 };
    switch (b) {
    case BLOCK_AIR:
    case BLOCK_WATER:
    case BLOCK_PORTAL:
    case BLOCK_LAVA:
    case BLOCK_BEDROCK:
        return d;
    case BLOCK_GRASS:
        d.id = BLOCK_DIRT;
        d.count = 1;
        return d;
    case BLOCK_COAL_ORE:
        d.id = ITEM_COAL;
        d.count = 1;
        return d;
    case BLOCK_COPPER_ORE:
        d.id = ITEM_COPPER_INGOT;
        d.count = 1;
        return d;
    case BLOCK_IRON_ORE:
        d.id = ITEM_IRON_INGOT;
        d.count = 1;
        return d;
    case BLOCK_GOLD_ORE:
        d.id = ITEM_GOLD_INGOT;
        d.count = 1;
        return d;
    case BLOCK_TIN_ORE:
        d.id = ITEM_TIN_INGOT;
        d.count = 1;
        return d;
    case BLOCK_SILVER_ORE:
        d.id = ITEM_SILVER_INGOT;
        d.count = 1;
        return d;
    case BLOCK_GEM_ORE:
    case BLOCK_AZURITE_ORE:
        d.id = ITEM_AZURITE;
        d.count = 1;
        return d;
    case BLOCK_VERDITE_ORE:
        d.id = ITEM_VERDITE_SHARD;
        d.count = 1;
        return d;
    case BLOCK_STARSTONE_ORE:
        d.id = ITEM_STARSTONE_SHARD;
        d.count = 1;
        return d;
    case BLOCK_EMBER_ORE:
        d.id = ITEM_EMBER_SHARD;
        d.count = 1;
        return d;
    case BLOCK_TALL_GRASS:
    case BLOCK_REED:
    case BLOCK_FERN:
        d.id = ITEM_PLANT_FIBER;
        d.count = 1;
        return d;
    case BLOCK_DEAD_BUSH:
        d.id = ITEM_STICK;
        d.count = 1;
        return d;
    default:
        d.id = item_from_block(b);
        d.count = d.id != ITEM_NONE ? 1 : 0;
        return d;
    }
}

const char *item_rarity(ItemId id) {
    int tier = item_def(id).tier;
    return tier >= 9 || id == ITEM_RELIC                         ? "Legendary"
           : tier >= 7 || id == ITEM_FOSSIL                      ? "Epic"
           : tier >= 4 || id == ITEM_DISC || id == ITEM_DISC_TWO ? "Rare"
           : tier > 1                                            ? "Uncommon"
                                                                 : "Common";
}
