#include "combat.h"
#include "enchant.h"
#include "ecs.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static bool no_blocks(void *ctx, int x, int y, int z) {
    (void)ctx;
    (void)x;
    (void)y;
    (void)z;
    return false;
}

static bool wall(void *ctx, int x, int y, int z) {
    (void)ctx;
    (void)y;
    (void)z;
    return x >= 5; /* a wall five blocks ahead */
}

static void test_classification(void) {
    assert(combat_is_weapon(ITEM_WOOD_SWORD) && combat_is_weapon(ITEM_IRON_DAGGER) && combat_is_weapon(ITEM_DAWN_HAMMER));
    assert(!combat_is_weapon(ITEM_WOOD_PICK) && !combat_is_weapon(ITEM_BOW) && !combat_is_weapon(ITEM_NONE));
    assert(combat_is_ranged(ITEM_BOW) && combat_is_ranged(ITEM_CROSSBOW) && !combat_is_ranged(ITEM_ARROW));
    for (int t = 0; t < ARROW_TYPE_COUNT; t++) {
        assert(combat_is_arrow(combat_arrow_item(t)) && combat_arrow_type(combat_arrow_item(t)) == (ArrowType)t);
        assert(combat_arrow_speed(t) > 0);
    }
    assert(!combat_is_arrow(ITEM_STICK) && combat_arrow_type(ITEM_STICK) == ARROW_NORMAL);
    assert(combat_arrow_type(ITEM_ARROW_FIRE) == ARROW_FIRE && combat_arrow_type(ITEM_ARROW_VOLT) == ARROW_VOLT);
}

static void test_melee(void) {
    Survival sv;
    survival_defaults(&sv);
    Attack hand = combat_melee(ITEM_NONE, 0, &sv, false, false);
    assert(hand.damage == 1 && hand.cooldown == .5f && !hand.critical);
    Attack wood = combat_melee(ITEM_WOOD_SWORD, 0, &sv, false, false);
    Attack iron = combat_melee(ITEM_IRON_SWORD, 0, &sv, false, false);
    assert(fabsf(wood.damage - 9.1f) < .001f && fabsf(iron.damage - 15.4f) < .001f);
    Attack dagger = combat_melee(ITEM_WOOD_DAGGER, 0, &sv, false, false);
    Attack spear = combat_melee(ITEM_WOOD_SPEAR, 0, &sv, false, false);
    Attack hammer = combat_melee(ITEM_WOOD_HAMMER, 0, &sv, false, false);
    assert(dagger.cooldown < wood.cooldown && wood.cooldown < spear.cooldown && spear.cooldown < hammer.cooldown);
    assert(spear.reach > wood.reach && wood.reach > dagger.reach);
    assert(hammer.stamina == 20 && hammer.stun > wood.stun && hammer.knockback > wood.knockback);
    /* Critical hits double the damage and never stack. */
    Attack crit = combat_melee(ITEM_WOOD_SWORD, 0, &sv, true, false);
    assert(crit.critical && fabsf(crit.damage - wood.damage * 2) < .001f);
    assert(combat_melee(ITEM_WOOD_SWORD, 0, &sv, true, true).damage == crit.damage);
    /* Effects and enchantments scale the blow. */
    survival_apply_effect(&sv, FX_STRENGTH, 30, 0);
    Attack strong = combat_melee(ITEM_WOOD_SWORD, 0, &sv, false, false);
    assert(fabsf(strong.damage - wood.damage * 1.3f) < .001f);
    survival_apply_effect(&sv, FX_WEAKNESS, 30, 0);
    assert(fabsf(combat_melee(ITEM_WOOD_SWORD, 0, &sv, false, false).damage - wood.damage) < .001f);
    Attack powered = combat_melee(ITEM_WOOD_SWORD, ENCH_POWER, &sv, false, false);
    assert(powered.damage > wood.damage && powered.knockback > wood.knockback);
    survival_defaults(&sv);
    /* A tired swing with a heavy weapon is weak and stuns nobody. */
    sv.stamina = 0;
    Attack tired = combat_melee(ITEM_WOOD_HAMMER, 0, &sv, false, false);
    assert(tired.damage < hammer.damage && tired.stun == 0 && tired.stamina == 0);
    assert(combat_melee(ITEM_WOOD_HAMMER, 0, &sv, false, false).damage == tired.damage);
}

static void test_bash_and_dodge(void) {
    Survival sv;
    survival_defaults(&sv);
    Attack bash = combat_shield_bash(&sv);
    assert(bash.bash && bash.damage == 0 && bash.stun == 1 && bash.stamina == 15);
    sv.stamina = 0;
    Attack tired = combat_shield_bash(&sv);
    assert(tired.bash && tired.stun < bash.stun && tired.knockback < bash.knockback && tired.stamina == 0);
    sv.stamina = 30;
    assert(combat_dodge_impulse(&sv) == 9 && sv.stamina == 10);
    assert(combat_dodge_impulse(&sv) == 0 && sv.stamina == 10);
    assert(combat_dodge_cooldown() > 0);
    assert(combat_block_factor(&sv, true) == .25f && combat_block_factor(&sv, false) == 1);
    sv.died = true;
    assert(combat_block_factor(&sv, true) == 1);
}

static void test_shots(void) {
    Survival sv;
    survival_defaults(&sv);
    assert(combat_charge_time(ITEM_CROSSBOW) > combat_charge_time(ITEM_BOW));
    assert(combat_charge(ITEM_BOW, .05f) == 0); /* below the minimum draw */
    assert(fabsf(combat_charge(ITEM_BOW, .5f) - .5f) < .001f);
    assert(combat_charge(ITEM_BOW, 5) == 1);
    assert(combat_charge(ITEM_CROSSBOW, 1) < 1);
    Attack weak = combat_shot(ITEM_BOW, 0, ARROW_NORMAL, .2f, &sv);
    Attack full = combat_shot(ITEM_BOW, 0, ARROW_NORMAL, 1, &sv);
    Attack bolt = combat_shot(ITEM_CROSSBOW, 0, ARROW_NORMAL, 1, &sv);
    assert(weak.damage < full.damage && full.critical && !weak.critical);
    assert(bolt.damage > full.damage && bolt.cooldown > full.cooldown);
    assert(fabsf(full.stamina - 10) < .001f && weak.stamina < full.stamina);
    Attack volt = combat_shot(ITEM_BOW, 0, ARROW_VOLT, .5f, &sv);
    assert(volt.payload == ARROW_VOLT && volt.stun == 1);
    assert(combat_shot(ITEM_BOW, 0, ARROW_TYPE_COUNT, 1, &sv).payload == ARROW_NORMAL);
    survival_apply_effect(&sv, FX_WEAKNESS, 30, 0);
    assert(combat_shot(ITEM_BOW, 0, ARROW_NORMAL, 1, &sv).damage < full.damage);
}

/* Runs the projectile system for dt seconds on an entity store, like the game. */
static int fly(Ecs *ecs, Projectiles *p, float dt, const CombatTarget *targets, int count,
               bool (*solid)(void *ctx, int x, int y, int z), ProjectileHit *hits, int max) {
    ProjectileContext pc = { p, targets, count, hits, max, 0 };
    EcsWorldOps ops = { solid, NULL, NULL };
    EcsSystem systems[] = { projectiles_tick };
    void *contexts[] = { &pc };
    ecs_update(ecs, &ops, systems, contexts, 1, dt);
    return pc.hits;
}

static void test_projectiles(void) {
    Ecs ecs;
    ecs_init(&ecs);
    Projectiles p = { 0 };
    projectiles_init(&p, &ecs);
    /* Fire straight at a creature four blocks ahead. */
    CombatTarget body = { .5f, 1.45f, -4, .6f, 7 };
    assert(projectiles_fire(&p, .5f, 1.5f, .5f, 0, 0, -1, 30, 9, ARROW_FIRE));
    assert(projectiles_count(&p) == 1 && ecs.alive == 1);
    ProjectileHit hits[4];
    int n = fly(&ecs, &p, .25f, &body, 1, no_blocks, hits, 4);
    assert(n == 1 && hits[0].id == 7 && hits[0].kind == ARROW_FIRE && hits[0].damage == 9 && !hits[0].critical);
    assert(hits[0].z < 0 && hits[0].z > -4.2f);
    assert(!p.items[0].active && p.items[0].entity == ECS_NONE && ecs.alive == 0);
    /* A wall stops the arrow inside the wall cell. */
    assert(projectiles_fire(&p, .5f, 1.5f, .5f, 1, 0, 0, 30, 5, ARROW_NORMAL));
    n = fly(&ecs, &p, .5f, NULL, 0, wall, hits, 4);
    assert(n == 1 && hits[0].id == -1 && hits[0].x >= 5 && hits[0].x < 5.3f);
    /* Gravity bends the flight; arrows expire after eight seconds. */
    projectiles_init(&p, NULL);
    assert(projectiles_fire(&p, 0, 10, 0, 0, 1, 0, 10, 3, ARROW_NORMAL));
    int slot = ecs_slot(p.items[0].entity);
    for (int i = 0; i < 5; i++) fly(&ecs, &p, .1f, NULL, 0, no_blocks, hits, 4);
    assert(p.items[0].active && ecs.body[slot].vel.y <= 0 && ecs.transform[slot].pos.y > 12);
    for (int i = 0; i < 4; i++) fly(&ecs, &p, .1f, NULL, 0, no_blocks, hits, 4);
    assert(p.items[0].active && ecs.body[slot].vel.y < 0 && ecs.transform[slot].pos.y > 10.5f);
    for (int i = 0; i < 80; i++) fly(&ecs, &p, .1f, NULL, 0, no_blocks, hits, 4);
    assert(!p.items[0].active && ecs.alive == 0);
    /* Invalid shots are refused; the pool holds MAX_PROJECTILES arrows. */
    assert(!projectiles_fire(&p, 0, 0, 0, 0, 0, 0, 10, 1, ARROW_NORMAL));
    assert(!projectiles_fire(&p, 0, 0, 0, 1, 0, 0, 0, 1, ARROW_NORMAL));
    for (int i = 0; i < MAX_PROJECTILES; i++) assert(projectiles_fire(&p, 0, 50, 0, 1, 0, 0, 10, 1, ARROW_NORMAL));
    assert(!projectiles_fire(&p, 0, 50, 0, 1, 0, 0, 10, 1, ARROW_NORMAL));
    assert(projectiles_count(&p) == MAX_PROJECTILES && ecs.alive == MAX_PROJECTILES);
    projectiles_init(&p, NULL);
    assert(projectiles_count(&p) == 0 && ecs.alive == 0);
    /* Head and body targets: the nearer sphere wins. */
    CombatTarget parts[2] = { { 0, 1.45f, -3, .6f, 3 }, { 0, 2.05f, -3, .35f, 103 } };
    assert(projectiles_fire(&p, 0, 2.25f, 0, 0, 0, -1, 30, 4, ARROW_NORMAL));
    n = fly(&ecs, &p, .2f, parts, 2, no_blocks, hits, 4);
    assert(n == 1 && hits[0].id == 103);
}

int main(void) {
    test_classification();
    test_melee();
    test_bash_and_dodge();
    test_shots();
    test_projectiles();
    puts("Combat tests passed");
    return 0;
}
