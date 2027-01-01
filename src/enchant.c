#include "enchant.h"

#include <stdio.h>
#include <string.h>

const EnchantDef ENCHANTS[ENCH_COUNT] = {
    { ENCH_ENDURANCE, "Endurance", "Wears half as fast", ENCH_TARGET_TOOL | ENCH_TARGET_ARMOUR | ENCH_TARGET_BOW, 10 },
    { ENCH_POWER, "Power", "Hits harder, digs faster", ENCH_TARGET_TOOL | ENCH_TARGET_BOW, 10 },
    { ENCH_EFFICIENCY, "Efficiency", "Digs much faster", ENCH_TARGET_TOOL, 8 },
    { ENCH_BANE, "Bane of the Hollow", "+30% damage to Hollow creatures", ENCH_TARGET_TOOL | ENCH_TARGET_BOW, 6 },
    { ENCH_PROTECTION, "Protection", "Armour blocks more", ENCH_TARGET_ARMOUR, 10 },
    { ENCH_FORTUNE, "Fortune", "Mined blocks may drop twice", ENCH_TARGET_TOOL, 5 },
    { ENCH_SILK, "Silk Touch", "Mined blocks drop themselves", ENCH_TARGET_TOOL, 4 },
    { ENCH_FIRE, "Fire Aspect", "Strikes set creatures burning", ENCH_TARGET_TOOL | ENCH_TARGET_BOW, 6 },
    { ENCH_KNOCKBACK, "Knockback", "Strikes throw creatures further", ENCH_TARGET_TOOL, 7 },
    { ENCH_LOOTING, "Looting", "Defeated creatures may drop more", ENCH_TARGET_TOOL | ENCH_TARGET_BOW, 5 },
    { ENCH_FEATHER, "Feather Falling", "Softer landings", ENCH_TARGET_ARMOUR, 6 },
};

const EnchantDef *enchant_def(int bit) {
    for (int i = 0; i < ENCH_COUNT; i++)
        if (ENCHANTS[i].bit == bit) return &ENCHANTS[i];
    return NULL;
}

const char *enchant_name(int bit) {
    const EnchantDef *d = enchant_def(bit);
    return d ? d->name : "Unknown";
}

int enchant_targets(ItemId item) {
    Tool tool = item_def(item).tool;
    if (!item_def(item).durability) return 0;
    switch (tool) {
    case TK_HELM: case TK_MAIL: case TK_LEGS: case TK_BOOTS: return ENCH_TARGET_ARMOUR;
    case TK_BOW: return ENCH_TARGET_BOW;
    case TK_PICK: case TK_AXE: case TK_SHOVEL: case TK_HOE: case TK_SHEARS: case TK_SWORD: case TK_DAGGER:
    case TK_SPEAR: case TK_HAMMER: case TK_SHIELD:
        return ENCH_TARGET_TOOL;
    default: return 0;
    }
}

bool enchant_fits(ItemId item, int mods, int bit) {
    const EnchantDef *d = enchant_def(bit);
    if (!d || (mods & bit) || !(enchant_targets(item) & d->targets)) return false;
    /* Fortune and Silk Touch contradict each other. */
    if (bit == ENCH_FORTUNE && (mods & ENCH_SILK)) return false;
    if (bit == ENCH_SILK && (mods & ENCH_FORTUNE)) return false;
    return true;
}

int enchant_offers(ItemId item, int mods, uint32_t *rng, int out[3]) {
    int n = 0, total, room = ENCH_MAX_PER_ITEM - enchant_cost(mods) + 1;
    out[0] = out[1] = out[2] = 0;
    if (room <= 0) return 0; /* the item carries as many as it can */
    for (;;) {
        total = 0;
        for (int i = 0; i < ENCH_COUNT; i++)
            if (enchant_fits(item, mods | (n ? out[0] : 0) | (n > 1 ? out[1] : 0), ENCHANTS[i].bit)) total += ENCHANTS[i].weight;
        if (!total || n >= room || n == 3) break;
        uint32_t roll = rng ? *rng % (uint32_t)total : 0;
        if (rng) *rng = *rng * 1103515245u + 12345u;
        int picked = 0;
        for (int i = 0; i < ENCH_COUNT && !picked; i++) {
            int bit = ENCHANTS[i].bit;
            if (!enchant_fits(item, mods | (n ? out[0] : 0) | (n > 1 ? out[1] : 0), bit)) continue;
            if ((int)roll < ENCHANTS[i].weight) picked = bit;
            else roll -= (uint32_t)ENCHANTS[i].weight;
        }
        if (!picked) break;
        out[n++] = picked;
    }
    return n;
}

int enchant_cost(int mods) {
    int count = 0;
    for (int i = 0; i < ENCH_COUNT; i++)
        if (mods & ENCHANTS[i].bit) count++;
    return 1 + count;
}

void enchant_list(int mods, char *buf, size_t size) {
    buf[0] = 0;
    for (int i = 0; i < ENCH_COUNT; i++) {
        if (!(mods & ENCHANTS[i].bit)) continue;
        size_t len = strlen(buf);
        if (len && len + 2 < size) {
            buf[len++] = ',';
            buf[len++] = ' ';
            buf[len] = 0;
        }
        snprintf(buf + strlen(buf), size - strlen(buf), "%s", ENCHANTS[i].name);
    }
}
