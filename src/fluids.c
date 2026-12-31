#include "fluids.h"
#include "mesher.h"
#include "ecology.h"
#include "noise.h"
#include <math.h>

// Level 0 is an authored spring. All other levels are transient and
// recomputed from nearby sources, never added to the player's edit log.
#define FLOW_LIMIT 8192
struct Fluids {
    Coord queue[FLOW_LIMIT];
    unsigned head, count, tick;
    float elapsed;
};
static const Coord axes[] = {
    { 0, -1, 0 }, { 1, 0, 0 }, { -1, 0, 0 }, { 0, 0, -1 }, { 0, 0, 1 }, { 0, 1, 0 }
};
static Coord neighbor(Coord p, int i) {
    return (Coord){ p.x + axes[i].x, p.y + axes[i].y, p.z + axes[i].z };
}
static bool liquid(BlockId b) {
    return b == BLOCK_WATER || b == BLOCK_LAVA;
}
void fluids_wake(World *w, Coord p) {
    if (!w->fluids) w->fluids = calloc(1, sizeof *w->fluids);
    struct Fluids *q = w->fluids;
    if (!q || q->count >= FLOW_LIMIT) return;
    for (unsigned i = 0; i < q->count && i < 256; i++)
        if (coord_equal(q->queue[(q->head + q->count - 1 - i) % FLOW_LIMIT], p)) return;
    q->queue[(q->head + q->count++) % FLOW_LIMIT] = p;
}
static BlockId at(const World *w, Coord p, uint16_t *state) {
    return world_get(w, p.x, p.y, p.z, state);
}
static void step(World *w, Coord p, Coord *dirty, int *changes) {
    Chunk *c = world_chunk(w, chunk_of(p.x, p.y, p.z));
    if (!c || c->generating) return;
    uint16_t level;
    BlockId old = at(w, p, &level), next = BLOCK_AIR;
    if (old != BLOCK_AIR && !liquid(old)) return;
    int strength = 99;
    if (liquid(old) && level == 0) {
        next = old;
        strength = 0;
    }
    for (int i = 0; i <= 5; i++) {
        Coord n = neighbor(p, i);
        uint16_t depth;
        BlockId b = at(w, n, &depth);
        if (!liquid(b)) continue;
        if (old == BLOCK_LAVA && b == BLOCK_WATER) {
            next = BLOCK_OBSIDIAN;
            strength = 0;
            break;
        }
        if (!i) continue;
        // A falling stream only spreads sideways when it reaches a floor.
        if (i != 5 && !block_is_solid(at(w, neighbor(n, 0), NULL))) continue;
        int value = i == 5 ? 1 : depth + 1;
        if (value < strength && value <= (b == BLOCK_WATER ? 7 : 3)) {
            next = b;
            strength = value;
        }
    }
    if (!next) strength = 0;
    if (old == next && strength == level) return;
    if ((next == BLOCK_LAVA || old == BLOCK_LAVA) && w->fluids->tick % 4) {
        fluids_wake(w, p);
        return;
    }
    if (next == BLOCK_OBSIDIAN) {
        world_edit(w, (BlockEdit){ p.x, p.y, p.z, BLOCK_OBSIDIAN, 0 });
        return;
    }
    if (!chunk_set_state(&c->blocks, chunk_index(p.x, p.y, p.z), next, strength)) return;
    int slot = 0;
    while (slot < *changes && !coord_equal(dirty[slot], c->key)) slot++;
    if (slot == *changes) dirty[(*changes)++] = c->key;
    for (int i = 0; i < 6; i++) fluids_wake(w, neighbor(p, i));
}
void fluids_update(World *w, Vector3 pos, float dt) {
    if (!w->fluids) fluids_wake(w, (Coord){ w->origin.x * 16, w->origin.y * 16, w->origin.z * 16 });
    struct Fluids *q = w->fluids;
    if (!q || (q->elapsed += dt) < .15f) return;
    q->elapsed = 0;
    q->tick++;
    Coord center = { w->origin.x * 16 + (int)floorf(pos.x), w->origin.y * 16 + (int)floorf(pos.y),
                     w->origin.z * 16 + (int)floorf(pos.z) };
    // Sweep one slice at a time to restart natural falls after streaming.
    for (int i = -10; i <= 10; i++)
        for (int j = -10; j <= 10; j++) {
            Coord p = { center.x + i, center.y + j, center.z + (int)(q->tick % 21) - 10 };
            if (!liquid(at(w, p, NULL))) continue;
            for (int k = 0; k < 5; k++) {
                Coord n = neighbor(p, k);
                if (at(w, n, NULL) == BLOCK_AIR) fluids_wake(w, n);
            }
        }
    Coord dirty[64];
    int changes = 0;
    unsigned n = q->count < 64 ? q->count : 64;
    while (n--) {
        Coord p = q->queue[q->head];
        q->head = (q->head + 1) % FLOW_LIMIT;
        q->count--;
        if (llabs(p.x - center.x) <= 32 && llabs(p.y - center.y) <= 32 && llabs(p.z - center.z) <= 32)
            step(w, p, dirty, &changes);
    }
    for (int i = 0; i < changes; i++) world_invalidate(w, dirty[i]);
}
Vector3 fluid_current(const World *w, int x, int y, int z) {
    Coord p = { w->origin.x * 16 + x, w->origin.y * 16 + y, w->origin.z * 16 + z };
    Vector3 v = { 0 };
    for (int i = 1; i <= 4; i++) {
        uint16_t d;
        Coord n = neighbor(p, i);
        BlockId b = at(w, n, &d);
        if (b == BLOCK_AIR) d = 8;
        if (b == BLOCK_AIR || b == BLOCK_WATER) {
            v.x += .22f * d * axes[i].x;
            v.z += .22f * d * axes[i].z;
        }
    }
    // Follow the tangent of the same contour that cut the river channel.
    if (!w->classic && p.y <= SEA_LEVEL && p.y >= SEA_LEVEL - 6 &&
        world_biome_at(w, p.x, p.z) == BIOME_RIVER) {
        uint32_t seed = w->seed ^ 0x51ed27;
        double u = p.x * .0034, t = p.z * .0034;
        float dx = fbm2(u + .0068, t, 3, seed) - fbm2(u - .0068, t, 3, seed);
        float dz = fbm2(u, t + .0068, 3, seed) - fbm2(u, t - .0068, 3, seed);
        float speed = .85f / fmaxf(.001f, hypotf(dx, dz));
        v.x += dz * speed;
        v.z -= dx * speed;
    }
    if (at(w, neighbor(p, 0), NULL) == BLOCK_AIR) v.y = -2;
    return v;
}
