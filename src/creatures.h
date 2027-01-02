#ifndef WILDLANDS_CREATURES_H
#define WILDLANDS_CREATURES_H

#include <stdbool.h>
#include <stdint.h>

#include "creature_record.h"
#include "items.h"
#include "world.h"
#include "ecology.h" /* after world.h: it uses BiomeId and World */

/*
 * Creature roster. Every kind of creature in the game is one row of the
 * table in creatures.def: how it looks (rig model), how tough and fast it
 * is, where and when it spawns, what it drops and how it can be fed.
 * Pure data and rules: no raylib, no world access beyond the biome enum.
 */

#define CREATURE_LIST              \
    CREATURE(SNOW_CRITTER, 0)      \
    CREATURE(BLOSSOM_CRITTER, 1)   \
    CREATURE(AETHER_MOTH, 2)       \
    CREATURE(HOLLOW_STALKER, 3)    \
    CREATURE(SHEEP, 4)             \
    CREATURE(PIG, 5)               \
    CREATURE(COW, 6)               \
    CREATURE(CHICKEN, 7)           \
    CREATURE(RABBIT, 8)            \
    CREATURE(WOLF, 9)              \
    CREATURE(HORSE, 10)            \
    CREATURE(CAVE_CRAWLER, 11)     \
    CREATURE(BONE_ARCHER, 12)     \
    CREATURE(VILLAGER, 13)        \
    CREATURE(GUARD, 14)            \
    CREATURE(HOLLOW_WARDEN, 15)    /* NPCs (13, 14) never spawn wild; the Warden wakes in its arena */ \
    CREATURE(GOAT, 16)             \
    CREATURE(DEER, 17)             \
    CREATURE(FOX, 18)              /* S5 kinds appended; ids never renumber */ \
    CREATURE(AETHER_COLOSSUS, 19)  /* S8: the Aether's boss, never wild */

typedef enum CreatureKind {
#define CREATURE(id, index) CRE_##id = index,
    CREATURE_LIST
#undef CREATURE
    CREATURE_KINDS
} CreatureKind;

typedef enum CreatureTemper { TEMPER_PASSIVE = 0, TEMPER_NEUTRAL, TEMPER_HOSTILE } CreatureTemper;

/* Where and when a kind may spawn; several values can be combined. */
enum {
    SPAWN_SURFACE = 1,
    SPAWN_AETHER = 2,
    SPAWN_HOLLOW = 4,
    SPAWN_BEYOND = 8,
    SPAWN_DAY = 1,
    SPAWN_NIGHT = 2,
    SPAWN_ANY_TIME = 3
};
typedef enum BiomeGroup {
    BIOME_ANY = 0, /* any land biome */
    HABITAT_GRASS = 1,   /* plains, meadow, savanna, shrubland, sunflower fields */
    HABITAT_FOREST = 2,  /* forest, birch, autumn, dark forest, taiga */
    HABITAT_JUNGLE = 4,  /* jungle, bamboo jungle, swamp */
    HABITAT_SNOWY = 8,   /* snowy plains */
    HABITAT_DESERT = 16, /* desert, badlands */
    HABITAT_MOUNTAIN = 32
} BiomeGroup;

typedef struct CreatureDef {
    const char *name;    /* display name */
    const char *model;   /* rig file in assets/models/rigs without extension, or NULL */
    const char *card;    /* distance card in assets/textures/entities, or NULL */
    float width, height; /* body size in blocks */
    float health;
    float damage;        /* contact damage per hit (hostile and angry creatures) */
    float walk, run;     /* speeds in blocks per second */
    CreatureTemper temper;
    int realms;          /* SPAWN_* realm bits */
    int times;           /* SPAWN_DAY / SPAWN_NIGHT; only applies on the surface */
    int biomes;          /* BiomeGroup bits */
    int weight;          /* spawn weight among the eligible kinds */
    int group_min, group_max;
    int cap;             /* most of this kind near the player */
    ItemId drop[2];      /* items dropped when defeated */
    int drop_min[2], drop_max[2];
    ItemId breed_item;   /* feeding starts love mode; ITEM_NONE: cannot breed */
    ItemId tame_item;    /* feeding may tame; ITEM_NONE: cannot tame */
    int tame_chance;     /* percent per feeding */
    bool rideable;       /* accepts a saddle */
    int product_every;   /* seconds between products, 0 for none */
    ItemId product;      /* item left behind as a product (eggs) */
} CreatureDef;

/* The roster, indexed by CreatureKind. */
extern const CreatureDef CREATURE_DEFS[CREATURE_KINDS];

const CreatureDef *creature_def(int kind);
/* Biome group membership; ocean and stony shore counts as none of them. */
int creature_biome_groups(BiomeId biome);
/* True when the kind may appear in this realm, biome and time of day. */
bool creature_spawn_allowed(const CreatureDef *def, Realm realm, BiomeId biome, bool night);
/* Picks a kind to spawn from those allowed here whose population (counts,
 * indexed by kind) is below their cap. `roll` in [0, 1) selects by weight.
 * Returns -1 when nothing may spawn. */
int creature_pick_spawn(const int *counts, Realm realm, BiomeId biome, bool night, float roll);
/* Rolls the drops of a defeated creature into out (at most max entries). */
int creature_roll_drops(const CreatureDef *def, uint32_t *rng, ItemId *ids, int *counts, int max);

/* What feeding an item to a creature does. */
typedef enum CreatureFeed { FEED_NOTHING = 0, FEED_BREED, FEED_TAME } CreatureFeed;
/* Feeding rules: only adults in their right state react; the caller rolls
 * the taming chance with `tame_chance` percent. */
CreatureFeed creature_feed_result(const CreatureDef *def, ItemId item, bool baby, bool love, float breed_cd,
                                  bool tamed);
/* Growth of a baby in [0, 1] after `seconds` of life. */
float creature_growth(float seconds);
#define CREATURE_GROWTH_SECONDS 300.f
#define CREATURE_LOVE_SECONDS 15.f
#define CREATURE_BREED_COOLDOWN 60.f

#endif
