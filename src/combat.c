#include "combat.h"
#include "enchant.h"

#include <math.h>
#include <string.h>

#include "raymath.h"

/* Arrow items in ArrowType order; the first is the plain arrow from gear.def. */
static const ItemId ARROW_ITEMS[ARROW_TYPE_COUNT] = { ITEM_ARROW, ITEM_ARROW_FIRE, ITEM_ARROW_FROST,
                                                      ITEM_ARROW_VENOM, ITEM_ARROW_VOLT };

bool combat_is_weapon(ItemId id) {
    Tool tool = item_def(id).tool;
    return tool == TK_SWORD || tool == TK_DAGGER || tool == TK_SPEAR || tool == TK_HAMMER || tool == TK_AXE;
}
bool combat_is_ranged(ItemId id) {
    return item_def(id).tool == TK_BOW;
}
bool combat_is_arrow(ItemId id) {
    for (int i = 0; i < ARROW_TYPE_COUNT; i++)
        if (ARROW_ITEMS[i] == id) return true;
    return false;
}
ArrowType combat_arrow_type(ItemId id) {
    for (int i = 0; i < ARROW_TYPE_COUNT; i++)
        if (ARROW_ITEMS[i] == id) return (ArrowType)i;
    return ARROW_NORMAL;
}
ItemId combat_arrow_item(ArrowType type) {
    return type >= 0 && type < ARROW_TYPE_COUNT ? ARROW_ITEMS[type] : ITEM_ARROW;
}
float combat_arrow_speed(ArrowType type) {
    switch (type) {
    case ARROW_FROST: return .9f;
    case ARROW_VOLT: return 1.1f;
    default: return 1;
    }
}

Attack combat_melee(ItemId weapon, int mods, const Survival *sv, bool head_hit, bool falling) {
    ItemDef def = item_def(weapon);
    Attack a = { 1, .5f, 2.5f, 2, 0, 0, false, false, ARROW_NORMAL }; /* bare hands */
    if (combat_is_weapon(weapon)) {
        switch (def.tool) {
        case TK_SWORD: a = (Attack){ 7, .6f, 3.2f, 6, .25f, 0, false, false, ARROW_NORMAL }; break;
        case TK_DAGGER: a = (Attack){ 4, .3f, 2.6f, 3, .1f, 0, false, false, ARROW_NORMAL }; break;
        case TK_SPEAR: a = (Attack){ 6, .8f, 4.6f, 8, .35f, 0, false, false, ARROW_NORMAL }; break;
        case TK_HAMMER: a = (Attack){ 9, 1, 3, 10, .6f, 20, false, false, ARROW_NORMAL }; break;
        default: a = (Attack){ 6, .8f, 3, 6, .3f, 5, false, false, ARROW_NORMAL }; break; /* axe */
        }
        a.damage *= 1 + .3f * def.tier;
    }
    if (mods & ENCH_POWER) {
        a.damage *= 1.25f;
        a.knockback += 2;
    }
    if (mods & ENCH_KNOCKBACK) a.knockback += 4;
    if (mods & ENCH_BANE) a.damage *= 1.3f; /* the caller confirms a Hollow target */
    a.damage *= 1 + .3f * survival_level(sv, FX_STRENGTH) - .3f * survival_level(sv, FX_WEAKNESS);
    a.critical = head_hit || falling;
    if (a.critical) a.damage *= 2;
    /* A tired swing is slow and weak: heavy blows need stamina. */
    if (a.stamina > 0 && sv->stamina < a.stamina) {
        a.damage *= .5f;
        a.stun = 0;
        a.stamina = 0;
    }
    if (a.damage < 0) a.damage = 0;
    return a;
}

Attack combat_shield_bash(const Survival *sv) {
    Attack a = { 0, 1, 2.8f, 9, 1, 15, false, true, ARROW_NORMAL };
    if (sv->stamina < a.stamina) {
        a.stun = .2f;
        a.knockback = 3;
        a.stamina = 0;
    }
    return a;
}

float combat_charge_time(ItemId weapon) {
    return weapon == ITEM_CROSSBOW ? 1.4f : 1;
}

float combat_charge(ItemId weapon, float seconds) {
    float charge = fmaxf(0, seconds) / combat_charge_time(weapon);
    /* Below the minimum draw the shot is not worth releasing. */
    return charge < .15f ? 0 : fminf(1, charge);
}

Attack combat_shot(ItemId weapon, int mods, ArrowType arrow, float charge, const Survival *sv) {
    ItemDef def = item_def(weapon);
    bool crossbow = weapon == ITEM_CROSSBOW;
    Attack a = { 0, crossbow ? .8f : .3f, 0, 0, 0, 0, false, false,
                 arrow >= 0 && arrow < ARROW_TYPE_COUNT ? arrow : ARROW_NORMAL };
    a.damage = (crossbow ? 4 + 10 * charge : 2 + 8 * charge) * (1 + .15f * def.tier);
    a.knockback = 2 + 4 * charge;
    a.stun = arrow == ARROW_VOLT ? 1 : .1f;
    if (mods & ENCH_POWER) a.damage *= 1.25f;
    a.damage *= 1 + .2f * survival_level(sv, FX_STRENGTH) - .2f * survival_level(sv, FX_WEAKNESS);
    a.critical = charge >= .99f;
    if (a.critical) a.damage *= 1.5f;
    a.stamina = 10 * charge;
    return a;
}

float combat_dodge_impulse(Survival *sv) {
    return survival_spend_stamina(sv, 20) ? 9 : 0;
}
float combat_dodge_cooldown(void) {
    return .8f;
}
float combat_block_factor(const Survival *sv, bool blocking) {
    return blocking && !sv->died ? .25f : 1;
}

void projectiles_init(Projectiles *p, Ecs *ecs) {
    Ecs *store = ecs ? ecs : p->ecs;
    for (int i = 0; i < MAX_PROJECTILES; i++)
        if (p->items[i].active) projectiles_remove(p, p->items + i);
    memset(p, 0, sizeof *p);
    p->ecs = store;
    for (int i = 0; i < MAX_PROJECTILES; i++) p->items[i].entity = ECS_NONE;
}

bool projectiles_fire_hostile(Projectiles *p, float x, float y, float z, float dx, float dy, float dz, float speed,
                              float damage) {
    if (!projectiles_fire(p, x, y, z, dx, dy, dz, speed, damage, ARROW_NORMAL)) return false;
    for (int i = 0; i < MAX_PROJECTILES; i++)
        if (p->items[i].active && p->items[i].entity != ECS_NONE) p->items[i].hostile = true;
    return true;
}

void projectiles_remove(Projectiles *p, Projectile *pr) {
    if (p->ecs) ecs_destroy(p->ecs, pr->entity);
    pr->active = false;
    pr->entity = ECS_NONE;
}

int projectiles_count(const Projectiles *p) {
    int n = 0;
    for (int i = 0; i < MAX_PROJECTILES; i++) n += p->items[i].active != 0;
    return n;
}

bool projectiles_fire(Projectiles *p, float x, float y, float z, float dx, float dy, float dz, float speed,
                      float damage, ArrowType kind) {
    float length = sqrtf(dx * dx + dy * dy + dz * dz);
    if (length < .001f || speed <= 0 || !p || !p->ecs) return false;
    for (int i = 0; i < MAX_PROJECTILES; i++) {
        Projectile *pr = p->items + i;
        if (pr->active) continue;
        Entity e = ecs_create(p->ecs);
        if (e == ECS_NONE) return false;
        *pr = (Projectile){ 0 };
        pr->active = true;
        pr->entity = e;
        pr->damage = damage;
        pr->life = 8;
        pr->kind = kind;
        ecs_add(p->ecs, e, COMP_BODY);
        int slot = ecs_slot(e);
        p->ecs->transform[slot].pos = (Vector3){ x, y, z };
        p->ecs->transform[slot].prev = (Vector3){ x, y, z };
        p->ecs->body[slot] = (Body){ .vel = { dx / length * speed, dy / length * speed, dz / length * speed },
                                     .gravity = PROJECTILE_GRAVITY,
                                     .shape = BODY_PROJECTILE };
        return true;
    }
    return false;
}

/* Segment test: sample every quarter block so fast arrows cannot skip a
 * small body. Blocks are handled by the physics pass, which leaves the arrow
 * at the cell it entered. */
#define PROBE_STEP .25f

void projectiles_tick(void *ctx, float dt) {
    ProjectileContext *pc = ctx;
    if (!pc || !pc->projectiles || !pc->out) return;
    Projectiles *p = pc->projectiles;
    Ecs *ecs = p->ecs;
    if (!ecs) return;
    for (int i = 0; i < MAX_PROJECTILES && pc->hits < pc->max_out; i++) {
        Projectile *pr = p->items + i;
        if (!pr->active) continue;
        if (!ecs_alive(ecs, pr->entity)) {
            pr->active = false;
            pr->entity = ECS_NONE;
            continue;
        }
        pr->life -= dt;
        int slot = ecs_slot(pr->entity);
        const EcsTransform *t = ecs->transform + slot;
        Vector3 from = t->prev, to = t->pos;
        if (ecs->body[slot].stuck) {
            pc->out[pc->hits++] = (ProjectileHit){ -1, i, to.x, to.y, to.z, pr->damage, pr->kind, false };
            projectiles_remove(p, pr);
            continue;
        }
        Vector3 delta = Vector3Subtract(to, from);
        float length = Vector3Length(delta);
        int steps = (int)ceilf(length / PROBE_STEP);
        for (int s = 1; s <= steps; s++) {
            float k = (float)s / steps;
            Vector3 at = Vector3Add(from, Vector3Scale(delta, k));
            /* When spheres overlap (a head inside a body volume) the nearest
             * centre wins, so weak points still count. */
            const CombatTarget *best = NULL;
            float best_d = 0;
            for (int c = 0; c < pc->count; c++) {
                const CombatTarget *tg = pc->targets + c;
                if (pr->hostile ? tg->id != PLAYER_TARGET : tg->id == PLAYER_TARGET) continue;
                float ex = at.x - tg->x, ey = at.y - tg->y, ez = at.z - tg->z, d = ex * ex + ey * ey + ez * ez;
                if (d <= tg->radius * tg->radius && (!best || d < best_d)) best = tg, best_d = d;
            }
            if (best) {
                pc->out[pc->hits++] = (ProjectileHit){ best->id, i, at.x, at.y, at.z, pr->damage, pr->kind, false };
                projectiles_remove(p, pr);
                break;
            }
        }
        if (pr->active && (pr->life <= 0 || to.y < -64)) projectiles_remove(p, pr);
    }
}
