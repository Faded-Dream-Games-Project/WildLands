#include "drops.h"

#include <math.h>
#include <string.h>

static uint32_t drop_rand(ItemDrops *d) {
    d->rng = d->rng * 1664525u + 1013904223u;
    return d->rng >> 8;
}

void drops_init(ItemDrops *d) {
    memset(d, 0, sizeof(*d));
    d->rng = 0xC0FFEEu;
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
    int slot = -1;
    for (int i = 0; i < MAX_ITEM_DROPS; i++) {
        if (!d->items[i].active) {
            slot = i;
            break;
        }
    }
    if (slot < 0) return false;
    ItemDropEntity *e = &d->items[slot];
    memset(e, 0, sizeof(*e));
    e->active = true;
    e->id = stack.id;
    e->count = stack.count;
    e->wear = stack.wear;
    e->mods = stack.mods;
    e->tag = stack.tag;
    e->pos = pos;
    float ang = (float)(drop_rand(d) % 628) / 100.0f;
    e->vel.x = cosf(ang) * 0.9f;
    e->vel.z = sinf(ang) * 0.9f;
    e->vel.y = 2.4f;
    e->phase = (float)(drop_rand(d) % 628) / 100.0f;
    return true;
}

static bool solid_at(const World *w, float x, float y, float z) {
    return block_is_solid(world_block(w, (int)floorf(x), (int)floorf(y), (int)floorf(z)));
}

void drops_update(ItemDrops *d, const World *w, Inventory *inv, Vector3 player_pos, float dt) {
    if (!d) return;
    Vector3 center = { player_pos.x, player_pos.y + 0.9f, player_pos.z };
    for (int i = 0; i < MAX_ITEM_DROPS; i++) {
        ItemDropEntity *e = &d->items[i];
        if (!e->active) continue;
        e->age += dt;
        if (e->age > 300) {
            e->active = false;
            continue;
        }
        if (fabsf(e->pos.y - center.y) > 48 || fabsf(e->pos.x - center.x) > 48 ||
            fabsf(e->pos.z - center.z) > 48)
            continue;

        /* Gravity and simple block collision, substepped so fast falls cannot
         * tunnel through a one-block floor on a long frame. */
        float remain = dt;
        while (remain > 0.0001f) {
            float step = remain > 0.02f ? 0.02f : remain;
            remain -= step;
            e->vel.y -= 18.0f * step;
            if (e->vel.y < -18.0f) e->vel.y = -18.0f;
            Vector3 np = e->pos;
            np.x += e->vel.x * step;
            if (solid_at(w, np.x, np.y, e->pos.z)) {
                np.x = e->pos.x;
                e->vel.x = 0.0f;
            }
            np.z += e->vel.z * step;
            if (solid_at(w, np.x, np.y, np.z)) {
                np.z = e->pos.z;
                e->vel.z = 0.0f;
            }
            np.y += e->vel.y * step;
            if (solid_at(w, np.x, np.y - 0.15f, np.z)) {
                np.y = floorf(np.y - 0.15f) + 1.15f;
                e->vel.y = 0.0f;
                e->vel.x *= 0.6f;
                e->vel.z *= 0.6f;
            }
            e->pos = np;
        }


        if (e->age < 0.25f || !inv) continue;
        float dx = center.x - e->pos.x;
        float dy = center.y - e->pos.y;
        float dz = center.z - e->pos.z;
        float dist2 = dx * dx + dy * dy + dz * dz;
        if (dist2 < 2.25f * 2.25f) {
            float dist = sqrtf(dist2);
            if (dist > 0.001f) {
                float pull = 6.0f * dt / dist;
                e->pos.x += dx * pull;
                e->pos.y += dy * pull;
                e->pos.z += dz * pull;
            }
        }
        if (dist2 < 1.0f) {
            int left = inventory_add_stack(inv, (ItemStack){ e->id, e->count, e->wear, e->mods, e->tag });
            if (left <= 0) {
                e->active = false;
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
