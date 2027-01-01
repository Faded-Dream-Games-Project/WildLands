#include "survival.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* Runs the rules for a duration with a constant environment. */
static int run(Survival *sv, SurvivalEnv env, float seconds, float reduction, float insulation) {
    int events = SV_EVENT_NONE;
    int ticks = (int)(seconds * SV_TICK_HZ + .5f);
    for (int i = 0; i < ticks; i++)
        events |= survival_update(sv, &env, reduction, insulation, SV_TICK_SECONDS);
    return events;
}

/* Removes natural regeneration and starvation so damage totals are exact. */
static void no_regen(Survival *sv) {
    sv->food = sv->saturation = 0;
    sv->rules.hunger = HUNGER_RELAXED;
}

static SurvivalEnv idle(void) {
    SurvivalEnv env = { 0 };
    env.temperature = .5f;
    env.on_ground = true;
    return env;
}

static void test_defaults_and_names(void) {
    Survival sv;
    survival_defaults(&sv);
    assert(sv.health == SV_MAX_HEALTH && sv.food == SV_MAX_FOOD && sv.stamina == SV_MAX_STAMINA);
    assert(sv.rules.difficulty == DIFF_NORMAL && sv.rules.hunger == HUNGER_SURVIVAL);
    assert(sv.rules.mob_griefing && !sv.rules.keep_inventory);
    assert(!strcmp(difficulty_name(DIFF_HARDCORE), "Hardcore") && !strcmp(hunger_mode_name(2), "Brutal"));
    assert(!strcmp(death_message(&sv), "You died"));
    assert(damage_scale(DIFF_PEACEFUL) == 0 && damage_scale(DIFF_HARD) == 1.5f);
    for (int i = 0; i < DMG_COUNT; i++) assert(damage_type_name(i)[0] && damage_color(i) != 0);
    for (int i = 0; i < FX_COUNT; i++) assert(status_effect_name(i)[0]);
}

static void test_fall_damage(void) {
    Survival sv;
    survival_defaults(&sv);
    SurvivalEnv env = idle();
    env.on_ground = false;
    env.fall_step = .25f; /* ten blocks over two seconds */
    run(&sv, env, 2, 0, 0);
    assert(fabsf(sv.fall - 10) < .01f && sv.health == SV_MAX_HEALTH);
    env.on_ground = true;
    env.fall_step = 0;
    assert(run(&sv, env, SV_TICK_SECONDS, 0, 0) == (SV_EVENT_HURT | SV_EVENT_LAND));
    assert(fabsf(sv.health - 65) < .01f && sv.last_damage == DMG_FALL);
    assert(!strcmp(death_message(&sv), "You fell from a high place"));
    assert(sv.numbers[0].amount > 34 && sv.numbers[0].type == DMG_FALL);
    /* Water and flight cancel a fall. */
    survival_defaults(&sv);
    env.on_ground = false;
    env.body_water = true;
    run(&sv, env, 3, 0, 0);
    env.body_water = false;
    env.on_ground = true;
    run(&sv, env, 1, 0, 0);
    assert(sv.health == SV_MAX_HEALTH);
    /* Armour does not soften a fall. */
    survival_defaults(&sv);
    env = idle();
    env.on_ground = false;
    env.fall_step = .25f;
    run(&sv, env, 2, 0, 0);
    env.on_ground = true;
    env.fall_step = 0;
    run(&sv, env, SV_TICK_SECONDS, .8f, 0);
    assert(fabsf(sv.health - 65) < .01f);
}

static void test_drowning(void) {
    Survival sv;
    survival_defaults(&sv);
    SurvivalEnv env = idle();
    env.head_water = env.body_water = true;
    run(&sv, env, 14, 0, 0);
    assert(sv.air == SV_MAX_AIR - 280 && sv.health == SV_MAX_HEALTH);
    run(&sv, env, 2, 0, 0);
    assert(sv.air == 0 && fabsf(sv.health - 95) < .01f && sv.last_damage == DMG_DROWNING);
    assert(!strcmp(death_message(&sv), "You drowned"));
    /* Natural regeneration only slows drowning down. */
    run(&sv, env, 60, 0, 0);
    assert(sv.died && sv.deaths == 1 && sv.health == 0);
    survival_respawn(&sv, (Coord){ 1, 2, 3 }, false, NULL);
    assert(sv.health == SV_MAX_HEALTH && !sv.died && sv.air == SV_MAX_AIR);
    survival_apply_effect(&sv, FX_WATER_BREATHING, 30, 0);
    assert(survival_has(&sv, FX_WATER_BREATHING) && survival_effect_seconds(&sv, FX_WATER_BREATHING) == 30);
    run(&sv, env, 10, 0, 0);
    assert(sv.air == SV_MAX_AIR && sv.health == SV_MAX_HEALTH);
    env.head_water = false;
    env.body_water = false;
    survival_clear_effect(&sv, FX_WATER_BREATHING);
    sv.air = 10;
    run(&sv, env, 2, 0, 0);
    assert(sv.air == 170);
    run(&sv, env, 2, 0, 0);
    assert(sv.air == SV_MAX_AIR);
}

static void test_fire_and_lava(void) {
    Survival sv;
    survival_defaults(&sv);
    SurvivalEnv env = idle();
    env.feet_lava = true;
    run(&sv, env, 1, 0, 0);
    /* Lava burns for ten every half second and also sets the body on fire. */
    assert(fabsf(sv.health - 75) < .01f && sv.last_damage == DMG_LAVA && sv.fire > 7.9f);
    env.feet_lava = false;
    run(&sv, env, 1, 0, 0);
    assert(fabsf(sv.health - 70) < .01f && sv.last_damage == DMG_FIRE);
    env.body_water = true;
    run(&sv, env, SV_TICK_SECONDS, 0, 0);
    assert(sv.fire == 0);
    env.body_water = false;
    no_regen(&sv);
    run(&sv, env, 5, 0, 0);
    assert(fabsf(sv.health - 70) < .01f);
    survival_defaults(&sv);
    survival_apply_effect(&sv, FX_FIRE_RESISTANCE, 60, 0);
    env = idle();
    env.in_fire = env.feet_lava = true;
    run(&sv, env, 5, 0, 0);
    assert(sv.health == SV_MAX_HEALTH && sv.fire == 0);
}

static void test_hunger(void) {
    Survival sv;
    survival_defaults(&sv);
    SurvivalEnv env = idle();
    env.sprinting = true;
    env.moved = 1 / (float)SV_TICK_HZ * 6; /* six blocks per second */
    run(&sv, env, 60, 0, 0);
    /* Sixty seconds of sprinting costs 36 exhaustion plus the baseline: the
     * five saturation points go first, then food. */
    assert(sv.saturation == 0 && sv.food < SV_MAX_FOOD && sv.food > 14 && sv.health == SV_MAX_HEALTH);
    sv.food = 0;
    sv.saturation = 0;
    assert(!survival_can_sprint(&sv));
    assert(run(&sv, idle(), 40, 0, 0) & SV_EVENT_HURT);
    assert(fabsf(sv.health - 55) < 1.5f && sv.last_damage == DMG_STARVATION);
    run(&sv, idle(), 400, 0, 0);
    assert(!sv.died && fabsf(sv.health - 1) < .01f);
    /* Starvation kills on hard and never hurts in relaxed worlds. */
    sv.rules.difficulty = DIFF_HARD;
    sv.rules.hunger = HUNGER_SURVIVAL;
    run(&sv, idle(), 5, 0, 0);
    assert(sv.died && !strcmp(death_message(&sv), "You starved to death"));
    survival_respawn(&sv, (Coord){ 0, 0, 0 }, false, NULL);
    sv.rules.hunger = HUNGER_RELAXED;
    sv.food = sv.saturation = 0;
    run(&sv, idle(), 100, 0, 0);
    assert(!sv.died && sv.health == SV_MAX_HEALTH);
    /* Saturation is spent before food. */
    survival_defaults(&sv);
    sv.exhaustion = 4;
    run(&sv, idle(), SV_TICK_SECONDS, 0, 0);
    assert(sv.saturation == 4 && sv.food == SV_MAX_FOOD);
    /* Eating restores food and applies the food's effect. */
    sv.food = 10;
    assert(survival_eat(&sv, ITEM_STEW));
    assert(sv.food == 16 && fabsf(sv.saturation - 11.2f) < .01f && survival_has(&sv, FX_REGENERATION));
    assert(!survival_eat(&sv, BLOCK_STONE));
    assert(survival_eat(&sv, ITEM_TROUT) && survival_has(&sv, FX_HUNGER));
}

static void test_stamina_and_sleep(void) {
    Survival sv;
    survival_defaults(&sv);
    SurvivalEnv env = idle();
    env.sprinting = true;
    run(&sv, env, 20, 0, 0);
    assert(sv.stamina == 0 && !survival_can_sprint(&sv));
    assert(fabsf(survival_speed_factor(&sv) - .9f) < .001f);
    assert(!survival_spend_stamina(&sv, 25));
    env.sprinting = false;
    run(&sv, env, 5, 0, 0);
    assert(fabsf(sv.stamina - 80) < .01f && survival_can_sprint(&sv));
    env.climbing = true;
    run(&sv, env, 1, 0, 0);
    assert(fabsf(sv.stamina - 74) < .01f);
    survival_sleep(&sv);
    assert(sv.stamina == SV_MAX_STAMINA && survival_has(&sv, FX_RESTED));
    assert(survival_spend_stamina(&sv, 25) && fabsf(sv.stamina - 75) < .01f);
}

static void test_temperature(void) {
    Survival sv;
    survival_defaults(&sv);
    SurvivalEnv env = idle();
    env.temperature = 0;
    env.rain = 1;
    env.sky_exposed = true;
    run(&sv, env, 20, 0, 0);
    assert(sv.wetness > .5f && sv.body < .15f && sv.health < SV_MAX_HEALTH);
    assert(sv.last_damage == DMG_FREEZING && sv.ambient == 0);
    assert(fabsf(survival_speed_factor(&sv) - .8f) < .001f);
    /* Insulation slows the loss of body heat. */
    survival_defaults(&sv);
    run(&sv, env, 20, 0, .6f);
    assert(sv.body > .15f && sv.health == SV_MAX_HEALTH);
    run(&sv, env, 100, 0, .6f);
    assert(sv.body < .15f && sv.health < SV_MAX_HEALTH);
    /* A campfire dries and warms. */
    env.rain = 0;
    env.warmth = 1;
    run(&sv, env, 120, 0, .6f);
    assert(sv.wetness == 0 && sv.body > .8f);
    /* Deserts at noon overheat the body. */
    survival_defaults(&sv);
    env = idle();
    env.temperature = 1;
    run(&sv, env, 120, 0, 0);
    assert(sv.body > .85f && sv.health < SV_MAX_HEALTH && sv.last_damage == DMG_HEAT);
    assert(!strcmp(death_message(&sv), "You died of overheating"));
    /* Water cools a hot body; fire resistance keeps it comfortable. */
    survival_apply_effect(&sv, FX_FIRE_RESISTANCE, 600, 0);
    run(&sv, env, 120, 0, 0);
    assert(fabsf(sv.body - .5f) < .02f);
}

static void test_effects(void) {
    Survival sv;
    survival_defaults(&sv);
    survival_apply_effect(&sv, FX_SPEED, 30, 0);
    assert(survival_level(&sv, FX_SPEED) == 1 && sv.ticks[FX_SPEED] == 600);
    survival_apply_effect(&sv, FX_SPEED, 10, 1);
    assert(survival_level(&sv, FX_SPEED) == 2 && sv.ticks[FX_SPEED] == 600);
    /* A longer but weaker dose replaces the amplifier once it lasts longer. */
    survival_apply_effect(&sv, FX_SPEED, 60, 0);
    assert(survival_level(&sv, FX_SPEED) == 1 && sv.ticks[FX_SPEED] == 1200);
    run(&sv, idle(), 1, 0, 0);
    assert(sv.ticks[FX_SPEED] == 1180);
    survival_apply_effect(&sv, FX_HEAL, 1, 0);
    sv.health = 50;
    survival_apply_effect(&sv, FX_HEAL, 1, 0);
    assert(sv.health == 90 && !survival_has(&sv, FX_HEAL));
    survival_apply_effect(&sv, FX_POISON, 30, 0);
    survival_apply_effect(&sv, FX_ANTIDOTE, 1, 0);
    assert(!survival_has(&sv, FX_POISON));
    /* Poison cannot kill. */
    no_regen(&sv);
    survival_apply_effect(&sv, FX_POISON, 120, 0);
    run(&sv, idle(), 120, 0, 0);
    assert(sv.health == 1 && !sv.died && sv.last_damage == DMG_POISON);
    /* Absorption soaks damage before health. */
    survival_apply_effect(&sv, FX_ABSORPTION, 60, 0);
    assert(survival_hit(&sv, 15, DMG_MOB, "wolf", 0) && sv.health == 1 && sv.absorb == 5);
    assert(!strcmp(sv.killer, "wolf") && !strcmp(death_message(&sv), "You were slain by wolf"));
    sv.immune = 0;
    assert(survival_hit(&sv, 10, DMG_MOB, "wolf", 0) && sv.health == 0 && sv.died && sv.deaths == 1);
    assert(!survival_has(&sv, FX_ABSORPTION));
    /* Out-of-range effects are ignored. */
    survival_apply_effect(&sv, FX_COUNT, 1, 0);
    survival_apply_effect(&sv, -1, 1, 0);
}

static void test_hit_rules(void) {
    Survival sv;
    survival_defaults(&sv);
    /* Immunity frames block a second discrete hit but not sustained damage. */
    assert(survival_hit(&sv, 10, DMG_MOB, "zombie", 0));
    assert(!survival_hit(&sv, 10, DMG_MOB, "zombie", 0));
    assert(survival_hit(&sv, 2, DMG_FIRE, NULL, 0));
    run(&sv, idle(), .6f, 0, 0);
    assert(survival_hit(&sv, 10, DMG_MOB, "zombie", 0));
    /* Armour halves mob damage, capped at 80%. */
    sv.immune = 0;
    sv.health = 100;
    assert(survival_hit(&sv, 10, DMG_MOB, "zombie", .5f) && fabsf(sv.health - 95) < .01f);
    sv.immune = 0;
    sv.health = 100;
    assert(survival_hit(&sv, 10, DMG_MOB, "zombie", 2) && fabsf(sv.health - 98) < .01f);
    /* Resistance stacks up to 80%. */
    survival_apply_effect(&sv, FX_RESISTANCE, 60, 4);
    sv.immune = 0;
    sv.health = 100;
    assert(survival_hit(&sv, 10, DMG_MOB, "zombie", 0) && fabsf(sv.health - 98) < .01f);
    /* Peaceful worlds ignore creature damage. */
    sv.rules.difficulty = DIFF_PEACEFUL;
    sv.immune = 0;
    assert(!survival_hit(&sv, 50, DMG_MOB, "zombie", 0));
    assert(survival_hit(&sv, 50, DMG_FALL, NULL, 0));
    /* Dead players take no further damage. */
    survival_clear_effect(&sv, FX_RESISTANCE);
    sv.immune = 0;
    assert(survival_hit(&sv, 100, DMG_FALL, NULL, 0) && sv.died);
    assert(!survival_hit(&sv, 100, DMG_FIRE, NULL, 0));
    assert(sv.deaths == 1 && sv.health == 0);
    /* Damage numbers keep the strongest recent hits. */
    survival_defaults(&sv);
    for (int i = 0; i < 40; i++) {
        sv.immune = 0;
        sv.health = 100;
        survival_hit(&sv, (float)(i + 1), DMG_GENERIC, NULL, 0);
    }
    assert(sv.numbers[0].amount == 40);
    run(&sv, idle(), 2, 0, 0);
    assert(sv.numbers[0].life == 0 && sv.numbers[7].life == 0);
}

static void test_respawn(void) {
    Survival sv;
    survival_defaults(&sv);
    Coord out = { 0 };
    sv.rules.difficulty = DIFF_HARD;
    sv.food = 3;
    sv.health = 10;
    sv.deaths = 4;
    survival_set_spawn(&sv, (Coord){ 7, 70, -3 });
    survival_respawn(&sv, (Coord){ 1, 1, 1 }, false, &out);
    assert(out.x == 1 && sv.health == SV_MAX_HEALTH && sv.food == SV_MAX_FOOD && sv.deaths == 4);
    assert(sv.rules.difficulty == DIFF_HARD && sv.has_spawn && sv.spawn.x == 7);
    survival_respawn(&sv, (Coord){ 1, 1, 1 }, true, &out);
    assert(out.x == 7 && out.z == -3);
}

static void test_fixed_step(void) {
    Survival sv;
    survival_defaults(&sv);
    SurvivalEnv env = idle();
    env.on_ground = false;
    env.fall_step = 10; /* one frame of fast descent */
    /* A long frame is capped at a quarter second so stalls cannot skip rules. */
    assert(survival_update(&sv, &env, 0, 0, .5f) == SV_EVENT_NONE);
    assert(sv.tick == 5 && fabsf(sv.fall - 10) < .01f);
    env.fall_step = 0;
    env.on_ground = true;
    int events = SV_EVENT_NONE;
    for (int i = 0; i < 5; i++) events |= survival_update(&sv, &env, 0, 0, 1 / 60.f);
    assert(events == (SV_EVENT_HURT | SV_EVENT_LAND));
    assert(fabsf(sv.health - 65) < .01f && sv.tick == 6);
    /* Creative players are kept whole. */
    survival_defaults(&sv);
    env.creative = true;
    env.head_water = env.feet_lava = true;
    env.on_ground = false;
    env.fall_step = 5;
    assert(survival_update(&sv, &env, 0, 0, 1) == SV_EVENT_NONE);
    assert(sv.health == SV_MAX_HEALTH && sv.air == SV_MAX_AIR && sv.food == SV_MAX_FOOD && sv.fall == 0);
    assert(survival_update(NULL, &env, 0, 0, 1) == SV_EVENT_NONE);
    assert(survival_update(&sv, NULL, 0, 0, 1) == SV_EVENT_NONE);
}

/* Status-effect motes: timed effects show three deterministic particles,
 * instant ones none, and each effect keeps its own tint. */
static void test_effect_particles(void) {
    float a[4], b[4];
    unsigned char ca[3], cb[3];
    /* Instant and out-of-range effects show nothing. */
    assert(!effect_particle(FX_HEAL, 0, 1, a, ca));
    assert(!effect_particle(FX_ANTIDOTE, 1, 1, a, ca));
    assert(!effect_particle(-1, 0, 1, a, ca) && !effect_particle(FX_COUNT, 0, 1, a, ca));
    assert(!effect_particle(FX_POISON, -1, 1, a, ca) && !effect_particle(FX_POISON, 3, 1, a, ca));
    /* Poison: three motes near the player, rising and fading, deterministic. */
    for (int i = 0; i < 3; i++) assert(effect_particle(FX_POISON, i, 2.5, a, ca));
    assert(fabsf(a[0]) < .6f && fabsf(a[2]) < .6f && a[1] >= .2f && a[1] < 1.9f);
    assert(a[3] > 0 && a[3] <= 255);
    assert(effect_particle(FX_POISON, 1, 2.5, b, cb) && effect_particle(FX_POISON, 1, 2.5, a, ca));
    for (int k = 0; k < 4; k++) assert(fabsf(a[k] - b[k]) < .0001f); /* same inputs, same mote */
    assert(effect_particle(FX_POISON, 1, 2.6, b, cb) && fabsf(a[1] - b[1]) > .001f); /* it moves */
    /* Each effect has its own tint. */
    assert(effect_particle(FX_POISON, 0, 1, a, ca) && effect_particle(FX_FIRE_RESISTANCE, 0, 1, b, cb));
    assert(ca[1] > ca[0] && cb[0] > cb[2]); /* poison is green, fire resistance red-orange */
    assert(effect_particle(FX_GLOWING, 0, 0, a, ca) && ca[0] == 255 && ca[2] == 160);
}

int main(void) {
    test_defaults_and_names();
    test_effect_particles();
    test_fall_damage();
    test_drowning();
    test_fire_and_lava();
    test_hunger();
    test_stamina_and_sleep();
    test_temperature();
    test_effects();
    test_hit_rules();
    test_respawn();
    test_fixed_step();
    puts("Survival rules tests passed");
    return 0;
}
