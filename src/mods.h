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
} Mods;

/* Finds and validates mods. Returns how many are enabled. */
int mods_scan(Mods *m, const char *exe_dir, const char *game_version);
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
