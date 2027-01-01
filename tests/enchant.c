/* Enchantment rules: the table, what fits which item, altar offers and costs. */
#include "enchant.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_table(void) {
    int bits = 0;
    for (int i = 0; i < ENCH_COUNT; i++) {
        const EnchantDef *d = &ENCHANTS[i];
        assert(d->bit && !(bits & d->bit) && d->bit < 65536 && d->name && d->description && d->weight > 0);
        assert(d->targets & (ENCH_TARGET_TOOL | ENCH_TARGET_ARMOUR | ENCH_TARGET_BOW));
        assert(enchant_def(d->bit) == d && !strcmp(enchant_name(d->bit), d->name));
        for (int j = 0; j < i; j++) assert(strcmp(d->name, ENCHANTS[j].name) != 0);
        bits |= d->bit;
    }
    /* The first two bits keep the meaning older saves gave them. */
    assert(ENCH_ENDURANCE == 1 && ENCH_POWER == 2);
    assert(!enchant_def(1 << 15) && !strcmp(enchant_name(1 << 15), "Unknown"));
}

static void test_targets(void) {
    assert(enchant_targets(ITEM_STICK) == 0 && enchant_targets(BLOCK_STONE) == 0);
    assert(enchant_targets(ITEM_STONE_SWORD) == ENCH_TARGET_TOOL);
    assert(enchant_targets(ITEM_BOW) == ENCH_TARGET_BOW && enchant_targets(ITEM_CROSSBOW) == ENCH_TARGET_BOW);
    assert(enchant_targets(ITEM_WOOD_BOOTS) == ENCH_TARGET_ARMOUR && enchant_targets(ITEM_IRON_HELM) == ENCH_TARGET_ARMOUR);
    assert(enchant_targets(ITEM_WAND_EMBER) == 0); /* wands carry no enchantments */
    assert(enchant_fits(ITEM_BOW, 0, ENCH_POWER) && !enchant_fits(ITEM_BOW, 0, ENCH_PROTECTION));
    assert(enchant_fits(ITEM_WOOD_BOOTS, 0, ENCH_FEATHER) && !enchant_fits(ITEM_WOOD_BOOTS, 0, ENCH_POWER));
    assert(!enchant_fits(ITEM_BOW, ENCH_POWER, ENCH_POWER)); /* already there */
    assert(enchant_fits(ITEM_STONE_PICK, 0, ENCH_FORTUNE));
}

static void test_offers(void) {
    uint32_t rng = 7;
    int out[3];
    /* A sword gets three distinct offers that all fit it. */
    int n = enchant_offers(ITEM_STONE_SWORD, 0, &rng, out);
    assert(n == 3 && out[0] && out[1] && out[2] && out[0] != out[1] && out[1] != out[2] && out[0] != out[2]);
    for (int k = 0; k < 3; k++) assert(enchant_fits(ITEM_STONE_SWORD, 0, out[k]));
    /* Nothing fits a stick, and an item that carries three is full. */
    assert(enchant_offers(ITEM_STICK, 0, &rng, out) == 0 && out[0] == 0);
    int full = ENCH_POWER | ENCH_KNOCKBACK | ENCH_FIRE;
    assert(enchant_offers(ITEM_STONE_SWORD, full, &rng, out) == 0);
    /* Fortune and Silk Touch never come together. */
    assert(!enchant_fits(ITEM_STONE_PICK, ENCH_FORTUNE, ENCH_SILK) && !enchant_fits(ITEM_STONE_PICK, ENCH_SILK, ENCH_FORTUNE));
    assert(enchant_fits(ITEM_STONE_PICK, ENCH_FORTUNE, ENCH_EFFICIENCY));
    /* Costs grow with what the item already carries. */
    assert(enchant_cost(0) == 1 && enchant_cost(ENCH_POWER) == 2 && enchant_cost(ENCH_POWER | ENCH_FIRE) == 3);
    char list[96];
    enchant_list(ENCH_POWER | ENCH_BANE, list, sizeof list);
    assert(!strcmp(list, "Power, Bane of the Hollow"));
    enchant_list(0, list, sizeof list);
    assert(list[0] == 0);
}

int main(void) {
    test_table();
    test_targets();
    test_offers();
    puts("Enchantment tests passed");
    return 0;
}
