#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "blocks.h"
#include "crafting.h"
#include "inventory.h"
#include "items.h"

static void grid_clear(ItemStack *grid) {
    for (int i = 0; i < 9; i++) grid[i] = stack_empty();
}

static void test_block_predicates(void) {
    /* Flora and torches are non-solid, non-opaque, and visible to raycasts. */
    assert(!block_is_solid(BLOCK_FLOWER));
    assert(!block_is_solid(BLOCK_TALL_GRASS));
    assert(!block_is_solid(BLOCK_TORCH));
    assert(block_is_solid(BLOCK_STONE));
    assert(!block_is_opaque(BLOCK_FLOWER));
    assert(!block_is_opaque(BLOCK_TORCH));
    assert(block_is_opaque(BLOCK_GRASS));
    assert(block_is_replaceable(BLOCK_FLOWER));
    assert(!block_is_replaceable(BLOCK_TORCH));
    assert(!block_is_targetable(BLOCK_AIR));
    assert(!block_is_targetable(BLOCK_WATER));
    assert(block_is_targetable(BLOCK_STONE));
    assert(block_is_targetable(BLOCK_FLOWER));
    assert(block_is_targetable(BLOCK_TORCH));
    assert(block_is_light(BLOCK_TORCH));
    assert(!block_is_light(BLOCK_STONE));
}

static void test_items(void) {
    assert(ITEM_NONE == 0);
    assert((int)ITEM_BLOCK_END == (int)BLOCK_COUNT);
    assert(item_is_block((ItemId)BLOCK_STONE));
    assert(item_block((ItemId)BLOCK_STONE) == BLOCK_STONE);
    assert(!item_is_block(ITEM_STICK));
    assert(item_block(ITEM_STICK) == BLOCK_AIR);
    assert(item_from_block(BLOCK_AIR) == ITEM_NONE);
    assert(item_from_block(BLOCK_GRASS) == (ItemId)BLOCK_GRASS);
    assert(strcmp(item_name((ItemId)BLOCK_GRASS), "Grass") == 0);
    assert(strcmp(item_name(ITEM_IRON_INGOT), "Iron Ingot") == 0);
    assert(strcmp(item_name(ITEM_NONE), "Empty") == 0);
    assert(item_max_stack((ItemId)BLOCK_STONE) == 64);
    assert(item_icon((ItemId)BLOCK_STONE) == -1);
    assert(item_icon(ITEM_COAL) == ITEM_ICON_COAL);
    for (int i = 1; i < ITEM_COUNT; i++) {
        ItemDef d = item_def((ItemId)i);
        assert(d.name && d.name[0]);
        assert(d.max_stack > 0);
        if (i < ITEM_BLOCK_END) assert(d.icon == -1 && d.block == (BlockId)i);
        else assert(d.icon > 0 && d.block == BLOCK_AIR);
    }
    assert(item_icon_count() == ITEM_ICON_COUNT - 1);
    for (int icon = 1; icon < ITEM_ICON_COUNT; icon++) {
        assert(strcmp(item_icon_name(icon), "none") != 0);
    }

    assert(block_drop(BLOCK_GRASS).id == BLOCK_DIRT);
    assert(block_drop(BLOCK_STONE).id == BLOCK_STONE);
    assert(block_drop(BLOCK_COAL_ORE).id == ITEM_COAL);
    assert(block_drop(BLOCK_IRON_ORE).id == ITEM_IRON_INGOT);
    assert(block_drop(BLOCK_GEM_ORE).id == ITEM_AZURITE);
    assert(block_drop(BLOCK_TALL_GRASS).id == ITEM_PLANT_FIBER);
    assert(block_drop(BLOCK_DEAD_BUSH).id == ITEM_STICK);
    assert(block_drop(BLOCK_YELLOW_FLOWER).id == BLOCK_YELLOW_FLOWER);
    assert(block_drop(BLOCK_BEDROCK).id == ITEM_NONE);
    assert(block_drop(BLOCK_WATER).id == ITEM_NONE);
}

static void test_inventory(void) {
    Inventory inv;
    inventory_init(&inv);
    assert(inventory_count(&inv, BLOCK_STONE) == 0);
    assert(!inventory_has_space(&inv, ITEM_NONE, 1));

    /* Stack limit is 64 and fills existing partial stacks first. */
    assert(inventory_add(&inv, BLOCK_STONE, 70) == 0);
    assert(inv.slots[0].id == BLOCK_STONE && inv.slots[0].count == 64);
    assert(inv.slots[1].id == BLOCK_STONE && inv.slots[1].count == 6);
    assert(inventory_count(&inv, BLOCK_STONE) == 70);
    assert(inventory_remove(&inv, BLOCK_STONE, 10) == 10);
    assert(inventory_count(&inv, BLOCK_STONE) == 60);
    assert(inv.slots[0].count == 54 && inv.slots[1].count == 6);

    /* Fill the whole inventory and check leftover. */
    inventory_clear(&inv);
    assert(inventory_add(&inv, ITEM_COAL, 64 * INVENTORY_SLOTS) == 0);
    assert(inventory_add(&inv, ITEM_COAL, 5) == 5);
    assert(inventory_has(&inv, ITEM_COAL, 64 * INVENTORY_SLOTS));
    assert(!inventory_has_space(&inv, ITEM_COAL, 1));
    inventory_clear(&inv);

    /* Shift-click style transfer between hotbar and main storage. */
    inv.slots[0] = stack_make(BLOCK_PLANKS, 30);
    assert(inventory_move_to_range(&inv, 0, INVENTORY_HOTBAR_SLOTS, INVENTORY_SLOTS));
    assert(stack_is_empty(&inv.slots[0]));
    assert(inv.slots[INVENTORY_HOTBAR_SLOTS].id == BLOCK_PLANKS &&
           inv.slots[INVENTORY_HOTBAR_SLOTS].count == 30);
    assert(!inventory_move_to_range(&inv, 0, INVENTORY_HOTBAR_SLOTS, INVENTORY_SLOTS));

    /* Merge into partial stack in target range. */
    inv.slots[9] = stack_make(BLOCK_PLANKS, 50);
    inv.slots[1] = stack_make(BLOCK_PLANKS, 30);
    assert(inventory_move_to_range(&inv, 1, INVENTORY_HOTBAR_SLOTS, INVENTORY_SLOTS));
    assert(inv.slots[9].count == 64);
    assert(inv.slots[10].id == BLOCK_PLANKS && inv.slots[10].count == 16);

    /* Swap and split. */
    inventory_swap(&inv, 0, 9);
    assert(inv.slots[0].count == 64 && inv.slots[9].count == 0);
    ItemStack half = inventory_split_half(&inv, 0);
    assert(half.id == BLOCK_PLANKS && half.count == 32 && inv.slots[0].count == 32);
    ItemStack half2 = inventory_split_half(&inv, 9);
    assert(stack_is_empty(&half2));

    /* Give-or-drop spills leftover items. */
    inventory_clear(&inv);
    assert(inventory_add(&inv, ITEM_STICK, 64 * (INVENTORY_SLOTS - 1) + 60) == 0);
    ItemDrop drop;
    inventory_give_or_drop(&inv, ITEM_STICK, 10, &drop);
    assert(drop.id == ITEM_STICK && drop.count == 6);
    assert(inventory_count(&inv, ITEM_STICK) == 64 * (INVENTORY_SLOTS - 1) + 64);

    inventory_clear(&inv);
    inv.slots[3].id = 0xFFFF;
    inv.slots[3].count = 5;
    inv.slots[4].id = ITEM_COAL;
    inv.slots[4].count = 200;
    inventory_sanitize(&inv);
    assert(stack_is_empty(&inv.slots[3]));
    assert(inv.slots[4].count == 64);
}

static void test_crafting(void) {
    ItemStack g[9];
    grid_clear(g);
    assert(crafting_match(g, 3, 3) == -1);
    assert(crafting_result(g, 3, 3) == NULL);

    /* All logs convert to their matching planks. */
    static const struct { BlockId log; BlockId planks; } woods[] = {
        { BLOCK_LOG, BLOCK_PLANKS },
        { BLOCK_BIRCH_LOG, BLOCK_BIRCH_PLANKS },
        { BLOCK_SPRUCE_LOG, BLOCK_SPRUCE_PLANKS },
        { BLOCK_JUNGLE_LOG, BLOCK_JUNGLE_PLANKS },
        { BLOCK_ACACIA_LOG, BLOCK_ACACIA_PLANKS }
    };
    for (size_t i = 0; i < sizeof woods / sizeof woods[0]; i++) {
        grid_clear(g);
        g[4] = stack_make((ItemId)woods[i].log, 1);
        const Recipe *r = crafting_result(g, 3, 3);
        assert(r && r->output == woods[i].planks && r->count == 4);
        crafting_consume(g, 3, 3);
        assert(stack_is_empty(&g[4]));
    }

    /* Sticks accept any plank type, vertically. */
    grid_clear(g);
    g[1] = stack_make(BLOCK_PLANKS, 2);
    g[4] = stack_make(BLOCK_SPRUCE_PLANKS, 1);
    const Recipe *r = crafting_result(g, 3, 3);
    assert(r && r->output == ITEM_STICK && r->count == 4);
    crafting_consume(g, 3, 3);
    assert(g[1].count == 1 && stack_is_empty(&g[4]));

    /* Sticks must be a 1x2 column, not horizontal. */
    grid_clear(g);
    g[0] = stack_make(BLOCK_PLANKS, 1);
    g[1] = stack_make(BLOCK_PLANKS, 1);
    assert(crafting_match(g, 3, 3) == -1);

    /* Torches: coal above stick. */
    grid_clear(g);
    g[0] = stack_make(ITEM_COAL, 3);
    g[2] = stack_make(ITEM_STICK, 2);
    r = crafting_result(g, 2, 2);
    assert(r && r->output == BLOCK_TORCH && r->count == 4);
    crafting_consume(g, 2, 2);
    assert(g[0].count == 2 && g[2].count == 1);

    /* 2x2 crafting table placed in the bottom-right of a 3x3 grid. */
    grid_clear(g);
    g[4] = stack_make(BLOCK_PLANKS, 1);
    g[5] = stack_make(BLOCK_PLANKS, 1);
    g[7] = stack_make(BLOCK_PLANKS, 1);
    g[8] = stack_make(BLOCK_PLANKS, 1);
    r = crafting_result(g, 3, 3);
    assert(r && r->output == BLOCK_CRAFTING_TABLE && r->count == 1);

    /* Stone bricks and sandstone. */
    grid_clear(g);
    for (int i = 0; i < 4; i++) g[i] = stack_make(BLOCK_STONE, 1);
    r = crafting_result(g, 2, 2);
    assert(r && r->output == BLOCK_STONE_BRICKS && r->count == 4);
    grid_clear(g);
    for (int i = 0; i < 4; i++) g[i] = stack_make(BLOCK_SAND, 1);
    r = crafting_result(g, 2, 2);
    assert(r && r->output == BLOCK_SANDSTONE && r->count == 1);

    /* Mossy cobblestone works in both orientations. */
    grid_clear(g);
    g[0] = stack_make(BLOCK_MOSS, 1);
    g[1] = stack_make(BLOCK_COBBLESTONE, 1);
    r = crafting_result(g, 3, 3);
    assert(r && r->output == BLOCK_MOSSY_COBBLESTONE);
    grid_clear(g);
    g[0] = stack_make(BLOCK_MOSS, 1);
    g[3] = stack_make(BLOCK_COBBLESTONE, 1);
    r = crafting_result(g, 3, 3);
    assert(r && r->output == BLOCK_MOSSY_COBBLESTONE);

    /* Wool from plant fiber. */
    grid_clear(g);
    for (int i = 0; i < 4; i++) g[i] = stack_make(ITEM_PLANT_FIBER, 1);
    r = crafting_result(g, 2, 2);
    assert(r && r->output == BLOCK_WOOL && r->count == 1);

    /* 3x3 recipes need a full 3x3 grid and do not match inside 2x2. */
    grid_clear(g);
    for (int i = 0; i < 9; i++) g[i] = stack_make(BLOCK_SAND, 1);
    g[4] = stack_make(ITEM_COAL, 1);
    r = crafting_result(g, 3, 3);
    assert(r && r->output == BLOCK_GLASS && r->count == 4);
    for (int i = 0; i < 4; i++) g[i] = stack_make(BLOCK_CLAY, 1);
    assert(crafting_match(g, 2, 2) == -1);
    grid_clear(g);
    for (int i = 0; i < 9; i++) g[i] = stack_make(BLOCK_CLAY, 1);
    r = crafting_result(g, 3, 3);
    assert(r && r->output == BLOCK_BRICKS && r->count == 4);
    /* Wrong center ingredient breaks the glass recipe. */
    grid_clear(g);
    for (int i = 0; i < 9; i++) g[i] = stack_make(BLOCK_SAND, 1);
    assert(crafting_match(g, 3, 3) == -1);

    /* Ingredient tags. */
    assert(crafting_ingredient_matches(ING_ANY_LOG, (ItemId)BLOCK_JUNGLE_LOG));
    assert(!crafting_ingredient_matches(ING_ANY_LOG, (ItemId)BLOCK_STONE));
    assert(crafting_ingredient_matches(ING_ANY_PLANKS, (ItemId)BLOCK_ACACIA_PLANKS));
    assert(!crafting_ingredient_matches(ING_ANY_PLANKS, (ItemId)BLOCK_LOG));
    assert(!crafting_ingredient_matches(0, (ItemId)BLOCK_STONE));
}

int main(void) {
    test_block_predicates();
    test_items();
    test_inventory();
    test_crafting();
    puts("Item/inventory/crafting tests passed");
    return 0;
}
