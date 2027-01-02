/* Mods: discovery, manifests, validation, resource resolution, data packs,
 * the runtime block/item/event registry and the disabled list. */
#include "mods.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "crafting.h"
#include "creatures.h"

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    assert(f);
    fputs(text, f);
    fclose(f);
}

int main(int argc, char **argv) {
    const char *tmp = argc > 1 ? argv[1] : "/tmp";
    char dir[256], path[2200];
    snprintf(dir, sizeof dir, "%.200s/wl_mods_test", tmp);
    snprintf(path, sizeof path, "rm -rf '%s' && mkdir -p '%s/mods/alpha/data' '%s/mods/alpha/audio' '%s/mods/beta' '%s/mods/old' '%s/mods/needy/data' '%s/assets/audio'",
             dir, dir, dir, dir, dir, dir, dir);
    assert(system(path) == 0);
    write_file((snprintf(path, sizeof path, "%s/mods/alpha/manifest.txt", dir), path), "id = alpha\nname = Alpha\ngame_version = 0.4.9\n");
    write_file((snprintf(path, sizeof path, "%s/mods/alpha/data/dialogue.txt", dir), path), "# comment\nsmith = Fine steel today.\nweaver = Warm wool.\nfarmer = Apples!\nbaker = no such job\n");
    write_file((snprintf(path, sizeof path, "%s/mods/alpha/data/loot.txt", dir), path), "Sheep | Raw Meat | 1 | 2\nNobody | Bone | 1 | 1\nHollow Stalker | #9999 | 1 | 1\nHollow Stalker | Bone | 4 | 2\n");
    write_file((snprintf(path, sizeof path, "%s/mods/alpha/data/recipes.txt", dir), path), "Torch Bundle | 1 | 2 | Coal | 1 | Coal,Stick\nBroken | 4 | 1 | Coal | 1 | Coal\nAlpha Bricks | 1 | 1 | alpha_brick | 2 | Stone,Stone\n");
    write_file((snprintf(path, sizeof path, "%s/mods/alpha/data/blocks.txt", dir), path), "# key | Label | base block\nalpha_brick | Alpha Brick | stone_bricks\nbroken | Broken | no_such_block\n");
    write_file((snprintf(path, sizeof path, "%s/mods/alpha/data/items.txt", dir), path), "alpha_charm | Alpha Charm | Gold Ingot | 16\nalpha_coin | Alpha Coin | Coal\n");
    write_file((snprintf(path, sizeof path, "%s/mods/alpha/data/events.txt", dir), path), "# event match | give item count | say text\ndefeat Sheep | give alpha_charm 1 | The shepherd's charm is yours.\ndefeat * | give Coal 2 | The forest spirits thank you.\ntrade Wool | give alpha_brick 2 | Woven into something new.\ntrade Coal | give Nothing 5\n");
    write_file((snprintf(path, sizeof path, "%s/mods/alpha/audio/hit.wav", dir), path), "fake");
    write_file((snprintf(path, sizeof path, "%s/assets/audio/hit.wav", dir), path), "base");
    write_file((snprintf(path, sizeof path, "%s/mods/beta/manifest.txt", dir), path), "id = beta\ngame_version = 0.4\ndepends = alpha, gamma\n");
    write_file((snprintf(path, sizeof path, "%s/mods/old/manifest.txt", dir), path), "id = old\ngame_version = 0.3\n");
    write_file((snprintf(path, sizeof path, "%s/mods/needy/data/loot.txt", dir), path), "Cow | Leather | 1 | 1\n"); /* no manifest */

    Mods m;
    assert(mods_scan(&m, dir, "0.4.1", "") == 1 && m.count == 4); /* alpha, beta, old, needy */
    int alpha = -1, beta = -1, old = -1, needy = -1;
    for (int i = 0; i < m.count; i++) {
        if (!strcmp(m.items[i].id, "alpha")) alpha = i;
        if (!strcmp(m.items[i].id, "beta")) beta = i;
        if (!strcmp(m.items[i].id, "old")) old = i;
        if (!strcmp(m.items[i].id, "needy") || !m.items[i].id[0]) needy = i;
    }
    assert(alpha >= 0 && beta >= 0 && old >= 0 && needy >= 0);
    assert(mods_enabled(&m.items[alpha]) && !strcmp(m.items[alpha].name, "Alpha"));
    assert(!mods_enabled(&m.items[beta]) && strstr(m.items[beta].problem, "gamma"));
    assert(!mods_enabled(&m.items[old]) && strstr(m.items[old].problem, "0.3"));
    assert(!mods_enabled(&m.items[needy]) && strstr(m.items[needy].problem, "manifest"));
    /* Resource resolution: the enabled mod's file wins over the base assets;
     * files only in the base still resolve; missing files do not. */
    char resolved[1500];
    assert(mods_resolve(&m, "audio/hit.wav", resolved, sizeof resolved) && strstr(resolved, "/mods/alpha/"));
    assert(mods_resolve(&m, "audio/step.wav", resolved, sizeof resolved) == false);
    assert(!mods_resolve(NULL, "audio/hit.wav", resolved, sizeof resolved));
    /* Loaders' path helper: a mod's file wins, anything else lands under the
     * assets root the loader was given. */
    char assets_root[300];
    snprintf(assets_root, sizeof assets_root, "%s/assets", dir);
    assert(strstr(mods_asset_under(assets_root, "audio/%s.wav", "hit"), "/mods/alpha/audio/hit.wav"));
    assert(strstr(mods_asset_under(assets_root, "audio/%s.wav", "step"), "/assets/audio/step.wav"));
    assert(strstr(mods_asset_under(assets_root, "textures/blocks/%s.png", "stone"), "/assets/textures/blocks/stone.png"));
    assert(!strcmp(mods_asset_under(NULL, "ui/title.txt"), "./ui/title.txt"));
    /* Data packs: only enabled mods contribute; bad lines are skipped. Blocks
     * and items register first, so the rules below can name them. */
    assert(mods_load_data(&m) == 6);
    assert(m.dialogue_count[1] == 1 && m.dialogue_count[2] == 1 && m.dialogue_count[0] == 1);
    assert(!strcmp(m.dialogue[1][0], "Fine steel today."));
    assert(m.loot_count == 2 && m.loot[0].kind == CRE_SHEEP && m.loot[0].item == ITEM_MEAT && m.loot[0].max == 2);
    assert(m.loot[1].kind == CRE_HOLLOW_STALKER && m.loot[1].item == ITEM_BONE && m.loot[1].min == 4 && m.loot[1].max == 4);
    assert(m.block_count == 1 && !strcmp(m.blocks[0].key, "alpha_brick") && !strcmp(m.blocks[0].label, "Alpha Brick"));
    assert(!strcmp(m.blocks[0].origin, "Alpha")); /* remembered for the catalog */
    assert(m.blocks[0].base == BLOCK_STONE_BRICKS);
    assert(m.item_count == 2 && !strcmp(m.mod_items[0].label, "Alpha Charm") && m.mod_items[0].stack == 16);
    assert(!strcmp(m.mod_items[0].origin, "Alpha"));
    assert(m.mod_items[1].base == ITEM_COAL && m.mod_items[1].stack == 64);
    assert(m.event_count == 3 && !strcmp(m.events[0].say, "The shepherd's charm is yours."));
    /* Runtime blocks live above every item id, so their item form (which keeps
     * "item id == block id") cannot collide with gear items. */
    int brick = block_from_key("alpha_brick");
    assert(brick == MOD_BLOCK_FIRST && brick >= (int)ITEM_COUNT);
    assert(!strcmp(block_name(brick), "Alpha Brick"));
    assert(block_info(brick).tool == block_info(BLOCK_STONE_BRICKS).tool);
    assert(block_face_tile(brick, FACE_PZ) == block_face_tile(BLOCK_STONE_BRICKS, FACE_PZ));
    assert(block_material((BlockId)brick) == MAT_STONE); /* a mod block sounds like its base */
    assert(block_from_key("broken") < 0);
    assert(!strcmp(item_def((ItemId)brick).name, "Alpha Brick")); /* was the gear item before the fix */
    assert(item_is_block((ItemId)brick) && item_block((ItemId)brick) == brick);
    /* Runtime items: named by key, appended after the built-ins. */
    assert(item_from_name("alpha_charm") == ITEM_COUNT && item_from_name("ALPHA_COIN") == ITEM_COUNT + 1);
    assert(!strcmp(item_def(ITEM_COUNT).name, "Alpha Charm") && item_max_stack(ITEM_COUNT) == 16);
    snprintf(path, sizeof path, "#%d", brick);
    assert(item_from_name(path) == brick);
    assert(item_from_name("alpha_brick") == brick); /* a block key names its item */
    /* Event rules: specific matches first, "*" catches the rest, unknown
     * gifts are skipped at load. */
    ItemId gift;
    int count;
    char say[80];
    assert(mods_event("defeat", "Sheep", &gift, &count, say, sizeof say) && gift == ITEM_COUNT && count == 1);
    assert(mods_event("defeat", "Hollow Stalker", &gift, &count, say, sizeof say) && gift == ITEM_COAL && count == 2);
    assert(!strcmp(say, "The forest spirits thank you."));
    assert(mods_event("trade", "Wool", &gift, &count, NULL, 0) && gift == brick && count == 2);
    assert(!mods_event("trade", "Coal", &gift, &count, say, sizeof say));
    assert(!mods_event("enchant", "Wool", &gift, &count, say, sizeof say));
    assert(m.recipe_count == 2 && m.recipes[0].output == ITEM_COAL && m.recipes[0].pattern[0] == ITEM_COAL && m.recipes[0].pattern[1] == ITEM_STICK);
    assert(!strcmp(m.recipes[0].name, "Torch Bundle") && m.recipes[0].h == 2);
    assert(m.recipes[1].output == brick && m.recipes[1].count == 2); /* a recipe can output the mod's block */
    /* The crafting table exposes the mod's recipes after the built-in ones. */
    int built_in = crafting_recipe_count() - 2;
    const Recipe *extra = crafting_recipe(built_in);
    assert(extra && extra->output == ITEM_COAL && extra->count == 1 && !strcmp(extra->name, "Torch Bundle"));
    const Recipe *bricks = crafting_recipe(built_in + 1);
    assert(bricks && bricks->output == brick && bricks->count == 2 && !crafting_recipe(built_in + 2));
    /* The disabled list: plain comma-separated ids, edited in place. */
    char list[256] = "";
    mods_toggle(list, sizeof list, "alpha");
    assert(mods_disabled(list, "alpha") && !strcmp(list, "alpha"));
    mods_toggle(list, sizeof list, "BETA"); /* case-insensitive */
    assert(mods_disabled(list, "beta") && mods_disabled(list, "ALPHA"));
    mods_toggle(list, sizeof list, "alpha");
    assert(!mods_disabled(list, "alpha") && !strcmp(list, "BETA")); /* case is kept */
    /* A disabled mod is listed with a reason, loads nothing, and its runtime
     * content disappears (as it does for the game when toggled at the title). */
    snprintf(list, sizeof list, "alpha");
    assert(mods_scan(&m, dir, "0.4.1", list) == 0);
    alpha = -1;
    for (int i = 0; i < m.count; i++)
        if (!strcmp(m.items[i].id, "alpha")) alpha = i;
    assert(alpha >= 0 && !mods_enabled(&m.items[alpha]) && !strcmp(m.items[alpha].problem, "disabled"));
    assert(mods_load_data(&m) == 0 && m.block_count == 0 && m.item_count == 0 && m.event_count == 0);
    assert(block_from_key("alpha_brick") < 0 && item_from_name("alpha_charm") == ITEM_NONE);
    assert(mods_block(MOD_BLOCK_FIRST) == NULL && mods_event("defeat", "Sheep", &gift, &count, say, sizeof say) == false);
    snprintf(path, sizeof path, "rm -rf '%s'", dir);
    assert(system(path) == 0);
    puts("Mod tests passed");
    return 0;
}
