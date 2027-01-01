/* Progression rules: statistics unlock advancements in tree order, and
 * recipes wait for named advancements. Pure logic, no world. */
#include "progress.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "items.h"

static void test_tree(void) {
    /* Every advancement counts a real stat, has a goal and a name, and its
     * requirement is an earlier entry (so the tree has no cycles). */
    for (int i = 0; i < ADVANCEMENT_COUNT; i++) {
        const AdvancementDef *d = &ADVANCEMENTS[i];
        assert(d->id && d->name && d->description && d->goal > 0);
        assert(d->stat >= 0 && d->stat < STAT_COUNT);
        int req = advancement_index(d->requires);
        assert(!d->requires || (req >= 0 && req < i));
        for (int j = 0; j < i; j++) assert(strcmp(d->id, ADVANCEMENTS[j].id) != 0);
    }
    assert(ADVANCEMENT_COUNT <= ADVANCEMENT_MAX);
    assert(advancement_index("nope") == -1 && advancement_index(NULL) == -1);
    assert(!strcmp(advancement_name("wood"), "Getting Wood") && !strcmp(advancement_name("unknown"), "unknown"));
}

static void test_unlocking(void) {
    Progress p;
    progress_default(&p);
    assert(progress_count(&p) == 0 && !progress_has(&p, 0) && progress_next(&p) == -1);
    /* The root unlocks as soon as a log is collected. */
    assert(progress_add(&p, STAT_LOGS_COLLECTED, 1) == advancement_index("wood"));
    assert(progress_has(&p, advancement_index("wood")) && progress_count(&p) == 1);
    assert(progress_fraction(&p, advancement_index("wood")) == 1);
    /* A later advancement whose requirement is missing waits, even when its
     * own goal is met; it unlocks once the requirement is made. */
    int stone = advancement_index("stone_age");
    assert(progress_add(&p, STAT_BLOCKS_MINED, 10) == -1); /* needs "handmade" first */
    assert(progress_fraction(&p, stone) == 1 && !progress_has(&p, stone));
    assert(progress_add(&p, STAT_ITEMS_CRAFTED, 1) == advancement_index("handmade"));
    assert(progress_next(&p) == stone && progress_next(&p) == -1);
    /* Deep Down follows Stone Age at a hundred mined blocks. */
    assert(progress_add(&p, STAT_BLOCKS_MINED, 89) == -1 && progress_value(&p, advancement_index("deep_down")) == 99);
    assert(progress_add(&p, STAT_BLOCKS_MINED, 1) == advancement_index("deep_down"));
    assert(progress_count(&p) == 4);
    /* Absolute values replace; bad stats are ignored. */
    assert(progress_set(&p, STAT_DISTANCE, 500) == -1 && p.stats.v[STAT_DISTANCE] == 500);
    assert(progress_add(&p, -1, 5) == -1 && progress_add(&p, STAT_COUNT, 5) == -1);
    assert(progress_set(&p, 99, 1) == -1);
    /* Realms are bits: two different realms unlock Realm Walker. */
    assert(progress_add(&p, STAT_REALMS_VISITED, 1u << 0) == -1);
    assert(progress_value(&p, advancement_index("realm_walker")) == 1);
    assert(progress_add(&p, STAT_REALMS_VISITED, 1u << 0) == -1); /* the same realm again */
    assert(progress_add(&p, STAT_REALMS_VISITED, 1u << 2) == advancement_index("realm_walker"));
    assert(p.stats.v[STAT_REALMS_VISITED] == 5);
    assert(progress_fraction(&p, 999) == 0 && !progress_has(&p, -1) && !progress_has(&p, ADVANCEMENT_MAX));
    /* One call reports the first new advancement; the rest follow. */
    progress_default(&p);
    progress_add(&p, STAT_LOGS_COLLECTED, 1);
    progress_default(&p);
    progress_add(&p, STAT_LOGS_COLLECTED, 1);
    assert(progress_add(&p, STAT_ITEMS_CRAFTED, 1) == advancement_index("handmade"));
    assert(progress_add(&p, STAT_BLOCKS_PLACED, 1000) == advancement_index("builder"));
    /* Definitions unlock in tree order (index order among the ready ones). */
    assert(progress_add(&p, STAT_BLOCKS_MINED, 100) == advancement_index("stone_age"));
    assert(progress_next(&p) == advancement_index("deep_down") && progress_next(&p) == advancement_index("architect") &&
           progress_next(&p) == -1);
    assert(progress_has(&p, advancement_index("architect")) && progress_has(&p, advancement_index("deep_down")));
    assert(progress_has(&p, advancement_index("hunter")) == false); /* nothing defeated */
}

static void test_gates(void) {
    assert(!strcmp(recipe_gate(ITEM_STEEL), "deep_down") && !strcmp(recipe_gate(ITEM_BOW), "hunter"));
    assert(!strcmp(recipe_gate(ITEM_SADDLE), "tamer") && !strcmp(recipe_gate(ITEM_SHEARS), "farmer"));
    assert(recipe_gate(ITEM_STICK) == NULL && recipe_gate(0) == NULL && recipe_gate(-1) == NULL);
    /* Every gate names an advancement that exists. */
    for (int i = 1; i < ITEM_COUNT; i++)
        if (recipe_gate(i)) assert(advancement_index(recipe_gate(i)) >= 0);
}

int main(void) {
    test_tree();
    test_unlocking();
    test_gates();
    puts("Progression tests passed");
    return 0;
}
