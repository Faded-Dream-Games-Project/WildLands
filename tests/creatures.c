#include "creatures.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "blocks.h"
#include "entity.h"
#include "items.h"

static bool valid_item(ItemId id) {
    return id == ITEM_NONE || (id > 0 && id < ITEM_COUNT && item_def(id).name != NULL);
}

static void test_roster(void) {
    assert(CREATURE_KINDS == CREATURE_RECORD_KINDS && sizeof CREATURE_DEFS / sizeof *CREATURE_DEFS == CREATURE_KINDS);
    assert(creature_def(-1) == &CREATURE_DEFS[CRE_SNOW_CRITTER] && creature_def(999) == creature_def(0));
    for (int k = 0; k < CREATURE_KINDS; k++) {
        const CreatureDef *d = &CREATURE_DEFS[k];
        assert(d->name && d->name[0] && d->health > 0 && d->walk > 0 && d->run >= d->walk);
        assert(d->width > 0 && d->height > 0 && d->cap >= 1 && d->group_min >= 1 && d->group_max >= d->group_min);
        assert(d->temper >= TEMPER_PASSIVE && d->temper <= TEMPER_HOSTILE);
        bool placed = (k >= CREATURE_NPC_FIRST && k <= CREATURE_NPC_LAST) || k == CRE_HOLLOW_WARDEN ||
                      k == CRE_AETHER_COLOSSUS;
        if (placed) {
            /* NPCs are placed by the village spawner, the Warden by its
             * arena: none of them spawn in the wild. */
            assert(d->realms == 0 && d->weight == 0);
            assert(!creature_spawn_allowed(d, SURFACE, BIOME_PLAINS, false) && !creature_spawn_allowed(d, HOLLOW, BIOME_PLAINS, true));
        } else {
            assert(d->realms && d->times && d->weight > 0);
        }
        for (int i = 0; i < 2; i++) {
            if (!(valid_item(d->drop[i]) && d->drop_max[i] >= 0 && d->drop_min[i] <= d->drop_max[i])) fprintf(stderr, "kind %d %s drop %d = %d max %d min %d\n", k, d->name, i, d->drop[i], d->drop_max[i], d->drop_min[i]);
            assert(valid_item(d->drop[i]) && d->drop_max[i] >= 0 && d->drop_min[i] <= d->drop_max[i]);
            if (d->drop[i] == ITEM_NONE) assert(d->drop_max[i] == 0);
        }
        assert(valid_item(d->breed_item) && valid_item(d->tame_item) && valid_item(d->product));
        if (d->tame_item != ITEM_NONE) assert(d->tame_chance > 0 && d->tame_chance <= 100);
        if (d->product_every > 0) assert(d->product != ITEM_NONE);
        /* Kinds that hurt the player say so; tame ones never do. */
        if (d->tame_item != ITEM_NONE) assert(d->temper != TEMPER_HOSTILE);
        /* Every kind but the procedural moth ships a model. */
        if (k != CRE_AETHER_MOTH) assert(d->model && d->card);
        for (int j = 0; j < k; j++) assert(strcmp(d->name, CREATURE_DEFS[j].name) != 0);
    }
    assert(!strcmp(creature_def(CRE_SHEEP)->name, "Sheep") && creature_def(CRE_HOLLOW_STALKER)->temper == TEMPER_HOSTILE);
    /* The save file names NPCs by number: the constants must track the kinds. */
    assert(NPC_KIND_VILLAGER == CRE_VILLAGER && NPC_KIND_GUARD == CRE_GUARD && NPC_PROFESSIONS == 3);
    assert(creature_def(CRE_VILLAGER)->temper == TEMPER_PASSIVE && creature_def(CRE_GUARD)->temper == TEMPER_NEUTRAL);
    assert(creature_def(CRE_GUARD)->damage > 0 && creature_def(CRE_VILLAGER)->damage == 0);
    /* The Hollow Warden: a boss that never spawns wild, twice a stalker's
     * size and health, and the only source of its heart. */
    const CreatureDef *warden = creature_def(CRE_HOLLOW_WARDEN);
    assert(warden->temper == TEMPER_HOSTILE && warden->realms == 0 && warden->weight == 0);
    assert(warden->health >= 200 && warden->height > 2 * creature_def(CRE_HOLLOW_STALKER)->height * .8f);
    assert(warden->drop[0] == ITEM_WARDEN_HEART && warden->drop_min[0] == 1 && warden->drop_max[0] == 1);
    /* The Aether Colossus, the second boss: never wild, twice a horse's size
     * and health, and the only source of its core. */
    const CreatureDef *colossus = creature_def(CRE_AETHER_COLOSSUS);
    assert(colossus->temper == TEMPER_HOSTILE && colossus->realms == 0 && colossus->weight == 0);
    assert(colossus->health >= 300 && colossus->height > 2 * creature_def(CRE_HORSE)->height * .8f);
    assert(colossus->drop[0] == ITEM_COLOSSUS_CORE && colossus->drop_min[0] == 1 && colossus->drop_max[0] == 1);
}

static void test_habitats(void) {
    assert(creature_biome_groups(BIOME_PLAINS) == HABITAT_GRASS);
    assert(creature_biome_groups(BIOME_FOREST) == (HABITAT_GRASS | HABITAT_FOREST));
    assert(creature_biome_groups(BIOME_JUNGLE) == HABITAT_JUNGLE);
    assert(creature_biome_groups(BIOME_SNOWY_PLAINS) == HABITAT_SNOWY);
    assert(creature_biome_groups(BIOME_DESERT) == HABITAT_DESERT);
    assert(creature_biome_groups(BIOME_MOUNTAINS) == (HABITAT_MOUNTAIN | HABITAT_SNOWY));
    assert(creature_biome_groups(BIOME_OCEAN) == 0 && creature_biome_groups(BIOME_BEACH) == 0);
}

static void test_spawn_rules(void) {
    const CreatureDef *sheep = creature_def(CRE_SHEEP), *wolf = creature_def(CRE_WOLF), *stalker = creature_def(CRE_HOLLOW_STALKER),
                      *crawler = creature_def(CRE_CAVE_CRAWLER), *rabbit = creature_def(CRE_RABBIT);
    assert(creature_spawn_allowed(sheep, SURFACE, BIOME_PLAINS, false));
    assert(!creature_spawn_allowed(sheep, SURFACE, BIOME_PLAINS, true));  /* night */
    assert(!creature_spawn_allowed(sheep, SURFACE, BIOME_DESERT, false)); /* wrong biome */
    assert(!creature_spawn_allowed(sheep, SURFACE, BIOME_OCEAN, false));
    assert(!creature_spawn_allowed(sheep, HOLLOW, BIOME_PLAINS, false)); /* wrong realm */
    assert(creature_spawn_allowed(wolf, SURFACE, BIOME_FOREST, true) && !creature_spawn_allowed(wolf, SURFACE, BIOME_FOREST, false));
    assert(creature_spawn_allowed(stalker, HOLLOW, BIOME_PLAINS, false) && !creature_spawn_allowed(stalker, SURFACE, BIOME_PLAINS, false));
    assert(creature_spawn_allowed(crawler, SURFACE, BIOME_PLAINS, true) && creature_spawn_allowed(crawler, HOLLOW, BIOME_PLAINS, false));
    assert(!creature_spawn_allowed(crawler, SURFACE, BIOME_PLAINS, false));
    assert(creature_spawn_allowed(rabbit, SURFACE, BIOME_SNOWY_PLAINS, true) && creature_spawn_allowed(rabbit, SURFACE, BIOME_SNOWY_PLAINS, false));
    /* The S5 kinds: goats on mountains by day, deer in forests and meadows by
     * day, foxes in forests and snow at night. */
    const CreatureDef *goat = creature_def(CRE_GOAT), *deer = creature_def(CRE_DEER), *fox = creature_def(CRE_FOX);
    assert(CRE_GOAT == 16 && CRE_DEER == 17 && CRE_FOX == 18 && CRE_AETHER_COLOSSUS == 19 &&
           CREATURE_KINDS == 20);
    assert(goat->temper == TEMPER_NEUTRAL && deer->temper == TEMPER_PASSIVE && fox->temper == TEMPER_NEUTRAL);
    assert(creature_spawn_allowed(goat, SURFACE, BIOME_MOUNTAINS, false));
    assert(creature_spawn_allowed(goat, SURFACE, BIOME_SNOWY_PLAINS, false));
    assert(!creature_spawn_allowed(goat, SURFACE, BIOME_MOUNTAINS, true) && !creature_spawn_allowed(goat, SURFACE, BIOME_FOREST, false));
    assert(creature_spawn_allowed(deer, SURFACE, BIOME_FOREST, false) && creature_spawn_allowed(deer, SURFACE, BIOME_PLAINS, false));
    assert(!creature_spawn_allowed(deer, SURFACE, BIOME_FOREST, true) && !creature_spawn_allowed(deer, SURFACE, BIOME_DESERT, false));
    assert(creature_spawn_allowed(fox, SURFACE, BIOME_FOREST, true) && creature_spawn_allowed(fox, SURFACE, BIOME_SNOWY_PLAINS, true));
    assert(!creature_spawn_allowed(fox, SURFACE, BIOME_FOREST, false) && !creature_spawn_allowed(fox, SURFACE, BIOME_DESERT, true));
    /* Foxes tame with bones like wolves; goats and deer cannot be tamed. */
    assert(goat->tame_item == ITEM_NONE && deer->tame_item == ITEM_NONE && fox->tame_item == ITEM_BONE);
    assert(creature_feed_result(fox, ITEM_BONE, false, false, 0, false) == FEED_TAME);
    assert(creature_feed_result(fox, ITEM_BONE, false, false, 0, true) == FEED_NOTHING);
    assert(creature_spawn_allowed(creature_def(CRE_AETHER_MOTH), AETHER, BIOME_PLAINS, false));
    assert(!creature_spawn_allowed(NULL, SURFACE, BIOME_PLAINS, false));
    /* Nothing lands in the ocean or the Beyond. */
    for (int k = 0; k < CREATURE_KINDS; k++) {
        assert(!creature_spawn_allowed(&CREATURE_DEFS[k], SURFACE, BIOME_OCEAN, false));
        assert(!creature_spawn_allowed(&CREATURE_DEFS[k], BEYOND, BIOME_PLAINS, true));
    }
}

static void test_pick(void) {
    int counts[CREATURE_KINDS] = { 0 };
    /* Surface plains by day: the lowest roll picks the first eligible kind,
     * the highest the last one, and only eligible kinds come up. */
    int first = creature_pick_spawn(counts, SURFACE, BIOME_PLAINS, false, 0);
    int last = creature_pick_spawn(counts, SURFACE, BIOME_PLAINS, false, .9999f);
    assert(first == CRE_SNOW_CRITTER && last == CRE_DEER); /* deer joined the plains day set in S5 */
    for (int i = 0; i < 200; i++) {
        int k = creature_pick_spawn(counts, SURFACE, BIOME_PLAINS, false, (float)i / 200);
        assert(creature_spawn_allowed(&CREATURE_DEFS[k], SURFACE, BIOME_PLAINS, false));
        assert(k != CRE_WOLF && k != CRE_CAVE_CRAWLER && k != CRE_HOLLOW_STALKER);
    }
    /* Caps: a kind at its cap is never picked; everything capped gives -1. */
    counts[CRE_SHEEP] = creature_def(CRE_SHEEP)->cap;
    for (int i = 0; i < 200; i++) assert(creature_pick_spawn(counts, SURFACE, BIOME_PLAINS, false, (float)i / 200) != CRE_SHEEP);
    for (int k = 0; k < CREATURE_KINDS; k++) counts[k] = CREATURE_DEFS[k].cap;
    assert(creature_pick_spawn(counts, SURFACE, BIOME_PLAINS, false, .5f) == -1);
    /* At night in a forest the wolves and crawlers join; the Hollow offers
     * its two hostiles only. */
    memset(counts, 0, sizeof counts);
    int night_total = 0;
    for (int i = 0; i < 100; i++) {
        int k = creature_pick_spawn(counts, SURFACE, BIOME_FOREST, true, (float)i / 100);
        assert(creature_spawn_allowed(&CREATURE_DEFS[k], SURFACE, BIOME_FOREST, true));
        night_total += k == CRE_WOLF;
    }
    assert(night_total > 0);
    int stalker = 0;
    for (int i = 0; i < 100; i++) {
        int k = creature_pick_spawn(counts, HOLLOW, BIOME_PLAINS, false, (float)i / 100);
        assert(k == CRE_HOLLOW_STALKER || k == CRE_CAVE_CRAWLER || k == CRE_BONE_ARCHER);
        stalker += k == CRE_HOLLOW_STALKER;
    }
    assert(stalker > 0);
    assert(creature_pick_spawn(counts, SURFACE, BIOME_OCEAN, false, .5f) == -1);
    /* Weights are proportional: 1000 picks over the surface plains day set
     * give each kind roughly its share. */
    memset(counts, 0, sizeof counts);
    int total = 0, sheep = 0;
    for (int i = 0; i < 1000; i++) {
        int k = creature_pick_spawn(counts, SURFACE, BIOME_PLAINS, false, (float)(i * 7919 % 1000) / 1000);
        if (k >= 0) total++;
        sheep += k == CRE_SHEEP;
    }
    int expected = 0;
    for (int k = 0; k < CREATURE_KINDS; k++) expected += creature_spawn_allowed(&CREATURE_DEFS[k], SURFACE, BIOME_PLAINS, false) ? CREATURE_DEFS[k].weight : 0;
    double share = (double)creature_def(CRE_SHEEP)->weight / expected;
    assert(total == 1000 && fabs((double)sheep / total - share) < .05);
}

static void test_drops_and_feeding(void) {
    uint32_t rng = 12345;
    const CreatureDef *cow = creature_def(CRE_COW);
    int meat_min = 99, meat_max = 0, leather_seen = 0;
    for (int i = 0; i < 200; i++) {
        ItemId ids[2];
        int counts[2];
        int n = creature_roll_drops(cow, &rng, ids, counts, 2);
        assert(n >= 1 && n <= 2 && ids[0] == ITEM_MEAT && counts[0] >= 1 && counts[0] <= 2);
        meat_min = counts[0] < meat_min ? counts[0] : meat_min;
        meat_max = counts[0] > meat_max ? counts[0] : meat_max;
        if (n == 2) {
            assert(ids[1] == ITEM_LEATHER && counts[1] >= 1 && counts[1] <= 2);
            leather_seen++;
        }
    }
    assert(meat_min == 1 && meat_max == 2 && leather_seen > 50 && leather_seen < 200);
    ItemId ids[2];
    int counts[2];
    assert(creature_roll_drops(creature_def(CRE_SNOW_CRITTER), &rng, ids, counts, 2) == 0);
    assert(creature_roll_drops(creature_def(CRE_BONE_ARCHER), &rng, ids, counts, 1) == 1);
    assert(creature_roll_drops(creature_def(CRE_BONE_ARCHER), &rng, ids, counts, 2) == 2 && ids[1] == ITEM_ARROW);
    /* Feeding: breeding food for idle adults, taming food for untamed adults. */
    assert(creature_feed_result(creature_def(CRE_SHEEP), ITEM_GRAIN, false, false, 0, false) == FEED_BREED);
    assert(creature_feed_result(creature_def(CRE_SHEEP), ITEM_GRAIN, true, false, 0, false) == FEED_NOTHING);
    assert(creature_feed_result(creature_def(CRE_SHEEP), ITEM_GRAIN, false, true, 0, false) == FEED_NOTHING);
    assert(creature_feed_result(creature_def(CRE_SHEEP), ITEM_GRAIN, false, false, 30, false) == FEED_NOTHING);
    assert(creature_feed_result(creature_def(CRE_SHEEP), ITEM_APPLE, false, false, 0, false) == FEED_NOTHING);
    assert(creature_feed_result(creature_def(CRE_WOLF), ITEM_BONE, false, false, 0, false) == FEED_TAME);
    assert(creature_feed_result(creature_def(CRE_WOLF), ITEM_BONE, false, false, 0, true) == FEED_NOTHING);
    assert(creature_feed_result(creature_def(CRE_WOLF), ITEM_BONE, true, false, 0, false) == FEED_NOTHING);
    assert(creature_feed_result(creature_def(CRE_HORSE), ITEM_APPLE, false, false, 0, false) == FEED_TAME);
    assert(creature_feed_result(creature_def(CRE_HOLLOW_STALKER), ITEM_BONE, false, false, 0, false) == FEED_NOTHING);
    assert(creature_feed_result(NULL, ITEM_GRAIN, false, false, 0, false) == FEED_NOTHING);
    assert(creature_growth(0) == 0 && fabsf(creature_growth(150) - .5f) < 1e-6f && creature_growth(600) == 1 && creature_growth(-5) == 0);
}

int main(void) {
    test_roster();
    test_habitats();
    test_spawn_rules();
    test_pick();
    test_drops_and_feeding();
    puts("Creature tests passed");
    return 0;
}
