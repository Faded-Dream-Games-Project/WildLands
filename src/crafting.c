#include <string.h>

#include "crafting.h"
#include "mods.h"

#include <stddef.h>

#define ANY_LOG ING_ANY_LOG
#define ANY_PLANKS ING_ANY_PLANKS

static const Recipe RECIPES[] = {
    /* Logs -> planks (one per wood type). */
    { "Oak Planks", 1, 1, { BLOCK_LOG }, BLOCK_PLANKS, 4 },
    { "Birch Planks", 1, 1, { BLOCK_BIRCH_LOG }, BLOCK_BIRCH_PLANKS, 4 },
    { "Spruce Planks", 1, 1, { BLOCK_SPRUCE_LOG }, BLOCK_SPRUCE_PLANKS, 4 },
    { "Jungle Planks", 1, 1, { BLOCK_JUNGLE_LOG }, BLOCK_JUNGLE_PLANKS, 4 },
    { "Acacia Planks", 1, 1, { BLOCK_ACACIA_LOG }, BLOCK_ACACIA_PLANKS, 4 },

    { "Sticks", 1, 2, { ANY_PLANKS, ANY_PLANKS }, ITEM_STICK, 4 },
    { "Ember Wand", 1, 3, { ITEM_COAL, ITEM_AZURITE, ITEM_STICK }, ITEM_WAND_EMBER, 1 },
    { "Frost Wand", 1, 3, { BLOCK_ICE, ITEM_AZURITE, ITEM_STICK }, ITEM_WAND_FROST, 1 },
    { "Storm Wand", 1, 3, { ITEM_STARSTONE_SHARD, ITEM_AZURITE, ITEM_STICK }, ITEM_WAND_STORM, 1 },
    { "Torches", 1, 2, { ITEM_COAL, ITEM_STICK }, BLOCK_TORCH, 4 },
    { "Crafting Table", 2, 2, { ANY_PLANKS, ANY_PLANKS,
                                ANY_PLANKS, ANY_PLANKS }, BLOCK_CRAFTING_TABLE, 1 },
    { "Stone Bricks", 2, 2, { BLOCK_STONE, BLOCK_STONE,
                              BLOCK_STONE, BLOCK_STONE }, BLOCK_STONE_BRICKS, 4 },
    { "Sandstone", 2, 2, { BLOCK_SAND, BLOCK_SAND,
                           BLOCK_SAND, BLOCK_SAND }, BLOCK_SANDSTONE, 1 },
    { "Mossy Cobblestone", 2, 1, { BLOCK_MOSS, BLOCK_COBBLESTONE }, BLOCK_MOSSY_COBBLESTONE, 1 },
    { "Mossy Cobblestone", 1, 2, { BLOCK_MOSS, BLOCK_COBBLESTONE }, BLOCK_MOSSY_COBBLESTONE, 1 },
    { "Wool", 2, 2, { ITEM_PLANT_FIBER, ITEM_PLANT_FIBER,
                      ITEM_PLANT_FIBER, ITEM_PLANT_FIBER }, BLOCK_WOOL, 1 },

    /* 3x3 recipes: these need a Crafting Table nearby. */
    { "Glass", 3, 3, { BLOCK_SAND, BLOCK_SAND, BLOCK_SAND,
                       BLOCK_SAND, ITEM_COAL, BLOCK_SAND,
                       BLOCK_SAND, BLOCK_SAND, BLOCK_SAND }, BLOCK_GLASS, 4 },
    { "Bricks", 3, 3, { BLOCK_CLAY, BLOCK_CLAY, BLOCK_CLAY,
                        BLOCK_CLAY, BLOCK_CLAY, BLOCK_CLAY,
                        BLOCK_CLAY, BLOCK_CLAY, BLOCK_CLAY }, BLOCK_BRICKS, 4 }
};

#undef ANY_LOG
#undef ANY_PLANKS

/* Recipes the item is an ingredient of (through group wildcards too): fills
 * up to max recipe pointers and returns the total number of them. */
int crafting_used_in(ItemId ingredient, const Recipe **out, int max) {
    int n = 0;
    for (int i = 0; i < crafting_recipe_count(); i++) {
        const Recipe *r = crafting_recipe(i);
        for (int j = 0; j < r->w * r->h; j++)
            if (r->pattern[j] && crafting_ingredient_matches(r->pattern[j], ingredient)) {
                if (n < max) out[n] = r;
                n++;
                break;
            }
    }
    return n;
}

int crafting_recipe_count(void) {
    const Mods *mods = mods_active();
    return (int)(sizeof(RECIPES) / sizeof(RECIPES[0])) + (mods ? mods->recipe_count : 0);
}

const Recipe *crafting_recipe(int index) {
    if (index < 0 || index >= crafting_recipe_count()) return NULL;
    size_t built_in = sizeof(RECIPES) / sizeof(RECIPES[0]);
    if (index < (int)built_in) return &RECIPES[index];
    /* Recipes from data packs, shown through the same shape. */
    static Recipe extra;
    const ModRecipe *r = &mods_active()->recipes[index - (int)built_in];
    extra.name = r->name;
    extra.w = r->w, extra.h = r->h;
    memcpy(extra.pattern, r->pattern, sizeof extra.pattern);
    extra.output = r->output;
    extra.count = r->count;
    return &extra;
}

bool crafting_ingredient_matches(uint16_t ingredient, ItemId id) {
    if (ingredient == 0 || id == ITEM_NONE) return false;
    if (ingredient < ING_TAG_BASE) return id == ingredient;
    switch (ingredient) {
    case ING_ANY_LOG:
        return item_is_block(id) && block_is_log(item_block(id));
    case ING_ANY_PLANKS:
        return item_is_block(id) && block_is_planks(item_block(id));
    default:
        return false;
    }
}

int crafting_match(const ItemStack *grid, int grid_w, int grid_h) {
    if (!grid || grid_w <= 0 || grid_h <= 0 || grid_w > 3 || grid_h > 3) return -1;

    int min_x = grid_w, min_y = grid_h, max_x = -1, max_y = -1;
    for (int y = 0; y < grid_h; y++) {
        for (int x = 0; x < grid_w; x++) {
            if (stack_is_empty(&grid[y * grid_w + x])) continue;
            if (x < min_x) min_x = x;
            if (x > max_x) max_x = x;
            if (y < min_y) min_y = y;
            if (y > max_y) max_y = y;
        }
    }
    if (max_x < min_x || max_y < min_y) return -1;

    int bw = max_x - min_x + 1;
    int bh = max_y - min_y + 1;

    int count = crafting_recipe_count();
    for (int r = 0; r < count; r++) {
        const Recipe *rec = &RECIPES[r];
        if (rec->w != bw || rec->h != bh) continue;
        bool ok = true;
        for (int y = 0; y < bh && ok; y++) {
            for (int x = 0; x < bw && ok; x++) {
                const ItemStack *s = &grid[(min_y + y) * grid_w + (min_x + x)];
                uint16_t ing = rec->pattern[y * rec->w + x];
                if (ing == 0) {
                    if (!stack_is_empty(s)) ok = false;
                } else if (!crafting_ingredient_matches(ing, s->id)) {
                    ok = false;
                }
            }
        }
        if (ok) return r;
    }
    return -1;
}

const Recipe *crafting_result(const ItemStack *grid, int grid_w, int grid_h) {
    int idx = crafting_match(grid, grid_w, grid_h);
    return idx >= 0 ? &RECIPES[idx] : NULL;
}

void crafting_consume(ItemStack *grid, int grid_w, int grid_h) {
    if (!grid || grid_w <= 0 || grid_h <= 0) return;
    for (int i = 0; i < grid_w * grid_h; i++) {
        if (stack_is_empty(&grid[i])) continue;
        grid[i].count--;
        if (grid[i].count == 0) grid[i] = stack_empty();
    }
}
