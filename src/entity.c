#include <limits.h>
#include "entity.h"

#include "ecology.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "blocks.h"
#include "raymath.h"
#include "rlgl.h"

#define ARROW_SPEED 22.f /* archers' arrows, blocks per second */

static const int BOX_N[6][3] = {
    { 1, 0, 0}, {-1, 0, 0}, { 0, 1, 0}, { 0,-1, 0}, { 0, 0, 1}, { 0, 0,-1}
};

/* CCW corners: bottom-left, bottom-right, top-right, top-left from outside. */
static const float BOX_CORNERS[6][4][3] = {
    {{1, 0, 1}, {1, 0, 0}, {1, 1, 0}, {1, 1, 1}},
    {{0, 0, 0}, {0, 0, 1}, {0, 1, 1}, {0, 1, 0}},
    {{0, 1, 1}, {1, 1, 1}, {1, 1, 0}, {0, 1, 0}},
    {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}},
    {{0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}},
    {{1, 0, 0}, {0, 0, 0}, {0, 1, 0}, {1, 1, 0}}
};

static const float BOX_UV[4][2] = {
    {0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}
};

static const unsigned char BOX_SHADE[6] = { 215, 200, 255, 140, 235, 205 };

static uint32_t rng_next(Critters *cs) {
    uint32_t x = cs->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    cs->rng = x;
    return x;
}

static float rng_f(Critters *cs) {
    return (float)(rng_next(cs) & 0x00ffffffu) / 16777216.0f;
}

/* Animation states shared by the creature rigs; the clip names are the
 * animation names inside the model files. */
static const RigStateDef CRITTER_STATES[] = {
    { "idle", true, 1, -1, .25f },
    { "walk", true, 1, -1, .2f },
    { "run", true, 1, -1, .2f },
    { "attack", false, 1, CRIG_IDLE, .1f },
    { "hit", false, 1, CRIG_IDLE, .05f },
    { "die", false, 1, -1, .1f },
    { NULL, false, 1, -1, 0 },
};

static Mesh make_box_mesh(float min_x, float min_y, float min_z,
                          float max_x, float max_y, float max_z,
                          Rectangle body_rect, Rectangle face_rect) {
    const int vc = 24;
    Mesh m;
    memset(&m, 0, sizeof(m));
    m.vertexCount = vc;
    m.triangleCount = 12;
    m.vertices = (float *)malloc((size_t)vc * 3 * sizeof(float));
    m.texcoords = (float *)malloc((size_t)vc * 2 * sizeof(float));
    m.normals = (float *)malloc((size_t)vc * 3 * sizeof(float));
    m.colors = (unsigned char *)malloc((size_t)vc * 4);
    m.indices = (unsigned short *)malloc((size_t)36 * sizeof(unsigned short));

    for (int face = 0; face < 6; face++) {
        Rectangle r = (face == 4) ? face_rect : body_rect;
        for (int k = 0; k < 4; k++) {
            int v = face * 4 + k;
            float fx = BOX_CORNERS[face][k][0];
            float fy = BOX_CORNERS[face][k][1];
            float fz = BOX_CORNERS[face][k][2];
            m.vertices[v * 3 + 0] = min_x + fx * (max_x - min_x);
            m.vertices[v * 3 + 1] = min_y + fy * (max_y - min_y);
            m.vertices[v * 3 + 2] = min_z + fz * (max_z - min_z);
            m.texcoords[v * 2 + 0] = r.x + BOX_UV[k][0] * r.width;
            m.texcoords[v * 2 + 1] = r.y + BOX_UV[k][1] * r.height;
            m.normals[v * 3 + 0] = (float)BOX_N[face][0];
            m.normals[v * 3 + 1] = (float)BOX_N[face][1];
            m.normals[v * 3 + 2] = (float)BOX_N[face][2];
            m.colors[v * 4 + 0] = BOX_SHADE[face];
            m.colors[v * 4 + 1] = BOX_SHADE[face];
            m.colors[v * 4 + 2] = BOX_SHADE[face];
            m.colors[v * 4 + 3] = 255;
        }
        int base = face * 4;
        int ii = face * 6;
        m.indices[ii + 0] = (unsigned short)(base + 0);
        m.indices[ii + 1] = (unsigned short)(base + 1);
        m.indices[ii + 2] = (unsigned short)(base + 2);
        m.indices[ii + 3] = (unsigned short)(base + 0);
        m.indices[ii + 4] = (unsigned short)(base + 2);
        m.indices[ii + 5] = (unsigned short)(base + 3);
    }
    UploadMesh(&m, false);
    return m;
}

float critter_max_health(int kind) {
    return creature_def(kind)->health;
}

const char *critter_name(const Critter *c) {
    return creature_def(c->kind)->name;
}

bool critter_hurt(Critter *c, float damage, bool critical, float knockback, float stun, int ailment, Vector3 from) {
    if (!c->active || c->dying > 0 || (!(damage > 0) && !(knockback > 0))) return false;
    if (damage > 0) {
        /* Barding softens ordinary blows; critical hits find a gap. */
        c->health -= damage * (c->barding && !critical ? .4f : 1);
        c->hurt = .35f;
    }
    Vector3 push = Vector3Subtract(c->pos, from);
    push.y = 0;
    float length = Vector3Length(push);
    if (length > .001f) push = Vector3Scale(push, knockback / length);
    else
        push = (Vector3){ sinf(c->yaw) * knockback, 0, cosf(c->yaw) * knockback };
    push.y = knockback * .35f;
    c->knock = Vector3Add(c->knock, push);
    c->stun = fmaxf(c->stun, stun);
    if (ailment == AIL_FIRE) c->burn = fmaxf(c->burn, 3);
    if (ailment == AIL_VENOM) c->poison = fmaxf(c->poison, 5);
    if (ailment == AIL_FROST) c->chill = fmaxf(c->chill, 4);
    if (ailment == AIL_VOLT) c->stun = fmaxf(c->stun, 1.2f);
    if (c->health > 0) {
        c->next_state = CRIG_HIT;
        /* Neutral kinds retaliate when hurt; tame ones never turn on their
         * owner, passive ones run. */
        const CreatureDef *def = creature_def(c->kind);
        if (def->temper != TEMPER_PASSIVE && !c->tamed) c->anger = 20;
        else if (def->temper == TEMPER_PASSIVE) c->flee = 6;
        if (c->tamed) c->sitting = false;
        return false;
    }
    /* The creature plays its death animation before it is removed. */
    c->dying = 1.2f;
    c->next_state = CRIG_DIE;
    return true;
}

static bool solid_op(void *ctx, int x, int y, int z) {
    return block_is_solid(world_block(ctx, x, y, z));
}
static int top_op(void *ctx, int x, int z) {
    return world_top_solid_y(ctx, x, z);
}
EcsWorldOps critters_world_ops(const World *w) {
    return (EcsWorldOps){ solid_op, top_op, (void *)w };
}

int critters_count(const Critters *cs) {
    int n = 0;
    for (int i = 0; i < MAX_CRITTERS; i++) n += cs->items[i].active != 0;
    return n;
}

void critter_move(Critters *cs, Critter *c, Vector3 pos) {
    c->pos = pos;
    if (!cs || !cs->ecs || c->entity == ECS_NONE) return;
    int slot = ecs_slot(c->entity);
    cs->ecs->transform[slot].pos = pos;
    cs->ecs->transform[slot].prev = pos;
    cs->ecs->body[slot].vel = (Vector3){ 0 };
}

/* Finds a free table row and gives it a body at `pos`. */
static Critter *claim(Critters *cs, int kind, Vector3 pos) {
    if (!cs->ecs) return NULL;
    for (int i = 0; i < MAX_CRITTERS; i++) {
        Critter *c = &cs->items[i];
        if (c->active) continue;
        /* A dead creature whose row is reused before the next tick must not
         * leave its body behind in the store. */
        if (c->entity != ECS_NONE) ecs_destroy(cs->ecs, c->entity);
        Entity e = ecs_create(cs->ecs);
        if (e == ECS_NONE) return NULL;
        memset(c, 0, sizeof *c);
        c->entity = e;
        c->active = true;
        c->kind = kind;
        c->health = critter_max_health(kind);
        c->next_state = -1;
        rig_player_init(&c->player, CRIG_IDLE);
        ecs_add(cs->ecs, e, COMP_BODY);
        int slot = ecs_slot(e);
        const CreatureDef *def = creature_def(kind);
        cs->ecs->transform[slot].pos = pos;
        cs->ecs->transform[slot].prev = pos;
        cs->ecs->body[slot] = (Body){ .width = def->width, .height = def->height, .gravity = 24, .shape = BODY_CREATURE };
        return c;
    }
    return NULL;
}

Critter *critters_place(Critters *cs, int kind, Vector3 pos) {
    Critter *c = claim(cs, kind, pos);
    if (!c) return NULL;
    c->pos = pos;
    c->yaw = c->target_yaw = 0;
    c->speed = 0;
    return c;
}

void critters_init(Critters *cs, const Assets *assets, Ecs *ecs) {
    Ecs *store = ecs;
    critters_shutdown(cs);
    cs->ecs = store;
    cs->rng = 0x9e3779b9u;
    cs->spawn_timer = 1.0f;
    for (int i = 0; i < MAX_CRITTERS; i++) cs->items[i].entity = ECS_NONE;

    Rectangle body_rect = { 0.0f, 0.0f, 0.5f, 1.0f };
    Rectangle face_rect = { 0.5f, 0.0f, 0.5f, 1.0f };
    cs->body_mesh = make_box_mesh(-0.28f, 0.02f, -0.43f, 0.28f, 0.52f, 0.43f, body_rect, body_rect);
    cs->head_mesh = make_box_mesh(-0.21f, 0.30f, 0.29f, 0.21f, 0.72f, 0.71f, body_rect, face_rect);

    cs->mat_white = LoadMaterialDefault();
    cs->mat_white.maps[MATERIAL_MAP_DIFFUSE].texture = assets->critter_white;
    cs->mat_pink = LoadMaterialDefault();
    cs->mat_pink.maps[MATERIAL_MAP_DIFFUSE].texture = assets->critter_pink;

    /* Every kind whose definition names a model gets its skinned rig when
     * the file is present; the box meshes remain as the fallback. */
    cs->rigged = false;
    for (int k = 0; k < CREATURE_KINDS; k++) {
        const CreatureDef *def = creature_def(k);
        if (!def->model) continue;
        char path[1400];
        snprintf(path, sizeof path, "%s/models/rigs/%s.glb", assets->root, def->model);
        if (!rig_load(&cs->rigs[k], path, CRITTER_STATES)) continue;
        if (def->card) {
            snprintf(path, sizeof path, "%s/textures/entities/%s_card.png", assets->root, def->card);
            rig_set_card(&cs->rigs[k], path, def->height);
        }
        cs->rigged = true;
    }
    cs->drops = NULL;
    cs->night = false;
}

static void release_critter_material(Material *mat) {
    /* The textures belong to Assets; keep them alive when switching worlds. */
    if (mat->maps != NULL && mat->maps[MATERIAL_MAP_DIFFUSE].texture.id != 0) {
        mat->maps[MATERIAL_MAP_DIFFUSE].texture.id = rlGetTextureIdDefault();
    }
    UnloadMaterial(*mat);
    memset(mat, 0, sizeof(*mat));
}

void critters_clear(Critters *cs) {
    if (cs->ecs)
        for (int i = 0; i < MAX_CRITTERS; i++) ecs_destroy(cs->ecs, cs->items[i].entity);
    memset(cs->items, 0, sizeof cs->items);
    for (int i = 0; i < MAX_CRITTERS; i++) cs->items[i].entity = ECS_NONE;
}

void critters_shutdown(Critters *cs) {
    critters_clear(cs);
    for (int k = 0; k < CREATURE_KINDS; k++)
        if (cs->rigs[k].loaded) rig_unload(cs->rigs + k);
    if (cs->body_mesh.vertexCount > 0) UnloadMesh(cs->body_mesh);
    if (cs->head_mesh.vertexCount > 0) UnloadMesh(cs->head_mesh);
    release_critter_material(&cs->mat_white);
    release_critter_material(&cs->mat_pink);
    memset(cs, 0, sizeof(*cs));
    for (int i = 0; i < MAX_CRITTERS; i++) cs->items[i].entity = ECS_NONE;
}

/* Population near the player, by kind and by temper. */
static void census(const Critters *cs, int *counts, int *tempers, int *wild) {
    if (wild) *wild = 0;
    for (int k = 0; k < CREATURE_KINDS; k++) counts[k] = 0;
    for (int t = 0; t < 3; t++) tempers[t] = 0;
    for (int i = 0; i < MAX_CRITTERS; i++) {
        const Critter *c = &cs->items[i];
        if (!c->active || c->dying > 0) continue;
        counts[c->kind]++;
        tempers[creature_def(c->kind)->temper]++;
        if (!c->tamed && wild) (*wild)++;
    }
}

/* Finds a free spot on solid ground and places a creature of an eligible
 * kind there (or of `force_kind` when given, for groups and restores). */
static bool spawn_one(Critters *cs, const World *w, Vector3 center, float min_r, float max_r, int force_kind) {
    if (!cs->ecs) return false;
    Realm realm = w->classic ? SURFACE : realm_at(w->origin.y * 16);
    if (realm == BEYOND) return false;
    int counts[CREATURE_KINDS], tempers[3];
    census(cs, counts, tempers, NULL);
    for (int tries = 0; tries < 24; tries++) {
        float ang = rng_f(cs) * 2.0f * PI;
        float dist = min_r + rng_f(cs) * (max_r - min_r);
        int bx = (int)floorf(center.x + cosf(ang) * dist);
        int bz = (int)floorf(center.z + sinf(ang) * dist);
        int top = world_top_solid_y(w, bx, bz);
        if (top == INT_MIN || fabsf(top - center.y) > 32) continue;
        BlockId ground = world_block(w, bx, top, bz);
        if (ground == BLOCK_LEAVES || ground == BLOCK_LOG || ground == BLOCK_WATER) continue;
        if (world_block(w, bx, top + 1, bz) != BLOCK_AIR) continue;
        if (world_block(w, bx, top + 2, bz) != BLOCK_AIR) continue;
        BiomeId biome = biome_at_height(w, w->origin.x * 16 + bx, w->origin.y * 16 + top + 1, w->origin.z * 16 + bz);
        int kind = force_kind >= 0 ? force_kind : creature_pick_spawn(counts, realm, biome, cs->night, rng_f(cs));
        if (kind < 0) return false;
        /* Tempered population limits apply to wild creatures only. */
        int temper = (int)creature_def(kind)->temper;
        int limit = temper == TEMPER_PASSIVE ? CAP_PASSIVE : temper == TEMPER_NEUTRAL ? CAP_NEUTRAL : CAP_HOSTILE;
        if (tempers[temper] >= limit || (force_kind < 0 && counts[kind] >= creature_def(kind)->cap)) return false;

        Critter *c = claim(cs, kind, (Vector3){ (float)bx + .5f, (float)(top + 1), (float)bz + .5f });
        if (!c) return false;
        c->yaw = rng_f(cs) * 2.0f * PI;
        c->target_yaw = c->yaw;
        c->timer = rng_f(cs) * 2.0f;
        c->speed = 0.0f;
        tempers[temper]++;
        counts[kind]++;
        /* Herds: the rest of the group appears around the first one. */
        if (force_kind < 0) {
            const CreatureDef *def = creature_def(kind);
            int group = def->group_min + (int)(rng_next(cs) % (uint32_t)(def->group_max - def->group_min + 1));
            for (int g = 1; g < group; g++)
                if (!spawn_one(cs, w, c->pos, 1.5f, 5.0f, kind)) break;
        }
        return true;
    }
    return false;
}

void critters_spawn_initial(Critters *cs, const World *w, Vector3 center) {
    int spawned = 0;
    for (int i = 0; i < MAX_CRITTERS && spawned < TARGET_CRITTERS; i++) {
        if (spawn_one(cs, w, center, 5.0f, 36.0f, -1)) spawned++;
    }
}

/* Love mode: two adults of one kind close together produce a baby. */
static void try_breed(Critters *cs, int index, float dt) {
    Critter *c = &cs->items[index];
    if (c->love <= 0 || c->baby || !cs->ecs) return;
    for (int j = 0; j < MAX_CRITTERS; j++) {
        Critter *o = &cs->items[j];
        if (j == index || !o->active || o->dying > 0 || o->kind != c->kind || o->love <= 0 || o->baby) continue;
        float dx = o->pos.x - c->pos.x, dz = o->pos.z - c->pos.z;
        if (dx * dx + dz * dz > 2.25f) continue; /* steer towards the partner in the mind code */
        c->love = o->love = 0;
        c->breed_cd = o->breed_cd = CREATURE_BREED_COOLDOWN;
        Vector3 at = { (c->pos.x + o->pos.x) * .5f, fmaxf(c->pos.y, o->pos.y), (c->pos.z + o->pos.z) * .5f };
        Critter *baby = claim(cs, c->kind, at);
        if (baby) {
            baby->baby = true;
            baby->growth = 0;
            baby->timer = 1;
            baby->target_yaw = baby->yaw = rng_f(cs) * 2 * PI;
        }
        return;
    }
    (void)dt;
}

/* A creature that finished dying leaves its drops behind. */
static void release_corpse(Critters *cs, Critter *c) {
    if (!cs->drops) return;
    const CreatureDef *def = creature_def(c->kind);
    ItemId ids[2];
    int counts[2];
    int n = creature_roll_drops(def, &cs->rng, ids, counts, 2);
    for (int d = 0; d < n; d++) drops_spawn(cs->drops, c->pos, ids[d], counts[d]);
}

/* Steering towards a target: straight there when the way is walkable,
 * otherwise along an A* route (computed within the tick's budget). */
static void steer_toward(Critters *cs, CritterContext *cc, const AiGrid *g, Critter *c, Vector3 target, float speed,
                         float dt) {
    c->target_yaw = atan2f(target.x - c->pos.x, target.z - c->pos.z);
    c->speed = speed;
    if (!g || ai_line_walkable(g, c->pos, target)) {
        c->path_count = 0;
        return;
    }
    AiPoint here = ai_ground_cell(g, (int)floorf(c->pos.x), (int)floorf(c->pos.y), (int)floorf(c->pos.z));
    AiPoint there = ai_ground_cell(g, (int)floorf(target.x), (int)floorf(target.y), (int)floorf(target.z));
    c->path_timer -= dt;
    if (c->path_count == 0 || c->path_timer <= 0 ||
        (c->path_count > 0 && (c->path[c->path_count - 1].x != there.x || c->path[c->path_count - 1].z != there.z))) {
        if (cc->budget <= 0) { /* try again next tick */
            c->speed = 0;
            return;
        }
        cc->budget--;
        c->path_count = ai_find_path(g, here, there, AI_PATH_RADIUS, AI_PATH_BUDGET, c->path, AI_PATH_MAX);
        c->path_index = 0;
        c->path_timer = 1.5f + rng_f(cs);
        if (c->path_count == 0) {
            c->speed = 0;
            return;
        }
    }
    AiPoint wp = c->path[c->path_index];
    Vector3 at = { (float)wp.x + .5f, (float)wp.y, (float)wp.z + .5f };
    if (Vector3Distance(c->pos, at) < .7f && ++c->path_index >= c->path_count) {
        c->path_count = 0;
        c->speed = 0;
        return;
    }
    wp = c->path[c->path_index];
    c->target_yaw = atan2f((float)wp.x + .5f - c->pos.x, (float)wp.z + .5f - c->pos.z);
}

/* The cell one step ahead of a creature at chest height. */
static AiPoint cell_ahead(const Critter *c) {
    return (AiPoint){ (int)floorf(c->pos.x + sinf(c->yaw) * .9f), (int)floorf(c->pos.y + .5f),
                      (int)floorf(c->pos.z + cosf(c->yaw) * .9f) };
}

/* Nearest living adult creature of the same kind within `radius` blocks. */
static Critter *nearest_kin(Critters *cs, const Critter *c, float radius) {
    Critter *best = NULL;
    float best_d = radius * radius;
    for (int j = 0; j < MAX_CRITTERS; j++) {
        Critter *o = &cs->items[j];
        if (o == c || !o->active || o->dying > 0 || o->kind != c->kind || o->baby) continue;
        float d = Vector3DistanceSqr(o->pos, c->pos);
        if (d < best_d) best_d = d, best = o;
    }
    return best;
}

/* Mind system: needs, herding, steering and combat states. Runs at the fixed
 * tick after the physics pass; the velocities it sets move the bodies on the
 * following tick. */
void critters_tick(void *ctx, float dt) {
    CritterContext *cc = ctx;
    Critters *cs = cc->cs;
    Ecs *ecs = cs->ecs;
    Vector3 player_pos = cc->player;
    if (!ecs) return;
    cs->night = cc->night;
    int active = 0, wild = 0;
    for (int i = 0; i < MAX_CRITTERS; i++) {
        Critter *c = &cs->items[i];
        if (!c->active) {
            if (c->entity != ECS_NONE) {
                ecs_destroy(ecs, c->entity);
                c->entity = ECS_NONE;
            }
            continue;
        }
        if (!ecs_alive(ecs, c->entity)) {
            c->active = false;
            c->entity = ECS_NONE;
            continue;
        }
        int slot = ecs_slot(c->entity);
        EcsTransform *t = &ecs->transform[slot];
        Body *b = &ecs->body[slot];
        c->pos = t->pos;

        float dxp = c->pos.x - player_pos.x;
        float dzp = c->pos.z - player_pos.z;
        float dist2 = dxp * dxp + dzp * dzp;
        const CreatureDef *def = creature_def(c->kind);
        /* Tamed creatures stay with the player; wild ones beyond 64 blocks are
         * released (hostiles even at 48). */
        float despawn = def->temper == TEMPER_HOSTILE ? 48 : 64;
        if (!c->tamed && (dist2 > despawn * despawn || fabsf(c->pos.y - player_pos.y) > 48)) {
            c->active = false;
            continue;
        }
        active++;
        if (!c->tamed) wild++;
        if (c->health <= 0 && c->dying <= 0) c->health = critter_max_health(c->kind);
        if (c->dying > 0) {
            /* Dead creatures only finish their animation; they cannot act or be hit. */
            c->dying -= dt;
            b->vel = Vector3Scale(b->vel, .5f);
            rig_player_set(&c->player, &cs->rigs[c->kind], CRIG_DIE);
            c->next_state = -1;
            if (c->dying <= 0) {
                release_corpse(cs, c);
                c->active = false;
            }
            continue;
        }
        /* Growing up, breeding timers, products and tamed regeneration. */
        if (c->baby) {
            c->growth = creature_growth(c->growth * CREATURE_GROWTH_SECONDS + dt);
            if (c->growth >= 1) c->baby = false;
        }
        c->love = fmaxf(0, c->love - dt);
        c->breed_cd = fmaxf(0, c->breed_cd - dt);
        c->anger = fmaxf(0, c->anger - dt);
        c->flee = fmaxf(0, c->flee - dt);
        if (!c->baby && def->product_every > 0) {
            c->product -= dt;
            if (c->product <= 0) {
                c->product = (float)def->product_every;
                if (cs->drops) drops_spawn(cs->drops, c->pos, def->product, 1);
            }
        }
        if (c->tamed && c->health < def->health && (c->regen += dt) >= 2) {
            c->regen = 0;
            c->health = fminf(def->health, c->health + 1);
        }
        if (c->hurt > 0) c->hurt -= dt;
        /* Ailments tick on a half-second clock: burning and venom wound, frost slows. */
        if (c->burn > 0 || c->poison > 0) {
            c->phase += dt;
            if (c->phase > .5f) {
                c->phase = 0;
                c->health -= (c->burn > 0 ? 1.5f : 0) + (c->poison > 0 ? 1 : 0);
                if (c->health <= 0) {
                    c->active = false;
                    continue;
                }
            }
        }
        c->burn = fmaxf(0, c->burn - dt);
        c->poison = fmaxf(0, c->poison - dt);
        c->chill = fmaxf(0, c->chill - dt);
        if (c->stun > 0) c->stun -= dt;

        /* A wall stopped the last step: turn around soon. */
        if (c->speed > 0.01f && b->vel.x == 0 && b->vel.z == 0 && Vector3LengthSqr(c->knock) < .01f) {
            c->target_yaw = c->yaw + PI;
            if (c->timer > 0.5f) c->timer = 0.5f;
        }
        /* Needs: hunger leads passive adults to graze; diurnal kinds rest at night. */
        c->think -= dt;
        if (c->grazing > 0) {
            c->grazing -= dt;
            c->speed = 0;
            c->next_state = CRIG_ATTACK; /* head down, like a bite */
        } else if (def->temper == TEMPER_PASSIVE && !c->baby) {
            c->hunger = fminf(100, c->hunger + dt * 2);
            if (c->hunger > 60 && c->speed < .1f && c->love <= 0 && c->flee <= 0) {
                c->hunger = 0;
                c->grazing = 3;
            }
        }
        bool hostile = def->temper == TEMPER_HOSTILE || c->anger > 0;
        bool seen = hostile && cc->w && dist2 < 256 &&
                    ai_line_of_sight(&(AiGrid){ solid_op, (void *)(uintptr_t)cc->w },
                                     Vector3Add(c->pos, (Vector3){ 0, def->height * .8f, 0 }),
                                     Vector3Add(player_pos, (Vector3){ 0, 1.2f, 0 }));
        /* Wounded fighters back off for a while before returning. */
        if (hostile && seen && c->health < def->health * .3f && c->flee <= 0 && rng_f(cs) < dt * .5f) c->flee = 4;
        /* Anger spreads to nearby kin: a pack reacts together. */
        if (c->anger > 19.9f)
            for (int j = 0; j < MAX_CRITTERS; j++) {
                Critter *o = &cs->items[j];
                if (o != c && o->active && o->kind == c->kind && !o->tamed && Vector3DistanceSqr(o->pos, c->pos) < 144)
                    o->anger = fmaxf(o->anger, 15);
            }
        /* Drives, in order of priority. */
        AiGrid *g = cc->w ? &(AiGrid){ solid_op, (void *)(uintptr_t)cc->w } : NULL;
        bool resting = cc->night && def->times == SPAWN_DAY && !hostile && c->flee <= 0 && c->love <= 0;
        if (hostile && seen && dist2 < 256) {
            c->timer = 1;
            if (c->kind == CRE_BONE_ARCHER && dist2 > 16) {
                /* Archers keep their distance and shoot. */
                c->speed = 0;
                c->target_yaw = atan2f(-dxp, -dzp);
                c->shoot -= dt;
                if (c->shoot <= 0 && cs->projectiles) {
                    c->shoot = 2.2f;
                    Vector3 from = Vector3Add(c->pos, (Vector3){ 0, def->height * .8f, 0 });
                    Vector3 aim = Vector3Add(cc->player_head, (Vector3){ (rng_f(cs) - .5f) * .8f, (rng_f(cs) - .5f) * .4f, (rng_f(cs) - .5f) * .8f });
                    Vector3 dir = Vector3Subtract(aim, from);
                    /* Aim high by the distance the arrow drops on its way. */
                    float flight = Vector3Length(dir) / ARROW_SPEED;
                    float lead = .5f * PROJECTILE_GRAVITY * flight * flight;
                    if (projectiles_fire_hostile(cs->projectiles, from.x, from.y, from.z, dir.x, dir.y + lead, dir.z, ARROW_SPEED, 3))
                        c->next_state = CRIG_ATTACK;
                }
            } else {
                steer_toward(cs, cc, g, c, player_pos, def->run, dt);
                if (dist2 < 2.25f) c->next_state = CRIG_ATTACK;
            }
        } else if (c->flee > 0 && dist2 < 400) {
            c->timer = 1;
            c->target_yaw = atan2f(dxp, dzp);
            c->speed = def->run;
            c->path_count = 0;
        } else if (c->tamed && !c->sitting && (dist2 > 36 || (dist2 > 4 && !ai_line_walkable(g, c->pos, player_pos)))) {
            /* Follow the owner: from six blocks out, or closer when a wall
             * still separates them; teleport when left far behind. */
            c->timer = 1;
            steer_toward(cs, cc, g, c, player_pos, def->run, dt);
            if (dist2 > 1600) {
                critter_move(cs, c, (Vector3){ player_pos.x + 1.5f, player_pos.y, player_pos.z });
                c->pos = cs->ecs->transform[ecs_slot(c->entity)].pos;
            }
        } else if (c->love > 0) {
            /* Head for a partner in love. */
            Critter *partner = NULL;
            float best = 64;
            for (int j = 0; j < MAX_CRITTERS; j++) {
                Critter *o = &cs->items[j];
                if (j == i || !o->active || o->dying > 0 || o->kind != c->kind || o->love <= 0 || o->baby) continue;
                float dx = o->pos.x - c->pos.x, dz = o->pos.z - c->pos.z, d = dx * dx + dz * dz;
                if (d < best) best = d, partner = o;
            }
            if (partner) {
                c->timer = 1;
                if (best > 2.25f)
                    steer_toward(cs, cc, g, c, partner->pos, def->walk, dt);
                else
                    c->speed = 0;
            }
            try_breed(cs, i, dt);
        } else if (resting || c->grazing > 0) {
            c->speed = 0;
        } else if (!c->tamed && def->temper == TEMPER_PASSIVE && !c->baby && c->think <= 0) {
            /* Herds: keep within a few blocks of the nearest kin, but not on top of it. */
            c->think = .5f;
            Critter *kin = nearest_kin(cs, c, 12);
            c->speed = 0;
            if (kin) {
                float d = Vector3Distance(kin->pos, c->pos);
                if (d > 7)
                    steer_toward(cs, cc, g, c, kin->pos, def->walk, dt);
                else if (d < .9f)
                    c->target_yaw = atan2f(c->pos.x - kin->pos.x, c->pos.z - kin->pos.z), c->speed = def->walk;
                else
                    c->timer = .5f;
            }
        } else if (!c->tamed || !c->sitting) {
            c->timer -= dt;
            if (c->timer <= 0.0f) {
                if (rng_f(cs) < 0.3f) {
                    c->speed = 0.0f;
                    c->timer = 1.0f + rng_f(cs) * 2.5f;
                } else {
                    c->target_yaw = c->yaw + (rng_f(cs) - 0.5f) * 3.4f;
                    if (rng_f(cs) < 0.35f) c->target_yaw = rng_f(cs) * 2.0f * PI;
                    c->speed = def->walk * (0.9f + rng_f(cs) * 0.3f);
                    c->timer = 1.5f + rng_f(cs) * 3.0f;
                }
            }
        } else {
            c->speed = 0;
        }
        if (c->sitting || c->stun > 0) c->speed = 0;
        /* Pushed against an obstacle: open doors, smash wooden barriers
         * (hostiles only) and give up on a stale route. */
        if (c->speed > .1f && b->vel.x == 0 && b->vel.z == 0 && Vector3LengthSqr(c->knock) < .01f) {
            c->blocked += dt;
            if (cc->w && c->blocked > .5f) {
                AiPoint ahead = cell_ahead(c);
                BlockId block = world_block(cc->w, ahead.x, ahead.y, ahead.z);
                if (block_door(block) && cc->use && fmodf(c->blocked, .5f) < dt) cc->use(cc->use_ctx, ahead.x, ahead.y, ahead.z);
                else if (block && block_info(block).tool == TK_AXE && hostile && c->blocked > 3 && cc->smash) {
                    cc->smash(cc->smash_ctx, ahead.x, ahead.y, ahead.z);
                    c->blocked = 0;
                    c->next_state = CRIG_ATTACK;
                }
            }
            if (c->blocked > 2.5f) {
                c->blocked = 0;
                c->path_count = 0;
                c->target_yaw = c->yaw + PI * .5f;
            }
        } else {
            c->blocked = 0;
        }
        if (c->sitting || c->stun > 0) c->speed = 0;

        float diff = c->target_yaw - c->yaw;
        while (diff > PI) diff -= 2.0f * PI;
        while (diff < -PI) diff += 2.0f * PI;
        float turn = 3.2f * dt;
        if (diff > turn) diff = turn;
        else if (diff < -turn) diff = -turn;
        c->yaw += diff;

        /* Walking and knockback become the body velocity for the next tick. */
        float pace = c->chill > 0 ? .35f : c->baby ? .8f : 1;
        float speed = c->speed * pace;
        /* Pick the animation from the event of this tick or the pace. */
        int want = c->next_state;
        c->next_state = -1;
        if (want < 0) want = speed > def->walk * 1.3f ? CRIG_RUN : speed > .01f ? CRIG_WALK : CRIG_IDLE;
        if (cs->rigs[c->kind].loaded) rig_player_set(&c->player, &cs->rigs[c->kind], want);
        b->vel.x = sinf(c->yaw) * speed + c->knock.x;
        b->vel.z = cosf(c->yaw) * speed + c->knock.z;
        c->phase += speed * dt * 6.5f;
        c->knock = Vector3Scale(c->knock, fmaxf(0, 1 - 6 * dt));
    }

    cs->spawn_timer -= dt;
    if (cc->w && wild < TARGET_CRITTERS && cs->spawn_timer <= 0.0f) {
        cs->spawn_timer = 2.0f;
        spawn_one(cs, cc->w, player_pos, 14.0f, 36.0f, -1);
    }
}

bool critter_feed(Critters *cs, Critter *c, ItemId item, char *msg, size_t msg_size) {
    const CreatureDef *def = creature_def(c->kind);
    if (!c->active || c->dying > 0 || item == ITEM_NONE) return false;
    if (c->baby && item == def->breed_item) {
        c->growth = creature_growth(c->growth * CREATURE_GROWTH_SECONDS + 60);
        snprintf(msg, msg_size, "%s is growing up", def->name);
        return true;
    }
    switch (creature_feed_result(def, item, c->baby, c->love > 0, c->breed_cd, c->tamed)) {
    case FEED_TAME:
        if (rng_f(cs) * 100 < def->tame_chance) {
            c->tamed = true;
            c->sitting = false;
            c->anger = 0;
            snprintf(msg, msg_size, "%s is now tamed", def->name);
        } else {
            snprintf(msg, msg_size, "%s is not interested yet", def->name);
        }
        return true;
    case FEED_BREED:
        c->love = CREATURE_LOVE_SECONDS;
        snprintf(msg, msg_size, "%s is looking for a partner", def->name);
        return true;
    default:
        snprintf(msg, msg_size, "%s does not eat that", def->name);
        return false;
    }
}

bool critter_toggle_sit(Critter *c) {
    if (!c->tamed) return false;
    c->sitting = !c->sitting;
    return true;
}

const Critter *critters_threat(const Critters *cs, Vector3 pos, float radius) {
    const Critter *best = NULL;
    float best_d = radius * radius;
    for (int i = 0; i < MAX_CRITTERS; i++) {
        const Critter *c = &cs->items[i];
        if (!c->active || c->dying > 0 || c->tamed) continue;
        const CreatureDef *def = creature_def(c->kind);
        if (!(def->damage > 0) || (def->temper != TEMPER_HOSTILE && c->anger <= 0)) continue;
        float d = Vector3DistanceSqr(c->pos, pos);
        if (d < best_d) best_d = d, best = c;
    }
    return best;
}

int critters_collect(const Critters *cs, Vector3 player, int64_t origin_x, int64_t origin_y, int64_t origin_z,
                     CreatureRecord *out, int max) {
    int n = 0;
    for (int i = 0; i < MAX_CRITTERS && n < max; i++) {
        const Critter *c = &cs->items[i];
        if (!c->active || c->dying > 0) continue;
        /* Hostile wild creatures come back through the spawning rules. */
        if (!c->tamed && creature_def(c->kind)->temper == TEMPER_HOSTILE) continue;
        if (Vector3Distance(c->pos, player) > 64) continue;
        CreatureRecord *r = &out[n++];
        r->kind = c->kind;
        r->x = origin_x * 16 + c->pos.x;
        r->y = origin_y * 16 + c->pos.y;
        r->z = origin_z * 16 + c->pos.z;
        r->health = c->health;
        r->tamed = c->tamed;
        r->sitting = c->sitting;
        r->barding = c->barding;
        r->baby = c->baby;
        r->growth = c->growth;
    }
    return n;
}

int critters_restore(Critters *cs, const World *w, const CreatureRecord *in, int count, int64_t origin_x,
                     int64_t origin_y, int64_t origin_z) {
    int placed = 0;
    for (int i = 0; i < count && i < CREATURE_RECORD_MAX; i++) {
        const CreatureRecord *r = &in[i];
        if (r->kind < 0 || r->kind >= CREATURE_KINDS) continue;
        Vector3 pos = { (float)(r->x - origin_x * 16), (float)(r->y - origin_y * 16), (float)(r->z - origin_z * 16) };
        if (isnan(pos.x) || isnan(pos.y) || isnan(pos.z)) continue;
        /* Drop onto the ground if the saved spot is now in the air. */
        int top = world_top_solid_y(w, (int)floorf(pos.x), (int)floorf(pos.z));
        if (top != INT_MIN && pos.y > (float)(top + 1) + .5f) pos.y = (float)(top + 1);
        Critter *c = claim(cs, r->kind, pos);
        if (!c) break;
        c->pos = pos;
        c->yaw = c->target_yaw = 0;
        c->speed = 0;
        c->timer = 1;
        c->health = r->health > 0 && r->health <= critter_max_health(r->kind) ? r->health : critter_max_health(r->kind);
        c->tamed = r->tamed;
        c->sitting = r->sitting && r->tamed;
        c->barding = r->barding;
        c->baby = r->baby;
        c->growth = r->baby ? r->growth : 1;
        if (c->baby && c->growth >= 1) c->baby = false;
        placed++;
    }
    return placed;
}

void critters_render(Critters *cs, Camera3D camera, float dt) {
    if (!cs->ecs) return;
    for (int i = 0; i < MAX_CRITTERS; i++) {
        Critter *c = &cs->items[i];
        if (!c->active || !ecs_alive(cs->ecs, c->entity)) continue;
        Vector3 pos;
        ecs_render_pos(cs->ecs, c->entity, &pos);
        float bob = (c->speed > 0.01f) ? fabsf(sinf(c->phase)) * 0.045f : 0.0f;
        Color tint = c->hurt > 0 ? RED : c->burn > 0 ? ORANGE : c->poison > 0 ? (Color){ 120, 200, 60, 255 } : WHITE;
        if (cs->rigs[c->kind].loaded) {
            /* Rigged kinds: the model faces -Z, so it is turned half a turn
             * to head along the creature's yaw. Far away the card is drawn
             * and the animation is not advanced. Babies are drawn smaller. */
            Rig *rig = &cs->rigs[c->kind];
            float distance = Vector3Distance(camera.position, pos);
            RigLod lod = rig_lod(rig, distance);
            if (lod != RIG_FAR) rig_player_update(&c->player, rig, dt, lod == RIG_MID ? 1.f / 30 : 0);
            float scale = c->baby ? .5f + .5f * c->growth : 1;
            rig_draw(rig, &c->player, camera, pos, c->yaw + PI, scale, tint);
            continue;
        }
        if (c->kind == 2) {
            Vector3 p = pos;
            p.y += 2 + .5f * sinf(c->phase);
            DrawCube(p, .68f, .44f, .45f, SKYBLUE);
            for (int j = -1; j <= 1; j += 2)
                DrawCube((Vector3){ p.x + j * .54f, p.y + .13f * sinf(c->phase * 4), p.z }, .52f, .09f, .35f,
                         WHITE);
            continue;
        }
        if (c->kind == 3) {
            Vector3 p = pos;
            p.y += .55f + bob;
            DrawCube(p, .85f, .88f, .8f, (Color){ 60, 41, 61, 255 });
            for (int j = -1; j <= 1; j += 2) {
                DrawCube((Vector3){ p.x + j * .28f, p.y + .53f, p.z }, .2f, .4f, .18f, ORANGE);
                DrawCube((Vector3){ p.x + j * .21f, p.y + .1f, p.z }, .15f, .12f, .85f, RED);
            }
            continue;
        }
        Matrix rotation = MatrixRotateY(c->yaw);
        Matrix translation = MatrixTranslate(pos.x, pos.y + bob, pos.z);
        Matrix transform = MatrixMultiply(rotation, translation);
        const Material *mat = (c->kind == 0) ? &cs->mat_white : &cs->mat_pink;
        if (c->hurt > 0 || c->burn > 0 || c->poison > 0) {
            Vector3 p = pos;
            p.y += .4f;
            DrawCube(p, .7f, .8f, .95f, (Color){ tint.r, tint.g, tint.b, 90 });
        }
        DrawMesh(cs->body_mesh, *mat, transform);
        DrawMesh(cs->head_mesh, *mat, transform);
    }
}
