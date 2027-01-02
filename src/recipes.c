#include "workshop.h"
#include "crafting.h"

#include "skills.h"
#include "mods.h"
#include <stdio.h>

// The workbench and the recipe book share the original shaped recipes.
// Families below can be made directly from the book at the named station.
Formula formula(ItemId id) {
    Formula f = { .output = id };
    ItemDef it = item_def(id);
    if (!id || id >= ITEM_COUNT) return f;
    for (int i = 0; i < crafting_recipe_count(); i++) {
        const Recipe *r = crafting_recipe(i);
        if (r->output != id || id == BLOCK_GLASS || id == BLOCK_BRICKS) continue;
        f.count = r->count;
        if (r->w == 3 || r->h == 3) f.station = BLOCK_CRAFTING_TABLE;
        for (int j = 0; j < r->w * r->h; j++) {
            ItemId cell = r->pattern[j];
            if (!cell) continue;
            for (int k = 0; k < 3; k++)
                if (!f.material[k] || f.material[k] == cell) {
                    f.material[k] = cell;
                    f.amount[k]++;
                    break;
                }
        }
        return f;
    }
#define MAKE(n, station, a, x, b, y, c, z)                                                                   \
    return (Formula) {                                                                                       \
        id, { a, b, c }, n, { x, y, z }, station, false                                                      \
    }
#define HEAT(n, station, a, x, b, y)                                                                         \
    return (Formula) {                                                                                       \
        id, { a, b }, n, { x, y }, station, true                                                             \
    }
    switch (id) {
    case BLOCK_COBBLESTONE: MAKE(1, 0, BLOCK_STONE, 1, 0, 0, 0, 0);
    case BLOCK_CRACKED_STONE_BRICKS: HEAT(1, BLOCK_FURNACE, BLOCK_STONE_BRICKS, 1, 0, 0);
    case BLOCK_CHISELED_STONE_BRICKS: MAKE(1, BLOCK_STONECUTTER, BLOCK_STONE_BRICKS, 1, 0, 0, 0, 0);
    case BLOCK_GLASS: HEAT(4, BLOCK_FURNACE, BLOCK_SAND, 4, 0, 0);
    case BLOCK_BRICKS: HEAT(4, BLOCK_KILN, BLOCK_CLAY, 4, 0, 0);
    case BLOCK_TERRACOTTA: HEAT(2, BLOCK_KILN, BLOCK_CLAY, 2, 0, 0);
    case BLOCK_LANTERN: MAKE(1, BLOCK_CRAFTING_TABLE, BLOCK_TORCH, 1, ITEM_IRON_INGOT, 1, 0, 0);
    case BLOCK_BOOKS: MAKE(1, BLOCK_CRAFTING_TABLE, ITEM_BOOK, 2, ING_ANY_PLANKS, 3, 0, 0);
    case BLOCK_COPPER_BLOCK: MAKE(1, 0, ITEM_COPPER_INGOT, 4, 0, 0, 0, 0);
    case BLOCK_IRON_BLOCK: MAKE(1, 0, ITEM_IRON_INGOT, 4, 0, 0, 0, 0);
    case BLOCK_GILT_BLOCK: MAKE(1, 0, ITEM_GOLD_INGOT, 4, 0, 0, 0, 0);
    case BLOCK_STEEL_BLOCK: MAKE(1, 0, ITEM_STEEL, 4, 0, 0, 0, 0);
    case BLOCK_VOIDSTEEL_BLOCK: HEAT(1, BLOCK_BLAST_FURNACE, BLOCK_VOIDSTEEL_ORE, 2, ITEM_STEEL, 1);
    case BLOCK_RUNE_DUST: MAKE(8, 0, ITEM_COAL, 1, ITEM_COPPER_INGOT, 1, 0, 0);
    case BLOCK_HAY: MAKE(1, 0, ITEM_GRAIN, 4, 0, 0, 0, 0);
    case BLOCK_HONEYCOMB: MAKE(1, 0, ITEM_HONEY, 3, 0, 0, 0, 0);
    case BLOCK_SPAWNER: MAKE(1, BLOCK_ALTAR, BLOCK_OBSIDIAN, 4, ITEM_RELIC, 1, ITEM_STARSTONE_SHARD, 1);
    case ITEM_IRON_INGOT: HEAT(2, BLOCK_FURNACE, BLOCK_IRON_ORE, 1, 0, 0);
    case ITEM_COPPER_INGOT: HEAT(2, BLOCK_FURNACE, BLOCK_COPPER_ORE, 1, 0, 0);
    case ITEM_GOLD_INGOT: HEAT(2, BLOCK_BLAST_FURNACE, BLOCK_GOLD_ORE, 1, 0, 0);
    case ITEM_TIN_INGOT: HEAT(2, BLOCK_FURNACE, BLOCK_TIN_ORE, 1, 0, 0);
    case ITEM_SILVER_INGOT: HEAT(2, BLOCK_BLAST_FURNACE, BLOCK_SILVER_ORE, 1, 0, 0);
    case ITEM_STEEL: HEAT(2, BLOCK_BLAST_FURNACE, ITEM_IRON_INGOT, 2, ITEM_COKE, 1);
    case ITEM_COKE: HEAT(4, BLOCK_COKE_OVEN, ITEM_COAL, 2, 0, 0);
    case ITEM_GAS: HEAT(4, BLOCK_COKE_OVEN, ITEM_COKE, 1, ITEM_BOTTLE, 1);
    case ITEM_SHEARS:
    case ITEM_FLINT:
    case ITEM_BUCKET: MAKE(1, BLOCK_CRAFTING_TABLE, ITEM_IRON_INGOT, 2, 0, 0, 0, 0);
    case ITEM_SHIELD:
    case ITEM_BARDING: MAKE(1, BLOCK_SMITH, ITEM_IRON_INGOT, 3, BLOCK_WOOL, 1, 0, 0);
    case ITEM_BOW:
    case ITEM_CROSSBOW:
        MAKE(1, BLOCK_FLETCHER, ITEM_STICK, 3, ITEM_PLANT_FIBER, 2, id == ITEM_BOW ? 0 : ITEM_STEEL,
             id == ITEM_BOW ? 0 : 1);
    case ITEM_ARROW: MAKE(8, BLOCK_FLETCHER, ITEM_STICK, 2, BLOCK_GRAVEL, 1, 0, 0);
    case ITEM_ARROW_FIRE: MAKE(4, BLOCK_FLETCHER, ITEM_ARROW, 4, ITEM_EMBER_SHARD, 1, 0, 0);
    case ITEM_ARROW_FROST: MAKE(4, BLOCK_FLETCHER, ITEM_ARROW, 4, BLOCK_ICE, 1, 0, 0);
    case ITEM_ARROW_VENOM: MAKE(4, BLOCK_FLETCHER, ITEM_ARROW, 4, BLOCK_RED_MUSHROOM, 1, 0, 0);
    case ITEM_ARROW_VOLT: MAKE(4, BLOCK_FLETCHER, ITEM_ARROW, 4, BLOCK_VOLTAIC_ORE, 1, 0, 0);
    case ITEM_BRUSH:
    case ITEM_ROD:
    case ITEM_LEAD: MAKE(1, 0, ITEM_STICK, 2, ITEM_PLANT_FIBER, 2, 0, 0);
    case ITEM_SPYGLASS: MAKE(1, BLOCK_GLASSWORKS, BLOCK_GLASS, 1, ITEM_COPPER_INGOT, 2, 0, 0);
    case ITEM_COMPASS:
    case ITEM_CLOCK:
        MAKE(1, BLOCK_CRAFTING_TABLE, BLOCK_RUNE_DUST, 1,
             id == ITEM_COMPASS ? ITEM_IRON_INGOT : ITEM_GOLD_INGOT, 2, 0, 0);
    case ITEM_MAP:
    case ITEM_PLAN: MAKE(1, BLOCK_CARTOGRAPHER, ITEM_PLANT_FIBER, 3, ITEM_COAL, 1, 0, 0);
    case ITEM_BOOK: MAKE(1, 0, ITEM_PLANT_FIBER, 3, 0, 0, 0, 0);
    case ITEM_PACK:
    case ITEM_BUNDLE:
    case ITEM_SADDLE: MAKE(1, BLOCK_LOOM, BLOCK_WOOL, id == ITEM_PACK ? 4 : 2, ITEM_PLANT_FIBER, 2, 0, 0);
    case ITEM_BOTTLE: HEAT(3, BLOCK_GLASSWORKS, BLOCK_GLASS, 1, 0, 0);
    case ITEM_FERTILIZER: MAKE(3, 0, ITEM_PLANT_FIBER, 2, BLOCK_DIRT, 1, 0, 0);
    case ITEM_HERB: MAKE(1, 0, ITEM_PLANT_FIBER, 2, 0, 0, 0, 0);
    case ITEM_BREAD: HEAT(2, BLOCK_FURNACE, ITEM_GRAIN, 3, 0, 0);
    case ITEM_PIE: HEAT(2, BLOCK_SMOKER, ITEM_PUMPKIN, 1, ITEM_GRAIN, 2);
    case ITEM_STEW: HEAT(2, BLOCK_COOKPOT, ITEM_POTATO, 1, ITEM_CARROT, 1);
    case ITEM_ROAST: HEAT(1, BLOCK_CAMPFIRE, ITEM_TROUT, 1, 0, 0);
    case ITEM_FEAST: MAKE(2, BLOCK_COOKPOT, ITEM_BREAD, 1, ITEM_PIE, 1, ITEM_STEW, 1);
    case ITEM_PATTERN: MAKE(2, BLOCK_LOOM, ITEM_PLANT_FIBER, 1, ITEM_COAL, 1, 0, 0);
    case ITEM_ROCKET: MAKE(4, BLOCK_CRAFTING_TABLE, ITEM_COAL, 1, ITEM_PLANT_FIBER, 2, 0, 0);
    default: break;
    }
    if (id >= BLOCK_STONE_SLAB && id < BLOCK_COUNT) {
        BlockInfo b = block_info(id);
        int dye = block_color(id);
        if (dye >= 0)
            MAKE(b.shape == SH_PANE ? 4 : 1, BLOCK_LOOM, b.base, 1, ITEM_DYE_WHITE + 2 * dye, 1,
                 b.shape == SH_BED ? BLOCK_WOOL : 0, b.shape == SH_BED ? 2 : 0);
        if (b.shape == SH_CROP) MAKE(2, 0, BLOCK_DIRT, 1, ITEM_PLANT_FIBER, 1, 0, 0);
        if (b.shelf == CAT_BUILD && b.tool == TK_PICK && b.shape != SH_CUBE)
            MAKE(b.shape == SH_SLAB ? 2 : 1, BLOCK_STONECUTTER, b.base, 1, 0, 0, 0, 0);
        if ((b.shelf == CAT_RUNE || b.shelf == CAT_TRANSIT) && b.shape != SH_BUTTON && b.shape != SH_PLATE &&
            id != BLOCK_LEVER)
            MAKE(b.shape == SH_RAIL ? 8 : 1, BLOCK_CRAFTING_TABLE, b.base, 1, BLOCK_RUNE_DUST, 1,
                 ITEM_COPPER_INGOT, 1);
        MAKE(b.shape == SH_SLAB ? 2 : 1, BLOCK_CRAFTING_TABLE,
             b.base == BLOCK_PLANKS ? ING_ANY_PLANKS : b.base, b.shelf == CAT_STATION ? 2 : 1, 0, 0, 0, 0);
    }
    if (id >= ITEM_WOOD_PICK && id <= ITEM_DAWN_BOOTS) {
        const ItemId metals[] = {
            0,          ING_ANY_PLANKS,  BLOCK_STONE,          ITEM_COPPER_INGOT,     ITEM_IRON_INGOT,
            ITEM_STEEL, ITEM_GOLD_INGOT, ITEM_STARSTONE_SHARD, BLOCK_VOIDSTEEL_BLOCK, BLOCK_CRYSTAL,
            ITEM_RELIC
        };
        MAKE(1, it.tier <= 2 ? BLOCK_CRAFTING_TABLE : BLOCK_SMITH, metals[it.tier],
             it.tool >= TK_HELM ? 4 : 2, ITEM_STICK, 1, it.tier == 10 ? ITEM_STARSTONE_SHARD : 0,
             it.tier == 10 ? 1 : 0);
    }
    if (it.tool == TK_POTION) {
        int kind = (id - ITEM_HEAL) / 3, variant = (id - ITEM_HEAL) % 3;
        const ItemId catalyst[] = { ITEM_HONEY, ITEM_COFFEE,        ITEM_BEET,   ITEM_GRAPES,
                                    ITEM_RICE,  ITEM_EMBER_SHARD,   ITEM_CARROT, ITEM_CORN,
                                    ITEM_TEA,   BLOCK_RED_MUSHROOM, ITEM_POTATO, ITEM_PUMPKIN,
                                    ITEM_APPLE };
        if (variant) MAKE(1, BLOCK_BREWER, id - variant, 1, variant == 1 ? ITEM_COAL : ITEM_GAS, 1, 0, 0);
        MAKE(1, BLOCK_BREWER, ITEM_BOTTLE, 1, ITEM_HERB, 1, catalyst[kind], 1);
    }
    if (it.tool == TK_DYE) {
        if ((id - ITEM_DYE_WHITE) % 2) MAKE(4, BLOCK_CAULDRON, id - 1, 1, BLOCK_CLAY, 1, 0, 0);
        MAKE(3, 0, ITEM_PLANT_FIBER, 1, 0, 0, 0, 0);
    }
    return f;
#undef MAKE
#undef HEAT
}
bool near_station(Workshop *a, BlockId b) {
    if (!b) return true;
    Coord p = player_cell(a);
    for (int x = -4; x <= 4; x++)
        for (int y = -3; y <= 3; y++)
            for (int z = -4; z <= 4; z++) {
                Coord q = point(p, x, y, z);
                if (resident(a, q) && sample_at(a, q).id == b) return true;
            }
    return false;
}
static bool use_parts(Inventory *inv, ItemId id, int amount) {
    for (int i = 0; i < INVENTORY_SLOTS && amount; i++)
        if (crafting_ingredient_matches(id, inv->slots[i].id)) amount -= inventory_take(inv, i, amount);
    return amount == 0;
}
bool workshop_make(Workshop *a, ItemId id) {
    if (!id || id >= ITEM_COUNT) return false;
    /* Recipes that wait for an advancement stay locked until it is made. */
    const char *gate = recipe_gate(id);
    if (gate && (!a->progress || !progress_has(a->progress, advancement_index(gate))))
        return feedback(a, TextFormat("Unlocks with the advancement: %s", advancement_name(gate)));
    Inventory trial = *a->inv;
    if (a->data->creative) {
        ItemStack *slot = trial.slots + a->player->hotbar_index;
        ItemStack previous = *slot;
        *slot = stack_make(id, item_max_stack(id));
        if (previous.id && !stack_matches(&previous, slot) && inventory_add_stack(&trial, previous))
            return feedback(a, "Make room for the previous stack first.");
    } else {
        Formula f = formula(id);
        if (!f.count) return feedback(a, "Gather or trade for this item.");
        if (!near_station(a, f.station)) return feedback(a, "Move closer to the required station.");
        for (int i = 0; i < 3; i++)
            if (!use_parts(&trial, f.material[i], f.amount[i])) return feedback(a, "Missing ingredients");
        if (f.fuel && !inventory_remove(&trial, ITEM_COAL, 1) && !inventory_remove(&trial, ITEM_COKE, 1) &&
            !inventory_remove(&trial, ITEM_GAS, 1))
            return feedback(a, "Add coal, coke or fuel gas.");
        if (inventory_add(&trial, id, f.count)) return feedback(a, "Inventory full");
    }
    *a->inv = trial;
    if (a->progress) progress_add(a->progress, STAT_ITEMS_CRAFTED, 1);
    feedback(a, item_name(id));
    return true;
}
ItemId market_item(Workshop *a, int i) {
    static const ItemId goods[][10] = {
        { ITEM_GRAIN, ITEM_APPLE, ITEM_HONEY, ITEM_CARROT, ITEM_CORN, ITEM_STEW, ITEM_TEA, ITEM_PUMPKIN,
          ITEM_BREAD, ITEM_FERTILIZER },
        { ITEM_COAL, BLOCK_STONE, ITEM_COPPER_INGOT, ITEM_IRON_INGOT, ITEM_STEEL, ITEM_SHEARS,
          ITEM_STARSTONE_SHARD, ITEM_ARROW, ITEM_COKE, ITEM_TIN_INGOT },
        { BLOCK_WOOL, ITEM_PLANT_FIBER, ITEM_BOOK, ITEM_PATTERN, ITEM_DYE_WHITE, ITEM_DYE_RED, ITEM_PACK,
          ITEM_BUNDLE, BLOCK_GLASS, ITEM_HERB },
        { ITEM_TROUT, ITEM_CARP, ITEM_TUNA, ITEM_DISC, ITEM_DISC_TWO, ITEM_RELIC, ITEM_FOSSIL, ITEM_BARDING,
          ITEM_LEAD, ITEM_ROCKET }
    };
    return goods[a->merchant % 4][(i + a->trade) % 10];
}
int market_price(Workshop *a, int i) {
    static const int base[4][10] = { { 2, 2, 3, 2, 2, 6, 2, 3, 5, 2 },
                                     { 2, 2, 3, 5, 10, 12, 25, 2, 4, 4 },
                                     { 4, 2, 4, 3, 2, 2, 25, 10, 3, 2 },
                                     { 4, 5, 6, 40, 40, 60, 35, 20, 12, 4 } };
    int price = base[a->merchant % 4][(i + a->trade) % 10] + a->demand[a->merchant][i];
    /* Villages with a good standing with the player charge a little less,
     * and a seasoned haggler talks them down further. */
    if (a->data->reputation >= 20) price = price * 9 / 10;
    if (skill_perk(a->progress, SKILL_TRADING, 0)) price = price * 9 / 10;
    return price < 2 ? 2 : price;
}
void market_trade(Workshop *a, int i, bool buy) {
    ItemId id = market_item(a, i);
    int cost = market_price(a, i);
    Inventory trial = *a->inv;
    if (!buy && id == ITEM_PACK)
        for (int j = 0; j < INVENTORY_SLOTS; j++)
            if (trial.slots[j].id == id && trial.slots[j].mods) {
                feedback(a, "Cannot sell an opened backpack.");
                return;
            }
    if (!buy && id == ITEM_BUNDLE) {
        feedback(a, "Bundles are purchase only.");
        return;
    }
    if (inventory_remove(&trial, buy ? ITEM_COIN : id, buy ? cost : 1) != (buy ? cost : 1)) {
        feedback(a, buy ? "Not enough crowns" : "Missing trade item");
        return;
    }
    if (inventory_add(&trial, buy ? id : ITEM_COIN, buy ? 1 : cost / 2)) {
        feedback(a, "Inventory full");
        return;
    }
    *a->inv = trial;
    /* Every fair trade earns a little standing with the villages. */
    if (a->data->reputation < 100) a->data->reputation++;
    if (a->progress) progress_add(a->progress, STAT_TRADES, 1);
    if (abs(a->demand[a->merchant][i]) < 6 || ((a->demand[a->merchant][i] > 0) != buy))
        a->demand[a->merchant][i] += buy ? 1 : -1;
    /* A mod's event rules may thank the player for the trade with a gift. */
    ItemId gift;
    int gifts;
    char say[80];
    if (mods_event("trade", item_name(id), &gift, &gifts, say, sizeof say)) {
        if (inventory_add(a->inv, gift, gifts) && a->drops) drops_spawn(a->drops, a->player->pos, gift, gifts);
        if (*say) feedback(a, say);
    }
    feedback(a, buy ? "Purchase complete" : "Sold for crowns");
}
