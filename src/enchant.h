#ifndef WILDLANDS_ENCHANT_H
#define WILDLANDS_ENCHANT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "blocks.h"
#include "items.h"

/*
 * Enchantments: bits in ItemStack.mods, defined in one table. The altar
 * offers up to three that fit the held item; the game applies their effects
 * (combat, mining, drops, armour). The first two bits keep their original
 * meaning so older saves load unchanged.
 */

enum {
    ENCH_ENDURANCE = 1, /* tools and armour wear half as often */
    ENCH_POWER = 2,     /* weapons and arrows hit harder, tools dig faster */
    ENCH_EFFICIENCY = 4,
    ENCH_BANE = 8,      /* extra damage against Hollow creatures */
    ENCH_PROTECTION = 16,
    ENCH_FORTUNE = 32,  /* mined blocks may drop twice */
    ENCH_SILK = 64,     /* mined blocks drop themselves */
    ENCH_FIRE = 128,    /* weapons set creatures burning */
    ENCH_KNOCKBACK = 256,
    ENCH_LOOTING = 512, /* defeated creatures may drop more */
    ENCH_FEATHER = 1024 /* softer landings */
};

enum { ENCH_TARGET_TOOL = 1, ENCH_TARGET_ARMOUR = 2, ENCH_TARGET_BOW = 4 };

typedef struct EnchantDef {
    int bit;
    const char *name;
    const char *description;
    int targets; /* ENCH_TARGET_* bits */
    int weight;  /* how often the altar offers it */
} EnchantDef;

#define ENCH_COUNT 11
extern const EnchantDef ENCHANTS[ENCH_COUNT];
#define ENCH_MAX_PER_ITEM 3

const EnchantDef *enchant_def(int bit);
/* Name of one enchantment bit, or "Unknown" for bits without a definition. */
const char *enchant_name(int bit);
/* Which groups of enchantments an item accepts (ENCH_TARGET_* bits). */
int enchant_targets(ItemId item);
/* True when the bit may be put on the item and is not on it yet. */
bool enchant_fits(ItemId item, int mods, int bit);
/* Offers for the item: up to three distinct fitting bits, chosen by weight
 * with rng (0 when nothing fits). Returns how many were written. */
int enchant_offers(ItemId item, int mods, uint32_t *rng, int out[3]);
/* Azurite needed to add an enchantment to an item that has some already. */
int enchant_cost(int mods);
/* Comma-separated names of the enchantments on an item. */
void enchant_list(int mods, char *buf, size_t size);

#endif
