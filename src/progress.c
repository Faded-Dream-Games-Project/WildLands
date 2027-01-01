#include "progress.h"

#include <string.h>

#include "items.h"

/* The tree: each entry names the advancement it follows. Numbers are
 * placeholder balance; ids never change once saved. */
const AdvancementDef ADVANCEMENTS[ADVANCEMENT_COUNT] = {
    { "wood", "Getting Wood", "Collect a log", STAT_LOGS_COLLECTED, 1, NULL },
    { "handmade", "Handmade", "Craft anything", STAT_ITEMS_CRAFTED, 1, "wood" },
    { "stone_age", "Stone Age", "Mine ten blocks", STAT_BLOCKS_MINED, 10, "handmade" },
    { "deep_down", "Deep Down", "Mine a hundred blocks", STAT_BLOCKS_MINED, 100, "stone_age" },
    { "builder", "Builder", "Place a hundred blocks", STAT_BLOCKS_PLACED, 100, "wood" },
    { "architect", "Architect", "Place a thousand blocks", STAT_BLOCKS_PLACED, 1000, "builder" },
    { "hunter", "Hunter", "Defeat ten creatures", STAT_CREATURES_DEFEATED, 10, "handmade" },
    { "first_blood", "First Blood", "Defeat a Hollow creature", STAT_HOSTILES_DEFEATED, 1, "wood" },
    { "hollow_hunter", "Hollow Hunter", "Defeat ten Hollow creatures", STAT_HOSTILES_DEFEATED, 10, "first_blood" },
    { "veteran", "Veteran Hunter", "Defeat a hundred creatures", STAT_CREATURES_DEFEATED, 100, "hollow_hunter" },
    { "tamer", "Beast Friend", "Tame an animal", STAT_ANIMALS_TAMED, 1, "handmade" },
    { "trader", "Regular Customer", "Trade ten times", STAT_TRADES, 10, "handmade" },
    { "rested", "Well Rested", "Sleep in a bed three nights", STAT_NIGHTS_SLEPT, 3, "wood" },
    { "angler", "Angler", "Catch five fish", STAT_FISH_CAUGHT, 5, "handmade" },
    { "farmer", "Green Thumb", "Harvest twenty crops", STAT_CROPS_HARVESTED, 20, "wood" },
    { "wanderer", "Wanderer", "Walk a thousand blocks", STAT_DISTANCE, 1000, "wood" },
    { "realm_walker", "Realm Walker", "Set foot in two realms", STAT_REALMS_VISITED, 2, "wood" },
    { "survivor", "Hard to Kill", "Take a hundred damage and live", STAT_DAMAGE_TAKEN, 100, "wood" },
    { "warden_slayer", "Warden Slayer", "Defeat the Hollow Warden", STAT_BOSSES_DEFEATED, 1, "hollow_hunter" },
};

int advancement_index(const char *id) {
    if (!id) return -1;
    for (int i = 0; i < ADVANCEMENT_COUNT; i++)
        if (!strcmp(ADVANCEMENTS[i].id, id)) return i;
    return -1;
}

const char *advancement_name(const char *id) {
    int i = advancement_index(id);
    return i >= 0 ? ADVANCEMENTS[i].name : id;
}

void progress_default(Progress *p) {
    memset(p, 0, sizeof *p);
}

bool progress_has(const Progress *p, int advancement) {
    return advancement >= 0 && advancement < ADVANCEMENT_MAX && (p->unlocked & (1u << advancement)) != 0;
}

static uint64_t counted(const Progress *p, int advancement);

uint64_t progress_value(const Progress *p, int advancement) {
    if (advancement < 0 || advancement >= ADVANCEMENT_COUNT) return 0;
    return counted(p, advancement);
}

static uint64_t counted(const Progress *p, int advancement) {
    const AdvancementDef *d = &ADVANCEMENTS[advancement];
    uint64_t v = p->stats.v[d->stat];
    if (d->stat == STAT_REALMS_VISITED) { /* count the bits */
        int bits = 0;
        for (; v; v >>= 1) bits += (int)(v & 1);
        return (uint64_t)bits;
    }
    return v;
}

int progress_next(Progress *p) {
    for (int i = 0; i < ADVANCEMENT_COUNT; i++) {
        const AdvancementDef *d = &ADVANCEMENTS[i];
        if (progress_has(p, i) || counted(p, i) < d->goal) continue;
        int req = advancement_index(d->requires);
        if (req >= 0 && !progress_has(p, req)) continue;
        p->unlocked |= 1u << i;
        return i;
    }
    return -1;
}

int progress_add(Progress *p, int stat, uint64_t n) {
    if (stat < 0 || stat >= STAT_COUNT) return -1;
    if (stat == STAT_REALMS_VISITED) p->stats.v[stat] |= n;
    else p->stats.v[stat] += n;
    return progress_next(p);
}

int progress_set(Progress *p, int stat, uint64_t value) {
    if (stat < 0 || stat >= STAT_COUNT) return -1;
    p->stats.v[stat] = stat == STAT_REALMS_VISITED ? p->stats.v[stat] | value : value;
    return progress_next(p);
}

float progress_fraction(const Progress *p, int advancement) {
    if (advancement < 0 || advancement >= ADVANCEMENT_COUNT) return 0;
    uint64_t have = counted(p, advancement);
    uint64_t goal = ADVANCEMENTS[advancement].goal;
    return !goal ? 1 : have >= goal ? 1 : (float)have / (float)goal;
}

int progress_count(const Progress *p) {
    int n = 0;
    for (uint32_t bits = p->unlocked; bits; bits >>= 1) n += (int)(bits & 1);
    return n;
}

/* Recipes that wait for an advancement before they can be crafted. */
typedef struct Gate {
    ItemId item;
    const char *advancement;
} Gate;

static const Gate GATES[] = {
    { ITEM_STEEL, "deep_down" },  { ITEM_COKE, "deep_down" },
    { ITEM_BOW, "hunter" },       { ITEM_CROSSBOW, "hunter" },
    { ITEM_SADDLE, "tamer" },     { ITEM_LEAD, "tamer" },
    { ITEM_BARDING, "tamer" },    { ITEM_SHEARS, "farmer" },
};

const char *recipe_gate(int item) {
    if (item <= 0) return NULL;
    for (size_t i = 0; i < sizeof GATES / sizeof *GATES; i++)
        if (GATES[i].item == item) return GATES[i].advancement;
    return NULL;
}
