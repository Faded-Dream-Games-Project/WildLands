#ifndef WILDLANDS_PROGRESS_H
#define WILDLANDS_PROGRESS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Progression: per-world statistics, a tree of advancements (the journal)
 * and recipes that unlock with them. Pure logic: the game reports what the
 * player did, the module decides what that unlocks. Saved in save v10.
 */

typedef enum Stat {
    STAT_BLOCKS_MINED = 0,
    STAT_BLOCKS_PLACED,
    STAT_ITEMS_CRAFTED,
    STAT_ITEMS_PICKED_UP,
    STAT_LOGS_COLLECTED,
    STAT_CREATURES_DEFEATED,
    STAT_HOSTILES_DEFEATED,
    STAT_TRADES,
    STAT_DAMAGE_TAKEN,
    STAT_DEATHS,
    STAT_DISTANCE,
    STAT_ANIMALS_TAMED,
    STAT_NIGHTS_SLEPT,
    STAT_FISH_CAUGHT,
    STAT_CROPS_HARVESTED,
    STAT_REALMS_VISITED, /* bit per realm (Realm enum order) */
    STAT_BOSSES_DEFEATED, /* appended in save v11 */
    STAT_WANDS_CAST, /* appended in save v14; feeds the Magic skill */
    STAT_COUNT
} Stat;
#define PROGRESS_STATS_V10 16 /* statistics written by save v10 */

typedef struct Stats {
    uint64_t v[STAT_COUNT];
} Stats;

typedef struct AdvancementDef {
    const char *id;   /* stable name: recipe gates and saves refer to it */
    const char *name; /* journal title */
    const char *description;
    int stat;         /* Stat it counts (STAT_REALMS_VISITED counts bits) */
    uint64_t goal;
    const char *requires; /* id of the advancement before it, or NULL */
} AdvancementDef;

#define ADVANCEMENT_COUNT 19
#define ADVANCEMENT_MAX 32 /* one 32-bit word of unlock flags */
extern const AdvancementDef ADVANCEMENTS[ADVANCEMENT_COUNT];

typedef struct Progress {
    Stats stats;
    uint32_t unlocked; /* bit per advancement index */
} Progress;

/* Index of an advancement by id, or -1. */
int advancement_index(const char *id);
/* Clears everything (a new world). */
void progress_default(Progress *p);
/* Adds n to a stat (REALMS_VISITED: n is a bit to set). Returns the first
 * advancement this change unlocks, or -1; progress_next() reports more. */
int progress_add(Progress *p, int stat, uint64_t n);
/* Sets a stat to an absolute value. Returns a newly unlocked advancement or -1. */
int progress_set(Progress *p, int stat, uint64_t value);
/* The next advancement whose goal is met and whose requirement is unlocked,
 * marking it unlocked; -1 when there is none. */
int progress_next(Progress *p);
bool progress_has(const Progress *p, int advancement);
/* The counted value towards an advancement (for the journal's "n / goal"). */
uint64_t progress_value(const Progress *p, int advancement);
/* Progress towards an advancement's goal, 0..1. */
float progress_fraction(const Progress *p, int advancement);
/* Number of unlocked advancements. */
int progress_count(const Progress *p);
/* The advancement a recipe waits for (its id), or NULL when it is always
 * available. `item` is the recipe's output item. */
const char *recipe_gate(int item);
/* Title of an advancement by id, or the id itself when unknown. */
const char *advancement_name(const char *id);

#endif
