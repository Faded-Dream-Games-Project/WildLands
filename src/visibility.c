#include "mesher.h"
#include "visibility.h"
#include <stdlib.h>
#include "raymath.h"
#include <string.h>

// Six portals per cube. Two faces connect if a flood through non-opaque
// voxels can reach both. Closed chambers never propagate visibility.
void visibility_links(Chunk *c) {
    memset(c->links, 0, 6);
    if (!c->blocks.direct && !c->blocks.indices) {
        if (!block_is_opaque(c->blocks.palette[0])) memset(c->links, 63, 6);
        return;
    }
    uint8_t seen[CHUNK_VOLUME];
    uint16_t queue[CHUNK_VOLUME];
    const int steps[] = { 1, -1, 256, -256, 16, -16 };
    for (int i = 0; i < CHUNK_VOLUME; i++) seen[i] = block_is_opaque(chunk_get(&c->blocks, i));
    for (int start = 0; start < CHUNK_VOLUME; start++) {
        if (seen[start]) continue;
        queue[0] = start;
        seen[start] = 1;
        int n = 1, mask = 0;
        for (int i = 0; i < n; i++) {
            int p = queue[i], coord[] = { p & 15, p >> 8, (p >> 4) & 15 };
            for (int f = 0; f < 6; f++) {
                if (coord[f / 2] == ((f & 1) ? 0 : 15)) {
                    mask |= 1 << f;
                    continue;
                }
                int v = p + steps[f];
                if (!seen[v]) {
                    seen[v] = 1;
                    queue[n++] = v;
                }
            }
        }
        for (int f = 0; f < 6; f++)
            if (mask & (1 << f)) c->links[f] |= mask;
        if (mask == 63) return;
    }
}
void visibility_update(World *w, Camera3D cam, float aspect) {
    Vector3 f = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    Vector3 right = Vector3Normalize(Vector3CrossProduct(f, cam.up)), up = Vector3CrossProduct(right, f);
    float v = tanf(cam.fovy * DEG2RAD * .5f), u = v * aspect;
    Coord o = w->origin;
    Chunk *start = world_chunk(w, (Coord){ o.x + (int)floorf(cam.position.x / 16),
                                           o.y + (int)floorf(cam.position.y / 16),
                                           o.z + (int)floorf(cam.position.z / 16) });
    if (w->chunk_count > w->visibility_capacity) {
        Chunk **q = realloc(w->visible_queue, (size_t)w->capacity * 6 * sizeof *q);
        if (q) {
            w->visible_queue = q;
            w->visibility_capacity = w->capacity;
        }
    }
    bool traverse = start && !start->generating && w->visibility_capacity >= w->chunk_count;
    for (int i = 0; i < w->chunk_count; i++) {
        Chunk *c = w->chunks[i];
        Vector3 p = { (c->key.x - o.x) * 16 + 8, (c->key.y - o.y) * 16 + 8, (c->key.z - o.z) * 16 + 8 };
        p = Vector3Subtract(p, cam.position);
        float depth = Vector3DotProduct(p, f);
        c->in_view = depth >= -14 &&
                     fabsf(Vector3DotProduct(p, right)) <= depth * u + 14 * sqrtf(1 + u * u) &&
                     fabsf(Vector3DotProduct(p, up)) <= depth * v + 14 * sqrtf(1 + v * v);
        c->visible = !traverse && c->in_view;
        c->exits = 0;
    }
    if (!traverse) return;
    start->visible = true;
    start->exits = 63;
    int tail = 1;
    w->visible_queue[0] = start;
    for (int i = 0; i < tail; i++) {
        Chunk *c = w->visible_queue[i];
        for (int k = 0; k < 6; k++) {
            if (!(c->exits & (1 << k))) continue;
            int d = (k & 1) ? -1 : 1;
            Coord key = c->key;
            if (k < 2)
                key.x += d;
            else if (k < 4)
                key.y += d;
            else
                key.z += d;
            Chunk *other = world_chunk(w, key);
            if (!other || other->generating || !other->in_view) continue;
            other->visible = true;
            int paths = other->links[k ^ 1];
            if (paths & ~other->exits) {
                other->exits |= paths;
                w->visible_queue[tail++] = other;
            }
        }
    }
}
