#include <limits.h>
#include "entity.h"
#include "mods.h"

#include "ecology.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "blocks.h"
#include "raymath.h"
#include "rlgl.h"

#define ARROW_SPEED 22.f /* archers' arrows, blocks per second */
#define ELITE_CHANCE .08f    /* share of wild hostiles that are elites */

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
    static char elite[48];
    if (c->elite) {
        snprintf(elite, sizeof elite, "Elite %s", creature_def(c->kind)->name);
        return elite;
    }
    return creature_def(c->kind)->name;
}

float critter_damage(const Critter *c) {
    return creature_def(c->kind)->damage * (c->elite ? 1.5f : 1);
}

bool critter_hurt_ex(Critter *c, float damage, bool critical, float knockback, float stun, int ailment, Vector3 from,
                     bool player) {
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
        /* Neutral kinds retaliate against the player when hurt; tame ones
         * never turn on their owner, passive ones run. Creatures fighting
         * each other (guards against raiders) take the blow without a
         * grudge against the player. */
        const CreatureDef *def = creature_def(c->kind);
        if (!player) {
            /* nothing more */
        } else if (def->temper != TEMPER_PASSIVE && !c->tamed)
            c->anger = 20;
        else if (def->temper == TEMPER_PASSIVE)
            c->flee = 6;
        if (c->tamed) c->sitting = false;
        return false;
    }
    /* The creature plays its death animation before it is removed. */
    c->dying = 1.2f;
    c->next_state = CRIG_DIE;
    return true;
}

/* Climbable cells for navigation and body physics: ladder-shaped blocks plus
 * vines, the two the player can climb. */
static bool ladder_op(void *ctx, int x, int y, int z) {
    const World *w = ctx;
    BlockId b = world_block(w, x, y, z);
    return block_is_ladder(b) || b == BLOCK_VINE;
}

bool critters_spot_dark(const World *w, int x, int y, int z) {
    if (!w) return true;
    for (int dy = 0; dy <= 4; dy++)
        for (int dz = -6; dz <= 6; dz++)
            for (int dx = -6; dx <= 6; dx++)
                if (block_is_emissive(world_block(w, x + dx, y + dy, z + dz))) return false;
    return true;
}

/* A burning block (lava, campfire) within `radius`; when found, the
 * direction from the fire to the creature is written into *away. */
static bool fire_near(const World *w, Vector3 pos, int radius, float *away_x, float *away_z) {
    if (!w) return false;
    int bx = (int)floorf(pos.x), by = (int)floorf(pos.y), bz = (int)floorf(pos.z);
    for (int dy = -1; dy <= 2; dy++)
        for (int dz = -radius; dz <= radius; dz++)
            for (int dx = -radius; dx <= radius; dx++) {
                BlockId b = world_block(w, bx + dx, by + dy, bz + dz);
                if (b == BLOCK_LAVA || b == BLOCK_CAMPFIRE) {
                    if (away_x) *away_x = -(float)dx;
                    if (away_z) *away_z = -(float)dz;
                    return true;
                }
            }
    return false;
}

/* Sky exposure: nothing solid above the cell within a few blocks. */
static bool sky_exposed(const World *w, int x, int y, int z) {
    for (int dy = 1; dy <= 6; dy++)
        if (block_is_solid(world_block(w, x, y + dy, z))) return false;
    return true;
}

static bool solid_op(void *ctx, int x, int y, int z) {
    return block_is_solid(world_block(ctx, x, y, z));
}
static int top_op(void *ctx, int x, int z) {
    return world_top_solid_y(ctx, x, z);
}
EcsWorldOps critters_world_ops(const World *w) {
    return (EcsWorldOps){ solid_op, top_op, ladder_op, (void *)(uintptr_t)w };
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
        snprintf(path, sizeof path, "%s", mods_asset_under(assets->root, "models/rigs/%s.glb", def->model));
        if (!rig_load(&cs->rigs[k], path, CRITTER_STATES)) continue;
        if (def->card) {
            snprintf(path, sizeof path, "%s", mods_asset_under(assets->root, "textures/entities/%s_card.png", def->card));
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

static bool is_npc(const Critter *c);

/* Population near the player, by kind and by temper. */
static void census(const Critters *cs, int *counts, int *tempers, int *wild) {
    if (wild) *wild = 0;
    for (int k = 0; k < CREATURE_KINDS; k++) counts[k] = 0;
    for (int t = 0; t < 3; t++) tempers[t] = 0;
    for (int i = 0; i < MAX_CRITTERS; i++) {
        const Critter *c = &cs->items[i];
        if (!c->active || c->dying > 0) continue;
        counts[c->kind]++;
        if (!is_npc(c)) tempers[creature_def(c->kind)->temper]++;
        if (!c->tamed && !is_npc(c) && wild) (*wild)++;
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
        /* Light-level rule: hostile kinds only appear in the dark. */
        if (force_kind < 0 && creature_def(kind)->temper == TEMPER_HOSTILE &&
            !critters_spot_dark(w, bx, top + 1, bz))
            continue;
        /* Tempered population limits apply to wild creatures only. */
        int temper = (int)creature_def(kind)->temper;
        int limit = temper == TEMPER_PASSIVE ? CAP_PASSIVE : temper == TEMPER_NEUTRAL ? CAP_NEUTRAL : CAP_HOSTILE;
        if (tempers[temper] >= limit || (force_kind < 0 && counts[kind] >= creature_def(kind)->cap)) return false;

        Critter *c = claim(cs, kind, (Vector3){ (float)bx + .5f, (float)(top + 1), (float)bz + .5f });
        if (!c) return false;
        /* Now and then a wild hostile is an elite: twice the health, half
         * again the damage, and it always leaves loot. */
        if (force_kind < 0 && creature_def(kind)->temper == TEMPER_HOSTILE && rng_f(cs) < ELITE_CHANCE) {
            c->elite = true;
            c->health = critter_max_health(kind) * 2;
            c->loot = true;
        }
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
    critters_villages(cs, w, center);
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
    /* Data packs may add loot to a kind. */
    const Mods *mods = mods_active();
    for (int i = 0; mods && i < mods->loot_count && n < 2; i++) {
        const LootRule *rule = &mods->loot[i];
        if (rule->kind != c->kind) continue;
        ids[n] = rule->item;
        counts[n] = rule->min + (int)(rng_next(cs) % (uint32_t)(rule->max - rule->min + 1));
        n++;
    }
    for (int d = 0; d < n; d++) {
        if (c->loot && rng_f(cs) < .5f && counts[d] < 255) counts[d]++;
        drops_spawn(cs->drops, c->pos, ids[d], counts[d]);
    }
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
    if (wp.x == (int)floorf(c->pos.x) && wp.z == (int)floorf(c->pos.z)) {
        /* A vertical ladder step: the climb drives the body, not the legs. */
        c->speed = 0;
        return;
    }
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

/* ------------------------------------------------------------------ */
/* NPCs: villagers and guards of the generated villages.               */

/* NPCs are exactly the villager and guard kinds; later kinds (bosses) are not. */
static bool is_npc(const Critter *c) { return c->kind >= CREATURE_NPC_FIRST && c->kind <= CREATURE_NPC_LAST; }

/* Centre of a world block in the world's local frame (feet at the block's floor). */
static Vector3 world_place(const World *w, Coord p) {
    return (Vector3){ (float)(p.x - w->origin.x * 16) + .5f, (float)(p.y - w->origin.y * 16),
                      (float)(p.z - w->origin.z * 16) + .5f };
}

void critter_assign(Critter *c, int profession, Coord home, Coord work) {
    c->profession = profession;
    c->home = home;
    c->work = work;
    c->goal = (Vector3){ 0 };
    c->think = 0;
}

const char *npc_name(const Critter *c, char *buf, size_t size) {
    static const char *names[] = { "Aldo", "Bryn", "Corin", "Dara", "Edda", "Falk", "Gilda", "Harl",
                                   "Ines", "Jora", "Kel",  "Lira", "Moss", "Nell", "Orin", "Pell" };
    static const char *jobs[] = { "farmer", "smith", "weaver" };
    if (!is_npc(c)) return critter_name(c);
    if (c->kind == CRE_GUARD) {
        snprintf(buf, size, "a guard");
        return buf;
    }
    uint64_t key = ((uint64_t)c->home.x * 31u + (uint64_t)c->home.z * 17u) ^ (uint64_t)c->home.y;
    int job = c->profession >= 0 && c->profession < NPC_PROFESSIONS ? c->profession : 0;
    snprintf(buf, size, "%s the %s", names[key % 16], jobs[job]);
    return buf;
}

Critter *critters_nearest(Critters *cs, Vector3 pos, float radius, int first_kind, int last_kind) {
    Critter *best = NULL;
    float best_d = radius * radius;
    for (int j = 0; j < MAX_CRITTERS; j++) {
        Critter *o = &cs->items[j];
        if (!o->active || o->dying > 0 || o->kind < first_kind || o->kind >= last_kind) continue;
        float d = Vector3DistanceSqr(o->pos, pos);
        if (d < best_d) best_d = d, best = o;
    }
    return best;
}

/* Nearest hostile creature within radius of c. */
static Critter *nearest_hostile(Critters *cs, const Critter *c, float radius) {
    Critter *best = NULL;
    float best_d = radius * radius;
    for (int j = 0; j < MAX_CRITTERS; j++) {
        Critter *o = &cs->items[j];
        if (o == c || !o->active || o->dying > 0 || creature_def(o->kind)->temper != TEMPER_HOSTILE) continue;
        float d = Vector3DistanceSqr(o->pos, c->pos);
        if (d < best_d) best_d = d, best = o;
    }
    return best;
}

/* The village anchor nearest to a world position, within radius blocks. */
static bool nearest_village(const World *w, int64_t wx, int64_t wz, float radius, int64_t *vx, int64_t *vz) {
    int64_t cx = floor_div(wx, 128), cz = floor_div(wz, 128);
    bool found = false;
    double best = (double)radius * radius;
    for (int dx = -1; dx <= 1; dx++)
        for (int dz = -1; dz <= 1; dz++) {
            int64_t ax, az;
            if (!village_cell(w->seed, (cx + dx) * 128, (cz + dz) * 128, &ax, &az)) continue;
            double d = (double)(ax - wx) * (ax - wx) + (double)(az - wz) * (az - wz);
            if (d < best) best = d, *vx = ax, *vz = az, found = true;
        }
    return found;
}

static bool npc_home_taken(const Critters *cs, Coord home) {
    for (int j = 0; j < MAX_CRITTERS; j++) {
        const Critter *o = &cs->items[j];
        if (o->active && is_npc(o) && coord_equal(o->home, home)) return true;
    }
    return false;
}

int critters_villages(Critters *cs, const World *w, Vector3 player) {
    if (!cs->ecs || !w) return 0;
    int64_t wx = w->origin.x * 16 + (int64_t)floorf(player.x), wz = w->origin.z * 16 + (int64_t)floorf(player.z);
    int64_t cx = floor_div(wx, 128), cz = floor_div(wz, 128);
    int placed = 0, npcs = 0;
    for (int j = 0; j < MAX_CRITTERS; j++) npcs += cs->items[j].active && is_npc(&cs->items[j]);
    for (int dx = -1; dx <= 1 && npcs < CAP_NPCS; dx++)
        for (int dz = -1; dz <= 1 && npcs < CAP_NPCS; dz++) {
            int64_t vx, vz;
            if (!village_cell(w->seed, (cx + dx) * 128, (cz + dz) * 128, &vx, &vz)) continue;
            /* A guard patrols between the village centre and the foot of the
             * watchtower (one cell beside its 3x3 column). */
            int64_t tx = vx + 10, tz = vz + 10;
            int tg = terrain_height(w, tx, tz);
            Coord centre = { vx, terrain_height(w, vx, vz) + 1, vz };
            Coord tower = tg > SEA_LEVEL + 1 ? (Coord){ tx - 1, tg + 1, tz + 2 } : centre;
            Vector3 c_at = world_place(w, centre);
            float reach = Vector2Distance((Vector2){ c_at.x, c_at.z }, (Vector2){ player.x, player.z });
            if (reach <= 56 && !npc_home_taken(cs, tower) &&
                world_block(w, (int)floorf(c_at.x), (int)floorf(c_at.y), (int)floorf(c_at.z)) == BLOCK_AIR) {
                Critter *guard = claim(cs, CRE_GUARD, c_at);
                if (guard) {
                    critter_assign(guard, 0, tower, centre);
                    guard->yaw = guard->target_yaw = rng_f(cs) * 2.0f * PI;
                    npcs++, placed++;
                }
            }
            /* Every hut with its market stall gets a villager of the stall's trade. */
            for (int i = 0; i < 3 && npcs < CAP_NPCS; i++) {
                Coord hut;
                if (!village_hut(w, vx, vz, i, &hut)) continue;
                Coord stall = { hut.x + 1, hut.y + 1, hut.z + 2 };
                Vector3 s_at = world_place(w, stall);
                float dist = Vector2Distance((Vector2){ s_at.x, s_at.z }, (Vector2){ player.x, player.z });
                if (dist > 56) continue;
                /* Only huts whose chunk is generated: the stall block exists. */
                if (world_block(w, (int)floorf(s_at.x), (int)floorf(s_at.y), (int)floorf(s_at.z)) != BLOCK_MARKET)
                    continue;
                Coord home = { hut.x + 2, hut.y + 1, hut.z + 2 };
                if (npc_home_taken(cs, home)) continue;
                Critter *v = claim(cs, CRE_VILLAGER, world_place(w, home));
                if (!v) return placed;
                critter_assign(v, i % NPC_PROFESSIONS, home, stall);
                v->yaw = v->target_yaw = rng_f(cs) * 2.0f * PI;
                v->timer = rng_f(cs) * 3;
                npcs++, placed++;
            }
        }
    return placed;
}

int critters_raid(Critters *cs, const World *w, Vector3 center) {
    if (!cs->ecs || !w) return 0;
    int64_t wx = w->origin.x * 16 + (int64_t)floorf(center.x), wz = w->origin.z * 16 + (int64_t)floorf(center.z);
    int64_t vx, vz;
    if (!nearest_village(w, wx, wz, 40, &vx, &vz)) return 0;
    int placed = 0, count = 2 + (int)(rng_next(cs) % 3);
    for (int i = 0; i < count; i++) {
        float ang = rng_f(cs) * 2.0f * PI, dist = 14 + rng_f(cs) * 6;
        int64_t bx = vx + (int64_t)(cosf(ang) * dist), bz = vz + (int64_t)(sinf(ang) * dist);
        Vector3 at = world_place(w, (Coord){ bx, terrain_height(w, bx, bz) + 1, bz });
        int top = world_top_solid_y(w, (int)floorf(at.x), (int)floorf(at.z));
        if (top == INT_MIN) continue; /* chunk not generated */
        at.y = (float)(top + 1);
        float roll = rng_f(cs);
        int kind = roll < .5f ? CRE_HOLLOW_STALKER : roll < .8f ? CRE_CAVE_CRAWLER : CRE_BONE_ARCHER;
        Critter *c = claim(cs, kind, at);
        if (!c) break;
        c->raid = true;
        c->yaw = c->target_yaw = ang;
        c->timer = 1;
        placed++;
    }
    return placed;
}

/* Guards within reach of a hurt villager turn on the attacker (the player). */
void critters_npc_hurt(Critters *cs, const Critter *victim) {
    for (int j = 0; j < MAX_CRITTERS; j++) {
        Critter *o = &cs->items[j];
        if (!o->active || o->dying > 0 || o->kind != CRE_GUARD) continue;
        if (Vector3DistanceSqr(o->pos, victim->pos) < 576) o->anger = 20;
    }
}

/* Minds of villagers and guards: places and schedules instead of needs. */
static void npc_mind(Critters *cs, CritterContext *cc, const AiGrid *g, Critter *c, const CreatureDef *def, float dt,
                     float dist2) {
    c->timer = 1;
    if (!cc->w) {
        c->speed = 0;
        return;
    }
    Vector3 home = world_place(cc->w, c->home), work = world_place(cc->w, c->work);
    if (Vector3LengthSqr(c->goal) == 0) c->goal = work;
    if (c->kind == CRE_GUARD) {
        /* Angry guards hunt the player; otherwise they fight nearby hostiles. */
        if (c->anger > 0 && dist2 < 400) {
            steer_toward(cs, cc, g, c, cc->player, def->run, dt);
            return;
        }
        Critter *foe = nearest_hostile(cs, c, 14);
        if (foe) {
            if (Vector3DistanceSqr(foe->pos, c->pos) > 2.9f) {
                steer_toward(cs, cc, g, c, foe->pos, def->run, dt);
            } else {
                c->speed = 0;
                c->target_yaw = atan2f(foe->pos.x - c->pos.x, foe->pos.z - c->pos.z);
                c->shoot -= dt;
                if (c->shoot <= 0) {
                    c->shoot = 1;
                    c->next_state = CRIG_ATTACK;
                    critter_hurt_ex(foe, def->damage, false, 2, .1f, AIL_NONE, c->pos, false);
                }
            }
            return;
        }
        /* Patrol: walk between the village centre and the watchtower, pausing
         * at each end (think: walking budget, then the pause). */
        c->think -= dt;
        if (Vector3DistanceSqr(c->pos, c->goal) < 2.25f) {
            c->speed = 0;
            if (c->think <= 0) {
                bool home_side = Vector3DistanceSqr(c->goal, home) <= Vector3DistanceSqr(c->goal, work);
                c->goal = home_side ? work : home;
                c->think = 12;
            }
        } else {
            if (c->think <= 0) c->think = 12;
            steer_toward(cs, cc, g, c, c->goal, def->walk, dt);
        }
        return;
    }
    /* Villagers: home at night or when raiders are about; by day they stroll
     * in front of their hut and now and then stand at their stall. */
    bool shelter = cc->night || nearest_hostile(cs, c, 10) != NULL;
    if (!shelter) {
        c->think -= dt;
        if (c->think <= 0 || Vector3DistanceSqr(c->pos, c->goal) < 1) {
            c->think = 4 + rng_f(cs) * 6;
            if (rng_f(cs) < .35f) {
                c->goal = home;
            } else {
                for (int tries = 0; tries < 8; tries++) {
                    int lx = (int)floorf(home.x) - 7 + (int)(rng_next(cs) % 11);
                    int lz = (int)floorf(home.z) - 8 + (int)(rng_next(cs) % 6);
                    AiPoint cell = ai_ground_cell(g, lx, (int)floorf(home.y) + 2, lz);
                    if (!g->solid(g->ctx, cell.x, cell.y - 1, cell.z)) continue; /* no ground within reach */
                    if (!ai_fits(g, cell.x, cell.y, cell.z, AI_BODY_HEIGHT) || fabsf((float)cell.y - home.y) > 3)
                        continue;
                    c->goal = (Vector3){ (float)cell.x + .5f, (float)cell.y, (float)cell.z + .5f };
                    break;
                }
            }
        }
    }
    Vector3 target = shelter ? home : c->goal;
    if (Vector3DistanceSqr(c->pos, target) < (shelter ? 2.25f : 1)) {
        c->speed = 0;
        c->path_count = 0;
        if (!shelter) c->target_yaw = atan2f(work.x - c->pos.x, work.z - c->pos.z); /* face the stall */
    } else {
        steer_toward(cs, cc, g, c, target, shelter ? def->run : def->walk, dt);
    }
}

/* Bosses: the Hollow Warden and the Aether Colossus wake in their arenas
 * when the player steps in. */
Critter *critters_spawn_boss(Critters *cs, Vector3 pos, Coord arena, int kind) {
    Critter *c = critters_place(cs, kind, pos);
    if (!c) return NULL;
    c->boss = true;
    c->arena = arena;
    c->think = 4; /* first ability a few seconds in */
    c->shoot = 3;
    cs->bosses_woken++;
    return c;
}

Critter *critters_bosses(Critters *cs, const World *w, Vector3 player) {
    if (!cs->ecs || !w) return NULL;
    Realm realm = realm_at(w->origin.y * 16 + (int64_t)floorf(player.y));
    if (realm != HOLLOW && realm != AETHER) return NULL;
    int64_t wx = w->origin.x * 16 + (int64_t)floorf(player.x), wz = w->origin.z * 16 + (int64_t)floorf(player.z);
    int64_t cx = floor_div(wx, 128), cz = floor_div(wz, 128);
    for (int dx = -1; dx <= 1; dx++)
        for (int dz = -1; dz <= 1; dz++) {
            int64_t ax, ay, az;
            bool arena = realm == HOLLOW ? warden_arena_at(w, (cx + dx) * 128, (cz + dz) * 128, &ax, &ay, &az)
                                         : colossus_arena_at(w, (cx + dx) * 128, (cz + dz) * 128, &ax, &ay, &az);
            if (!arena) continue;
            Vector3 at = world_place(w, (Coord){ ax, ay, az });
            if (Vector3Distance(at, player) > 14) continue;
            /* Only a generated arena (its dais top is in place) wakes its boss;
             * the dais block sits one above the arena's base layer. */
            BlockId dais = realm == HOLLOW ? BLOCK_RUNIC_STONE : BLOCK_CRYSTAL;
            if (world_block(w, (int)floorf(at.x), (int)floorf(at.y) + 1, (int)floorf(at.z)) != dais) continue;
            bool awake = false;
            for (int j = 0; j < MAX_CRITTERS && !awake; j++)
                awake = cs->items[j].active && cs->items[j].boss && coord_equal(cs->items[j].arena, (Coord){ ax, ay, az });
            if (awake) continue;
            at.y += 1; /* stand on the dais */
            return critters_spawn_boss(cs, at, (Coord){ ax, ay, az },
                                       realm == HOLLOW ? CRE_HOLLOW_WARDEN : CRE_AETHER_COLOSSUS);
        }
    return NULL;
}

const Critter *critters_boss(const Critters *cs, Vector3 pos, float radius) {
    const Critter *best = NULL;
    float best_d = radius * radius;
    for (int j = 0; j < MAX_CRITTERS; j++) {
        const Critter *o = &cs->items[j];
        if (!o->active || o->dying > 0 || !o->boss) continue;
        float d = Vector3DistanceSqr(o->pos, pos);
        if (d < best_d) best_d = d, best = o;
    }
    return best;
}

/* Boss abilities on a clock (`think`): a slam when the player is close,
 * volleys of arrows from the second phase, crawler summons from the second
 * phase too, and more speed as its health runs out. */
static void boss_abilities(Critters *cs, CritterContext *cc, Critter *c, const CreatureDef *def, float dt, float dist2) {
    float health = c->health / def->health;
    bool colossus = c->kind == CRE_AETHER_COLOSSUS;
    int phase = health > .6f ? 1 : health > .25f ? 2 : 3;
    c->speed *= 1 + .15f * (phase - 1);
    c->think -= dt;
    if (c->think > 0) return;
    c->think = 7 - phase; /* faster in later phases */
    if (phase >= 2 && cs->projectiles) {
        /* A volley: the Warden's arrows, or the Colossus's crystal shards. */
        for (int k = 0; k < (colossus ? 2 : 3); k++) {
            Vector3 from = Vector3Add(c->pos, (Vector3){ 0, def->height * .7f, 0 });
            Vector3 aim = Vector3Add(cc->player_head, (Vector3){ (k - 1) * 1.2f, .3f, (k - 1) * .6f });
            Vector3 dir = Vector3Subtract(aim, from);
            float flight = Vector3Length(dir) / ARROW_SPEED;
            float lead = .5f * PROJECTILE_GRAVITY * flight * flight;
            projectiles_fire_hostile(cs->projectiles, from.x, from.y, from.z, dir.x, dir.y + lead, dir.z, ARROW_SPEED, 4);
        }
        c->next_state = CRIG_ATTACK;
    }
    if (phase >= 2 && !colossus) { /* the Warden calls its crawlers */
        /* Summon two crawlers, up to four at a time. */
        int minions = 0;
        for (int j = 0; j < MAX_CRITTERS; j++)
            minions += cs->items[j].active && cs->items[j].kind == CRE_CAVE_CRAWLER && !cs->items[j].raid &&
                       Vector3DistanceSqr(cs->items[j].pos, c->pos) < 144;
        for (int k = 0; k < 2 && minions < 4; k++, minions++) {
            Vector3 at = Vector3Add(c->pos, (Vector3){ k ? 2.5f : -2.5f, 0, k ? 1.5f : -1.5f });
            AiPoint ground = ai_ground_cell(&(AiGrid){ solid_op, ladder_op, (void *)(uintptr_t)cc->w }, (int)floorf(at.x), (int)floorf(at.y) + 1,
                                            (int)floorf(at.z));
            if (!claim(cs, CRE_CAVE_CRAWLER, (Vector3){ (float)ground.x + .5f, (float)ground.y, (float)ground.z + .5f })) break;
        }
    }
    if (dist2 < (colossus ? 25 : 16) && cc->smite) {
        /* Slam: everyone on the ground around the boss is thrown and hurt;
         * the Colossus's reach is wider. */
        c->next_state = CRIG_ATTACK;
        cc->smite(cc->smite_ctx, c->pos.x, c->pos.y, c->pos.z, colossus ? 5 : 4, def->damage);
    }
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
        if (c->raid && !cc->night) {
            c->active = false; /* raiders leave at first light */
            continue;
        }
        float despawn = c->boss ? 96 : c->raid ? 80 : def->temper == TEMPER_HOSTILE ? 48 : 64;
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
        c->fire_flee = fmaxf(0, c->fire_flee - dt);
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
        /* Needs: hunger leads passive adults to graze; diurnal kinds rest at
         * night. Passive kinds flee burning blocks and, in rain or snow,
         * walk away from the open sky. */
        c->think -= dt;
        if (c->grazing > 0) {
            c->grazing -= dt;
            c->speed = 0;
            c->next_state = CRIG_ATTACK; /* head down, like a bite */
        } else if (def->temper == TEMPER_PASSIVE && !c->baby && !is_npc(c)) {
            int bx = (int)floorf(c->pos.x), by = (int)floorf(c->pos.y), bz = (int)floorf(c->pos.z);
            float ax, az;
            if (cc->w && fire_near(cc->w, c->pos, 4, &ax, &az)) {
                if (c->fire_flee <= 0) c->target_yaw = atan2f(ax, az) + rng_f(cs) * .6f - .3f;
                c->fire_flee = 2; /* panic away from the flames */
            } else if (cc->w && cc->storm && c->think <= 0) {
                c->think = 1; /* look for cover about once a second */
                if (sky_exposed(cc->w, bx, by, bz)) {
                    /* Walk to the nearest covered, standable neighbour cell. */
                    int best_dx = 0, best_dz = 0;
                    float best_d = 25;
                    for (int dz = -4; dz <= 4; dz++)
                        for (int dx = -4; dx <= 4; dx++) {
                            float d = (float)(dx * dx + dz * dz);
                            if (d >= best_d || d < 1) continue;
                            if (sky_exposed(cc->w, bx + dx, by, bz + dz)) continue;
                            if (world_block(cc->w, bx + dx, by, bz + dz) != BLOCK_AIR) continue;
                            if (world_block(cc->w, bx + dx, by + 1, bz + dz) != BLOCK_AIR) continue;
                            best_d = d, best_dx = dx, best_dz = dz;
                        }
                    if (best_d < 25) {
                        c->target_yaw = atan2f((float)best_dx, (float)best_dz);
                        c->speed = def->walk;
                        c->timer = 1.5f; /* the trek outranks the wander drive */
                        c->next_state = CRIG_WALK;
                    }
                } else {
                    c->speed = 0; /* under cover: wait it out */
                    c->timer = fmaxf(c->timer, 1.0f);
                }
            }
            c->hunger = fminf(100, c->hunger + dt * 2);
            if (c->hunger > 60 && c->speed < .1f && c->love <= 0 && c->flee <= 0) {
                c->hunger = 0;
                c->grazing = 3;
            }
        }
        bool hostile = def->temper == TEMPER_HOSTILE || c->anger > 0;
        /* Melee hostiles go for a villager or guard that is closer than the
         * player (raids); archers always shoot at the player. */
        Critter *foe_npc = NULL;
        if (hostile && c->kind != CRE_BONE_ARCHER) foe_npc = critters_nearest(cs, c->pos, 12, CREATURE_NPC_FIRST, CREATURE_NPC_LAST + 1);
        if (foe_npc && Vector3DistanceSqr(foe_npc->pos, c->pos) > dist2) foe_npc = NULL;
        Vector3 foe = foe_npc ? foe_npc->pos : player_pos;
        float foe_dist2 = foe_npc ? Vector3DistanceSqr(foe_npc->pos, c->pos) : dist2;
        bool seen = hostile && cc->w && foe_dist2 < 256 &&
                    ai_line_of_sight(&(AiGrid){ solid_op, ladder_op, (void *)(uintptr_t)cc->w },
                                     Vector3Add(c->pos, (Vector3){ 0, def->height * .8f, 0 }),
                                     Vector3Add(foe, (Vector3){ 0, 1.2f, 0 }));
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
        AiGrid *g = cc->w ? &(AiGrid){ solid_op, ladder_op, (void *)(uintptr_t)cc->w } : NULL;
        bool resting = cc->night && def->times == SPAWN_DAY && !hostile && c->flee <= 0 && c->love <= 0;
        if (hostile && seen && foe_dist2 < 256) {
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
                steer_toward(cs, cc, g, c, foe, def->run, dt);
                if (c->boss) boss_abilities(cs, cc, c, def, dt, dist2);
                if (foe_dist2 < 2.25f) {
                    c->next_state = CRIG_ATTACK;
                    /* Strikes on villagers and guards land here; the player's
                     * contact damage is applied by the game. */
                    if (foe_npc && (c->shoot -= dt) <= 0) {
                        c->shoot = 1;
                        critter_hurt_ex(foe_npc, def->damage, false, 2, .1f, AIL_NONE, c->pos, false);
                    }
                }
            }
        } else if (c->fire_flee > 0) {
            c->timer = 1;
            c->speed = def->run; /* away from the fire, on the panic heading */
            c->path_count = 0;
        } else if (is_npc(c) && c->flee <= 0) {
            npc_mind(cs, cc, g, c, def, dt, dist2);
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
        /* Keep the heading in [-PI, PI] so years of turning stay precise. */
        if (c->yaw > PI) c->yaw -= 2.0f * PI;
        else if (c->yaw < -PI) c->yaw += 2.0f * PI;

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
        /* Ladders: a waypoint straight up or down the shaft becomes vertical
         * speed; a body in a ladder cell without one holds its level. */
        if (cc->w) {
            int lx = (int)floorf(c->pos.x), lz = (int)floorf(c->pos.z);
            if (ladder_op((void *)(uintptr_t)cc->w, lx, (int)floorf(c->pos.y + .2f), lz) ||
                ladder_op((void *)(uintptr_t)cc->w, lx, (int)floorf(c->pos.y + 1.1f), lz)) {
                float climb_to = 0;
                if (c->path_count > 0) {
                    AiPoint wp = c->path[c->path_index < c->path_count ? c->path_index : c->path_count - 1];
                    if (wp.x == lx && wp.z == lz) climb_to = (float)wp.y - c->pos.y;
                }
                b->vel.y = climb_to > .3f ? 2.4f : climb_to < -.3f ? -2.4f : 0;
            }
        }
        c->phase += speed * dt * 6.5f;
        c->knock = Vector3Scale(c->knock, fmaxf(0, 1 - 6 * dt));
    }

    cs->spawn_timer -= dt;
    if (cc->w && wild < TARGET_CRITTERS && cs->spawn_timer <= 0.0f) {
        cs->spawn_timer = 2.0f;
        spawn_one(cs, cc->w, player_pos, 14.0f, 36.0f, -1);
    }
    /* Villages near the player keep their NPCs; once a night, a village
     * within reach may be raided (the game reports cs->raids changing). */
    if (cc->w) {
        cs->village_timer -= dt;
        if (cs->village_timer <= 0) {
            cs->village_timer = 4;
            critters_villages(cs, cc->w, player_pos);
            critters_bosses(cs, cc->w, player_pos);
        }
        if (cc->clock < 12) cs->raid_rolled = false;
        if (cc->night && !cs->raid_rolled && cc->clock >= 20 && cc->clock < 22) {
            cs->raid_rolled = true;
            if (rng_f(cs) < RAID_CHANCE && critters_raid(cs, cc->w, player_pos) > 0) cs->raids++;
        }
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
        /* Hostile wild creatures come back through the spawning rules; NPCs
         * have their own records. */
        if (!c->tamed && creature_def(c->kind)->temper == TEMPER_HOSTILE) continue;
        if (is_npc(c)) continue;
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

int npcs_collect(const Critters *cs, Vector3 player, int64_t origin_x, int64_t origin_y, int64_t origin_z,
                 NpcRecord *out, int max) {
    int n = 0;
    for (int i = 0; i < MAX_CRITTERS && n < max; i++) {
        const Critter *c = &cs->items[i];
        if (!c->active || c->dying > 0 || !is_npc(c)) continue;
        if (Vector3Distance(c->pos, player) > 64) continue;
        NpcRecord *r = &out[n++];
        r->kind = c->kind;
        r->profession = c->profession;
        r->x = origin_x * 16 + c->pos.x;
        r->y = origin_y * 16 + c->pos.y;
        r->z = origin_z * 16 + c->pos.z;
        r->health = c->health;
        r->home_x = c->home.x, r->home_y = c->home.y, r->home_z = c->home.z;
        r->work_x = c->work.x, r->work_y = c->work.y, r->work_z = c->work.z;
    }
    return n;
}

int npcs_restore(Critters *cs, const World *w, const NpcRecord *in, int count, int64_t origin_x, int64_t origin_y,
                 int64_t origin_z) {
    int placed = 0;
    for (int i = 0; i < count && i < NPC_RECORD_MAX; i++) {
        const NpcRecord *r = &in[i];
        if (r->kind != CRE_VILLAGER && r->kind != CRE_GUARD) continue;
        Vector3 pos = { (float)(r->x - origin_x * 16), (float)(r->y - origin_y * 16), (float)(r->z - origin_z * 16) };
        if (isnan(pos.x) || isnan(pos.y) || isnan(pos.z)) continue;
        int top = world_top_solid_y(w, (int)floorf(pos.x), (int)floorf(pos.z));
        if (top != INT_MIN && pos.y > (float)(top + 1) + .5f) pos.y = (float)(top + 1);
        Critter *c = claim(cs, r->kind, pos);
        if (!c) break;
        c->pos = pos;
        c->yaw = c->target_yaw = 0;
        c->speed = 0;
        critter_assign(c, r->profession, (Coord){ r->home_x, r->home_y, r->home_z }, (Coord){ r->work_x, r->work_y, r->work_z });
        c->health = r->health > 0 && r->health <= critter_max_health(r->kind) ? r->health : critter_max_health(r->kind);
        placed++;
    }
    return placed;
}

bool critter_hurt(Critter *c, float damage, bool critical, float knockback, float stun, int ailment, Vector3 from) {
    return critter_hurt_ex(c, damage, critical, knockback, stun, ailment, from, true);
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
            float scale = (c->baby ? .5f + .5f * c->growth : 1) * (c->elite ? 1.25f : 1);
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
