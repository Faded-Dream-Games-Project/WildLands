#ifndef WILDLANDS_CRAFTING_H
#define WILDLANDS_CRAFTING_H

#include <stdbool.h>
#include <stdint.h>

#include "inventory.h"

/* Ingredient values >= ING_TAG_BASE match a category instead of a single item. */
#define ING_TAG_BASE 0x8000u
enum {
    ING_ANY_LOG = ING_TAG_BASE + 1,
    ING_ANY_PLANKS
};

typedef struct Recipe {
    const char *name;
    uint8_t w, h;              /* bounding size, 1..3 */
    uint16_t pattern[9];       /* row-major w*h; 0 = must be empty */
    ItemId output;
    uint8_t count;
} Recipe;

int crafting_recipe_count(void);
/* Recipes the item is an ingredient of: fills up to max pointers, returns the total. */
int crafting_used_in(ItemId ingredient, const Recipe **out, int max);
const Recipe *crafting_recipe(int index);

bool crafting_ingredient_matches(uint16_t ingredient, ItemId id);

/* Finds the recipe matching a grid (row-major, width grid_w, height grid_h).
 * Empty border rows/columns are ignored, so 2x2 shapes work anywhere in a 3x3
 * grid. Returns a recipe index or -1. */
int crafting_match(const ItemStack *grid, int grid_w, int grid_h);
const Recipe *crafting_result(const ItemStack *grid, int grid_w, int grid_h);

/* Consumes one of every non-empty ingredient in the grid (after a match). */
void crafting_consume(ItemStack *grid, int grid_w, int grid_h);

#endif
