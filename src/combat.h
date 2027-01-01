#ifndef WILDLANDS_COMBAT_H
#define WILDLANDS_COMBAT_H

#include <stdbool.h>
#include <stdint.h>

#include "ecs.h"
#include "items.h"
#include "survival.h"

/*
 * Combat numbers: melee weapons, critical hits, shield bashing, dodging,
 * charged bows and crossbows, arrow types and simple projectiles. Pure C so
 * the rules can be tested without a window; the game applies the results to
 * creatures and feeds the projectiles a list of targets and a solid-block
 * callback.
 */

#define MAX_PROJECTILES 32
#define PROJECTILE_GRAVITY 20.f /* blocks/s^2 pulling arrows down */

/* Arrow payloads. Normal arrows carry none. */
typedef enum ArrowType {
    ARROW_NORMAL = 0,
    ARROW_FIRE,
    ARROW_FROST,
    ARROW_VENOM,
    ARROW_VOLT,
    ARROW_TYPE_COUNT
} ArrowType;

/* Enchantment bits stored in ItemStack.mods; see enchant.h for the table
 * (ENCH_ENDURANCE = 1, ENCH_POWER = 2 and the rest). combat.c includes it. */

typedef struct Attack {
    float damage;    /* hit points before creature armour */
    float cooldown;  /* seconds before the next swing */
    float reach;     /* blocks */
    float knockback; /* blocks per second pushed away */
    float stun;      /* seconds the target cannot act */
    float stamina;   /* stamina spent on the attack */
    bool critical;   /* double damage that ignores creature armour */
    bool bash;       /* a shield bash deals no damage */
    ArrowType payload;
} Attack;

typedef struct CombatTarget {
    float x, y, z; /* sphere centre */
    float radius;
    int id;        /* index or handle reported back in the hit */
} CombatTarget;

/* Target id of the player in a ProjectileContext (negative, like block hits). */
#define PLAYER_TARGET (-3)

typedef struct Projectile {
    Entity entity; /* entity store slot holding the flight; ECS_NONE when inactive */
    bool hostile;  /* shot by a creature: only hits the player */
    float life;    /* seconds left before the arrow breaks */
    float damage;
    ArrowType kind;
    bool active;
} Projectile;

typedef struct ProjectileHit {
    int id;         /* CombatTarget id, -1 for a block, PLAYER_TARGET for the player */
    int slot;       /* projectile slot */
    float x, y, z;  /* where it landed */
    float damage;
    ArrowType kind;
    bool critical;
} ProjectileHit;

typedef struct Projectiles {
    Projectile items[MAX_PROJECTILES]; /* payloads, one per entity slot */
    Ecs *ecs;
} Projectiles;

/* Context for the projectile system: the targets of one tick and where the
 * hits are reported. */
typedef struct ProjectileContext {
    Projectiles *projectiles;
    const CombatTarget *targets;
    int count;
    ProjectileHit *out;
    int max_out;
    int hits;
} ProjectileContext;

bool combat_is_weapon(ItemId id);  /* sword, dagger, spear, hammer or axe */
bool combat_is_ranged(ItemId id);  /* bow or crossbow */
bool combat_is_arrow(ItemId id);
ArrowType combat_arrow_type(ItemId id);
ItemId combat_arrow_item(ArrowType type);
float combat_arrow_speed(ArrowType type);

/* Melee numbers for a held weapon. A head hit or a blow struck while falling
 * is critical. `mods` carries enchantment bits. */
Attack combat_melee(ItemId weapon, int mods, const Survival *sv, bool head_hit, bool falling);
Attack combat_shield_bash(const Survival *sv);
/* A released shot: charge runs 0..1 from combat_charge(). */
Attack combat_shot(ItemId weapon, int mods, ArrowType arrow, float charge, const Survival *sv);
float combat_charge_time(ItemId weapon); /* seconds to full draw */
/* Charge after holding for `seconds`; 0 before the minimum draw. */
float combat_charge(ItemId weapon, float seconds);
/* Dodge roll: spends stamina, returns the dash impulse (0 when too tired). */
float combat_dodge_impulse(Survival *sv);
float combat_dodge_cooldown(void);
/* Damage left after a raised shield, for damage a shield can stop. */
float combat_block_factor(const Survival *sv, bool blocking);

/* Clears every arrow, releasing the entities of those in flight. `p` must be
 * zeroed (or initialised earlier); `ecs` may be NULL to keep the current store. */
void projectiles_init(Projectiles *p, Ecs *ecs);
/* Fires from (x, y, z) along (dx, dy, dz). The arrow becomes an entity whose
 * body flies (and stops in blocks) on the entity tick. */
bool projectiles_fire(Projectiles *p, float x, float y, float z, float dx, float dy, float dz, float speed,
                      float damage, ArrowType kind);
/* An arrow shot by a creature: it ignores creatures and can only hit the
 * player (target id PLAYER_TARGET) or blocks. */
bool projectiles_fire_hostile(Projectiles *p, float x, float y, float z, float dx, float dy, float dz, float speed,
                              float damage);
void projectiles_remove(Projectiles *p, Projectile *pr);
/* Entity system: reads the flight segment of every arrow from the entity
 * store, tests it against ctx->targets and reports block and body hits to
 * ctx->out. Context is a ProjectileContext. */
void projectiles_tick(void *ctx, float dt);
int projectiles_count(const Projectiles *p);

#endif
