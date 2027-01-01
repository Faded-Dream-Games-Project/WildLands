#include "survival.h"
#include "enchant.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static const char *const DIFFICULTY_NAMES[] = { "Peaceful", "Easy", "Normal", "Hard", "Hardcore" };
static const char *const HUNGER_NAMES[] = { "Relaxed", "Survival", "Brutal" };
static const char *const DAMAGE_NAMES[DMG_COUNT] = {
    "generic",  "fall",   "fire",   "lava",    "drowning", "freezing",    "heat",   "suffocation",
    "starving", "thirst", "poison", "thorns",  "lightning", "creature",   "magic"
};
static const char *const EFFECT_NAMES[FX_COUNT] = {
    "Healing",      "Speed",   "Strength",      "Invisibility",     "Water Breathing", "Fire Resistance",
    "Night Vision", "Leaping", "Regeneration",  "Poison",           "Weakness",        "Slowness",
    "Antidote",     "Haste",   "Absorption",    "Hunger",           "Nausea",          "Rested",
    "Resistance",   "Glowing"
};
static const int DAMAGE_COLORS[DMG_COUNT] = { 0xffffff, 0xd8d8d8, 0xff8a2a, 0xff5a1a, 0x5ab6ff, 0x9fe8ff,
                                              0xffd23a, 0xc8c8c8, 0xd8a060, 0x5ab6ff, 0xa0e040, 0x70c050,
                                              0xfff080, 0xff4a4a, 0xc060ff };

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

/* Damage that arrives on a timer ignores the short immunity after a hit. */
static bool continuous(int type) {
    switch (type) {
    case DMG_FIRE:
    case DMG_LAVA:
    case DMG_DROWNING:
    case DMG_FREEZING:
    case DMG_HEAT:
    case DMG_SUFFOCATION:
    case DMG_STARVATION:
    case DMG_DEHYDRATION:
    case DMG_POISON:
    case DMG_THORNS: return true;
    default: return false;
    }
}

/* Armour only helps against physical blows. */
static bool armour_helps(int type) {
    return type == DMG_GENERIC || type == DMG_MOB || type == DMG_THORNS || type == DMG_MAGIC;
}

static void add_number(Survival *sv, float amount, int type) {
    DamageNumber *slot = sv->numbers;
    for (int i = 1; i < SV_NUMBERS; i++)
        if (sv->numbers[i].life < slot->life) slot = sv->numbers + i;
    *slot = (DamageNumber){ amount, 1.2f, (uint8_t)type };
}

/* Advances a periodic clock. Returns true on the tick where it fires. */
static bool due(float *clock, float period, bool active) {
    if (!active) {
        *clock = 0;
        return false;
    }
    *clock += SV_TICK_SECONDS;
    if (*clock < period) return false;
    *clock -= period;
    return true;
}

void survival_defaults(Survival *sv) {
    memset(sv, 0, sizeof *sv);
    sv->rules = (WorldRules){ DIFF_NORMAL, HUNGER_SURVIVAL, false, true, 0 };
    sv->health = SV_MAX_HEALTH;
    sv->mana = SV_MANA_MAX;
    sv->food = SV_MAX_FOOD;
    sv->saturation = 5;
    sv->thirst = SV_MAX_FOOD;
    sv->stamina = SV_MAX_STAMINA;
    sv->air = SV_MAX_AIR;
    sv->body = .5f;
    sv->ambient = .5f;
}

/* Mote colours per effect; instant effects (heal, antidote) show nothing. */
bool effect_particle(int effect, int i, double t, float out[4], unsigned char rgb[3]) {
    if (effect < 0 || effect >= FX_COUNT || i < 0 || i > 2) return false;
    static const struct {
        bool show;
        unsigned char rgb[3];
    } MOTES[FX_COUNT] = {
        [FX_SPEED] = { 1, { 190, 230, 255 } },   [FX_STRENGTH] = { 1, { 255, 160, 120 } },
        [FX_INVISIBILITY] = { 1, { 210, 210, 230 } }, [FX_WATER_BREATHING] = { 1, { 120, 190, 255 } },
        [FX_FIRE_RESISTANCE] = { 1, { 255, 150, 60 } }, [FX_NIGHT_VISION] = { 1, { 120, 255, 210 } },
        [FX_LEAPING] = { 1, { 160, 230, 120 } }, [FX_REGENERATION] = { 1, { 255, 120, 190 } },
        [FX_POISON] = { 1, { 120, 200, 60 } },   [FX_WEAKNESS] = { 1, { 160, 130, 110 } },
        [FX_SLOWNESS] = { 1, { 130, 130, 160 } }, [FX_HASTE] = { 1, { 255, 230, 120 } },
        [FX_ABSORPTION] = { 1, { 255, 220, 100 } }, [FX_HUNGER] = { 1, { 150, 160, 90 } },
        [FX_NAUSEA] = { 1, { 190, 130, 200 } },  [FX_RESTED] = { 1, { 200, 220, 255 } },
        [FX_GLOWING] = { 1, { 255, 255, 160 } },
    };
    if (!MOTES[effect].show) return false;
    /* Each mote orbits its own ring, rising slowly: deterministic from
     * (effect, index, time) so the game and tests agree. */
    unsigned seed = (unsigned)(effect * 7 + i * 13);
    const float TAU = 6.2831853f;
    float angle = (seed % 24) * (TAU / 24) + (float)fmod(t * .6, (double)TAU);
    float radius = .35f + .12f * (seed % 3);
    float rise = (float)fmod(t * .45 + (seed % 11) * .09, 1.6);
    out[0] = cosf(angle) * radius;              /* x offset */
    out[1] = .2f + rise;                        /* y above the feet */
    out[2] = sinf(angle) * radius;              /* z offset */
    out[3] = (float)(255 - (int)(rise * 120));  /* fades as it rises */
    if (rgb) {
        rgb[0] = MOTES[effect].rgb[0];
        rgb[1] = MOTES[effect].rgb[1];
        rgb[2] = MOTES[effect].rgb[2];
    }
    return true;
}

void survival_set_spawn(Survival *sv, Coord bed) {
    sv->spawn = bed;
    sv->has_spawn = true;
}

void survival_respawn(Survival *sv, Coord world_spawn, bool use_bed, Coord *out_spawn) {
    Coord at = use_bed && sv->has_spawn ? sv->spawn : world_spawn;
    Survival fresh;
    survival_defaults(&fresh);
    fresh.rules = sv->rules;
    fresh.has_death = sv->has_death;
    fresh.deaths = sv->deaths;
    fresh.spawn = sv->spawn;
    fresh.has_spawn = sv->has_spawn;
    fresh.death = sv->death;
    fresh.tick = sv->tick;
    *sv = fresh;
    if (out_spawn) *out_spawn = at;
}

void survival_sleep(Survival *sv) {
    sv->stamina = SV_MAX_STAMINA;
    sv->air = SV_MAX_AIR;
    survival_apply_effect(sv, FX_RESTED, 300, 0);
}

const char *difficulty_name(int difficulty) {
    return difficulty >= 0 && difficulty < DIFF_COUNT ? DIFFICULTY_NAMES[difficulty] : "Normal";
}
const char *hunger_mode_name(int mode) {
    return mode >= 0 && mode < HUNGER_COUNT ? HUNGER_NAMES[mode] : "Survival";
}
const char *damage_type_name(int type) {
    return type >= 0 && type < DMG_COUNT ? DAMAGE_NAMES[type] : DAMAGE_NAMES[0];
}
const char *status_effect_name(int effect) {
    return effect >= 0 && effect < FX_COUNT ? EFFECT_NAMES[effect] : "";
}
int damage_color(int type) {
    return type >= 0 && type < DMG_COUNT ? DAMAGE_COLORS[type] : DAMAGE_COLORS[0];
}
float damage_scale(int difficulty) {
    static const float scale[DIFF_COUNT] = { 0, .5f, 1, 1.5f, 1.5f };
    return difficulty >= 0 && difficulty < DIFF_COUNT ? scale[difficulty] : 1;
}

const char *death_message(const Survival *sv) {
    static char message[48];
    if (sv->last_damage == DMG_MOB && sv->killer[0]) {
        snprintf(message, sizeof message, "You were slain by %.30s", sv->killer);
        return message;
    }
    switch (sv->last_damage) {
    case DMG_FALL: return "You fell from a high place";
    case DMG_FIRE: return "You burned to death";
    case DMG_LAVA: return "You tried to swim in lava";
    case DMG_DROWNING: return "You drowned";
    case DMG_FREEZING: return "You froze to death";
    case DMG_HEAT: return "You died of overheating";
    case DMG_SUFFOCATION: return "You suffocated in a wall";
    case DMG_STARVATION: return "You starved to death";
    case DMG_DEHYDRATION: return "You died of thirst";
    case DMG_POISON: return "You were poisoned";
    case DMG_THORNS: return "You were pricked to death";
    case DMG_LIGHTNING: return "You were struck by lightning";
    case DMG_MOB: return "You were slain";
    case DMG_MAGIC: return "You were killed by magic";
    default: return "You died";
    }
}

void survival_apply_effect(Survival *sv, int effect, float seconds, int amplifier) {
    if (effect < 0 || effect >= FX_COUNT) return;
    if (amplifier < 0) amplifier = 0;
    if (amplifier > 255) amplifier = 255;
    if (effect == FX_HEAL) {
        survival_heal(sv, 40 * (amplifier + 1));
        return;
    }
    if (effect == FX_ANTIDOTE) {
        survival_clear_effect(sv, FX_POISON);
        survival_clear_effect(sv, FX_HUNGER);
        survival_clear_effect(sv, FX_NAUSEA);
        survival_clear_effect(sv, FX_SLOWNESS);
        survival_clear_effect(sv, FX_WEAKNESS);
        return;
    }
    uint32_t ticks = (uint32_t)(fmaxf(0, seconds) * SV_TICK_HZ + .5f);
    if (ticks > UINT16_MAX) ticks = UINT16_MAX;
    if (ticks >= sv->ticks[effect] || amplifier >= sv->amp[effect]) sv->amp[effect] = (uint8_t)amplifier;
    if (ticks > sv->ticks[effect]) sv->ticks[effect] = (uint16_t)ticks;
    if (effect == FX_ABSORPTION) sv->absorb = fmaxf(sv->absorb, 20 * (amplifier + 1));
}

void survival_clear_effect(Survival *sv, int effect) {
    if (effect < 0 || effect >= FX_COUNT) return;
    sv->ticks[effect] = 0;
    sv->amp[effect] = 0;
    if (effect == FX_ABSORPTION) sv->absorb = 0;
}

bool survival_has(const Survival *sv, int effect) {
    return effect >= 0 && effect < FX_COUNT && sv->ticks[effect] > 0;
}
int survival_level(const Survival *sv, int effect) {
    return survival_has(sv, effect) ? sv->amp[effect] + 1 : 0;
}
float survival_effect_seconds(const Survival *sv, int effect) {
    return survival_has(sv, effect) ? sv->ticks[effect] / (float)SV_TICK_HZ : 0;
}

bool survival_hit(Survival *sv, float amount, int type, const char *source, float reduction) {
    if (!(amount > 0) || sv->died || sv->health <= 0) return false;
    if (type < 0 || type >= DMG_COUNT) type = DMG_GENERIC;
    if (type == DMG_MOB && sv->rules.difficulty == DIFF_PEACEFUL) return false;
    if (!continuous(type)) {
        if (sv->immune > 0) return false;
        sv->immune = .5f;
    }
    if (armour_helps(type)) amount *= 1 - clampf(reduction, 0, .8f);
    if (type == DMG_MAGIC) amount *= .6f;
    amount *= 1 - fminf(.8f, .2f * survival_level(sv, FX_RESISTANCE));
    sv->last_damage = (uint8_t)type;
    snprintf(sv->killer, sizeof sv->killer, "%.23s", source ? source : "");
    if (sv->absorb > 0) {
        float taken = fminf(sv->absorb, amount);
        sv->absorb -= taken;
        amount -= taken;
        if (sv->absorb <= 0) survival_clear_effect(sv, FX_ABSORPTION);
        if (!(amount > 0)) return true;
    }
    sv->health -= amount;
    sv->hurt = .5f;
    sv->exhaustion += .1f;
    if (amount >= .5f) add_number(sv, amount, type);
    if (sv->health <= 0) {
        sv->health = 0;
        sv->died = true;
        sv->deaths++;
    }
    return true;
}

void survival_heal(Survival *sv, float amount) {
    if (sv->died || !(amount > 0)) return;
    sv->health = fminf(SV_MAX_HEALTH, sv->health + amount);
}

void survival_exhaust(Survival *sv, float amount) {
    sv->exhaustion += amount * (sv->rules.hunger == HUNGER_RELAXED ? .3f : sv->rules.hunger == HUNGER_BRUTAL ? 1.6f : 1);
}

bool survival_can_sprint(const Survival *sv) {
    return sv->stamina > 5 && (sv->rules.difficulty == DIFF_PEACEFUL || sv->food > 6);
}
bool survival_spend_stamina(Survival *sv, float amount) {
    if (sv->stamina < amount) return false;
    sv->stamina -= amount;
    return true;
}

float survival_speed_factor(const Survival *sv) {
    float factor = 1 + .5f * survival_level(sv, FX_SPEED) - .55f * survival_level(sv, FX_SLOWNESS);
    if (sv->body < .2f) factor -= .2f;
    if (sv->stamina <= 0) factor -= .1f;
    return fmaxf(.1f, factor);
}

FoodInfo survival_food(ItemId id) {
    /* Raw fish and raw tubers can upset the stomach; drinks restore thirst. */
    static const struct {
        ItemId id;
        float food, saturation;
        int effect;
        float seconds;
        bool thirst;
    } table[] = {
        { ITEM_HONEY, 6, 2.4f, -1, 0, false },         { ITEM_APPLE, 4, 2.4f, -1, 0, false },
        { ITEM_GRAIN, 2, 1.2f, -1, 0, false },         { ITEM_CARROT, 3, 3.6f, -1, 0, false },
        { ITEM_POTATO, 1, .6f, FX_HUNGER, 30, false }, { ITEM_BEET, 1, 1.2f, -1, 0, false },
        { ITEM_CORN, 2, 1.5f, -1, 0, false },          { ITEM_RICE, 2, 1, -1, 0, false },
        { ITEM_PUMPKIN, 3, 1.5f, -1, 0, false },       { ITEM_MELON, 2, 1.2f, -1, 0, false },
        { ITEM_BERRIES, 2, .8f, -1, 0, false },        { ITEM_GRAPES, 3, 1.5f, -1, 0, true },
        { ITEM_TOMATO, 2, 1.2f, -1, 0, true },         { ITEM_COCOA, 1, .5f, -1, 0, false },
        { ITEM_TEA, 1, .6f, FX_RESTED, 120, true },    { ITEM_COFFEE, 2, 1, FX_SPEED, 180, true },
        { ITEM_BREAD, 5, 6, -1, 0, false },            { ITEM_STEW, 6, 7.2f, FX_REGENERATION, 90, false },
        { ITEM_PIE, 8, 4.8f, FX_REGENERATION, 90, false },
        { ITEM_ROAST, 8, 12.8f, -1, 0, false },        { ITEM_FEAST, 12, 12, FX_REGENERATION, 180, false },
        { ITEM_TROUT, 2, .4f, FX_HUNGER, 30, false },  { ITEM_CARP, 2, .4f, FX_HUNGER, 30, false },
        { ITEM_TUNA, 3, .6f, FX_HUNGER, 30, false },   { ITEM_MEAT, 3, 1.8f, FX_HUNGER, 30, false },
        { ITEM_EGG, 2, 1.2f, -1, 0, false }
    };
    FoodInfo none = { 0, 0, -1, 0, false };
    for (size_t i = 0; i < sizeof table / sizeof *table; i++)
        if (table[i].id == id)
            return (FoodInfo){ table[i].food, table[i].saturation, table[i].effect, table[i].seconds,
                               table[i].thirst };
    return none;
}

bool survival_eat(Survival *sv, ItemId id) {
    FoodInfo f = survival_food(id);
    if (!(f.food > 0)) return false;
    sv->food = fminf(SV_MAX_FOOD, sv->food + f.food);
    sv->saturation = fminf(sv->food, sv->saturation + f.saturation);
    if (f.thirst) survival_drink(sv);
    if (f.effect >= 0) survival_apply_effect(sv, f.effect, f.seconds, 0);
    return true;
}

void survival_drink(Survival *sv) {
    sv->thirst = SV_MAX_FOOD;
}

static void step(Survival *sv, const SurvivalEnv *env, float reduction, float insulation, int *events) {
    bool peaceful = sv->rules.difficulty == DIFF_PEACEFUL;
    bool brutal = sv->rules.hunger == HUNGER_BRUTAL;
    bool relaxed = sv->rules.hunger == HUNGER_RELAXED;
    float drain = relaxed ? .3f : brutal ? 1.6f : 1;
    bool hurt = false, was_dead = sv->died;
    sv->tick++;
    for (int i = 0; i < FX_COUNT; i++)
        if (sv->ticks[i]) sv->ticks[i]--;
    sv->immune = fmaxf(0, sv->immune - SV_TICK_SECONDS);
    sv->hurt = fmaxf(0, sv->hurt - SV_TICK_SECONDS);
    for (int i = 0; i < SV_NUMBERS; i++)
        sv->numbers[i].life = fmaxf(0, sv->numbers[i].life - SV_TICK_SECONDS);
    sv->ambient = clampf(env->temperature + env->warmth, 0, 1);
    sv->fall = fminf(300, sv->fall + env->fall_step);
    sv->exhaustion += .0035f * drain;
    sv->thirst = fmaxf(0, sv->thirst - SV_TICK_SECONDS / 30);

    if (env->creative) {
        sv->food = SV_MAX_FOOD;
        sv->saturation = SV_MAX_FOOD;
        sv->stamina = SV_MAX_STAMINA;
        sv->air = SV_MAX_AIR;
        sv->thirst = SV_MAX_FOOD;
        sv->fire = sv->fall = sv->exhaustion = 0;
        sv->body += (.5f - sv->body) * .05f;
        return;
    }

    /* Falling: flying, swimming and climbing cancel the fall. */
    if (env->on_ground || env->flying || env->body_water || env->climbing) {
        if (env->on_ground && sv->fall >= 1) *events |= SV_EVENT_LAND;
        if (env->on_ground && sv->fall > 3 && !env->body_water)
            hurt |= survival_hit(sv, (sv->fall - 3) * 5 * (1 - fminf(.8f, fmaxf(0, sv->feather))), DMG_FALL, NULL, 0);
        sv->fall = 0;
    }

    /* Fire and lava: standing in them sets you burning for eight seconds. */
    bool fire_resist = survival_has(sv, FX_FIRE_RESISTANCE);
    if (!fire_resist && (env->feet_lava || env->in_fire)) sv->fire = 8;
    if (env->body_water || fire_resist) sv->fire = 0;
    sv->fire = fmaxf(0, sv->fire - SV_TICK_SECONDS);
    if (sv->fire > 0 && due(&sv->burn_clock, 1, true)) hurt |= survival_hit(sv, 5, DMG_FIRE, NULL, 0);
    if (env->feet_lava && !fire_resist) {
        if (due(&sv->lava_clock, .5f, true)) hurt |= survival_hit(sv, 10, DMG_LAVA, NULL, 0);
    } else
        sv->lava_clock = 0;

    /* Breath. */
    bool breathing = survival_has(sv, FX_WATER_BREATHING);
    if (env->head_water && !breathing) {
        if (sv->air > 0)
            sv->air -= 1;
        else if (due(&sv->drown_clock, 1, true))
            hurt |= survival_hit(sv, 5, DMG_DROWNING, NULL, 0);
    } else {
        sv->air = fminf(SV_MAX_AIR, sv->air + 4);
        sv->drown_clock = 0;
    }
    if (due(&sv->suffocate_clock, 1, env->head_solid))
        hurt |= survival_hit(sv, 5, DMG_SUFFOCATION, NULL, 0);
    if (due(&sv->thorn_clock, 1, env->on_thorns)) hurt |= survival_hit(sv, 2.5f, DMG_THORNS, "thorns", reduction);
    if (env->lightning && env->sky_exposed) hurt |= survival_hit(sv, 10, DMG_LIGHTNING, NULL, 0);

    /* Hunger: sprinting, swimming, the hunger effect and time add exhaustion. */
    if (env->sprinting) sv->exhaustion += .1f * env->moved * drain;
    if (env->swimming) sv->exhaustion += .015f * env->moved * drain;
    sv->exhaustion += .005f * drain * survival_level(sv, FX_HUNGER);
    while (sv->exhaustion >= 4) {
        sv->exhaustion -= 4;
        if (sv->saturation > 0)
            sv->saturation -= 1;
        else if (!peaceful)
            sv->food = fmaxf(0, sv->food - 1);
    }
    if (due(&sv->food_clock, 4, peaceful && sv->food < SV_MAX_FOOD)) sv->food = fminf(SV_MAX_FOOD, sv->food + 1);
    if (brutal && sv->thirst <= 0 && due(&sv->thirst_clock, 2, true))
        hurt |= survival_hit(sv, 1, DMG_DEHYDRATION, NULL, 0);

    /* Mana flows back on its own. */
    sv->mana = fminf(SV_MANA_MAX, sv->mana + SV_TICK_SECONDS * SV_MANA_REGEN);
    /* Natural regeneration needs food; without it a starving body wastes away. */
    float food = sv->food;
    bool can_regen = peaceful || sv->rules.difficulty == DIFF_EASY ? food >= 18
                    : sv->rules.difficulty == DIFF_NORMAL ? food >= 18 && (sv->saturation > 0 || food >= 20)
                                                           : food >= 20 && sv->saturation > 0;
    if (due(&sv->regen_clock, peaceful ? .5f : 4, can_regen && sv->health < SV_MAX_HEALTH)) {
        survival_heal(sv, 5);
        if (!peaceful) sv->exhaustion += 6;
    }
    if (!relaxed && !peaceful && food <= 0) {
        float floor = sv->rules.difficulty == DIFF_EASY ? 10 : sv->rules.difficulty == DIFF_NORMAL ? 1 : 0;
        if (sv->health > floor && due(&sv->starve_clock, 4, true))
            hurt |= survival_hit(sv, fminf(5, sv->health - floor), DMG_STARVATION, NULL, 0);
    } else
        sv->starve_clock = 0;
    if (survival_has(sv, FX_POISON) && due(&sv->poison_clock, 1.5f, true) && sv->health > 1) {
        float dose = 2.5f * survival_level(sv, FX_POISON);
        sv->health = fmaxf(1, sv->health - dose);
        sv->last_damage = DMG_POISON;
        sv->hurt = .3f;
        add_number(sv, dose, DMG_POISON);
    }
    if (due(&sv->effect_clock, 2, survival_has(sv, FX_REGENERATION)))
        survival_heal(sv, 5 * survival_level(sv, FX_REGENERATION));

    /* Stamina. */
    if (env->sprinting)
        sv->stamina -= 7 * SV_TICK_SECONDS;
    else if (env->climbing)
        sv->stamina -= 6 * SV_TICK_SECONDS;
    else if (env->swimming)
        sv->stamina -= 4 * SV_TICK_SECONDS;
    else
        sv->stamina += (env->moved > 0 ? 10 : 16) * SV_TICK_SECONDS * (food <= 6 ? .3f : 1) *
                       (survival_has(sv, FX_RESTED) ? 2 : 1);
    sv->stamina = clampf(sv->stamina, 0, SV_MAX_STAMINA);

    /* Body temperature follows the ambient value, slowed by insulation. Wet
     * skin loses heat, water cools, and fire resistance keeps the body comfortable. */
    float target = fire_resist ? .5f : sv->ambient;
    target -= sv->wetness * .2f * (1 - target);
    if (env->body_water && !env->feet_lava) target = target * .5f + .225f;
    sv->body += (clampf(target, 0, 1) - sv->body) * .006f * (1 - clampf(insulation, 0, .6f));
    if (due(&sv->freeze_clock, 1, sv->body < .15f))
        hurt |= survival_hit(sv, 1 + 5 * (.15f - sv->body) / .15f, DMG_FREEZING, NULL, 0);
    if (due(&sv->heat_clock, 1, sv->body > .85f)) {
        sv->exhaustion += .02f * drain * 20;
        if (!fire_resist) hurt |= survival_hit(sv, 1 + 5 * (sv->body - .85f) / .15f, DMG_HEAT, NULL, 0);
    }

    /* Wetness from water and rain; heat sources dry you out. */
    if (env->body_water) {
        if (sv->wetness < .99f) *events |= SV_EVENT_SPLASH;
        sv->wetness = 1;
    } else if (env->rain > 0 && env->sky_exposed)
        sv->wetness = fminf(1, sv->wetness + SV_TICK_SECONDS / 30 * env->rain);
    else
        sv->wetness = fmaxf(0, sv->wetness - SV_TICK_SECONDS / 60 * (1 + 3 * env->warmth));

    if (hurt) *events |= SV_EVENT_HURT;
    if (sv->died && !was_dead) {
        sv->death = env->position; /* absolute world blocks, already */
        sv->has_death = true;
        *events |= SV_EVENT_DIED;
    }
}

int survival_update(Survival *sv, const SurvivalEnv *env, float reduction, float insulation, float dt) {
    if (!sv || !env || !(dt > 0)) return SV_EVENT_NONE;
    int events = SV_EVENT_NONE;
    sv->accumulator += fminf(dt, .25f);
    sv->moved_carry += fmaxf(0, env->moved);
    sv->fall_carry += fmaxf(0, env->fall_step);
    /* Movement is sampled per frame and shared out over the ticks it covers. */
    SurvivalEnv scaled = *env;
    while (sv->accumulator >= SV_TICK_SECONDS) {
        float share = fminf(1, SV_TICK_SECONDS / sv->accumulator);
        scaled.moved = sv->moved_carry * share;
        scaled.fall_step = sv->fall_carry * share;
        sv->moved_carry -= scaled.moved;
        sv->fall_carry -= scaled.fall_step;
        sv->accumulator -= SV_TICK_SECONDS;
        step(sv, &scaled, reduction, insulation, &events);
    }
    return events;
}
