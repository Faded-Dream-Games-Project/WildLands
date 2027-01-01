#ifndef WILDLANDS_SURVIVAL_H
#define WILDLANDS_SURVIVAL_H

#include <stdbool.h>
#include <stdint.h>

#include "coords.h"
#include "items.h"

/*
 * Survival core: health, damage types, hunger, stamina, air, temperature,
 * wetness, status effects, difficulty and per-world rules.
 *
 * The module is pure C. The game samples the world into a SurvivalEnv once
 * per frame and calls survival_update(), which advances the rules on a fixed
 * 20 Hz step so the outcome does not depend on the frame rate.
 */

#define SV_TICK_HZ 20
#define SV_TICK_SECONDS (1.0f / SV_TICK_HZ)
#define SV_MANA_MAX 100.f
#define SV_MANA_COST 25.f
#define SV_MANA_REGEN 5.f /* per second */
#define SV_MAX_HEALTH 100.0f
#define SV_MAX_FOOD 20.0f
#define SV_MAX_STAMINA 100.0f
#define SV_MAX_AIR 300.0f /* ticks of breath: 15 seconds */
#define SV_EAT_SECONDS 1.6f
#define SV_NUMBERS 8

typedef enum DamageType {
    DMG_GENERIC = 0,
    DMG_FALL,
    DMG_FIRE,
    DMG_LAVA,
    DMG_DROWNING,
    DMG_FREEZING,
    DMG_HEAT,
    DMG_SUFFOCATION,
    DMG_STARVATION,
    DMG_DEHYDRATION,
    DMG_POISON,
    DMG_THORNS,
    DMG_LIGHTNING,
    DMG_MOB,
    DMG_MAGIC,
    DMG_COUNT
} DamageType;

typedef enum Difficulty {
    DIFF_PEACEFUL = 0,
    DIFF_EASY,
    DIFF_NORMAL,
    DIFF_HARD,
    DIFF_HARDCORE,
    DIFF_COUNT
} Difficulty;

typedef enum HungerMode {
    HUNGER_RELAXED = 0, /* hunger drains slowly and never kills */
    HUNGER_SURVIVAL,    /* the standard rules */
    HUNGER_BRUTAL,      /* faster hunger plus thirst */
    HUNGER_COUNT
} HungerMode;

/* Timed effects. The first thirteen follow the potion order in gear.def so a
 * potion's effect index is (item - ITEM_HEAL) / 3. */
typedef enum StatusEffect {
    FX_HEAL = 0, /* instant */
    FX_SPEED,
    FX_STRENGTH,
    FX_INVISIBILITY,
    FX_WATER_BREATHING,
    FX_FIRE_RESISTANCE,
    FX_NIGHT_VISION,
    FX_LEAPING,
    FX_REGENERATION,
    FX_POISON,
    FX_WEAKNESS,
    FX_SLOWNESS,
    FX_ANTIDOTE, /* instant */
    FX_HASTE,
    FX_ABSORPTION,
    FX_HUNGER,
    FX_NAUSEA,
    FX_RESTED,
    FX_RESISTANCE,
    FX_GLOWING,
    FX_COUNT
} StatusEffect;

typedef struct WorldRules {
    uint8_t difficulty;     /* Difficulty */
    uint8_t hunger;         /* HungerMode */
    bool keep_inventory;
    bool mob_griefing;
    uint16_t day_length_min; /* 0 = follow the global setting; else minutes per day */
} WorldRules;

typedef struct DamageNumber {
    float amount; /* points lost, 0 = hidden */
    float life;   /* seconds remaining */
    uint8_t type; /* DamageType */
} DamageNumber;

typedef struct Survival {
    float feather;      /* 0..1 fall damage removed by Feather Falling boots (set each tick, not saved) */
    float mana;         /* 0..SV_MANA_MAX for wands (refills, not saved) */
    WorldRules rules;
    float health;
    float food;        /* 0..20, drained by exhaustion */
    float saturation;  /* 0..20, spent before food */
    float exhaustion;  /* accumulates; every 4 points cost saturation or food */
    float thirst;      /* 0..20, only used in brutal mode */
    float stamina;     /* 0..100, spent by sprinting, climbing and heavy attacks */
    float air;         /* SV_MAX_AIR..0 while the head is under water */
    float wetness;     /* 0..1 */
    float body;        /* body temperature, 0.5 is comfortable */
    float ambient;     /* last sampled ambient temperature, for the HUD */
    float fall;        /* blocks fallen since leaving the ground */
    float fire;        /* seconds of burning left */
    float immune;      /* seconds of immunity after a discrete hit */
    float hurt;        /* seconds of hurt flash left */
    float absorb;      /* absorption pool from FX_ABSORPTION */
    /* Seconds accumulated towards the next timed damage or regeneration step. */
    float lava_clock, burn_clock, drown_clock, suffocate_clock, thorn_clock, food_clock, thirst_clock;
    float regen_clock, starve_clock, poison_clock, effect_clock, freeze_clock, heat_clock;
    uint16_t ticks[FX_COUNT]; /* remaining duration in 20 Hz ticks */
    uint8_t amp[FX_COUNT];    /* amplifier, level = amplifier + 1 */
    uint8_t last_damage;      /* DamageType of the last hit */
    char killer[24];          /* creature or source name for DMG_MOB */
    Coord spawn;              /* bed spawn in absolute blocks */
    Coord death;              /* position of the last death, absolute world blocks */
    bool has_spawn;
    bool died;                /* death is waiting for the death screen */
    bool has_death;           /* death is set: the minimap shows a waypoint */
    uint32_t deaths;
    DamageNumber numbers[SV_NUMBERS];
    /* Fixed-step carry and movement not yet consumed by a tick (not saved). */
    float accumulator, moved_carry, fall_carry;
    uint32_t tick;
} Survival;

/* Everything the rules need to know about the player's surroundings. The
 * game fills this in from the world, sky and weather. */
typedef struct SurvivalEnv {
    float temperature; /* climate 0..1 after season, time, weather and realm */
    float warmth;      /* nearby torches, campfires and lava, 0..1 */
    float rain;        /* precipitation reaching the player, 0..1 */
    float fall_step;   /* blocks descended since the previous tick */
    float moved;       /* horizontal distance moved since the previous tick */
    Coord position;    /* feet cell in absolute blocks */
    bool head_water, body_water, feet_lava, head_solid, in_fire, on_thorns;
    bool sky_exposed, lightning, sprinting, climbing, swimming, on_ground, flying;
    bool creative, night;
} SurvivalEnv;

enum SurvivalEvent {
    SV_EVENT_NONE = 0,
    SV_EVENT_HURT = 1,   /* a new hit landed this frame */
    SV_EVENT_DIED = 2,   /* health reached zero this frame */
    SV_EVENT_LAND = 4,   /* landed after a fall of at least one block */
    SV_EVENT_SPLASH = 8, /* became soaked */
    SV_EVENT_ATE = 16    /* finished eating */
};

void survival_defaults(Survival *sv);
void survival_respawn(Survival *sv, Coord world_spawn, bool use_bed, Coord *out_spawn);
void survival_set_spawn(Survival *sv, Coord bed);
void survival_sleep(Survival *sv);

const char *difficulty_name(int difficulty);
const char *hunger_mode_name(int mode);
const char *damage_type_name(int type);
const char *status_effect_name(int effect);
const char *death_message(const Survival *sv);
/* Colour used for damage numbers and the hurt flash, as 0xRRGGBB. */
int damage_color(int type);
float damage_scale(int difficulty); /* creature damage multiplier */

void survival_apply_effect(Survival *sv, int effect, float seconds, int amplifier);
void survival_clear_effect(Survival *sv, int effect);
bool survival_has(const Survival *sv, int effect);
int survival_level(const Survival *sv, int effect);
float survival_effect_seconds(const Survival *sv, int effect);

/* Status-effect particles: one floating mote per active effect. For particle
 * index i (0..2) and the clock t (seconds), writes the mote's offset around
 * the player's feet into out (x, y, z, alpha) and its tint into rgb, and
 * returns true when the effect shows motes at all (instant effects like
 * healing do not). Pure and deterministic; the game draws the result. */
bool effect_particle(int effect, int i, double t, float out[4], unsigned char rgb[3]);

/* Damage after armour (reduction 0..1), resistance and absorption. Continuous
 * types ignore the short immunity after a hit. Returns true when health fell. */
bool survival_hit(Survival *sv, float amount, int type, const char *source, float reduction);
void survival_heal(Survival *sv, float amount);
void survival_exhaust(Survival *sv, float amount);
bool survival_can_sprint(const Survival *sv);
bool survival_spend_stamina(Survival *sv, float amount);
float survival_speed_factor(const Survival *sv); /* 1 = normal */

/* Food value of an item; food is 0 for anything inedible. */
typedef struct FoodInfo {
    float food, saturation;
    int effect;     /* StatusEffect applied on eating, -1 for none */
    float seconds;  /* duration of that effect */
    bool thirst;    /* also restores thirst */
} FoodInfo;
FoodInfo survival_food(ItemId id);
/* Applies a food item: returns false when it is not food. Saturation cannot
 * exceed the food level afterwards, as in the classic rules. */
bool survival_eat(Survival *sv, ItemId id);
void survival_drink(Survival *sv);

/* Advances the rules by dt using fixed 20 Hz steps. Returns the events that
 * happened during those steps. reduction is the armour damage reduction. */
int survival_update(Survival *sv, const SurvivalEnv *env, float reduction, float insulation, float dt);

#endif
