#include "creatures.h"

#include <stddef.h>

/* CREATURE_DEFS is defined by creatures.def at the end of this file. */

const CreatureDef *creature_def(int kind) {
    if (kind < 0 || kind >= CREATURE_KINDS) kind = CRE_SNOW_CRITTER;
    return &CREATURE_DEFS[kind];
}

int creature_biome_groups(BiomeId biome) {
    switch (biome) {
    case BIOME_PLAINS:
    case BIOME_MEADOW:
    case BIOME_SAVANNA:
    case BIOME_SUNFLOWER_FIELDS:
    case BIOME_SHRUBLAND:
        return HABITAT_GRASS;
    case BIOME_FOREST:
    case BIOME_TAIGA:
    case BIOME_BIRCH_FOREST:
    case BIOME_AUTUMN_FOREST:
    case BIOME_DARK_FOREST:
        return HABITAT_GRASS | HABITAT_FOREST;
    case BIOME_JUNGLE:
    case BIOME_SWAMP:
    case BIOME_BAMBOO_JUNGLE:
        return HABITAT_JUNGLE;
    case BIOME_SNOWY_PLAINS:
        return HABITAT_SNOWY;
    case BIOME_DESERT:
    case BIOME_BADLANDS:
        return HABITAT_DESERT;
    case BIOME_MOUNTAINS:
        return HABITAT_MOUNTAIN | HABITAT_SNOWY;
    default:
        return 0; /* ocean, beach, stony shore: no land creature spawns */
    }
}

bool creature_spawn_allowed(const CreatureDef *def, Realm realm, BiomeId biome, bool night) {
    if (!def) return false;
    int realm_bit = realm == SURFACE   ? SPAWN_SURFACE
                    : realm == AETHER  ? SPAWN_AETHER
                    : realm == HOLLOW  ? SPAWN_HOLLOW
                    : realm == BEYOND  ? SPAWN_BEYOND
                                       : 0;
    if (!(def->realms & realm_bit)) return false;
    /* Day and night only matter on the surface: the other realms have no sun. */
    if (realm == SURFACE && !(def->times & (night ? SPAWN_NIGHT : SPAWN_DAY))) return false;
    int groups = creature_biome_groups(biome);
    if (def->biomes == BIOME_ANY) return groups != 0;
    return (groups & def->biomes) != 0;
}

int creature_pick_spawn(const int *counts, Realm realm, BiomeId biome, bool night, float roll) {
    int total = 0;
    for (int k = 0; k < CREATURE_KINDS; k++) {
        const CreatureDef *def = &CREATURE_DEFS[k];
        if (!creature_spawn_allowed(def, realm, biome, night)) continue;
        if (counts && counts[k] >= def->cap) continue;
        total += def->weight;
    }
    if (total <= 0) return -1;
    if (!(roll >= 0)) roll = 0;
    if (roll >= 1) roll = .999999f;
    float pick = roll * total;
    for (int k = 0; k < CREATURE_KINDS; k++) {
        const CreatureDef *def = &CREATURE_DEFS[k];
        if (!creature_spawn_allowed(def, realm, biome, night)) continue;
        if (counts && counts[k] >= def->cap) continue;
        pick -= def->weight;
        if (pick < 0) return k;
    }
    return -1;
}

int creature_roll_drops(const CreatureDef *def, uint32_t *rng, ItemId *ids, int *counts, int max) {
    int n = 0;
    for (int d = 0; d < 2 && n < max; d++) {
        if (def->drop[d] == ITEM_NONE || def->drop_max[d] <= 0) continue;
        uint32_t r = *rng = *rng * 1664525u + 1013904223u;
        int span = def->drop_max[d] - def->drop_min[d] + 1;
        int count = def->drop_min[d] + (int)((r >> 8) % (uint32_t)span);
        if (count <= 0) continue;
        ids[n] = def->drop[d];
        counts[n] = count;
        n++;
    }
    return n;
}

CreatureFeed creature_feed_result(const CreatureDef *def, ItemId item, bool baby, bool love, float breed_cd,
                                  bool tamed) {
    if (!def || item == ITEM_NONE || baby) return FEED_NOTHING;
    if (def->tame_item != ITEM_NONE && item == def->tame_item && !tamed) return FEED_TAME;
    if (def->breed_item != ITEM_NONE && item == def->breed_item && !love && breed_cd <= 0) return FEED_BREED;
    return FEED_NOTHING;
}

float creature_growth(float seconds) {
    float g = seconds / CREATURE_GROWTH_SECONDS;
    return g < 0 ? 0 : g > 1 ? 1 : g;
}

#include "creatures.def"
