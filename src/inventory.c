#include "inventory.h"

#include <string.h>

ItemStack stack_empty(void) {
    ItemStack s = { ITEM_NONE, 0 };
    return s;
}

ItemStack stack_make(ItemId id, int count) {
    ItemStack s = { id, 0 };
    if (id == ITEM_NONE || count <= 0) {
        s.id = ITEM_NONE;
        return s;
    }
    int max = item_max_stack(id);
    if (max <= 0) max = 1;
    if (count > max) count = max;
    s.count = (uint16_t)count;
    return s;
}

bool stack_is_empty(const ItemStack *s) {
    return !s || s->id == ITEM_NONE || s->count == 0;
}

bool stack_matches(const ItemStack *a, const ItemStack *b) {
    return a->id == b->id && a->wear == b->wear && a->mods == b->mods && a->tag == b->tag;
}
void stack_merge(ItemStack *dst, ItemStack *src) {
    if (!dst || !src || stack_is_empty(src)) return;
    if (stack_is_empty(dst)) {
        *dst = *src;
        *src = stack_empty();
        return;
    }
    if (!stack_matches(dst, src)) return;
    int max = item_max_stack(dst->id);
    if (max <= 0) max = 1;
    int space = max - (int)dst->count;
    if (space <= 0) return;
    int move = src->count < space ? src->count : space;
    dst->count = (uint16_t)(dst->count + move);
    src->count = (uint16_t)(src->count - move);
    if (src->count == 0) *src = stack_empty();
}

void inventory_init(Inventory *inv) {
    if (inv) inventory_clear(inv);
}

void inventory_clear(Inventory *inv) {
    if (!inv) return;
    memset(inv, 0, sizeof(*inv));
}

void inventory_sanitize(Inventory *inv) {
    if (!inv) return;
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        ItemStack *s = &inv->slots[i];
        if (s->id == ITEM_NONE || s->count == 0 || s->id >= ITEM_COUNT) {
            *s = stack_empty();
            continue;
        }
        int max = item_max_stack(s->id);
        if (max <= 0) max = 1;
        if (s->count > max) s->count = (uint16_t)max;
    }
}

int inventory_add(Inventory *inv, ItemId id, int count) {
    if (!inv || id == ITEM_NONE || id >= ITEM_COUNT || count <= 0) return count > 0 ? count : 0;
    int max = item_max_stack(id);
    if (max <= 0) max = 1;

    /* Merge into existing partial stacks first. */
    for (int i = 0; i < INVENTORY_SLOTS && count > 0; i++) {
        ItemStack *s = &inv->slots[i];
        if (s->id != id || s->tag || s->mods || s->wear || s->count >= max) continue;
        int space = max - (int)s->count;
        int move = count < space ? count : space;
        s->count = (uint16_t)(s->count + move);
        count -= move;
    }
    /* Then fill empty slots. */
    for (int i = 0; i < INVENTORY_SLOTS && count > 0; i++) {
        ItemStack *s = &inv->slots[i];
        if (!stack_is_empty(s)) continue;
        int move = count < max ? count : max;
        *s = stack_make(id, move);
        count -= move;
    }
    return count;
}

int inventory_add_stack(Inventory *inv, ItemStack stack) {
    if (stack_is_empty(&stack)) return 0;
    if (!stack.mods && !stack.tag && !stack.wear) return inventory_add(inv, stack.id, stack.count);
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < INVENTORY_SLOTS && stack.count; i++) {
            ItemStack *s = inv->slots + i;
            if (stack_is_empty(s) == (pass == 1)) stack_merge(s, &stack);
        }
    return stack.count;
}

int inventory_take(Inventory *inv, int slot, int count) {
    if (!inv || slot < 0 || slot >= INVENTORY_SLOTS || count <= 0) return 0;
    ItemStack *s = &inv->slots[slot];
    if (stack_is_empty(s)) return 0;
    int take = (int)s->count < count ? (int)s->count : count;
    s->count = (uint16_t)(s->count - take);
    if (s->count == 0) *s = stack_empty();
    return take;
}

int inventory_remove(Inventory *inv, ItemId id, int count) {
    if (!inv || id == ITEM_NONE || count <= 0) return 0;
    int removed = 0;
    for (int i = 0; i < INVENTORY_SLOTS && removed < count; i++) {
        if (inv->slots[i].id != id) continue;
        removed += inventory_take(inv, i, count - removed);
    }
    return removed;
}

int inventory_count(const Inventory *inv, ItemId id) {
    if (!inv || id == ITEM_NONE) return 0;
    int total = 0;
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        if (inv->slots[i].id == id) total += inv->slots[i].count;
    }
    return total;
}

bool inventory_has(const Inventory *inv, ItemId id, int count) {
    if (count <= 0) return true;
    return inventory_count(inv, id) >= count;
}

bool inventory_has_space(const Inventory *inv, ItemId id, int count) {
    if (!inv || id == ITEM_NONE || id >= ITEM_COUNT || count <= 0) return false;
    int max = item_max_stack(id);
    if (max <= 0) max = 1;
    int space = 0;
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        const ItemStack *s = &inv->slots[i];
        if (stack_is_empty(s)) space += max;
        else if (s->id == id && !s->wear && !s->mods && !s->tag)
            space += max - (int)s->count;
        if (space >= count) return true;
    }
    return false;
}

void inventory_swap(Inventory *inv, int a, int b) {
    if (!inv || a < 0 || a >= INVENTORY_SLOTS || b < 0 || b >= INVENTORY_SLOTS || a == b) return;
    ItemStack tmp = inv->slots[a];
    inv->slots[a] = inv->slots[b];
    inv->slots[b] = tmp;
}

ItemStack inventory_split_half(Inventory *inv, int slot) {
    ItemStack out = stack_empty();
    if (!inv || slot < 0 || slot >= INVENTORY_SLOTS) return out;
    ItemStack *s = &inv->slots[slot];
    if (stack_is_empty(s)) return out;
    int half = ((int)s->count + 1) / 2;
    out = *s;
    out.count = (uint16_t)half;
    s->count = (uint16_t)(s->count - half);
    if (s->count == 0) *s = stack_empty();
    return out;
}

bool inventory_move_to_range(Inventory *inv, int from, int lo, int hi) {
    if (!inv || from < 0 || from >= INVENTORY_SLOTS || lo < 0 || hi > INVENTORY_SLOTS || lo >= hi) return false;
    if (from >= lo && from < hi) return false;
    ItemStack *src = &inv->slots[from];
    if (stack_is_empty(src)) return false;

    ItemStack carrying = *src;
    bool moved = false;

    /* Merge into same-item stacks with room. */
    for (int i = lo; i < hi && !stack_is_empty(&carrying); i++) {
        ItemStack *dst = &inv->slots[i];
        if (stack_is_empty(dst) || dst->id != carrying.id) continue;
        int before = dst->count;
        stack_merge(dst, &carrying);
        if (dst->count != before) moved = true;
    }
    if (!stack_is_empty(&carrying)) {
        *src = carrying;
    } else {
        *src = stack_empty();
    }
    /* Place the remainder in the first empty slot. */
    if (!stack_is_empty(&carrying)) {
        for (int i = lo; i < hi; i++) {
            if (!stack_is_empty(&inv->slots[i])) continue;
            inv->slots[i] = carrying;
            *src = stack_empty();
            moved = true;
            break;
        }
    }
    return moved;
}

void inventory_give_or_drop(Inventory *inv, ItemId id, int count, ItemDrop *out_drop) {
    if (out_drop) {
        out_drop->id = ITEM_NONE;
        out_drop->count = 0;
    }
    if (!inv || id == ITEM_NONE || count <= 0) return;
    int left = inventory_add(inv, id, count);
    if (left > 0 && out_drop) {
        int max = item_max_stack(id);
        if (max <= 0) max = 1;
        if (left > max) left = max;
        out_drop->id = id;
        out_drop->count = (uint16_t)left;
    }
}
