#ifndef WILDLANDS_INVENTORY_H
#define WILDLANDS_INVENTORY_H

#include <stdbool.h>
#include <stdint.h>

#include "items.h"

#define INVENTORY_HOTBAR_SLOTS HOTBAR_SLOTS
#define INVENTORY_MAIN_SLOTS 27
#define INVENTORY_SLOTS (INVENTORY_HOTBAR_SLOTS + INVENTORY_MAIN_SLOTS)

typedef struct ItemStack {
    ItemId id;
    uint16_t count, wear, mods, tag;
} ItemStack;

typedef struct Inventory {
    ItemStack slots[INVENTORY_SLOTS];   /* 0..8 hotbar, 9..35 main storage */
} Inventory;

ItemStack stack_empty(void);
ItemStack stack_make(ItemId id, int count);
bool stack_is_empty(const ItemStack *s);

/* Moves as much as possible from *src into *dst (same item or empty dst). */
bool stack_matches(const ItemStack *a, const ItemStack *b);
void stack_merge(ItemStack *dst, ItemStack *src);

void inventory_init(Inventory *inv);
void inventory_clear(Inventory *inv);
void inventory_sanitize(Inventory *inv);

/* Adds items, merging partial stacks and filling empty slots first. Returns
 * the number of items that did not fit. */
int inventory_add(Inventory *inv, ItemId id, int count);
int inventory_add_stack(Inventory *inv, ItemStack stack);

/* Removes up to count items from a slot. Returns how many were removed. */
int inventory_take(Inventory *inv, int slot, int count);

/* Removes up to count of an item from anywhere in the inventory. Returns how
 * many were removed. */
int inventory_remove(Inventory *inv, ItemId id, int count);

int inventory_count(const Inventory *inv, ItemId id);
bool inventory_has(const Inventory *inv, ItemId id, int count);
bool inventory_has_space(const Inventory *inv, ItemId id, int count);

void inventory_swap(Inventory *inv, int a, int b);

/* Takes half a stack (rounded up) out of a slot into a new stack. */
ItemStack inventory_split_half(Inventory *inv, int slot);

/* Shift-click style transfer within [lo, hi). Returns true if anything moved. */
bool inventory_move_to_range(Inventory *inv, int from, int lo, int hi);

/* Convenience for interactions: adds what fits, returns the remainder via out_drop. */
void inventory_give_or_drop(Inventory *inv, ItemId id, int count, ItemDrop *out_drop);

#endif
