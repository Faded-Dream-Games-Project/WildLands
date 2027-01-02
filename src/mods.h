#ifndef WILDLANDS_MODS_H
#define WILDLANDS_MODS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "items.h"

/*
 * Mods: folders under <exe_dir>/mods/<id>/ with a manifest.txt (id, name,
 * version, game_version, depends). Enabled mods act as resource packs
 * (their textures/, models/, audio/, lang/ folders override the game's
 * assets, in load order) and may carry data packs (data/dialogue.txt,
 * data/loot.txt, data/recipes.txt). Everything is read at runtime.
 */

#define MODS_MAX 16
#define MOD_LOOT_RULES 32
#define MOD_RECIPES 32
#define MOD_DIALOGUE_LINES 48
#define MOD_BLOCKS 32
#define MOD_ITEMS 32
#define MOD_EVENTS 32

/* Mod blocks' ids start above every item id, so a mod block's item form keeps
 * the "item id == block id" rule without colliding with gear or mod items. */
#define MOD_BLOCK_FIRST (ITEM_COUNT + MOD_ITEMS)

typedef struct Mod {
    char id[32], name[64], version[16], game_version[16], depends[96], path[1400];
    char problem[96]; /* why the mod is not loaded, or empty */
} Mod;

typedef struct LootRule {
    int kind;   /* CreatureKind */
    ItemId item;
    int min, max;
} LootRule;

typedef struct ModRecipe {
    char name[48];
    uint8_t w, h;
    uint16_t pattern[9];
    ItemId output;
    uint8_t count;
} ModRecipe;

typedef struct ModBlock {
    char key[32], label[48];
    int base; /* the built-in block whose shape, tool and tile it reuses */
    char origin[32]; /* the mod's name, shown in the catalog */
} ModBlock;

typedef struct ModItem {
    char key[32], label[48];
    int base, stack; /* the built-in item whose icon and kind it reuses */
    char origin[32]; /* the mod's name, shown in the catalog */
} ModItem;

typedef struct ModEvent {
    char event[12], match[32]; /* defeat or trade; a name, or * for any */
    uint16_t item;             /* the gift */
    int count;
    char say[80];              /* a line to show when it fires */
} ModEvent;

typedef struct Mods {
    Mod items[MODS_MAX];
    int count;
    char base_root[1400];
    /* Data packs of all enabled mods, merged. */
    char dialogue[3][MOD_DIALOGUE_LINES][96]; /* per villager profession */
    int dialogue_count[3];
    LootRule loot[MOD_LOOT_RULES];
    int loot_count;
    ModRecipe recipes[MOD_RECIPES];
    int recipe_count;
    ModBlock blocks[MOD_BLOCKS]; /* runtime-added blocks, ids from MOD_BLOCK_FIRST */
    int block_count;
    ModItem mod_items[MOD_ITEMS]; /* runtime-added items, ids from ITEM_COUNT */
    int item_count;
    ModEvent events[MOD_EVENTS];
    int event_count;
} Mods;

/* Finds and validates mods; ids in the comma-separated `disabled` list are
 * listed but skipped. Returns how many are enabled. */
int mods_scan(Mods *m, const char *exe_dir, const char *game_version, const char *disabled);
/* Runtime-added content of the enabled mods (NULL when out of range). */
const ModBlock *mods_block(int block); /* id = MOD_BLOCK_FIRST + i */
const ModItem *mods_item(ItemId id);   /* id = ITEM_COUNT + i */
/* The first event rule matching (event, match) — match "*" fires on anything:
 * its gift and its line. Returns false when nothing matches. */
bool mods_event(const char *event, const char *match, ItemId *item, int *count, char *say, size_t say_size);
/* Toggles a mod id in a comma-separated disabled list, in place. */
void mods_toggle(char *disabled, size_t size, const char *id);
/* True when the id appears in the comma-separated disabled list. */
bool mods_disabled(const char *list, const char *id);
const Mods *mods_active(void);
/* True when the mod is loaded (no problem). */
bool mods_enabled(const Mod *mod);
/* Resolves a path relative to the assets folder through the enabled mods
 * (first match wins) and falls back to the base assets. Returns false when
 * neither has the file. */
bool mods_resolve(const Mods *m, const char *relative, char *out, size_t size);
/* Resolves a formatted path relative to the assets folder (printf format)
 * through the enabled mods; when no mod has it, the path under root (the
 * game's assets folder) is returned, so loaders never depend on the scan
 * order. Returns a static buffer: use the path at once. */
const char *mods_asset_under(const char *root, const char *fmt, ...);
/* Loads every enabled mod's data packs. Returns the number of files read. */
int mods_load_data(Mods *m);
#endif
