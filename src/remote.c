#include "remote.h"

#include <math.h>
#include <string.h>

#include "raymath.h"

/* Local (origin-relative) position of an absolute world coordinate. */
static Vector3 to_local(Vector3 pos, int64_t ox, int64_t oy, int64_t oz) {
    return (Vector3){ pos.x - (float)(ox * 16), pos.y - (float)(oy * 16), pos.z - (float)(oz * 16) };
}

void remote_blend_init(RemoteBlend *rb) {
    memset(rb, 0, sizeof *rb);
    for (int i = 0; i < MAX_CRITTERS; i++) rb->kind[i] = -1;
}

void remote_snapshot(const Critters *cs, const ItemDrops *drops, const Projectiles *shots, int64_t ox, int64_t oy,
                     int64_t oz, NetCritter *out_c, int *n_c, NetDrop *out_d, int *n_d, NetShot *out_s, int *n_s) {
    int nc = 0, nd = 0, ns = 0;
    if (cs && cs->ecs)
        for (int i = 0; i < MAX_CRITTERS && nc < NET_MAX_STATE_CRITTERS; i++) {
            const Critter *c = &cs->items[i];
            if (!c->active || !ecs_alive(cs->ecs, c->entity)) continue;
            NetCritter *e = &out_c[nc++];
            e->slot = i;
            e->kind = c->kind;
            e->flags = (c->tamed ? NET_CRIT_TAMED : 0) | (c->baby ? NET_CRIT_BABY : 0) |
                       (c->sitting ? NET_CRIT_SITTING : 0) | (c->elite ? NET_CRIT_ELITE : 0) |
                       (c->barding ? NET_CRIT_BARDING : 0) | (c->dying > 0 ? NET_CRIT_DYING : 0) |
                       (c->hurt > 0 ? NET_CRIT_HURT : 0) | (c->burn > 0 ? NET_CRIT_BURN : 0) |
                       (c->poison > 0 ? NET_CRIT_POISON : 0);
            e->profession = c->profession;
            e->health = c->health;
            e->pos = (Vector3){ c->pos.x + (float)(ox * 16), c->pos.y + (float)(oy * 16), c->pos.z + (float)(oz * 16) };
            e->yaw = c->yaw;
            e->speed = c->speed;
        }
    if (drops && drops->ecs)
        for (int i = 0; i < MAX_ITEM_DROPS && nd < NET_MAX_STATE_DROPS; i++) {
            const ItemDropEntity *e = &drops->items[i];
            if (!e->active) continue;
            NetDrop *d = &out_d[nd++];
            d->slot = i;
            d->item = e->id;
            d->count = e->count;
            d->wear = e->wear;
            d->mods = e->mods;
            d->tag = e->tag;
            d->pos = (Vector3){ e->pos.x + (float)(ox * 16), e->pos.y + (float)(oy * 16), e->pos.z + (float)(oz * 16) };
        }
    if (shots && shots->ecs)
        for (int i = 0; i < MAX_PROJECTILES && ns < NET_MAX_STATE_SHOTS; i++) {
            const Projectile *pr = &shots->items[i];
            if (!pr->active || !ecs_alive(shots->ecs, pr->entity)) continue;
            Vector3 pos = { 0 };
            ecs_render_pos(shots->ecs, pr->entity, &pos);
            NetShot *s = &out_s[ns++];
            s->slot = i;
            s->kind = pr->kind;
            s->pos = (Vector3){ pos.x + (float)(ox * 16), pos.y + (float)(oy * 16), pos.z + (float)(oz * 16) };
        }
    *n_c = nc, *n_d = nd, *n_s = ns;
}

/* Client-side entity claim without a physics body: nothing moves it locally,
 * the blend pass drives the transform directly. */
static Entity claim_remote(Ecs *ecs, Vector3 pos) {
    Entity e = ecs_create(ecs);
    if (e == ECS_NONE) return ECS_NONE;
    ecs_add(ecs, e, COMP_TRANSFORM);
    int slot = ecs_slot(e);
    ecs->transform[slot].pos = pos;
    ecs->transform[slot].prev = pos;
    return e;
}

static void release_remote(Ecs *ecs, Entity *e) {
    if (*e != ECS_NONE) ecs_destroy(ecs, *e);
    *e = ECS_NONE;
}

static float approach_angle(float from, float to, float dt) {
    float d = to - from;
    while (d > PI) d -= 2.0f * PI;
    while (d < -PI) d += 2.0f * PI;
    return from + d * fminf(1, dt * 10);
}

void remote_apply(Critters *cs, ItemDrops *drops, Projectiles *shots, RemoteBlend *rb, const NetCritter *nc, int n_c,
                  const NetDrop *nd, int n_d, const NetShot *ns, int n_s, int64_t ox, int64_t oy, int64_t oz) {
    if (cs && cs->ecs) {
        bool seen[MAX_CRITTERS] = { false };
        for (int k = 0; k < n_c; k++) {
            const NetCritter *e = &nc[k];
            if (e->slot < 0 || e->slot >= MAX_CRITTERS) continue;
            seen[e->slot] = true;
            Critter *c = &cs->items[e->slot];
            Vector3 at = to_local(e->pos, ox, oy, oz);
            if (!c->active || rb->kind[e->slot] != e->kind) {
                /* A new (or reused) slot: appear in place, do not slide in. */
                release_remote(cs->ecs, &c->entity);
                Entity ent = claim_remote(cs->ecs, at);
                if (ent == ECS_NONE) continue;
                memset(c, 0, sizeof *c);
                c->entity = ent;
                c->active = true;
                c->kind = e->kind;
                c->next_state = -1;
                c->pos = at;
                rig_player_init(&c->player, CRIG_IDLE);
            }
            rb->kind[e->slot] = e->kind;
            rb->at[e->slot] = at;
            rb->yaw[e->slot] = e->yaw;
            rb->speed[e->slot] = e->speed;
            c->health = e->health;
            c->tamed = (e->flags & NET_CRIT_TAMED) != 0;
            c->baby = (e->flags & NET_CRIT_BABY) != 0;
            c->sitting = (e->flags & NET_CRIT_SITTING) != 0;
            c->elite = (e->flags & NET_CRIT_ELITE) != 0;
            c->barding = (e->flags & NET_CRIT_BARDING) != 0;
            c->profession = e->profession;
            if (e->flags & NET_CRIT_DYING) {
                if (c->dying <= 0) {
                    c->dying = 1.2f;
                    rig_player_set(&c->player, &cs->rigs[c->kind], CRIG_DIE);
                }
            } else
                c->dying = 0;
            if (e->flags & NET_CRIT_HURT) c->hurt = fmaxf(c->hurt, .3f);
            if (e->flags & NET_CRIT_BURN) c->burn = fmaxf(c->burn, .3f);
            if (e->flags & NET_CRIT_POISON) c->poison = fmaxf(c->poison, .3f);
        }
        for (int i = 0; i < MAX_CRITTERS; i++)
            if (!seen[i] && cs->items[i].active) {
                cs->items[i].active = false;
                release_remote(cs->ecs, &cs->items[i].entity);
                rb->kind[i] = -1;
            }
    }
    if (drops && drops->ecs) {
        bool seen[MAX_ITEM_DROPS] = { false };
        for (int k = 0; k < n_d; k++) {
            const NetDrop *e = &nd[k];
            if (e->slot < 0 || e->slot >= MAX_ITEM_DROPS) continue;
            seen[e->slot] = true;
            ItemDropEntity *d = &drops->items[e->slot];
            Vector3 at = to_local(e->pos, ox, oy, oz);
            if (!d->active || rb->drop_item[e->slot] != e->item) {
                release_remote(drops->ecs, &d->entity);
                Entity ent = claim_remote(drops->ecs, at);
                if (ent == ECS_NONE) continue;
                memset(d, 0, sizeof *d);
                d->entity = ent;
                d->active = true;
                d->pos = at;
                d->phase = (float)(e->slot % 7) * .7f; /* a stable bob phase */
            }
            d->id = (ItemId)e->item;
            d->count = (uint16_t)e->count;
            d->wear = (uint16_t)e->wear;
            d->mods = (uint16_t)e->mods;
            d->tag = (uint16_t)e->tag;
            rb->drop_item[e->slot] = e->item;
            rb->drop_seen[e->slot] = true;
            rb->drop_at[e->slot] = at;
        }
        for (int i = 0; i < MAX_ITEM_DROPS; i++)
            if (!seen[i] && drops->items[i].active) {
                drops->items[i].active = false;
                release_remote(drops->ecs, &drops->items[i].entity);
                rb->drop_seen[i] = false;
                rb->pickup_wait[i] = 0;
            }
    }
    if (shots && shots->ecs) {
        bool seen[MAX_PROJECTILES] = { false };
        for (int k = 0; k < n_s; k++) {
            const NetShot *e = &ns[k];
            if (e->slot < 0 || e->slot >= MAX_PROJECTILES) continue;
            seen[e->slot] = true;
            Projectile *pr = &shots->items[e->slot];
            Vector3 at = to_local(e->pos, ox, oy, oz);
            if (!pr->active) {
                release_remote(shots->ecs, &pr->entity);
                Entity ent = claim_remote(shots->ecs, at);
                if (ent == ECS_NONE) continue;
                memset(pr, 0, sizeof *pr);
                pr->entity = ent;
                pr->active = true;
            }
            pr->kind = (ArrowType)(e->kind % ARROW_TYPE_COUNT);
            rb->shot_seen[e->slot] = true;
            rb->shot_at[e->slot] = at;
        }
        for (int i = 0; i < MAX_PROJECTILES; i++)
            if (!seen[i] && shots->items[i].active) {
                shots->items[i].active = false;
                release_remote(shots->ecs, &shots->items[i].entity);
                rb->shot_seen[i] = false;
            }
    }
}

void remote_blend(Critters *cs, ItemDrops *drops, Projectiles *shots, RemoteBlend *rb, float dt) {
    if (cs && cs->ecs)
        for (int i = 0; i < MAX_CRITTERS; i++) {
            Critter *c = &cs->items[i];
            if (!c->active || !ecs_alive(cs->ecs, c->entity)) continue;
            int slot = ecs_slot(c->entity);
            EcsTransform *t = &cs->ecs->transform[slot];
            float k = fminf(1, dt * 10);
            t->pos = Vector3Lerp(t->pos, rb->at[i], k);
            c->pos = t->pos;
            c->yaw = approach_angle(c->yaw, rb->yaw[i], dt);
            c->speed = rb->speed[i];
            c->phase += rb->speed[i] * dt * 6.5f;
            /* Timers the render pass shows; the host owns the real values. */
            if (c->hurt > 0) c->hurt -= dt;
            if (c->burn > 0) c->burn -= dt;
            if (c->poison > 0) c->poison -= dt;
            if (c->dying > 0) c->dying -= dt;
            if (c->dying <= 0 && rb->speed[i] >= 0) {
                int want = rb->speed[i] > creature_def(c->kind)->walk * 1.3f ? CRIG_RUN
                           : rb->speed[i] > .01f                      ? CRIG_WALK
                                                                        : CRIG_IDLE;
                rig_player_set(&c->player, &cs->rigs[c->kind], want);
            }
        }
    if (drops && drops->ecs)
        for (int i = 0; i < MAX_ITEM_DROPS; i++) {
            ItemDropEntity *d = &drops->items[i];
            if (!d->active || !ecs_alive(drops->ecs, d->entity)) continue;
            int slot = ecs_slot(d->entity);
            EcsTransform *t = &drops->ecs->transform[slot];
            t->pos = Vector3Lerp(t->pos, rb->drop_at[i], fminf(1, dt * 10));
            d->pos = t->pos;
            d->age += dt;
        }
    if (shots && shots->ecs)
        for (int i = 0; i < MAX_PROJECTILES; i++) {
            Projectile *pr = &shots->items[i];
            if (!pr->active || !ecs_alive(shots->ecs, pr->entity)) continue;
            int slot = ecs_slot(pr->entity);
            EcsTransform *t = &shots->ecs->transform[slot];
            t->pos = Vector3Lerp(t->pos, rb->shot_at[i], fminf(1, dt * 20));
        }
}

void remote_request_pickups(ItemDrops *drops, Vector3 player, RemoteBlend *rb, Net *net, float dt) {
    if (!drops || !net) return;
    for (int i = 0; i < MAX_ITEM_DROPS; i++) {
        ItemDropEntity *d = &drops->items[i];
        if (!d->active) continue;
        if (rb->pickup_wait[i] > 0) {
            rb->pickup_wait[i] -= dt;
            continue;
        }
        Vector3 delta = Vector3Subtract(d->pos, (Vector3){ player.x, player.y + .9f, player.z });
        if (fabsf(delta.x) < 1.2f && fabsf(delta.y) < 1.4f && fabsf(delta.z) < 1.2f) {
            if (net_send_pickup(net, i)) rb->pickup_wait[i] = 1; /* retried if the grant fails */
        }
    }
}
