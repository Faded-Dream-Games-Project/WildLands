#include <limits.h>
#include "entity.h"
#include "ecology.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "blocks.h"
#include "raymath.h"
#include "rlgl.h"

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
    return kind == 3 ? 30 : kind == 2 ? 16 : 20;
}

bool critter_hurt(Critter *c, float damage, bool critical, float knockback, float stun, int ailment, Vector3 from) {
    if (!c->active || (!(damage > 0) && !(knockback > 0))) return false;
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
    if (c->health <= 0) {
        c->active = false;
        return true;
    }
    return false;
}

void critters_init(Critters *cs, const Assets *assets) {
    memset(cs, 0, sizeof(*cs));
    cs->rng = 0x9e3779b9u;
    cs->spawn_timer = 1.0f;

    Rectangle body_rect = { 0.0f, 0.0f, 0.5f, 1.0f };
    Rectangle face_rect = { 0.5f, 0.0f, 0.5f, 1.0f };
    cs->body_mesh = make_box_mesh(-0.28f, 0.02f, -0.43f, 0.28f, 0.52f, 0.43f, body_rect, body_rect);
    cs->head_mesh = make_box_mesh(-0.21f, 0.30f, 0.29f, 0.21f, 0.72f, 0.71f, body_rect, face_rect);

    cs->mat_white = LoadMaterialDefault();
    cs->mat_white.maps[MATERIAL_MAP_DIFFUSE].texture = assets->critter_white;
    cs->mat_pink = LoadMaterialDefault();
    cs->mat_pink.maps[MATERIAL_MAP_DIFFUSE].texture = assets->critter_pink;
}

static void release_critter_material(Material *mat) {
    /* The textures belong to Assets; keep them alive when switching worlds. */
    if (mat->maps != NULL && mat->maps[MATERIAL_MAP_DIFFUSE].texture.id != 0) {
        mat->maps[MATERIAL_MAP_DIFFUSE].texture.id = rlGetTextureIdDefault();
    }
    UnloadMaterial(*mat);
    memset(mat, 0, sizeof(*mat));
}

void critters_shutdown(Critters *cs) {
    if (cs->body_mesh.vertexCount > 0) UnloadMesh(cs->body_mesh);
    if (cs->head_mesh.vertexCount > 0) UnloadMesh(cs->head_mesh);
    release_critter_material(&cs->mat_white);
    release_critter_material(&cs->mat_pink);
    memset(cs, 0, sizeof(*cs));
}

static bool spawn_one(Critters *cs, const World *w, Vector3 center, float min_r, float max_r) {
    if (!w->classic && realm_at(w->origin.y * 16) == BEYOND) return false;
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

        for (int i = 0; i < MAX_CRITTERS; i++) {
            if (cs->items[i].active) continue;
            Critter *c = &cs->items[i];
            memset(c, 0, sizeof(*c));
            c->active = true;
            c->pos.x = (float)bx + 0.5f;
            c->pos.y = (float)(top + 1);
            c->pos.z = (float)bz + 0.5f;
            c->yaw = rng_f(cs) * 2.0f * PI;
            c->target_yaw = c->yaw;
            c->timer = rng_f(cs) * 2.0f;
            c->speed = 0.0f;
            c->kind = (int)(rng_next(cs) & 1u);
            if (!w->classic) {
                Realm r = realm_at(w->origin.y * 16);
                if (r == AETHER) c->kind = 2;
                if (r == HOLLOW) c->kind = 3;
            }
            c->health = critter_max_health(c->kind);
            return true;
        }
        return false;
    }
    return false;
}

void critters_spawn_initial(Critters *cs, const World *w, Vector3 center) {
    int spawned = 0;
    for (int i = 0; i < MAX_CRITTERS && spawned < TARGET_CRITTERS; i++) {
        if (spawn_one(cs, w, center, 5.0f, 36.0f)) spawned++;
    }
}

void critters_update(Critters *cs, const World *w, Vector3 player_pos, float dt) {
    int active = 0;
    for (int i = 0; i < MAX_CRITTERS; i++) {
        Critter *c = &cs->items[i];
        if (!c->active) continue;

        float dxp = c->pos.x - player_pos.x;
        float dzp = c->pos.z - player_pos.z;
        if (dxp * dxp + dzp * dzp > 64.0f * 64.0f || fabsf(c->pos.y - player_pos.y) > 48) {
            c->active = false;
            continue;
        }
        active++;
        if (c->health <= 0) c->health = critter_max_health(c->kind);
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
        if (c->stun > 0) {
            c->stun -= dt;
            c->speed = 0;
        }
        /* Knockback slides the creature and fades. */
        if (Vector3LengthSqr(c->knock) > .01f) {
            Vector3 step = Vector3Scale(c->knock, dt);
            int kx = (int)floorf(c->pos.x + step.x), kz = (int)floorf(c->pos.z + step.z);
            int top = world_top_solid_y(w, kx, kz);
            bool free = top == INT_MIN || (!block_is_solid(world_block(w, kx, (int)floorf(c->pos.y + .5f), kz)) &&
                                           fabsf(top + 1 - c->pos.y) < 1.5f);
            if (free) {
                c->pos.x += step.x;
                c->pos.z += step.z;
                if (top != INT_MIN) c->pos.y = (float)(top + 1);
            }
            c->knock = Vector3Scale(c->knock, fmaxf(0, 1 - 6 * dt));
        }

        if (c->kind == 3 && c->stun <= 0 && dxp * dxp + dzp * dzp < 225) {
            c->timer = 1;
            c->target_yaw = atan2f(-dxp, -dzp);
            c->speed = 2.6f;
        }
        c->timer -= dt;
        if (c->timer <= 0.0f) {
            if (rng_f(cs) < 0.3f) {
                c->speed = 0.0f;
                c->timer = 1.0f + rng_f(cs) * 2.5f;
            } else {
                c->target_yaw = c->yaw + (rng_f(cs) - 0.5f) * 3.4f;
                if (rng_f(cs) < 0.35f) c->target_yaw = rng_f(cs) * 2.0f * PI;
                c->speed = 0.9f + rng_f(cs) * 0.9f;
                c->timer = 1.5f + rng_f(cs) * 3.0f;
            }
        }

        float diff = c->target_yaw - c->yaw;
        while (diff > PI) diff -= 2.0f * PI;
        while (diff < -PI) diff += 2.0f * PI;
        float turn = 3.2f * dt;
        if (diff > turn) diff = turn;
        else if (diff < -turn) diff = -turn;
        c->yaw += diff;

        float pace = c->chill > 0 ? .35f : 1;
        if (c->speed > 0.01f) {
            float nx = c->pos.x + sinf(c->yaw) * c->speed * pace * dt;
            float nz = c->pos.z + cosf(c->yaw) * c->speed * pace * dt;
            int bx = (int)floorf(nx);
            int bz = (int)floorf(nz);
            int top = world_top_solid_y(w, bx, bz);
            bool moved = false;
            if (top != INT_MIN) {
                BlockId above = world_block(w, bx, top + 1, bz);
                float ny = (float)(top + 1);
                if (above != BLOCK_WATER && fabsf(ny - c->pos.y) <= 1.05f) {
                    c->pos.x = nx;
                    c->pos.z = nz;
                    c->pos.y = ny;
                    c->phase += c->speed * dt * 6.5f;
                    moved = true;
                }
            }
            if (!moved) {
                c->target_yaw = c->yaw + PI;
                if (c->timer > 0.5f) c->timer = 0.5f;
            }
        }
    }

    cs->spawn_timer -= dt;
    if (active < TARGET_CRITTERS && cs->spawn_timer <= 0.0f) {
        cs->spawn_timer = 2.0f;
        spawn_one(cs, w, player_pos, 14.0f, 36.0f);
    }
}

void critters_render(const Critters *cs) {
    for (int i = 0; i < MAX_CRITTERS; i++) {
        const Critter *c = &cs->items[i];
        if (!c->active) continue;
        float bob = (c->speed > 0.01f) ? fabsf(sinf(c->phase)) * 0.045f : 0.0f;
        if (c->kind == 2) {
            Vector3 p = c->pos;
            p.y += 2 + .5f * sinf(c->phase);
            DrawCube(p, .68f, .44f, .45f, SKYBLUE);
            for (int j = -1; j <= 1; j += 2)
                DrawCube((Vector3){ p.x + j * .54f, p.y + .13f * sinf(c->phase * 4), p.z }, .52f, .09f, .35f,
                         WHITE);
            continue;
        }
        if (c->kind == 3) {
            Vector3 p = c->pos;
            p.y += .55f + bob;
            DrawCube(p, .85f, .88f, .8f, (Color){ 60, 41, 61, 255 });
            for (int j = -1; j <= 1; j += 2) {
                DrawCube((Vector3){ p.x + j * .28f, p.y + .53f, p.z }, .2f, .4f, .18f, ORANGE);
                DrawCube((Vector3){ p.x + j * .21f, p.y + .1f, p.z }, .15f, .12f, .85f, RED);
            }
            continue;
        }
        Matrix rotation = MatrixRotateY(c->yaw);
        Matrix translation = MatrixTranslate(c->pos.x, c->pos.y + bob, c->pos.z);
        Matrix transform = MatrixMultiply(rotation, translation);
        const Material *mat = (c->kind == 0) ? &cs->mat_white : &cs->mat_pink;
        if (c->hurt > 0 || c->burn > 0 || c->poison > 0) {
            Color tint = c->hurt > 0 ? RED : c->burn > 0 ? ORANGE : (Color){ 120, 200, 60, 255 };
            Vector3 size = { .7f, .8f, .95f };
            Vector3 p = c->pos;
            p.y += .4f;
            DrawCube(p, size.x, size.y, size.z, (Color){ tint.r, tint.g, tint.b, 90 });
        }
        DrawMesh(cs->body_mesh, *mat, transform);
        DrawMesh(cs->head_mesh, *mat, transform);
    }
}
