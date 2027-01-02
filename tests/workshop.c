#include "workshop.h"
#include "save.h"
#include "skills.h"
#include "survival_env.h"
#include "crafting.h"
#include "mods.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "raymath.h"

static void check_catalog(void) {
    BlockModels models;
    block_models_init(&models);
    assert((int)BLOCK_COUNT <= ITEM_COUNT && TILE_COUNT <= ATLAS_ROWS * ATLAS_COLS);
    assert(ITEM_ICON_COUNT - 1 <= ITEM_ATLAS_COLS * ITEM_ATLAS_ROWS);
    for (int id = 1; id < ITEM_COUNT; id++) {
        ItemDef item = item_def(id);
        assert(item.name && *item.name && item.max_stack > 0 && item.shelf < CAT_COUNT);
        Formula f = formula(id);
        assert(f.output == id && f.station < BLOCK_COUNT && f.count <= item.max_stack);
        for (int i = 0; i < 3; i++)
            if (f.amount[i])
                assert(f.material[i] && f.material[i] != id &&
                       (f.material[i] < ITEM_COUNT || f.material[i] == ING_ANY_PLANKS));
        if (!item_is_block(id)) {
            assert(item.icon > 0 && item.icon < ITEM_ICON_COUNT);
            continue;
        }
        if (id >= BLOCK_STONE_SLAB) assert(f.count > 0);
        for (int state = 0; state < 16; state++) {
            BlockModel tmp;
            const BlockModel *m = block_resolve(&models, id, state, &tmp);
            assert(m && m->box_count <= BLOCK_MODEL_MAX_BOXES);
            if (m->kind != BLOCK_MODEL_BOXES) continue;
            assert(m->box_count > 0);
            for (int j = 0; j < m->box_count; j++)
                for (int k = 0; k < 3; k++) {
                    const BlockModelBox *b = m->boxes + j;
                    assert(b->from[k] >= 0 && b->to[k] <= 1 && b->from[k] < b->to[k]);
                }
        }
    }
}
static void check_build(Workshop *a) {
    Coord p = { 3, 240, 3 }, q = point(p, 0, 1, 0);
    a->data->creative = true;
    assert(build_single(a, p, (Voxel){ BLOCK_OAK_DOOR, 1 }, false));
    assert(sample_at(a, q).state & ST_UPPER);
    machine_use(a, q);
    assert(sample_at(a, p).state & ST_OPEN);
    assert(build_single(a, q, (Voxel){ 0 }, true) && sample_at(a, p).id == 0);
    assert(build_request(a, UNDO, p) && sample_at(a, q).id == BLOCK_OAK_DOOR);
    assert(build_request(a, REDO, p) && !sample_at(a, q).id);
    assert(write_at(a, p, (Voxel){ BLOCK_WATER, 0 }));
    assert(build_single(a, p, (Voxel){ BLOCK_STONE_STAIRS, ST_UPPER | 1 }, false));
    assert(sample_at(a, p).state == (ST_WET | ST_UPPER | 1));
    assert(build_single(a, p, (Voxel){ 0 }, true) && sample_at(a, p).id == BLOCK_WATER);
    a->first = p;
    a->last = q;
    a->a = a->b = true;
    *held(a) = stack_make(BLOCK_BRICKS, 4);
    assert(build_request(a, FILL, p) && sample_at(a, p).id == BLOCK_BRICKS);
    a->replace = BLOCK_BRICKS;
    *held(a) = stack_make(BLOCK_WOOL_RED, 1);
    assert(build_request(a, REPLACE, p) && sample_at(a, q).id == BLOCK_WOOL_RED);
    assert(build_request(a, COPY_PLAN, p));
    a->data->creative = false;
    Coord dest = point(p, 2, 0, 0);
    assert(!build_request(a, PASTE_PLAN, dest) && !sample_at(a, dest).id && held(a)->count == 1);
    held(a)->count = 2;
    assert(build_request(a, PASTE_PLAN, dest) && !held(a)->id && sample_at(a, dest).id == BLOCK_WOOL_RED);
    a->data->creative = true;
    a->mirror_origin = (Coord){ 7, 240, 5 };
    a->mirror = 1;
    assert(build_single(a, (Coord){ 6, 240, 5 }, (Voxel){ BLOCK_STONE_STAIRS, 1 }, false));
    assert(sample_at(a, (Coord){ 8, 240, 5 }).state == 3);
    a->mirror = 0;
}
static void check_runes(Workshop *a) {
    Coord p = { 1, 242, 5 }, wire = point(p, 1, 0, 0), lamp = point(p, 2, 0, 0), gate = point(wire, 0, 0, 1);
    assert(write_at(a, p, (Voxel){ BLOCK_LEVER, 0 }));
    assert(write_at(a, wire, (Voxel){ BLOCK_RUNE_DUST, 0 }));
    assert(write_at(a, lamp, (Voxel){ BLOCK_LAMP, 0 }));
    assert(write_at(a, gate, (Voxel){ BLOCK_OAK_GATE, 0 }));
    machine_use(a, p);
    machine_tick(a, 1);
    assert(signal_at(a, p) == 15 && !signal_at(a, wire));
    machine_tick(a, 1);
    assert(signal_at(a, wire) == 14);
    machine_tick(a, 1);
    assert(block_bright(BLOCK_LAMP, sample_at(a, lamp).state) && sample_at(a, gate).state & ST_OPEN);
    machine_use(a, p);
    for (int i = 0; i < 3; i++) machine_tick(a, 0);
    assert(!(sample_at(a, gate).state & ST_OPEN));
    Coord piston = { 9, 241, 10 }, switch_pos = point(piston, -1, 0, 0), cargo = ahead(piston, 1);
    assert(write_at(a, switch_pos, (Voxel){ BLOCK_LEVER, ST_OPEN }));
    assert(write_at(a, piston, (Voxel){ BLOCK_STICKY_PISTON, 1 }));
    assert(write_at(a, cargo, (Voxel){ BLOCK_GLASS, 0 }));
    machine_tick(a, 1);
    machine_tick(a, 1);
    assert(sample_at(a, ahead(cargo, 1)).id == BLOCK_GLASS);
    machine_use(a, switch_pos);
    machine_tick(a, 1);
    machine_tick(a, 1);
    assert(sample_at(a, cargo).id == BLOCK_GLASS);
    Coord start = { 0, 241, 0 }, end = point(start, 2, 0, 0);
    assert(write_at(a, start, (Voxel){ BLOCK_CHEST, 0 }) &&
           write_at(a, ahead(start, 1), (Voxel){ BLOCK_FILTER, 1 }) &&
           write_at(a, end, (Voxel){ BLOCK_BARREL, 0 }));
    Store *box = &a->data->stores[store_at(a, start, BLOCK_CHEST, true)];
    box->slot[0] = stack_make(ITEM_COAL, 2);
    box->slot[1] = (ItemStack){ ITEM_IRON_PICK, 1, 45, 2, 1 };
    a->data->stores[store_at(a, ahead(start, 1), BLOCK_FILTER, true)].filter = ITEM_IRON_PICK;
    for (int i = 0; i < 5; i++) machine_tick(a, 1);
    int k = store_at(a, end, BLOCK_BARREL, false);
    assert(k >= 0);
    assert(box->slot[0].count == 2 && !box->slot[1].id && a->data->stores[k].slot[0].wear == 45);
    assert(!build_single(a, end, (Voxel){ 0 }, true));
    Coord rail = { 1, 244, 1 };
    for (int i = 0; i < 6; i++) assert(write_at(a, point(rail, i, 0, 0), (Voxel){ BLOCK_RAIL, 1 }));
    assert(write_at(a, point(rail, 0, 1, 0), (Voxel){ BLOCK_CART, 1 | ST_OPEN }));
    for (int i = 0; i < 3; i++) machine_tick(a, 1);
    assert(sample_at(a, point(rail, 1, 1, 0)).id == BLOCK_CART);
    Coord plant = { 3, 243, 13 };
    assert(write_at(a, plant, (Voxel){ BLOCK_COFFEE, 0 }) &&
           write_at(a, point(plant, 1, -1, 0), (Voxel){ BLOCK_IRRIGATION, 0 }));
    for (int i = 0; i < 96; i++) machine_tick(a, 1);
    assert(sample_at(a, plant).state / ST_DATA == 3);
}
static void check_recipes(Workshop *a) {
    a->data->creative = false;
    inventory_clear(a->inv);
    inventory_add(a->inv, BLOCK_BIRCH_LOG, 1);
    assert(workshop_make(a, BLOCK_BIRCH_PLANKS) && workshop_make(a, BLOCK_CRAFTING_TABLE));
    inventory_add(a->inv, BLOCK_SAND, 4);
    assert(!workshop_make(a, BLOCK_GLASS));
    assert(write_at(a, point(player_cell(a), 2, 0, 0), (Voxel){ BLOCK_FURNACE, 0 }));
    assert(!workshop_make(a, BLOCK_GLASS) && inventory_count(a->inv, BLOCK_SAND) == 4);
    inventory_add(a->inv, ITEM_COAL, 1);
    assert(workshop_make(a, BLOCK_GLASS) && inventory_count(a->inv, BLOCK_GLASS) == 4);
    inventory_add(a->inv, ITEM_COIN, 5);
    market_trade(a, 0, true);
    assert(inventory_count(a->inv, ITEM_GRAIN) == 1 && market_price(a, 0) == 3);
    market_trade(a, 0, false);
    assert(!inventory_count(a->inv, ITEM_GRAIN) && market_price(a, 0) == 2);
}
/* The test world's terrain sits at local y = 240, outside the window that
 * world_top_solid_y searches (the game keeps the player near the origin),
 * so the entity tests provide their own ground query. */
static int test_top(void *ctx, int x, int z) {
    const World *w = ctx;
    for (int y = 300; y >= 200; y--)
        if (block_is_solid(world_block(w, x, y, z))) return y;
    return INT_MIN;
}

static int smites;
static float widest_smite;
static void test_smite(void *ctx, float x, float y, float z, float radius, float damage) {
    (void)x, (void)y, (void)z, (void)damage;
    widest_smite = fmaxf(widest_smite, radius);
    (*(int *)ctx)++;
}

static void check_survival(Workshop *a, Survival *sv) {
    /* Eating takes time and only completes while the use input is held. */
    survival_defaults(sv);
    sv->food = 10;
    sv->saturation = 0;
    inventory_clear(a->inv);
    inventory_add(a->inv, ITEM_BREAD, 2);
    a->eating = .001f;
    a->eat_item = ITEM_BREAD;
    assert(!workshop_eating_step(a, true, .8f) && a->eating > .8f);
    assert(!workshop_eating_step(a, false, .8f) && a->eating == 0);
    a->eating = .001f;
    assert(!workshop_eating_step(a, true, .8f) && inventory_count(a->inv, ITEM_BREAD) == 2);
    assert(workshop_eating_step(a, true, .9f) && inventory_count(a->inv, ITEM_BREAD) == 1);
    assert(sv->food == 15 && fabsf(sv->saturation - 6) < .01f);
    /* Switching items cancels a meal. */
    a->eating = .5f;
    a->eat_item = ITEM_APPLE;
    assert(!workshop_eating_step(a, true, .1f) && a->eating == 0);
    /* Beds bind the spawn point by day and skip the night after dusk. */
    Coord bed = { 8, 241, 8 };
    assert(write_at(a, bed, (Voxel){ BLOCK_BED_RED, 0 }));
    a->daylight = .9f;
    assert(workshop_bed(a, bed) && !a->slept && sv->has_spawn && sv->spawn.x == 8);
    a->daylight = .1f;
    assert(workshop_bed(a, bed) && a->slept);
    a->slept = false;
    assert(survival_bed_intact(a->world, bed));
    assert(write_at(a, point(bed, 0, 1, 0), (Voxel){ BLOCK_STONE, 0 }));
    assert(!survival_bed_intact(a->world, bed));
    /* Gear protects and insulates; creative mode ignores armour. */
    a->data->creative = false;
    a->data->gear[0] = stack_make(ITEM_WOOD_HELM, 1);
    a->data->gear[1] = stack_make(ITEM_IRON_MAIL, 1);
    float insulation = 0;
    assert(workshop_protection(a) > .05f);
    insulation = workshop_insulation(a);
    assert(insulation > .1f && insulation < .3f);
    a->data->gear[2] = stack_make(ITEM_GOLD_LEGS, 1);
    assert(workshop_insulation(a) < insulation);
    a->data->creative = true;
    assert(workshop_protection(a) == 0);
    a->data->creative = false;
    sv->health = 50;
    sv->food = 20;
    sv->saturation = 5;
    sv->rules.hunger = HUNGER_SURVIVAL;
    assert(survival_hit(sv, 20, DMG_MOB, "wolf", workshop_protection(a)) && sv->health < 50);
    assert(!strcmp(death_message(sv), "You were slain by wolf"));
    /* Creatures take hits, armour, knockback and ailments. */
    static Critters cs;
    static Ecs ecs;
    ecs_init(&ecs);
    cs.ecs = &ecs;
    Critter *c = critters_place(&cs, 0, (Vector3){ 8, 240, 8 });
    assert(c && c->active && ecs_alive(&ecs, c->entity) && c->health == critter_max_health(0));
    assert(!critter_hurt(c, 5, false, 6, .3f, AIL_FIRE, (Vector3){ 8, 240, 10 }));
    assert(c->health == 15 && c->burn == 3 && c->knock.z < 0 && fabsf(c->stun - .3f) < .001f);
    c->barding = true;
    critter_hurt(c, 10, false, 0, 0, AIL_NONE, c->pos);
    assert(fabsf(c->health - 11) < .001f);
    critter_hurt(c, 10, true, 0, 0, AIL_NONE, c->pos);
    assert(fabsf(c->health - 1) < .001f);
    /* The killing blow starts the death animation instead of removing the
     * creature at once; a dying creature cannot be hit again. */
    assert(critter_hurt(c, 5, false, 0, 0, AIL_NONE, c->pos) && c->active && c->dying > 0);
    assert(critter_max_health(3) == 30 && !critter_hurt(c, 5, false, 0, 0, AIL_NONE, c->pos));
    assert(!critter_hurt(c, 5, true, 0, 0, AIL_NONE, c->pos) && c->health <= 0);
    /* While the animation runs the creature stays put; after 1.2 s the tick
     * removes it and releases its body. */
    assert(c->active && c->dying > 0);
    CritterContext cc = { &cs, a->world, a->player->pos };
    EcsWorldOps ops = { critters_world_ops(a->world).solid, test_top, NULL, a->world };
    EcsSystem systems[] = { critters_tick, projectiles_tick };
    void *contexts[] = { &cc, &a->shots };
    workshop_prepare_projectiles(a);
    /* Frames are capped at a quarter of a second, so two updates make ten ticks. */
    assert(ecs_update(&ecs, &ops, systems, contexts, 2, .25f) == 5 && ecs_update(&ecs, &ops, systems, contexts, 2, .25f) == 5);
    assert(c->active && fabsf(c->dying - .7f) < 1e-5f); /* ten ticks of the 1.2 s animation have run */
    ecs_update(&ecs, &ops, systems, contexts, 2, .25f);
    ecs_update(&ecs, &ops, systems, contexts, 2, .25f);
    ecs_update(&ecs, &ops, systems, contexts, 2, .15f);
    assert(c->active && c->dying > 0 && c->next_state == -1);
    Entity corpse = c->entity;
    ecs_update(&ecs, &ops, systems, contexts, 2, .15f);
    assert(!c->active && !ecs_alive(&ecs, corpse) && c->entity == ECS_NONE);
    Critter *target = critters_place(&cs, 0, (Vector3){ 8.5f, 250, 4 });
    assert(target && target->active && ecs_alive(&ecs, target->entity) && ecs.alive == 1);
    Projectiles shots = { 0 };
    projectiles_init(&shots, &ecs);
    a->projectiles = &shots;
    a->critters = &cs;
    assert(projectiles_fire(&shots, 8.5f, 250.9f, 8.5f, 0, 0, -1, 30, 8, ARROW_FROST));
    /* The arrow flies on the entity tick: creatures and arrows step together. */
    workshop_prepare_projectiles(a);
    assert(ecs_update(&ecs, &ops, systems, contexts, 2, .25f) == 5 && ecs.tick == 31);
    workshop_apply_projectiles(a);
    assert(!shots.items[0].active && shots.items[0].entity == ECS_NONE);
    assert(fabsf(target->health - 12) < .001f && target->chill == 4 && a->hit_marker > 0);
    critters_clear(&cs);
    assert(!target->active && target->entity == ECS_NONE && ecs.alive == 0);
    projectiles_init(&shots, NULL);
    assert(projectiles_count(&shots) == 0 && ecs.alive == 0);
    /* Feeding: grain puts two sheep in love mode, a baby appears between
     * them and grows up; bones tame a wolf, which then sits on command. */
    Critter *ewe = critters_place(&cs, CRE_SHEEP, (Vector3){ 8, 240, 8 });
    Critter *ram = critters_place(&cs, CRE_SHEEP, (Vector3){ 9, 240, 8 });
    char msg[64];
    assert(ewe && ram && !critter_feed(&cs, ewe, ITEM_APPLE, msg, sizeof msg) && ewe->love == 0);
    assert(critter_feed(&cs, ewe, ITEM_GRAIN, msg, sizeof msg) && ewe->love == CREATURE_LOVE_SECONDS);
    assert(!critter_feed(&cs, ewe, ITEM_GRAIN, msg, sizeof msg)); /* already in love */
    assert(critter_feed(&cs, ram, ITEM_GRAIN, msg, sizeof msg) && ram->love > 0);
    int before = critters_count(&cs);
    for (int i = 0; i < 20 && critters_count(&cs) == before; i++) ecs_update(&ecs, &ops, systems, contexts, 2, .25f);
    assert(critters_count(&cs) == before + 1 && ewe->love == 0 && ram->love == 0 && ewe->breed_cd > 0);
    Critter *lamb = NULL;
    for (int i = 0; i < MAX_CRITTERS; i++)
        if (cs.items[i].active && cs.items[i].baby) lamb = &cs.items[i];
    assert(lamb && lamb->kind == CRE_SHEEP && lamb->growth < .05f);
    assert(critter_feed(&cs, lamb, ITEM_GRAIN, msg, sizeof msg) && lamb->growth > 0 && lamb->baby);
    Critter *wolf = critters_place(&cs, CRE_WOLF, (Vector3){ 12, 240, 8 });
    assert(wolf && !critter_toggle_sit(wolf));
    int bones = 0;
    while (!wolf->tamed && bones < 100) {
        assert(critter_feed(&cs, wolf, ITEM_BONE, msg, sizeof msg));
        bones++;
    }
    assert(wolf->tamed && bones < 100 && !critter_feed(&cs, wolf, ITEM_BONE, msg, sizeof msg));
    assert(critter_toggle_sit(wolf) && wolf->sitting && critter_toggle_sit(wolf) && !wolf->sitting);
    /* A neutral creature that is hurt turns on the player, a passive one flees. */
    assert(!critter_hurt(wolf, 2, false, 1, 0, AIL_NONE, (Vector3){ 12, 240, 10 }) && wolf->anger == 0);
    Critter *boar = critters_place(&cs, CRE_PIG, (Vector3){ 14, 240, 8 });
    assert(boar && !critter_hurt(boar, 1, false, 1, 0, AIL_NONE, (Vector3){ 14, 240, 10 }) && boar->flee > 0);
    /* Hostiles threaten the player at contact range; tame and passive ones do not. */
    Critter *stalker = critters_place(&cs, CRE_HOLLOW_STALKER, (Vector3){ 8, 240, 6.5f });
    assert(stalker && critters_threat(&cs, (Vector3){ 8, 240, 8 }, 2) == stalker);
    assert(!critters_threat(&cs, (Vector3){ 8, 243, 8 }, 2));
    /* Saving keeps tamed and passive creatures near the player, not hostiles. */
    CreatureRecord records[CREATURE_RECORD_MAX];
    cc.player = (Vector3){ 9, 240, 8 };
    int saved = critters_collect(&cs, (Vector3){ 9, 240, 8 }, 0, 15, 0, records, CREATURE_RECORD_MAX);
    assert(saved == 5); // ewe, ram, lamb, tamed wolf and the pig; the stalker is not saved
    for (int i = 0; i < saved; i++) assert(records[i].kind != CRE_HOLLOW_STALKER && records[i].y >= 479 && records[i].y <= 481);
    critters_clear(&cs);
    assert(critters_restore(&cs, a->world, records, saved, 0, 15, 0) == 5 && critters_count(&cs) == 5);
    assert(wolf->tamed && !wolf->sitting && lamb->baby);
    critters_clear(&cs);
    /* Minds: a follower routes around a wall (A* within the tick budget),
     * and a bone archer shoots arrows that only hurt the player. A flat
     * stone floor is laid a little above the terrain so the test does not
     * depend on the shape of the land. */
    int floor_y = 250;
    for (int x = 4; x <= 16; x++)
        for (int z = 8; z <= 22; z++) assert(write_at(a, (Coord){ x, floor_y, z }, (Voxel){ BLOCK_STONE, 0 }));
    for (int z = 10; z <= 20; z++)
        for (int y = floor_y + 1; y <= floor_y + 5; y++) assert(write_at(a, (Coord){ 10, y, z }, (Voxel){ BLOCK_PLANKS, 0 }));
    int feet = floor_y + 1;
    Critter *hound = critters_place(&cs, CRE_WOLF, (Vector3){ 14.5f, (float)feet, 15 });
    assert(hound);
    hound->tamed = true;
    cc.player = (Vector3){ 8, (float)feet, 15 };
    cc.player_head = (Vector3){ 8, (float)feet + 1.2f, 15 };
    cc.budget = 3;
    cc.night = false;
    ecs_update(&ecs, &ops, systems, contexts, 2, .05f);
    assert(hound->path_count > 0 && cc.budget == 2 && hound->speed > 0);
    /* Walking the route: the follower rounds the wall and stops within its
     * six-block follow distance on the player's side. */
    for (int i = 0; i < 400 && hound->pos.x > 9.5f; i++) {
        cc.budget = 3;
        ecs_update(&ecs, &ops, systems, contexts, 2, .1f);
    }
    assert(hound->pos.x < 9.5f && fabsf(hound->pos.y - feet) < 1.5f && Vector3Distance(hound->pos, cc.player) < 7);
    critters_clear(&cs); /* the follower would otherwise catch the arrows */
    Critter *archer = critters_place(&cs, CRE_BONE_ARCHER, (Vector3){ 8.5f, (float)feet, 21.5f });
    assert(archer && archer->shoot == 0);
    projectiles_init(&shots, &ecs);
    cs.projectiles = &shots;
    bool creative = a->data->creative;
    int difficulty = sv->rules.difficulty;
    a->data->creative = false; /* arrows only hurt players outside creative mode... */
    sv->rules.difficulty = DIFF_NORMAL; /* ...and outside peaceful difficulty */
    a->player->pos = cc.player; /* arrows test hits against the same player position */
    float health = sv->health;
    sv->immune = 0; /* the hurt immunity from earlier checks has worn off */
    for (int i = 0; i < 30 && sv->health == health; i++) {
        cc.budget = 3;
        workshop_prepare_projectiles(a);
        ecs_update(&ecs, &ops, systems, contexts, 2, .1f);
        workshop_apply_projectiles(a);
    }
    assert(sv->health < health && projectiles_count(&shots) <= 1);
    /* Hostile arrows pass creatures by: the sheep in the line of fire is unharmed. */
    Critter *bystander = critters_place(&cs, CRE_SHEEP, (Vector3){ 8.5f, (float)feet, 19 });
    assert(bystander && bystander->health == critter_max_health(CRE_SHEEP));
    for (int i = 0; i < 60; i++) {
        cc.budget = 3;
        workshop_prepare_projectiles(a);
        ecs_update(&ecs, &ops, systems, contexts, 2, .1f);
        workshop_apply_projectiles(a);
    }
    assert(bystander->health == critter_max_health(CRE_SHEEP) && bystander->active);
    a->data->creative = creative;
    sv->rules.difficulty = difficulty;
    critters_clear(&cs);
    /* NPCs: villagers keep a schedule (home at night, strolling by day),
     * guards fight raiders, raiders go for the nearest villager, talking
     * opens a trade, hurt villagers cost standing, and records survive a
     * save. Places are world coordinates; the test world's origin is known. */
    Coord origin = a->world->origin;
    Coord home = { origin.x * 16 + 6, origin.y * 16 + feet, origin.z * 16 + 19 };
    Coord work = { origin.x * 16 + 5, origin.y * 16 + feet, origin.z * 16 + 19 };
    Vector3 home_at = { 6.5f, (float)feet, 19.5f };
    Critter *villager = critters_place(&cs, CRE_VILLAGER, (Vector3){ 14.5f, (float)feet, 15 });
    assert(villager);
    critter_assign(villager, 1, home, work);
    char name[48];
    assert(strstr(npc_name(villager, name, sizeof name), " the smith") && villager->health == 20);
    cc.player = (Vector3){ 8, (float)feet, 15 };
    /* Night: the villager crosses the wall and settles at home. */
    cc.night = true;
    cc.clock = 23;
    for (int i = 0; i < 600 && Vector3Distance(villager->pos, home_at) > 1.5f; i++) {
        cc.budget = 3;
        ecs_update(&ecs, &ops, systems, contexts, 2, .1f);
    }
    assert(Vector3Distance(villager->pos, home_at) < 1.5f && villager->speed == 0 && villager->pos.x < 9);
    /* Day: it strolls off to a spot in front of the hut and comes back. */
    cc.night = false;
    cc.clock = 10;
    bool moved = false;
    for (int i = 0; i < 300; i++) {
        cc.budget = 3;
        ecs_update(&ecs, &ops, systems, contexts, 2, .1f);
        moved |= villager->speed > 0;
    }
    assert(moved && Vector2Distance((Vector2){ villager->pos.x, villager->pos.z }, (Vector2){ home_at.x, home_at.z }) < 12);
    /* A guard defeats a weakened raider that comes at it. */
    Critter *guard = critters_place(&cs, CRE_GUARD, (Vector3){ 6.5f, (float)feet, 10.5f });
    Critter *raider = critters_place(&cs, CRE_HOLLOW_STALKER, (Vector3){ 8.5f, (float)feet, 10.5f });
    assert(guard && raider && !critter_hurt(raider, 20, false, 0, 0, AIL_NONE, guard->pos) && raider->health == 10);
    for (int i = 0; i < 100 && raider->active && raider->dying <= 0; i++) {
        cc.budget = 3;
        ecs_update(&ecs, &ops, systems, contexts, 2, .1f);
    }
    assert(raider->dying > 0 && guard->active && guard->health > 0 && guard->health < 30);
    /* Raiders go for a villager nearer than the player. */
    critters_clear(&cs);
    Critter *farmer = critters_place(&cs, CRE_VILLAGER, (Vector3){ 6.5f, (float)feet, 12.5f });
    Critter *crawler = critters_place(&cs, CRE_CAVE_CRAWLER, (Vector3){ 8.5f, (float)feet, 9.5f });
    assert(farmer && crawler);
    critter_assign(farmer, 0, home, work);
    cc.player = (Vector3){ 15, (float)feet, 21 }; /* out of the raider's way: the villager is the nearer target */
    float farmer_health = farmer->health;
    for (int i = 0; i < 200 && farmer->health == farmer_health && farmer->active; i++) {
        cc.budget = 3;
        ecs_update(&ecs, &ops, systems, contexts, 2, .1f);
    }
    assert(farmer->health < farmer_health);
    assert(crawler->yaw >= -PI && crawler->yaw <= PI);
    /* Guards near a hurt villager turn on the player. */
    Critter *guard2 = critters_place(&cs, CRE_GUARD, (Vector3){ 14.5f, (float)feet, 21.5f });
    assert(guard2 && guard2->anger == 0);
    cc.player = (Vector3){ 8, (float)feet, 15 };
    critter_hurt(farmer, 1, false, 0, 0, AIL_NONE, cc.player);
    critters_npc_hurt(&cs, farmer);
    assert(guard2->anger == 20 && farmer->flee > 0);
    /* Talking to a villager opens their trade; trades earn standing, and a
     * village that distrusts the player refuses to trade. */
    critters_clear(&cs);
    a->player->pos = (Vector3){ 6, (float)feet, 14 };
    a->player->yaw = PI * .5f;
    a->player->pitch = -.3f;
    a->player->target = (BlockRayHit){ 0 };
    Critter *trader = critters_place(&cs, CRE_VILLAGER, (Vector3){ 8.5f, (float)feet, 14 });
    Critter *guard3 = critters_place(&cs, CRE_GUARD, (Vector3){ 10.5f, (float)feet, 14 });
    assert(trader && guard3);
    critter_assign(trader, 2, home, work);
    a->panel = CLOSED;
    a->data->reputation = 0;
    assert(workshop_talk(a) && a->panel == TRADE && a->merchant == 2 && strstr(a->message, " the weaver"));
    assert(inventory_count(a->inv, ITEM_COIN) >= 4 || !inventory_add(a->inv, ITEM_COIN, 40));
    assert(market_price(a, 0) >= 2);
    market_trade(a, 0, true);
    assert(a->data->reputation == 1 && inventory_count(a->inv, market_item(a, 0)) >= 1);
    a->demand[2][0] = 0;
    int full = market_price(a, 0);
    a->data->reputation = 30;
    assert(market_price(a, 0) == full * 9 / 10); /* a tenth off for a trusted customer */
    a->data->reputation = -1;
    a->panel = CLOSED;
    assert(workshop_talk(a) && a->panel == CLOSED && strstr(a->message, "remember"));
    a->data->reputation = 0;
    /* Striking a villager costs standing and angers the guards. */
    critter_hurt(trader, 1, false, 0, 0, AIL_NONE, a->player->pos);
    workshop_npc_struck(a, trader);
    assert(a->data->reputation == -8 && guard3->anger == 20);
    a->data->reputation = 0;
    /* Villagers and guards are saved with their places; they are not part
     * of the plain creature records. */
    NpcRecord npc_records[NPC_RECORD_MAX];
    int npcs_saved = npcs_collect(&cs, a->player->pos, origin.x, origin.y, origin.z, npc_records, NPC_RECORD_MAX);
    assert(npcs_saved == 2 && npc_records[0].kind == CRE_VILLAGER && npc_records[0].profession == 2);
    assert(npc_records[0].home_x == home.x && npc_records[0].work_z == work.z && npc_records[1].kind == CRE_GUARD);
    assert(critters_collect(&cs, a->player->pos, origin.x, origin.y, origin.z, (CreatureRecord[1]){ 0 }, 64) == 0);
    critters_clear(&cs);
    assert(npcs_restore(&cs, a->world, npc_records, npcs_saved, origin.x, origin.y, origin.z) == 2);
    for (int i = 0; i < MAX_CRITTERS; i++)
        if (cs.items[i].active && cs.items[i].kind == CRE_VILLAGER) trader = &cs.items[i];
    assert(trader->profession == 2 && trader->home.y == home.y && trader->work.x == work.x && trader->health == 19);
    /* The village spawner: seed 1 has a village at (79, 82) whose third hut
     * stands at (83, 27, 85). A villager takes the hut's stall and a guard
     * the village; calling again adds nobody, and a distant player is out
     * of reach. */
    critters_clear(&cs);
    World village;
    world_init(&village, 1, (Texture2D){ 0 }, NULL);
    Vector3 at = { 84.5f, 29, 88.5f };
    world_prepare_area(&village, at);
    int placed = critters_villages(&cs, &village, at);
    int villagers = 0, guards = 0;
    for (int i = 0; i < MAX_CRITTERS; i++) {
        const Critter *npc = &cs.items[i];
        if (!npc->active) continue;
        if (npc->kind == CRE_GUARD) guards++;
        if (npc->kind != CRE_VILLAGER) continue;
        villagers++;
        Vector3 stall = { (float)(npc->work.x - village.origin.x * 16), (float)(npc->work.y - village.origin.y * 16),
                          (float)(npc->work.z - village.origin.z * 16) };
        assert(world_block(&village, (int)stall.x, (int)stall.y, (int)stall.z) == BLOCK_MARKET);
        uint16_t state = 0;
        world_get(&village, npc->work.x, npc->work.y, npc->work.z, &state);
        assert(npc->profession == (int)(state / ST_DATA) % 3); /* the stall's trade */
        assert(npc->home.x == npc->work.x + 1 && npc->home.z == npc->work.z); /* the hut's centre beside the stall */
    }
    assert(placed == villagers + guards && villagers == 1 && guards <= 1);
    assert(critters_villages(&cs, &village, at) == 0);
    assert(critters_villages(&cs, &village, (Vector3){ 84.5f + 200, 29, 88.5f }) == 0);
    world_shutdown(&village);
    critters_clear(&cs);
    assert(ecs.alive == 0);
    /* Progression: edits, trades and defeats count; locked recipes name
     * their advancement and open once it has been made. */
    Progress prog;
    progress_default(&prog);
    workshop_set_progress(a, &prog);
    assert(build_single(a, (Coord){ 6, floor_y, 12 }, (Voxel){ BLOCK_AIR, 0 }, true) && prog.stats.v[STAT_BLOCKS_MINED] == 1);
    assert(build_single(a, (Coord){ 6, floor_y, 12 }, (Voxel){ BLOCK_STONE, 0 }, false) && prog.stats.v[STAT_BLOCKS_PLACED] == 1);
    bool was_creative = a->data->creative;
    a->data->creative = false;
    assert(!strcmp(recipe_gate(ITEM_STEEL), "deep_down"));
    assert(!workshop_make(a, ITEM_STEEL) && strstr(a->message, "Unlocks with") && prog.stats.v[STAT_ITEMS_CRAFTED] == 0);
    prog.stats.v[STAT_BLOCKS_MINED] = 100;
    prog.stats.v[STAT_ITEMS_CRAFTED] = 1;
    prog.stats.v[STAT_LOGS_COLLECTED] = 1;
    while (progress_next(&prog) >= 0) {}
    assert(progress_has(&prog, advancement_index("deep_down")) && progress_count(&prog) == 4);
    assert(!workshop_make(a, ITEM_STEEL) && !strstr(a->message, "Unlocks with")); /* now only parts are missing */
    a->data->creative = was_creative;
    a->merchant = 2;
    a->trade = 0;
    assert(inventory_count(a->inv, ITEM_COIN) >= 4 || !inventory_add(a->inv, ITEM_COIN, 40));
    uint64_t trades = prog.stats.v[STAT_TRADES];
    market_trade(a, 0, true);
    assert(prog.stats.v[STAT_TRADES] == trades + 1);
    Critter *victim = critters_place(&cs, CRE_HOLLOW_STALKER, (Vector3){ 8, (float)feet, 12 });
    assert(victim);
    workshop_defeated(a, victim);
    assert(prog.stats.v[STAT_CREATURES_DEFEATED] == 1 && prog.stats.v[STAT_HOSTILES_DEFEATED] == 1);
    critters_clear(&cs);
    workshop_set_progress(a, NULL);
    /* Enchanting: the altar offers enchantments that fit the held sword;
     * applying one costs azurite, disenchanting strips them all. */
    a->data->creative = false;
    *held(a) = stack_make(ITEM_STONE_SWORD, 1);
    a->panel = CLOSED;
    assert(inventory_add(a->inv, ITEM_AZURITE, 5) == 0);
    workshop_enchant_open(a);
    assert(a->panel == ENCHANT && a->offers[0] && a->offers[1] && a->offers[2]);
    int bit = a->offers[1];
    assert(workshop_enchant_apply(a, 1) && held(a)->mods == bit && a->panel == CLOSED);
    assert(inventory_count(a->inv, ITEM_AZURITE) == 4);
    workshop_enchant_open(a);
    assert(a->panel == ENCHANT && a->offers[0] && !(a->offers[0] & bit) && !(a->offers[1] & bit));
    a->panel = CLOSED;
    assert(workshop_disenchant(a) && held(a)->mods == 0 && !workshop_disenchant(a));
    *held(a) = stack_make(ITEM_STICK, 1);
    workshop_enchant_open(a);
    assert(a->panel == CLOSED && strstr(a->message, "Hold a tool"));
    /* Effects: knockback and bane in melee, feather falling from boots. */
    *held(a) = stack_make(ITEM_STONE_SWORD, 1);
    Attack plain = combat_melee(ITEM_STONE_SWORD, 0, a->survival, false, false);
    held(a)->mods = ENCH_KNOCKBACK | ENCH_BANE;
    Attack tuned = combat_melee(ITEM_STONE_SWORD, held(a)->mods, a->survival, false, false);
    assert(tuned.knockback > plain.knockback && tuned.damage > plain.damage);
    a->data->gear[3] = stack_make(ITEM_WOOD_BOOTS, 1);
    a->data->gear[3].mods = ENCH_FEATHER;
    workshop_protection(a);
    assert(a->survival->feather == .5f);
    a->data->gear[3] = (ItemStack){ 0 };
    /* Wands cast bolts that cost mana; the cooldown and the pool limit them. */
    *held(a) = stack_make(ITEM_WAND_FROST, 1);
    a->projectiles = &shots;
    projectiles_init(&shots, &ecs);
    a->cooldown = 0;
    a->survival->mana = 100;
    assert(projectiles_count(&shots) == 0 && workshop_cast(a) && projectiles_count(&shots) == 1);
    assert(a->survival->mana == 75 && shots.items[0].kind == ARROW_FROST);
    assert(workshop_cast(a) && projectiles_count(&shots) == 1); /* still cooling down */
    a->cooldown = 0;
    a->survival->mana = 10;
    assert(!workshop_cast(a) && strstr(a->message, "mana"));
    a->projectiles = NULL;
    projectiles_init(&shots, NULL);
    *held(a) = (ItemStack){ 0 };
    a->data->creative = was_creative;
    /* Bosses: the Hollow Warden slams when the player is close, and from its
     * second phase summons crawlers and fires volleys. Elites hit harder. */
    smites = 0;
    cc.smite = test_smite;
    cc.smite_ctx = &smites;
    cc.player = (Vector3){ 12, (float)feet, 12 }; /* same side of the wall as the boss */
    cc.player_head = Vector3Add(cc.player, (Vector3){ 0, 1.2f, 0 });
    Critter *warden = critters_spawn_boss(&cs, (Vector3){ 15, (float)feet, 13.5f }, (Coord){ 0, feet, 0 },
                                            CRE_HOLLOW_WARDEN);
    assert(warden && warden->boss && warden->health == 240 && cs.bosses_woken == 1);
    assert(critters_boss(&cs, cc.player, 40) == warden && !critters_boss(&cs, cc.player, 2));
    projectiles_init(&shots, &ecs);
    cs.projectiles = &shots;
    int crawlers = 0;
    for (int i = 0; i < 200; i++) {
        cc.budget = 3;
        ecs_update(&ecs, &ops, systems, contexts, 2, .1f);
    }
    assert(smites >= 1 && Vector3Distance(warden->pos, cc.player) < 3); /* it closed in and slammed */
    for (int i = 0; i < MAX_CRITTERS; i++) crawlers += cs.items[i].active && cs.items[i].kind == CRE_CAVE_CRAWLER;
    assert(crawlers == 0); /* first phase: no summons yet */
    warden->health = 120; /* second phase: volleys and summons */
    int arrows = 0;
    for (int i = 0; i < 100; i++) {
        cc.budget = 3;
        ecs_update(&ecs, &ops, systems, contexts, 2, .1f);
        arrows += projectiles_count(&shots) > 0;
    }
    crawlers = 0;
    for (int i = 0; i < MAX_CRITTERS; i++) crawlers += cs.items[i].active && cs.items[i].kind == CRE_CAVE_CRAWLER;
    assert(arrows > 0 && crawlers >= 2 && smites >= 2 && warden->health <= 120);
    warden->health = 50; /* third phase: faster abilities */
    int smites_before = smites;
    for (int i = 0; i < 100; i++) {
        cc.budget = 3;
        ecs_update(&ecs, &ops, systems, contexts, 2, .1f);
    }
    assert(smites > smites_before && warden->health > 0);
    Critter *elite = critters_place(&cs, CRE_HOLLOW_STALKER, (Vector3){ 14, (float)feet, 20 });
    elite->elite = true;
    assert(critter_damage(elite) == 9 && critter_damage(warden) == 8 && !strcmp(critter_name(elite), "Elite Hollow Stalker"));
    critters_clear(&cs);
    projectiles_init(&shots, NULL); /* the boss's arrows go too */
    cs.projectiles = NULL;
    assert(critters_boss(&cs, cc.player, 40) == NULL && ecs.alive == 0);
    /* Warden arenas are deterministic per 128-block cell. */
    int64_t ax, ay, az, bx2, by2, bz2;
    bool has = warden_arena_at(a->world, 10, 10, &ax, &ay, &az);
    assert(has == warden_arena_at(a->world, 64, 100, &bx2, &by2, &bz2) && (!has || (ax == bx2 && az == bz2 && ay == by2)));
    /* The Aether Colossus: it slams wider than the Warden, never summons,
     * and fires its shard volley from the second phase. */
    cc.player = (Vector3){ 12, (float)feet, 12 };
    cc.player_head = Vector3Add(cc.player, (Vector3){ 0, 1.2f, 0 });
    Critter *colossus = critters_spawn_boss(&cs, (Vector3){ 15, (float)feet, 13.5f }, (Coord){ 1, feet, 0 },
                                            CRE_AETHER_COLOSSUS);
    assert(colossus && colossus->boss && colossus->health == 300 && cs.bosses_woken == 2);
    projectiles_init(&shots, &ecs); /* the clear after the Warden released these */
    cs.projectiles = &shots;
    widest_smite = 0;
    smites = 0;
    int big_slams = 0, saved_smites;
    for (int i = 0; i < 200; i++) { /* it closes in and slams, phase one */
        cc.budget = 3;
        ecs_update(&ecs, &ops, systems, contexts, 2, .1f);
    }
    saved_smites = smites;
    assert(saved_smites >= 1 && widest_smite == 5); /* the Colossus slams wider than the Warden's 4 */
    colossus->health = 150; /* second phase: shards fly, no crawlers rise */
    arrows = 0;
    for (int i = 0; i < 100; i++) {
        cc.budget = 3;
        ecs_update(&ecs, &ops, systems, contexts, 2, .1f);
        arrows += projectiles_count(&shots) > 0;
    }
    crawlers = 0;
    for (int i = 0; i < MAX_CRITTERS; i++) crawlers += cs.items[i].active && cs.items[i].kind == CRE_CAVE_CRAWLER;
    assert(arrows > 0 && crawlers == 0 && smites >= saved_smites);
    assert(critter_damage(colossus) == 9 && !strcmp(critter_name(colossus), "Aether Colossus"));
    (void)big_slams;
    critters_clear(&cs);
    projectiles_init(&shots, NULL);
    cs.projectiles = NULL;
    assert(critters_boss(&cs, cc.player, 40) == NULL);
    /* Colossus arenas are deterministic per 128-block cell too, and never
     * share a cell's dice with the Warden's. */
    bool mine = colossus_arena_at(a->world, 10, 10, &ax, &ay, &az);
    assert(mine == colossus_arena_at(a->world, 64, 100, &bx2, &by2, &bz2) &&
           (!mine || (ax == bx2 && az == bz2 && ay == by2)));
    cc.smite = NULL;
}

/* Polls n for up to a couple of seconds looking for an event of kind. */
static bool lan_wait(Net *n, NetKind kind, NetEvent *out) {
    for (int spin = 0; spin < 40000000; spin++) {
        NetEvent e;
        while (net_poll(n, &e))
            if (e.kind == kind) {
                if (out) *out = e;
                return true;
            }
    }
    return false;
}

/* LAN glue: a workshop on a client sends its edits to the host in world
 * coordinates and gets them echoed back; a host workshop broadcasts to its
 * clients; an edit that arrived from the network is never sent on again. */
/* The gravestone: a container whose store takes the most valuable stacks
 * first (gear, then inventory) and leaves the rest for the ground. */
static void check_gravestone(void) {
    assert(block_container(BLOCK_GRAVESTONE));
    assert(store_slots(BLOCK_GRAVESTONE) == STORE_SLOTS);
    assert(!strcmp(block_name(BLOCK_GRAVESTONE), "Gravestone"));
    assert(block_face_tile(BLOCK_GRAVESTONE, FACE_PZ) > 0); /* it has a face tile */
    assert(block_info(BLOCK_GRAVESTONE).tool == TK_PICK);    /* mined like stone */
    /* A full inventory plus gear: 27 of the 41 stacks fit (all five gear
     * pieces first), the rest stay with the caller to drop. */
    Store grave = { .type = BLOCK_GRAVESTONE };
    Inventory inv = { 0 };
    ItemStack gear[EQUIP_SLOTS];
    for (int i = 0; i < INVENTORY_SLOTS; i++) inv.slots[i] = (ItemStack){ BLOCK_PLANKS, 4, 0, 0, 0 };
    for (int i = 0; i < EQUIP_SLOTS; i++) gear[i] = (ItemStack){ ITEM_STAR_HELM, 1, 0, 0, 0 };
    assert(workshop_bury(&grave, &inv, gear) == STORE_SLOTS);
    for (int i = 0; i < STORE_SLOTS; i++) assert(grave.slot[i].id); /* the grave is full */
    for (int i = 0; i < EQUIP_SLOTS; i++) assert(gear[i].id == 0);  /* all gear buried */
    int left = 0;
    for (int i = 0; i < INVENTORY_SLOTS; i++) left += inv.slots[i].id != 0;
    assert(left == INVENTORY_SLOTS + EQUIP_SLOTS - STORE_SLOTS); /* the remainder drops */
    /* The first five grave slots are the gear (buried before the planks). */
    for (int i = 0; i < EQUIP_SLOTS; i++) assert(grave.slot[i].id == ITEM_STAR_HELM);
    assert(grave.slot[EQUIP_SLOTS].id == BLOCK_PLANKS);
}

static void check_lan(Workshop *a) {
    Net *host = net_host("127.0.0.1", 0);
    assert(host && net_port(host) > 0);
    Net *client = net_join("127.0.0.1", net_port(host), "Cid", "9.9.9");
    assert(client && !net_is_host(client));
    Coord o = a->world->origin;
    NetEvent e;
    assert(lan_wait(host, NET_HELLO, &e) && !strcmp(e.text, "Cid"));
    int cid = e.from;
    assert(net_welcome(host, cid, 41, o.x, o.y, o.z, .5f, 0));
    assert(lan_wait(client, NET_WELCOME, &e) && e.seed == 41 && e.your_id == cid);
    assert(net_id(client) == cid && cid >= 1 && !strcmp(net_client_name(host, cid), "Cid"));

    Workshop lan;
    workshop_init(&lan, a->world, a->player, a->inv, a->data, a->survival, NULL, NULL, NULL);
    workshop_set_net(&lan, client);
    Coord q = { 6, 240, 6 };
    assert(build_single(&lan, q, (Voxel){ BLOCK_STONE, 0 }, false) && sample_at(&lan, q).id == BLOCK_STONE);
    /* The host hears about it in world coordinates, naming the author. */
    assert(lan_wait(host, NET_EDIT, &e));
    assert(e.from == cid && e.x == o.x * 16 + 6 && e.y == o.y * 16 + 240 && e.z == o.z * 16 + 6);
    assert(e.id == BLOCK_STONE && e.state == 0);
    /* The author gets the same edit back as confirmation. */
    assert(lan_wait(client, NET_EDIT, &e) && e.from == cid && e.x == o.x * 16 + 6 && e.y == o.y * 16 + 240);
    /* Applying an edit that came from the network must not send it on again. */
    lan.applying_remote = true;
    assert(build_single(&lan, q, (Voxel){ 0 }, true) && sample_at(&lan, q).id == 0);
    lan.applying_remote = false;
    assert(!lan_wait(host, NET_EDIT, NULL));
    /* A host workshop broadcasts its own edits to every client as the host's. */
    workshop_set_net(a, host);
    assert(build_single(a, q, (Voxel){ BLOCK_STONE_STAIRS, 1 }, false));
    assert(lan_wait(client, NET_EDIT, &e) && e.from == 0 && e.id == BLOCK_STONE_STAIRS && e.state == 1);
    assert(e.x == o.x * 16 + 6 && e.z == o.z * 16 + 6);
    assert(build_single(a, q, (Voxel){ 0 }, true));
    /* A client strike: the command crosses, the host owns the outcome and the
     * ack reports what happened; a killing blow reports the death. */
    static Critters cs;
    static Ecs ecs;
    ecs_init(&ecs);
    cs.ecs = &ecs;
    Critter *foe = critters_place(&cs, CRE_WOLF, (Vector3){ o.x * 16 + 8, o.y * 16 + 240, o.z * 16 + 8 });
    assert(foe);
    int fslot = (int)(foe - cs.items);
    float hp = foe->health;
    a->critters = &cs;
    lan.critters = &cs; /* the client's mirror of the host's table */
    assert(workshop_strike_as_client(&lan, foe, 5, true, 4, .3f, 0));
    assert(foe->health == hp && lan.hit_marker > 0); /* the local copy is untouched */
    assert(lan_wait(host, NET_STRIKE, &e) && e.from == cid && e.slot == fslot && fabsf(e.damage - 5) < .01f);
    assert(!workshop_remote_strike(a, fslot, e.damage, e.critical, e.knockback, e.stun, e.ailment));
    assert(foe->health < hp); /* the host's copy took the hit */
    assert(net_send_ack(host, cid, fslot, e.damage, e.critical, false));
    assert(lan_wait(client, NET_ACK, &e) && !e.died);
    assert(workshop_remote_strike(a, fslot, 500, false, 0, 0, AIL_NONE));
    assert(net_send_ack(host, cid, fslot, 500, false, true) && lan_wait(client, NET_ACK, &e) && e.died);
    a->critters = NULL;
    workshop_set_net(a, NULL);
    net_close(client), net_close(host);
}

/* Milking and shearing: the product timer gates both, the bucket becomes
 * milk, the wool lands in the inventory and babies never produce. */
static void check_creature_care(Workshop *a) {
    static Ecs ecs;
    static Critters cs;
    static ItemDrops drops;
    ecs_init(&ecs);
    cs.ecs = &ecs;
    drops_init(&drops, &ecs);
    Critter *cow = critters_place(&cs, CRE_COW, (Vector3){ 8, 240, 8 });
    Critter *sheep = critters_place(&cs, CRE_SHEEP, (Vector3){ 9, 240, 8 });
    assert(cow && sheep && cow->active && sheep->active);
    cow->product = sheep->product = 0; /* both ready */
    a->inv->slots[0] = stack_make(ITEM_BUCKET, 1);
    assert(a->player->hotbar_index == 0);
    assert(!workshop_milk(a, sheep) && a->inv->slots[0].id == ITEM_BUCKET); /* cows only */
    assert(workshop_milk(a, cow) && a->inv->slots[0].id == ITEM_MILK && cow->product == 120);
    a->inv->slots[0] = stack_make(ITEM_BUCKET, 1);
    assert(!workshop_milk(a, cow) && a->inv->slots[0].id == ITEM_BUCKET); /* not refilled yet */
    cow->product = 0, cow->baby = true;
    assert(!workshop_milk(a, cow)); /* calves give no milk */
    cow->baby = false;
    assert(!workshop_milk(NULL, cow) && !workshop_milk(a, NULL));
    /* Shears: one to three wool straight into the inventory, then a wait. */
    a->inv->slots[0] = stack_make(ITEM_SHEARS, 1);
    a->drops = &drops;
    int wool = 0;
    for (int i = 0; i < INVENTORY_SLOTS; i++)
        if (a->inv->slots[i].id == BLOCK_WOOL) wool += a->inv->slots[i].count;
    assert(!workshop_shear(a, cow)); /* sheep only */
    assert(workshop_shear(a, sheep) && sheep->product == 180);
    int gained = 0;
    for (int i = 0; i < INVENTORY_SLOTS; i++)
        if (a->inv->slots[i].id == BLOCK_WOOL) gained += a->inv->slots[i].count;
    assert(gained - wool >= 1 && gained - wool <= 3);
    assert(!workshop_shear(a, sheep) && sheep->product == 180); /* the fleece regrows */
    sheep->product = 0, sheep->baby = true;
    assert(!workshop_shear(a, sheep)); /* lambs have no fleece */
    sheep->baby = false;
    assert(workshop_shear(a, sheep) && sheep->product == 180);
    a->drops = NULL;
    /* Light-level spawns: a spot is dark with no emissive block within six
     * blocks sideways or five above; hostiles need exactly that. */
    World *w = a->world;
    int tx = 8, ty = 244, tz = 8;
    BlockId was = world_block(w, tx, ty, tz);
    assert(critters_spot_dark(w, tx, ty, tz)); /* the baseline: nothing glowing here */
    assert(world_set_block(w, tx, ty, tz, BLOCK_TORCH));
    assert(!critters_spot_dark(w, tx, ty, tz));       /* the torch itself */
    assert(!critters_spot_dark(w, tx + 5, ty, tz));   /* five aside */
    assert(!critters_spot_dark(w, tx - 6, ty, tz - 6)); /* the corner of the range */
    assert(!critters_spot_dark(w, tx, ty - 4, tz));   /* four below still sees it */
    assert(critters_spot_dark(w, tx + 7, ty, tz));    /* seven aside is dark again */
    assert(critters_spot_dark(w, tx, ty - 5, tz));    /* five below does not */
    assert(critters_spot_dark(w, tx, ty + 4, tz));    /* the scan looks up, not down */
    assert(world_set_block(w, tx, ty, tz, was));
    /* Fire panic and storm shelter on a platform high in the player's chunk:
     * a stone floor, open sky on the east half, a roof over the west half. */
    int fy = 250;
    for (int x = 0; x <= 15; x++)
        for (int z = 3; z <= 13; z++) {
            assert(world_set_block(w, x, fy, z, BLOCK_STONE));
            for (int y = fy + 1; y <= 255; y++) assert(world_set_block(w, x, y, z, BLOCK_AIR));
        }
    for (int x = 0; x <= 8; x++)
        for (int z = 5; z <= 11; z++) assert(world_set_block(w, x, fy + 3, z, BLOCK_STONE));
    cs.spawn_timer = 1e9f; /* no wild spawns or village visits while we watch */
    cs.village_timer = 1e9f;
    EcsWorldOps ops = { critters_world_ops(w).solid, test_top, critters_world_ops(w).climb, w };
    EcsSystem systems[] = { critters_tick };
    CritterContext cc = { .cs = &cs, .w = w, .player = a->player->pos, .budget = 100 };
    void *contexts[] = { &cc };
    /* A lava block in the floor: the sheep nearby panics away from it and
     * calms down once the fire is gone. */
    Critter *fire_sheep = critters_place(&cs, CRE_SHEEP, (Vector3){ 13.5f, (float)fy + 1, 8.5f });
    assert(fire_sheep);
    assert(world_set_block(w, 15, fy, 8, BLOCK_LAVA));
    for (int i = 0; i < 6; i++) ecs_update(&ecs, &ops, systems, contexts, 1, .25f); /* 1.5 s */
    assert(fire_sheep->fire_flee > 1 && fire_sheep->fire_flee <= 2 && fire_sheep->pos.x < 13.0f); /* it ran west,
                                                     * far enough that the panic is already decaying */
    assert(world_set_block(w, 15, fy, 8, BLOCK_STONE)); /* the fire is out */
    for (int i = 0; i < 12; i++) ecs_update(&ecs, &ops, systems, contexts, 1, .25f); /* 3 s */
    assert(fire_sheep->fire_flee == 0); /* the panic has passed */
    /* Rain: an exposed sheep walks towards the roofed half and presses
     * against its edge; one already under the roof waits it out. */
    cc.storm = true;
    Critter *wet = critters_place(&cs, CRE_SHEEP, (Vector3){ 12.5f, (float)fy + 1, 8.5f });
    assert(wet);
    bool walked = false;
    for (int i = 0; i < 8; i++) { /* 2 s */
        ecs_update(&ecs, &ops, systems, contexts, 1, .25f);
        if (wet->speed > .5f) walked = true;
    }
    assert(walked); /* the trek to cover outranks wandering */
    for (int i = 0; i < 12; i++) ecs_update(&ecs, &ops, systems, contexts, 1, .25f); /* 3 s */
    assert(wet->pos.x < 12.0f); /* it moved in under the roof's edge */
    Critter *dry = critters_place(&cs, CRE_SHEEP, (Vector3){ 4.5f, (float)fy + 1, 8.5f });
    assert(dry);
    for (int i = 0; i < 6; i++) ecs_update(&ecs, &ops, systems, contexts, 1, .25f); /* settle */
    for (int i = 0; i < 10; i++) { /* 2.5 s: sheltered means staying put */
        ecs_update(&ecs, &ops, systems, contexts, 1, .25f);
        assert(dry->speed == 0);
    }
}

/* Village errands end to end: accept, gather and pay out, a bounty that
 * fills with kills of the posted kind, and a delivery that only its
 * addressee takes. */
/* Mod event rules: defeats and market trades fire them, gifting items and
 * showing the rule's line. */
/* Reverse recipe lookup: what a given item is an ingredient of. */
static void check_used_in(void) {
    const Recipe *used[4];
    int n = crafting_used_in(ITEM_COAL, used, 4);
    assert(n >= 1);
    bool torches = false;
    for (int i = 0; i < n && i < 4; i++) torches |= !strcmp(used[i]->name, "Torches");
    assert(torches);
    assert(crafting_used_in(ITEM_STICK, used, 1) >= 1); /* the cap does not cut the count */
    assert(crafting_used_in(ITEM_NONE, used, 4) == 0);
}

static void check_mod_events(Workshop *a) {
    const char *dir = "/tmp/wl_workshop_mod";
    char cmd[300], path[340];
    snprintf(cmd, sizeof cmd, "rm -rf '%s' && mkdir -p '%s/mods/gifts/data'", dir, dir);
    assert(system(cmd) == 0);
    FILE *f = fopen((snprintf(path, sizeof path, "%s/mods/gifts/manifest.txt", dir), path), "wb");
    assert(f);
    fputs("id = gifts\nname = Gifts\ngame_version = 9.9\n", f);
    fclose(f);
    f = fopen((snprintf(path, sizeof path, "%s/mods/gifts/data/events.txt", dir), path), "wb");
    assert(f);
    fputs("defeat Sheep | give Bone 3 | The flock mourns.\ntrade * | give Coal 1 | Fair trade.\n", f);
    fclose(f);
    f = fopen((snprintf(path, sizeof path, "%s/mods/gifts/data/blocks.txt", dir), path), "wb");
    assert(f);
    fputs("gift_brick | Gift Brick | stone_bricks\n", f);
    fclose(f);
    f = fopen((snprintf(path, sizeof path, "%s/mods/gifts/data/items.txt", dir), path), "wb");
    assert(f);
    fputs("gift_charm | Gift Charm | Gold Ingot | 8\n", f);
    fclose(f);
    static Mods mods;
    assert(mods_scan(&mods, dir, "9.9", "") == 1);
    assert(mods_load_data(&mods) == 3 && mods.event_count == 2);
    /* The catalog lists built-ins first, then the mod's item and block, and
     * its search reaches them. */
    static ItemId list[ITEM_COUNT + MOD_ITEMS + MOD_BLOCKS];
    a->category = -1;
    a->slot = 0;
    a->search[0] = 0;
    int n = workshop_catalog_list(a, list, (int)(sizeof list / sizeof list[0]));
    assert(n == ITEM_COUNT - 1 + 2 && list[n - 2] == ITEM_COUNT && list[n - 1] == MOD_BLOCK_FIRST);
    assert(!strcmp(item_name(list[n - 2]), "Gift Charm") && !strcmp(item_name(list[n - 1]), "Gift Brick"));
    snprintf(a->search, sizeof a->search, "gift");
    n = workshop_catalog_list(a, list, (int)(sizeof list / sizeof list[0]));
    assert(n == 2);
    snprintf(a->search, sizeof a->search, "charm");
    n = workshop_catalog_list(a, list, (int)(sizeof list / sizeof list[0]));
    assert(n == 1 && list[0] == ITEM_COUNT);
    a->search[0] = 0;
    static Ecs ecs;
    static Critters cs;
    ecs_init(&ecs);
    cs.ecs = &ecs;
    a->critters = &cs;
    Critter *sheep = critters_place(&cs, CRE_SHEEP, (Vector3){ 8.5f, 250, 8.5f });
    assert(sheep);
    inventory_clear(a->inv);
    workshop_defeated(a, sheep);
    assert(inventory_count(a->inv, ITEM_BONE) == 3 && strstr(a->message, "The flock mourns."));
    /* The market hook fires on a purchase too; the gift lands with the goods. */
    inventory_add(a->inv, ITEM_COIN, 20);
    market_trade(a, 0, true);
    assert(inventory_count(a->inv, ITEM_COAL) == 1);
    snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
    assert(system(cmd) == 0);
}

static void check_quests(Workshop *a) {
    static Ecs ecs;
    static Critters cs;
    ecs_init(&ecs);
    cs.ecs = &ecs;
    a->critters = &cs;
    quest_state_init(&a->data->quests);
    int coins = inventory_count(a->inv, ITEM_COIN), rep = a->data->reputation;
    int iron = inventory_count(a->inv, ITEM_IRON_INGOT), wool = inventory_count(a->inv, BLOCK_WOOL);
    Coord farm = { 1, 240, 1 }, forge = { 2, 240, 2 }, loom = { 3, 240, 3 };
    Critter *farmer = critters_place(&cs, CRE_VILLAGER, (Vector3){ 8.5f, 250, 8.5f });
    Critter *smith = critters_place(&cs, CRE_VILLAGER, (Vector3){ 9.5f, 250, 8.5f });
    Critter *weaver = critters_place(&cs, CRE_VILLAGER, (Vector3){ 10.5f, 250, 8.5f });
    Critter *guard = critters_place(&cs, CRE_GUARD, (Vector3){ 11.5f, 250, 8.5f });
    assert(farmer && smith && weaver && guard);
    critter_assign(farmer, 0, farm, farm);
    critter_assign(smith, 1, forge, forge);
    critter_assign(weaver, 2, loom, loom);
    /* Accepting: the offer on the table becomes the giver's active errand,
     * and a second accept while one runs does nothing. */
    a->quest_giver = 1;
    a->quest_offer_now = (Quest){ QUEST_GATHER, 1, 3, 0, ITEM_IRON_INGOT, 30, { 0, 0, 0 }, "" };
    assert(workshop_quest_accept(a) && quest_active(&a->data->quests, 1) == a->data->quests.q + 1);
    assert(!workshop_quest_accept(a));
    /* A gather errand needs its goods: one short is refused, a wrong trade
     * will not take them, the full count pays out in crowns. */
    assert(inventory_add(a->inv, ITEM_IRON_INGOT, 2) == 0);
    assert(!workshop_quest_turn_in(a, smith) && !workshop_quest_turn_in(a, farmer));
    assert(inventory_add(a->inv, ITEM_IRON_INGOT, 1) == 0);
    assert(workshop_quest_turn_in(a, smith));
    assert(a->data->quests.q[1].kind == QUEST_NONE && a->data->quests.completed == 1);
    assert(inventory_count(a->inv, ITEM_COIN) == coins + 30 && inventory_count(a->inv, ITEM_IRON_INGOT) == iron);
    /* A delivery: only the villager it was addressed to takes it. */
    a->data->quests.q[2] = (Quest){ QUEST_DELIVER, 2, 2, 0, BLOCK_WOOL, 16, loom, "Aldo" };
    assert(inventory_add(a->inv, BLOCK_WOOL, 2) == 0);
    assert(!workshop_quest_turn_in(a, smith) && !workshop_quest_turn_in(a, guard));
    assert(workshop_quest_turn_in(a, weaver) && a->data->quests.completed == 2);
    assert(inventory_count(a->inv, ITEM_COIN) == coins + 46 && inventory_count(a->inv, BLOCK_WOOL) == wool);
    /* A bounty: only kills of the posted kind count, the guard pays when it
     * is full, and it never counts past its need. */
    a->data->quests.q[3] = (Quest){ QUEST_HUNT, 3, 2, 0, CRE_CAVE_CRAWLER, 16, { 0, 0, 0 }, "" };
    Critter *crawler = critters_place(&cs, CRE_CAVE_CRAWLER, (Vector3){ 12.5f, 250, 8.5f });
    Critter *sheep = critters_place(&cs, CRE_SHEEP, (Vector3){ 13.5f, 250, 8.5f });
    assert(crawler && sheep);
    workshop_defeated(a, sheep);
    assert(a->data->quests.q[3].done == 0);
    workshop_defeated(a, crawler);
    assert(a->data->quests.q[3].done == 1 && !workshop_quest_turn_in(a, guard));
    workshop_defeated(a, crawler);
    assert(a->data->quests.q[3].done == 2 && workshop_quest_turn_in(a, guard));
    assert(a->data->quests.completed == 3 && inventory_count(a->inv, ITEM_COIN) == coins + 62);
    a->data->quests.q[3] = (Quest){ QUEST_HUNT, 3, 2, 0, CRE_CAVE_CRAWLER, 16, { 0, 0, 0 }, "" };
    for (int i = 0; i < 5; i++) workshop_defeated(a, crawler);
    assert(a->data->quests.q[3].done == 2);
    /* Three errands done: six standing with the villages, capped at 100. */
    int expect = rep + 6 > 100 ? 100 : rep + 6;
    assert(a->data->reputation == expect);
    a->critters = NULL;
}

/* Skill perks at work: a seasoned haggler pays less at the market and a
 * practiced mage casts cheaper wand bolts. */
static void check_skills(Workshop *a) {
    assert(a->progress == NULL && skill_level(NULL, SKILL_TRADING) == 1);
    a->merchant = 0;
    a->trade = 0;
    a->demand[0][5] = 0; /* the stew row, priced clear of the minimum clamp */
    a->data->reputation = 0;
    int plain = market_price(a, 5);
    assert(plain > 2);
    static Progress prog;
    progress_default(&prog);
    workshop_set_progress(a, &prog);
    assert(!skill_perk(a->progress, SKILL_TRADING, 0) && market_price(a, 5) == plain);
    prog.stats.v[STAT_TRADES] = 225; /* Haggler */
    assert(skill_level(a->progress, SKILL_TRADING) == 4 && skill_perk(a->progress, SKILL_TRADING, 0));
    int haggled = market_price(a, 5);
    assert(haggled < plain && haggled >= plain * 8 / 10 - 1);
    /* Attuned: a cast drains 20% less mana and counts towards Magic. */
    static Ecs ecs;
    static Projectiles shots;
    ecs_init(&ecs);
    projectiles_init(&shots, &ecs);
    a->projectiles = &shots;
    a->inv->slots[0] = stack_make(ITEM_WAND_EMBER, 1);
    a->player->hotbar_index = 0;
    a->cooldown = 0;
    a->data->creative = false;
    a->survival->mana = 100;
    assert(workshop_cast(a) && a->survival->mana == 100 - (int)SV_MANA_COST && prog.stats.v[STAT_WANDS_CAST] == 1);
    a->cooldown = 0;
    prog.stats.v[STAT_WANDS_CAST] = 225; /* Attuned */
    assert(skill_perk(a->progress, SKILL_MAGIC, 0));
    assert(workshop_cast(a) && fabsf(a->survival->mana - (100 - SV_MANA_COST - SV_MANA_COST * .8f)) < .01f &&
           prog.stats.v[STAT_WANDS_CAST] == 226);
    a->projectiles = NULL;
    workshop_set_progress(a, NULL);
}

int main(void) {
    check_catalog();
    World w;
    world_init(&w, 41, (Texture2D){ 0 }, NULL);
    Player p = { .pos = { 8, 240, 8 } };
    world_prepare_area(&w, p.pos);
    Workshop a;
    SaveData sd;
    save_data_init(&sd);
    Inventory inv = { 0 };
    Survival sv;
    survival_defaults(&sv);
    workshop_init(&a, &w, &p, &inv, &sd.workshop, &sv, NULL, NULL, NULL);
    check_build(&a);
    check_runes(&a);
    check_recipes(&a);
    check_used_in();
    check_mod_events(&a);
    check_survival(&a, &sv);
    strcpy(sd.file, "workshop.wlw");
    strcpy(sd.name, "Workshop");
    sd.seed = 41;
    sd.workshop.label_count = 1;
    strcpy(sd.workshop.labels[0], "Pick");
    sd.workshop.gear[0] = (ItemStack){ ITEM_STAR_HELM, 1, 14, 1, 1 };
    sd.inv[0] = (ItemStack){ ITEM_DAWN_SWORD, 1, 20, 3, 1 };
    char err[512];
    assert(!save_write(".", &sd, err, sizeof err));
    save_data_free(&sd);
    assert(!save_read(".", "workshop.wlw", &sd, err, sizeof err));
    assert(sd.workshop.gear[0].mods == 1 && sd.inv[0].wear == 20 && sd.inv[0].tag == 1);
    assert(sd.workshop.store_count >= 3 && sd.workshop.plans[0].cell[1].id == BLOCK_WOOL_RED);
    assert(!strcmp(sd.workshop.labels[0], "Pick"));
    save_data_free(&sd);
    check_gravestone();
    check_creature_care(&a);
    check_quests(&a);
    check_skills(&a);
    check_lan(&a);
    world_shutdown(&w);
    printf("Workshop tests passed (%d blocks, %d items, %d tiles)\n", BLOCK_COUNT, ITEM_COUNT, TILE_COUNT);
}
