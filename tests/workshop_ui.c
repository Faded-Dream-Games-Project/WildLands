#include "workshop.h"
#include "render.h"
#include "save.h"
#include "inv_ui.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

// The raylib automation event IDs for key up/down and mouse up/down/position.
static void key(Workshop *a, const Sky *sky, int k) {
    PlayAutomationEvent((AutomationEvent){ .type = 2, .params = { k } });
    workshop_tick(a, sky, .016f, true);
    PlayAutomationEvent((AutomationEvent){ .type = 1, .params = { k } });
    BeginDrawing();
    EndDrawing();
}
static void panel(Workshop *a, Assets *assets, int x, int y) {
    if (x >= 0) {
        PlayAutomationEvent((AutomationEvent){ .type = 7, .params = { x, y } });
        PlayAutomationEvent((AutomationEvent){ .type = 6, .params = { 0 } });
    }
    BeginDrawing();
    ClearBackground(BLACK);
    workshop_ui(a, assets);
    EndDrawing();
    PlayAutomationEvent((AutomationEvent){ .type = 5, .params = { 0 } });
    BeginDrawing();
    EndDrawing();
}
int main(int argc, char **argv) {
    assert(argc == 2);
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(800, 500, "Workshop UI");
    assert(IsWindowReady());
    static Assets assets;
    char err[512] = { 0 };
    assert(assets_load(&assets, argv[1], err, sizeof err));
    render_init(assets.root, assets.atlas);
    Sky sky;
    sky_init(&sky, 1200);
    World w;
    world_init(&w, 41, assets.atlas, &assets.block_models);
    Player p;
    player_init(&p, 8.5f, 150, 8.5f);
    world_prepare_area(&w, p.pos);
    Workshop a;
    SaveData sd;
    save_data_init(&sd);
    Inventory inv = { 0 };
    Critters cs = { 0 };
    static Ecs ecs;
    ecs_init(&ecs);
    ItemDrops drops;
    drops_init(&drops, &ecs);
    static Survival sv;
    survival_defaults(&sv);
    workshop_init(&a, &w, &p, &inv, &sd.workshop, &sv, &cs, &drops, NULL);
    key(&a, &sky, KEY_F4);
    assert(a.data->creative);
    key(&a, &sky, KEY_B);
    assert(a.panel == CATALOG);
    panel(&a, &assets, 650, 393);
    assert(held(&a)->id == BLOCK_OAK_STAIRS && held(&a)->count == 64);
    panel(&a, &assets, 200, 50);
    assert(a.panel == PROJECTS);
    panel(&a, &assets, 340, 50);
    assert(a.panel == EQUIPMENT);
    inv.slots[0] = (ItemStack){ ITEM_IRON_HELM, 1, 18, 3 };
    panel(&a, &assets, 62, 171);
    assert(!held(&a)->id && sd.workshop.gear[0].wear == 18);
    a.box = store_at(&a, (Coord){ 2, 150, 2 }, BLOCK_CHEST, true);
    a.panel = STORAGE;
    inv.slots[0] = (ItemStack){ ITEM_CRYSTAL_PICK, 1, 40, 1 };
    panel(&a, &assets, 62, 153);
    assert(!held(&a)->id && sd.workshop.stores[a.box].slot[0].wear == 40);
    panel(&a, &assets, 442, 153);
    assert(held(&a)->id == ITEM_CRYSTAL_PICK && held(&a)->mods == 1);
    a.panel = TRADE;
    a.merchant = 0;
    a.quest_giver = 0; /* the farmer's stall, with today's errand on the table */
    a.quest_offer_now = (Quest){ QUEST_GATHER, 0, 6, 0, ITEM_GRAIN, 24, { 0, 0, 0 }, "" };
    panel(&a, &assets, -1, -1);
    panel(&a, &assets, 589, 435); /* the Accept button of the errand row */
    assert(quest_active(&sd.workshop.quests, 0) && sd.workshop.quests.q[0].need == 6);
    a.merchant = 3; /* the travelling merchant has no errand row */
    panel(&a, &assets, -1, -1);
    a.merchant = 0;
    panel(&a, &assets, -1, -1); /* the row now shows the errand in progress */
    a.panel = QUEST; /* the guard's board: an active bounty shows its count */
    a.quest_giver = 3;
    sd.workshop.quests.q[3] = (Quest){ QUEST_HUNT, 3, 4, 2, CRE_CAVE_CRAWLER, 32, { 0, 0, 0 }, "" };
    panel(&a, &assets, -1, -1);
    a.panel = JOURNAL; /* the journal lists the two errands */
    panel(&a, &assets, -1, -1);
    key(&a, &sky, KEY_B); /* back to the workshop, then the Skills tab */
    panel(&a, &assets, 411, 33); /* the fourth tab */
    assert(a.panel == SKILLS);
    sd.progress.stats.v[STAT_BLOCKS_MINED] = 225; /* Prospector pips at level 4 */
    panel(&a, &assets, -1, -1);
    a.panel = SURVEY;
    panel(&a, &assets, -1, -1);
    a.panel = WRITING;
    a.box = -1;
    strcpy(a.text, "My pick");
    panel(&a, &assets, 600, 329);
    assert(!a.panel && held(&a)->tag == 1 && !strcmp(sd.workshop.labels[0], "My pick"));
    InventoryUI ui = { 0 };
    inv_ui_open(&ui, &inv);
    ui.cursor = *held(&a);
    ui.cursor.tag = 1;
    for (int i = 0; i < INVENTORY_SLOTS; i++) inv.slots[i] = stack_make(BLOCK_STONE, 64);
    ItemStack overflow[INV_UI_MAX_LEFTOVERS];
    assert(inv_ui_close(&ui, &inv, overflow, INV_UI_MAX_LEFTOVERS) == 1);
    assert(overflow[0].tag == 1 && overflow[0].wear == 40);
    assert(drops_stack(&drops, p.pos, overflow[0]) && drops.items[0].mods == 1);
    // Stand on a lower slab, then aim at the full block through an open door.
    Coord floor = { 8, 149, 8 }, door = { 8, 150, 6 };
    assert(write_at(&a, floor, (Voxel){ BLOCK_STONE_SLAB, 0 }));
    for (int i = 0; i < 60; i++) player_update(&p, &w, 1.f / 60, false);
    assert(fabsf(p.pos.y - 149.5f) < .002f && p.on_ground);
    assert(build_single(&a, door, (Voxel){ BLOCK_OAK_DOOR, 0 }, false));
    assert(write_at(&a, (Coord){ 8, 150, 5 }, (Voxel){ BLOCK_STONE, 0 }));
    Vector3 eye = { 8.5f, 150.5f, 8.5f }, look = { 0, 0, -1 };
    BlockRayHit hit;
    assert(world_raycast(&w, eye, look, 6, &hit) && hit.block == BLOCK_OAK_DOOR);
    machine_use(&a, door);
    assert(world_raycast(&w, eye, look, 6, &hit) && hit.block == BLOCK_STONE);
    world_shutdown(&w);
    render_close();
    assets_unload(&assets);
    CloseWindow();
    puts("Workshop UI, item transfers, targeting and collision tests passed");
}
