#include "drops.h"
#include "audio.h"

#include <math.h>
#include <string.h>

static uint32_t drop_rand(ItemDrops *d) {
    d->rng = d->rng * 1664525u + 1013904223u;
    return d->rng >> 8;
}

void drops_init(ItemDrops *d, Ecs *ecs) {
    if (!d) return;
    Ecs *store = ecs ? ecs : d->ecs;
    for (int i = 0; i < MAX_ITEM_DROPS; i++)
        if (d->items[i].active) drops_remove(d, d->items + i);
    memset(d, 0, sizeof(*d));
    d->rng = 0xC0FFEEu;
    d->ecs = store;
    for (int i = 0; i < MAX_ITEM_DROPS; i++) d->items[i].entity = ECS_NONE;
}

void drops_remove(ItemDrops *d, ItemDropEntity *e) {
    if (d->ecs) ecs_destroy(d->ecs, e->entity);
    e->active = false;
    e->entity = ECS_NONE;
}

int drops_count(const ItemDrops *d) {
    int n = 0;
    for (int i = 0; i < MAX_ITEM_DROPS; i++) n += d->items[i].active != 0;
    return n;
}

void drops_spawn(ItemDrops *d, Vector3 pos, ItemId id, int count) {
    if (!d || id == ITEM_NONE || count <= 0) return;
    int max = item_max_stack(id);
    if (max <= 0) max = 1;
    while (count > 0) {
        int n = count > max ? max : count;
        if (!drops_stack(d, pos, stack_make(id, n))) return;
        count -= n;
    }
}

bool drops_stack(ItemDrops *d, Vector3 pos, ItemStack stack) {
    if (!d || !d->ecs) return false;
    int slot = -1;
    for (int i = 0; i < MAX_ITEM_DROPS; i++) {
        if (!d->items[i].active) {
            slot = i;
            break;
        }
    }
    if (slot < 0) return false;
    Entity e = ecs_create(d->ecs);
    if (e == ECS_NONE) return false;
    ItemDropEntity *drop = &d->items[slot];
    memset(drop, 0, sizeof(*drop));
    drop->active = true;
    drop->entity = e;
    drop->id = stack.id;
    drop->count = stack.count;
    drop->wear = stack.wear;
    drop->mods = stack.mods;
    drop->tag = stack.tag;
    drop->pos = pos;
    float ang = (float)(drop_rand(d) % 628) / 100.0f;
    drop->vel.x = cosf(ang) * 0.9f;
    drop->vel.z = sinf(ang) * 0.9f;
    drop->vel.y = 2.4f;
    drop->phase = (float)(drop_rand(d) % 628) / 100.0f;
    /* The body does the falling; the stack only records what is on the ground. */
    ecs_add(d->ecs, e, COMP_BODY);
    int s = ecs_slot(e);
    d->ecs->transform[s].pos = pos;
    d->ecs->transform[s].prev = pos;
    d->ecs->body[s] = (Body){ .vel = drop->vel, .width = .25f, .height = .25f, .gravity = 18, .shape = BODY_ITEM };
    return true;
}

void drops_tick(void *ctx, float dt) {
    DropsContext *dc = ctx;
    ItemDrops *d = dc->drops;
    Ecs *ecs = d->ecs;
    if (!ecs) return;
    Vector3 center = { dc->player_pos.x, dc->player_pos.y + 0.9f, dc->player_pos.z };
    for (int i = 0; i < MAX_ITEM_DROPS; i++) {
        ItemDropEntity *e = &d->items[i];
        if (!e->active) continue;
        if (!ecs_alive(ecs, e->entity)) {
            e->active = false;
            e->entity = ECS_NONE;
            continue;
        }
        int slot = ecs_slot(e->entity);
        EcsTransform *t = &ecs->transform[slot];
        Body *b = &ecs->body[slot];
        e->pos = t->pos;
        e->vel = b->vel;
        e->age += dt;
        if (e->age > 300) {
            drops_remove(d, e);
            continue;
        }
        if (fabsf(e->pos.y - center.y) > 48 || fabsf(e->pos.x - center.x) > 48 ||
            fabsf(e->pos.z - center.z) > 48) {
            b->vel.x = b->vel.z = 0;
            continue;
        }

        /* Fresh drops bounce clear of the player; after that they are pulled in. */
        if (e->age < 0.25f || !dc->inv) continue;
        float dx = center.x - e->pos.x;
        float dy = center.y - e->pos.y;
        float dz = center.z - e->pos.z;
        float dist2 = dx * dx + dy * dy + dz * dz;
        if (dist2 < 2.25f * 2.25f) {
            float dist = sqrtf(dist2);
            if (dist > 0.001f) {
                b->vel.x = dx / dist * 6;
                b->vel.y = dy / dist * 6;
                b->vel.z = dz / dist * 6;
            }
        }
        if (dist2 < 1.0f) {
            int before = e->count;
            int left = inventory_add_stack(dc->inv, (ItemStack){ e->id, e->count, e->wear, e->mods, e->tag });
            int taken = before - (left < 0 ? 0 : left);
            if (dc->audio && taken > 0) audio_play(dc->audio, SFX_PICKUP, .5f);
            if (dc->progress && taken > 0) {
                progress_add(dc->progress, STAT_ITEMS_PICKED_UP, (uint64_t)taken);
                if (e->id == BLOCK_LOG) progress_add(dc->progress, STAT_LOGS_COLLECTED, (uint64_t)taken);
            }
            if (left <= 0) {
                drops_remove(d, e);
            } else {
                e->count = (uint16_t)left;
            }
        }
    }
}

void drops_render(const ItemDrops *d, const Assets *assets, Camera3D camera) {
    if (!d || !assets) return;
    float block_tw = (float)assets->atlas.width / ATLAS_COLS;
    float block_th = (float)assets->atlas.height / ATLAS_ROWS;
    float item_tw = (float)assets->item_atlas.width / ITEM_ATLAS_COLS;
    float item_th = (float)assets->item_atlas.height / ITEM_ATLAS_ROWS;

    BeginBlendMode(BLEND_ALPHA);
    for (int i = 0; i < MAX_ITEM_DROPS; i++) {
        const ItemDropEntity *e = &d->items[i];
        if (!e->active) continue;
        Vector3 p = e->pos;
        if (d->ecs) ecs_render_pos(d->ecs, e->entity, &p);
        p.y += sinf(e->age * 2.6f + e->phase) * 0.06f;
        if (item_is_block(e->id)) {
            int tile = block_face_tile((int)item_block(e->id), FACE_PZ);
            Rectangle src = {
                (float)(tile % ATLAS_COLS) * block_tw,
                (float)(tile / ATLAS_COLS) * block_th,
                block_tw, block_th
            };
            DrawBillboardRec(camera, assets->atlas, src, p, (Vector2){ 0.36f, 0.36f }, WHITE);
        } else {
            int icon = item_icon(e->id);
            if (icon <= 0) continue;
            int cell = icon - 1;
            Rectangle src = {
                (float)(cell % ITEM_ATLAS_COLS) * item_tw,
                (float)(cell / ITEM_ATLAS_COLS) * item_th,
                item_tw, item_th
            };
            DrawBillboardRec(camera, assets->item_atlas, src, p, (Vector2){ 0.36f, 0.36f }, WHITE);
        }
    }
    EndBlendMode();
}
