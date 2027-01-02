#ifndef WILDLANDS_ITEMS_H
#define WILDLANDS_ITEMS_H

#include <stdbool.h>
#include <stdint.h>

#include "blocks.h"

typedef uint16_t ItemId;

/*
 * Item IDs 1..BLOCK_COUNT-1 double as placeable block items (the numeric value
 * equals the BlockId). Non-block items start at BLOCK_COUNT. This keeps every
 * block placeable while still letting items exist outside the block roster.
 * Mods append items at ITEM_COUNT and blocks (whose item form keeps the same
 * id) at MOD_BLOCK_FIRST, above every built-in item id.
 */
enum {
    ITEM_NONE = 0,
    ITEM_BLOCK_END = BLOCK_COUNT,
    ITEM_STICK = ITEM_BLOCK_END,
    ITEM_COAL,
    ITEM_COPPER_INGOT,
    ITEM_IRON_INGOT,
    ITEM_GOLD_INGOT,
    ITEM_TIN_INGOT,
    ITEM_SILVER_INGOT,
    ITEM_AZURITE,
    ITEM_VERDITE_SHARD,
    ITEM_STARSTONE_SHARD,
    ITEM_EMBER_SHARD,
    ITEM_PLANT_FIBER,
#define GEAR(n, label, icon, k, r, m) ITEM_##n,
#include "gear.def"
#undef GEAR
    ITEM_COUNT
};

/* Non-block item icons packed into the runtime item atlas. */
typedef enum ItemIcon {
    ITEM_ICON_NONE = 0,
    ITEM_ICON_STICK,
    ITEM_ICON_COAL,
    ITEM_ICON_COPPER_INGOT,
    ITEM_ICON_IRON_INGOT,
    ITEM_ICON_GOLD_INGOT,
    ITEM_ICON_TIN_INGOT,
    ITEM_ICON_SILVER_INGOT,
    ITEM_ICON_AZURITE,
    ITEM_ICON_VERDITE_SHARD,
    ITEM_ICON_STARSTONE_SHARD,
    ITEM_ICON_EMBER_SHARD,
    ITEM_ICON_PLANT_FIBER,
#define ART(n, f) ITEM_ICON_##n,
#include "workshop_icons.def"
#undef ART
    ITEM_ICON_COUNT
} ItemIcon;

#define ITEM_ATLAS_COLS 10
#define ITEM_ATLAS_ROWS 10

typedef struct ItemDef {
    const char *name;
    int max_stack;
    int icon;        /* ItemIcon for non-block items, -1 when using a block tile */
    BlockId block;   /* block placed by this item, or BLOCK_AIR */
    Tool tool;
    int tier, durability;
    Shelf shelf;
} ItemDef;
const char *item_rarity(ItemId id);

ItemDef item_def(ItemId id);
const char *item_name(ItemId id);
/* Item by name (case-insensitive) or "#id"; ITEM_NONE when unknown. */
ItemId item_from_name(const char *name);
int item_max_stack(ItemId id);
bool item_is_block(ItemId id);
BlockId item_block(ItemId id);
ItemId item_from_block(BlockId b);
int item_icon(ItemId id);

const char *item_icon_name(int icon);
int item_icon_count(void);

typedef struct ItemDrop {
    ItemId id;
    uint16_t count;
} ItemDrop;

/* What a broken block leaves behind (survival-style drops). */
ItemDrop block_drop(BlockId b);

#endif
