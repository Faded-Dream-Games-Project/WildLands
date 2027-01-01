/* Mods: discovery, manifests, validation, resource resolution and data packs. */
#include "mods.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "creatures.h"
#include "crafting.h"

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
    write_file((snprintf(path, sizeof path, "%s/mods/alpha/data/recipes.txt", dir), path), "Torch Bundle | 1 | 2 | Coal | 1 | Coal,Stick\nBroken | 4 | 1 | Coal | 1 | Coal\n");
    write_file((snprintf(path, sizeof path, "%s/mods/alpha/audio/hit.wav", dir), path), "fake");
    write_file((snprintf(path, sizeof path, "%s/assets/audio/hit.wav", dir), path), "base");
    write_file((snprintf(path, sizeof path, "%s/mods/beta/manifest.txt", dir), path), "id = beta\ngame_version = 0.4\ndepends = alpha, gamma\n");
    write_file((snprintf(path, sizeof path, "%s/mods/old/manifest.txt", dir), path), "id = old\ngame_version = 0.3\n");
    write_file((snprintf(path, sizeof path, "%s/mods/needy/data/loot.txt", dir), path), "Cow | Leather | 1 | 1\n"); /* no manifest */

    Mods m;
    assert(mods_scan(&m, dir, "0.4.1") == 1 && m.count == 4); /* alpha, beta, old, needy */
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
    /* Data packs: only enabled mods contribute; bad lines are skipped. */
    assert(mods_load_data(&m) == 3);
    assert(m.dialogue_count[1] == 1 && m.dialogue_count[2] == 1 && m.dialogue_count[0] == 1);
    assert(!strcmp(m.dialogue[1][0], "Fine steel today."));
    assert(m.loot_count == 2 && m.loot[0].kind == CRE_SHEEP && m.loot[0].item == ITEM_MEAT && m.loot[0].max == 2);
    assert(m.loot[1].kind == CRE_HOLLOW_STALKER && m.loot[1].item == ITEM_BONE && m.loot[1].min == 4 && m.loot[1].max == 4);
    assert(m.recipe_count == 1 && m.recipes[0].output == ITEM_COAL && m.recipes[0].pattern[0] == ITEM_COAL && m.recipes[0].pattern[1] == ITEM_STICK);
    assert(!strcmp(m.recipes[0].name, "Torch Bundle") && m.recipes[0].h == 2);
    /* The crafting table exposes the mod's recipe after the built-in ones. */
    int built_in = crafting_recipe_count() - 1;
    const Recipe *extra = crafting_recipe(built_in);
    assert(extra && extra->output == ITEM_COAL && extra->count == 1 && !strcmp(extra->name, "Torch Bundle") && !crafting_recipe(built_in + 1));
    snprintf(path, sizeof path, "rm -rf '%s'", dir);
    assert(system(path) == 0);
    puts("Mod tests passed");
    return 0;
}
