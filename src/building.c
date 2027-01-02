#include "workshop.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "raymath.h"

void workshop_init(Workshop *a, World *w, Player *p, Inventory *inv, WorkshopData *data, Survival *survival,
                   Critters *critters, ItemDrops *drops, Projectiles *projectiles) {
    memset(a, 0, sizeof *a);
    a->world = w;
    a->player = p;
    a->inv = inv;
    a->data = data;
    a->survival = survival;
    a->critters = critters;
    a->drops = drops;
    a->projectiles = projectiles;
    a->event = (Coord){ 0, WORLD_LIMIT, 0 };
    a->box = a->other = a->lead = a->ride_pet = -1;
    a->selected = BLOCK_OAK_STAIRS;
    a->category = -1;
    a->replace = BLOCK_AIR;
}
bool feedback(Workshop *a, const char *msg) {
    snprintf(a->message, sizeof a->message, "%s", msg);
    /* Refusals get the error sound. */
    if (a->audio && (!strncmp(msg, "Need ", 5) || !strncmp(msg, "Not enough", 10) || strstr(msg, "full") ||
                     !strncmp(msg, "Missing", 7) || !strncmp(msg, "Cannot ", 7)))
        audio_play(a->audio, SFX_ERROR, .6f);
    a->flash = 3;
    return false;
}
int store_slots(BlockId b) {
    if (b == BLOCK_GRAVESTONE) return STORE_SLOTS; /* a whole inventory fits */
    if (b == BLOCK_ITEM_FRAME) return 1;
    if (b == ITEM_BUNDLE || b == BLOCK_HOPPER || b == BLOCK_HOPPER_CART) return 9;
    if (b == ITEM_PACK || b == BLOCK_CRATE) return 18;
    return STORE_SLOTS;
}
int store_at(Workshop *a, Coord p, BlockId b, bool create) {
    WorkshopData *d = a->data;
    if (b == BLOCK_LINKED_CHEST) p = (Coord){ 0 };
    for (int i = 0; i < d->store_count; i++) {
        Store *s = &d->stores[i];
        if (s->type == b && coord_equal(s->key, p)) return i;
    }
    if (!create) return -1;
    int i = 0;
    while (i < d->store_count && d->stores[i].type) i++;
    if (i == STORE_LIMIT) {
        feedback(a, "Storage limit reached");
        return -1;
    }
    if (i == d->store_count) d->store_count++;
    d->stores[i] = (Store){ .type = b, .key = p };
    return i;
}
bool store_empty(Workshop *a, Coord p, BlockId b) {
    if (b == BLOCK_LINKED_CHEST) return true;
    int i = store_at(a, p, b, false);
    if (i >= 0)
        for (int j = 0; j < STORE_SLOTS; j++)
            if (a->data->stores[i].slot[j].count) return false;
    return true;
}
static bool intersects(Workshop *a, Coord p) {
    Vector3 v = relative(a, p), q = a->player->pos;
    return v.x < q.x + .3f && v.x + 1 > q.x - .3f && v.z < q.z + .3f && v.z + 1 > q.z - .3f &&
           v.y < q.y + 1.8f && v.y + 1 > q.y + .001f;
}
static bool stage(Workshop *a, History *h, Coord p, Voxel next, bool allow_solid) {
    if (!resident(a, p)) return feedback(a, "Move closer to the entire build.");
    Voxel old = sample_at(a, p);
    if (old.id == next.id && old.state == next.state) return true;
    if (old.id == BLOCK_BEDROCK || old.id == BLOCK_PORTAL) return feedback(a, "Protected block in selection");
    if (!allow_solid && !block_is_replaceable(old.id)) return feedback(a, "Area occupied");
    if (block_is_solid(next.id) && intersects(a, p)) return feedback(a, "Move out of the build area.");
    if (!store_empty(a, p, old.id)) return feedback(a, "Empty the container first.");
    if (h->count >= PLAN_VOLUME * 2) return feedback(a, "Selection too large");
    h->entries[h->count++] = (Change){ p, old, next };
    return true;
}
static bool mirrored(Workshop *a, History *h, Coord p, Voxel v, bool breaking) {
    if (!stage(a, h, p, v, breaking)) return false;
    if (!a->mirror || !a->data->creative) return true;
    Coord m = p;
    if (a->mirror == 1)
        m.x = 2 * a->mirror_origin.x - p.x;
    else
        m.z = 2 * a->mirror_origin.z - p.z;
    if (coord_equal(m, p)) return true;
    if ((v.state & 1) == (a->mirror == 1) && (block_info(v.id).shape != SH_LOG)) v.state ^= 2;
    return stage(a, h, m, v, breaking);
}
static bool commit(Workshop *a, History *h, bool reverse) {
    for (int i = 0; i < h->count; i++) {
        Change *c = h->entries + i;
        if (!resident(a, c->at) || !store_empty(a, c->at, sample_at(a, c->at).id))
            return feedback(a, "Build unavailable or container occupied");
        if (block_is_solid((reverse ? c->old : c->next).id) && intersects(a, c->at))
            return feedback(a, "Step clear before editing.");
    }
    for (int i = 0; i < h->count; i++) {
        Change *c = h->entries + i;
        if (!write_at(a, c->at, reverse ? c->old : c->next)) {
            while (i-- > 0) {
                c = h->entries + i;
                write_at(a, c->at, reverse ? c->next : c->old);
            }
            return feedback(a, "World edit failed");
        }
    }
    // Release empty local stores only after the whole edit succeeded.
    for (int i = 0; i < h->count; i++) {
        Change *c = h->entries + i;
        BlockId removed = (reverse ? c->next : c->old).id;
        if (c->next.id == c->old.id || removed == BLOCK_LINKED_CHEST || removed == BLOCK_SIGN) continue;
        if (block_container(removed)) {
            int k = store_at(a, c->at, removed, false);
            if (k >= 0) a->data->stores[k] = (Store){ 0 };
        }
    }
    h->reversed = reverse;
    return true;
}
bool build_single(Workshop *a, Coord p, Voxel next, bool breaking) {
    History *h = &a->history;
    h->count = 0;
    Voxel old = sample_at(a, p);
    if (breaking && (old.state & ST_WET) && old.id >= BLOCK_STONE_SLAB) next.id = BLOCK_WATER;
    if (!breaking && old.id == BLOCK_WATER && next.id >= BLOCK_STONE_SLAB &&
        block_info(next.id).shape != SH_CUBE)
        next.state |= ST_WET;
    if (!mirrored(a, h, p, next, breaking)) {
        h->count = 0;
        return false;
    }
    if (block_info(breaking ? old.id : next.id).shape == SH_DOOR) {
        Coord other = point(p, 0, breaking && (old.state & ST_UPPER) ? -1 : 1, 0);
        Voxel pair = sample_at(a, other);
        Voxel top = { next.id, (next.state & ~ST_WET) | ST_UPPER };
        if (pair.id == BLOCK_WATER) top.state |= ST_WET;
        if (breaking) top = (Voxel){ pair.state & ST_WET ? BLOCK_WATER : BLOCK_AIR, 0 };
        if ((!breaking || pair.id == old.id) && !mirrored(a, h, other, top, breaking)) {
            h->count = 0;
            return false;
        }
    }
    if (!commit(a, h, false)) {
        h->count = 0;
        return false;
    }
    if (!a->data->creative) h->count = 0;
    a->event = p;
    if (a->progress) progress_add(a->progress, breaking ? STAT_BLOCKS_MINED : STAT_BLOCKS_PLACED, 1);
    if (a->audio) {
        Vector3 at = { (float)p.x + .5f, (float)p.y + .5f, (float)p.z + .5f };
        audio_block_at(a->audio, breaking ? SFX_BREAK : SFX_PLACE, .7f, breaking ? old.id : next.id, at,
                       a->player->pos, cosf(a->player->yaw));
    }
    /* LAN: the host announces its edits, clients ask the host to apply theirs. */
    if (a->net && !a->applying_remote) {
        Coord w = absolute(a, (int)p.x, (int)p.y, (int)p.z);
        if (net_is_host(a->net))
            net_broadcast_edit(a->net, (int)w.x, (int)w.y, (int)w.z, next.id, next.state);
        else
            net_send_edit(a->net, (int)w.x, (int)w.y, (int)w.z, next.id, next.state);
    }
    return true;
}
static bool bounds(Workshop *a, Coord *min, Coord *size) {
    if (!a->a || !a->b) return feedback(a, "Select opposite corners with Z and X.");
    Coord f = a->first, l = a->last;
    *min = (Coord){ f.x < l.x ? f.x : l.x, f.y < l.y ? f.y : l.y, f.z < l.z ? f.z : l.z };
    *size = (Coord){ llabs(f.x - l.x) + 1, llabs(f.y - l.y) + 1, llabs(f.z - l.z) + 1 };
    if (size->x > PLAN_VOLUME || size->y > PLAN_VOLUME || size->z > PLAN_VOLUME ||
        size->x * size->y * size->z > PLAN_VOLUME)
        return feedback(a, "Select at most 2,048 cells.");
    return true;
}
bool build_request(Workshop *a, BuildOp op, Coord location) {
    bool creative = a->data->creative;
    if (op >= FILL && !creative) return feedback(a, "Creative mode required");
    if (op == UNDO || op == REDO) {
        History *h = &a->history;
        if (!h->count || h->reversed == (op == UNDO)) return feedback(a, "No matching edit");
        if (!commit(a, h, op == UNDO)) return false;
        feedback(a, op == UNDO ? "Undone" : "Redone");
        return true;
    }
    Blueprint *bp = a->data->plans + a->plan;
    Coord start = location, size = { bp->width, bp->height, bp->depth };
    if (op != PASTE_PLAN && !bounds(a, &start, &size)) return false;
    if (!size.x) return feedback(a, "Copy a selection first.");
    Blueprint plan = { .width = size.x, .height = size.y, .depth = size.z };
    History *h = calloc(1, sizeof *h);
    if (!h) return false;
    Inventory trial = *a->inv;
    int n = 0;
    bool ok = true;
    for (int y = 0; y < size.y && ok; y++)
        for (int z = 0; z < size.z && ok; z++)
            for (int x = 0; x < size.x && ok; x++, n++) {
                Coord p = point(start, x, y, z);
                if (!resident(a, p)) {
                    ok = feedback(a, "Move closer to the entire build.");
                    break;
                }
                Voxel old = sample_at(a, p);
                if (op == COPY_PLAN) {
                    if (old.id == BLOCK_PORTAL || old.id == BLOCK_BEDROCK || old.id >= BLOCK_COUNT) {
                        ok = feedback(a, "Protected block in blueprint");
                        break;
                    }
                    plan.cell[n] = old;
                    continue;
                }
                if (op == REPLACE && old.id != a->replace) continue;
                Voxel v = op == PASTE_PLAN ? bp->cell[n] : (Voxel){ item_block(held(a)->id), a->face };
                if (op != PASTE_PLAN && !v.id) {
                    ok = feedback(a, "Select a block in your hotbar.");
                    break;
                }
                if (!creative) {
                    if (!v.id || old.id == v.id) continue;
                    // Survival copies only geometry, never stored power, growth or fuel.
                    v.state &= ST_FACE | ST_UPPER | ST_OPEN;
                    if (old.id == BLOCK_WATER && v.id >= BLOCK_STONE_SLAB &&
                        block_info(v.id).shape != SH_CUBE)
                        v.state |= ST_WET;
                    bool upper = block_info(v.id).shape == SH_DOOR && (v.state & ST_UPPER) && y > 0 &&
                                 bp->cell[n - size.x * size.z].id == v.id;
                    if (v.id == BLOCK_WATER || v.id == BLOCK_LAVA ||
                        (!upper && !inventory_remove(&trial, v.id, 1))) {
                        char msg[100];
                        snprintf(msg, sizeof msg, "Need more %s", block_name(v.id));
                        ok = feedback(a, msg);
                        break;
                    }
                }
                ok = mirrored(a, h, p, v, creative);
            }
    if (ok && op == COPY_PLAN) {
        snprintf(plan.name, sizeof plan.name, "Build %d", a->plan + 1);
        *bp = plan;
        feedback(a, "Selection saved to library");
    } else if (ok && (ok = commit(a, h, false))) {
        if (creative)
            a->history = *h;
        else
            *a->inv = trial;
        feedback(a, "Build applied");
    }
    free(h);
    return ok;
}
