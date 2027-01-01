#include "pathfind.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "raymath.h"

bool ai_fits(const AiGrid *g, int x, int y, int z, int height) {
    for (int dy = 0; dy < height; dy++)
        if (g->solid(g->ctx, x, y + dy, z)) return false;
    return true;
}

bool ai_step_ok(const AiGrid *g, int x, int y, int z, int nx, int ny, int nz) {
    int dy = ny - y;
    if (dy > 1 || dy < -3) return false;
    /* Stepping up needs head room above the current cell as well. */
    if (dy > 0 && !ai_fits(g, x, y + AI_BODY_HEIGHT, z, dy)) return false;
    if (!ai_fits(g, nx, ny, nz, AI_BODY_HEIGHT)) return false;
    /* Walking on the level means the feet stay at the same height; a drop
     * lands on solid ground, a step up stands on solid ground. */
    return g->solid(g->ctx, nx, ny - 1, nz);
}

typedef struct Node {
    AiPoint at;
    int g, f, parent;
    bool closed;
} Node;

static Node nodes[AI_PATH_NODES];
static int heap[AI_PATH_NODES], heap_count;

static void heap_push(int index) {
    int i = heap_count++;
    heap[i] = index;
    while (i > 0) {
        int up = (i - 1) / 2;
        if (nodes[heap[up]].f <= nodes[heap[i]].f) break;
        int tmp = heap[up];
        heap[up] = heap[i];
        heap[i] = tmp;
        i = up;
    }
}

static int heap_pop(void) {
    int best = heap[0];
    heap[0] = heap[--heap_count];
    int i = 0;
    for (;;) {
        int l = 2 * i + 1, r = l + 1, m = i;
        if (l < heap_count && nodes[heap[l]].f < nodes[heap[m]].f) m = l;
        if (r < heap_count && nodes[heap[r]].f < nodes[heap[m]].f) m = r;
        if (m == i) break;
        int tmp = heap[m];
        heap[m] = heap[i];
        heap[i] = tmp;
        i = m;
    }
    return best;
}

int ai_find_path(const AiGrid *g, AiPoint start, AiPoint target, int radius, int budget, AiPoint *out, int max_out) {
    if (!g || !g->solid || !out || max_out <= 0) return 0;
    if (budget <= 0 || budget > AI_PATH_NODES) budget = AI_PATH_NODES;
    if (radius <= 0) radius = AI_PATH_RADIUS;
    int dx0 = target.x - start.x, dz0 = target.z - start.z, dy0 = target.y - start.y;
    if (abs(dx0) > radius || abs(dz0) > radius || abs(dy0) > radius) return 0;
    if (!ai_fits(g, target.x, target.y, target.z, AI_BODY_HEIGHT)) return 0;

    int count = 0;
    heap_count = 0;
    nodes[count] = (Node){ start, 0, abs(dx0) + abs(dz0) + abs(dy0), -1, false };
    heap_push(count++);
    const int DIRS[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    for (int expanded = 0; heap_count > 0 && expanded < budget; expanded++) {
        int current = heap_pop();
        Node *n = &nodes[current];
        if (n->closed) {
            expanded--;
            continue;
        }
        n->closed = true;
        if (n->at.x == target.x && n->at.y == target.y && n->at.z == target.z) {
            /* Walk the parent chain back to the start and reverse it. */
            AiPoint reversed[AI_PATH_MAX];
            int len = 0;
            for (int i = current; nodes[i].parent >= 0 && len < AI_PATH_MAX; i = nodes[i].parent) reversed[len++] = nodes[i].at;
            if (len > max_out) return 0;
            for (int i = 0; i < len; i++) out[i] = reversed[len - 1 - i];
            return len;
        }
        for (int d = 0; d < 4; d++) {
            int nx = n->at.x + DIRS[d][0], nz = n->at.z + DIRS[d][1];
            if (abs(nx - start.x) > radius || abs(nz - start.z) > radius) continue;
            /* Try the same level first, then a step up, then drops. */
            for (int dy = 1; dy >= -3; dy--) {
                int ny = n->at.y + dy;
                if (!ai_step_ok(g, n->at.x, n->at.y, n->at.z, nx, ny, nz)) continue;
                int known = -1;
                for (int i = 0; i < count; i++)
                    if (nodes[i].at.x == nx && nodes[i].at.y == ny && nodes[i].at.z == nz) {
                        known = i;
                        break;
                    }
                int cost = n->g + (dy > 0 ? 14 : dy < 0 ? 6 : 10);
                if (known >= 0) {
                    if (nodes[known].closed || nodes[known].g <= cost) continue;
                    nodes[known].g = cost;
                    nodes[known].f = cost + abs(target.x - nx) + abs(target.z - nz) + abs(target.y - ny);
                    nodes[known].parent = current;
                    heap_push(known);
                } else {
                    if (count >= AI_PATH_NODES) break;
                    nodes[count] = (Node){ { nx, ny, nz }, cost, cost + abs(target.x - nx) + abs(target.z - nz) + abs(target.y - ny),
                                           current, false };
                    heap_push(count++);
                }
            }
        }
    }
    return 0;
}

AiPoint ai_ground_cell(const AiGrid *g, int x, int y, int z) {
    /* Climb out of solid cells first (the start may be inside a wall or a
     * slope), then find the first cell with solid ground below it. */
    int cy = y;
    while (cy < y + 4 && g->solid(g->ctx, x, cy, z)) cy++;
    for (; cy >= y - 4; cy--)
        if (g->solid(g->ctx, x, cy - 1, z)) return (AiPoint){ x, cy, z };
    return (AiPoint){ x, y, z };
}

bool ai_line_walkable(const AiGrid *g, Vector3 a, Vector3 b) {
    if (!g || !g->solid) return true;
    float dx = b.x - a.x, dz = b.z - a.z;
    float length = sqrtf(dx * dx + dz * dz);
    int steps = (int)ceilf(length / .5f);
    if (steps <= 0) return true;
    AiPoint cell = ai_ground_cell(g, (int)floorf(a.x), (int)floorf(a.y), (int)floorf(a.z));
    for (int s = 1; s <= steps; s++) {
        float t = (float)s / steps;
        int x = (int)floorf(a.x + dx * t), z = (int)floorf(a.z + dz * t);
        AiPoint next = ai_ground_cell(g, x, cell.y + 1, z);
        int dy = next.y - cell.y;
        if (dy > 1 || dy < -3) return false;
        if (!ai_fits(g, next.x, next.y, next.z, AI_BODY_HEIGHT)) return false;
        cell = next;
    }
    return true;
}

bool ai_line_of_sight(const AiGrid *g, Vector3 from, Vector3 to) {
    Vector3 delta = Vector3Subtract(to, from);
    float length = Vector3Length(delta);
    int steps = (int)ceilf(length / .25f);
    for (int s = 1; s < steps; s++) {
        Vector3 at = Vector3Add(from, Vector3Scale(delta, (float)s / steps));
        if (g->solid(g->ctx, (int)floorf(at.x), (int)floorf(at.y), (int)floorf(at.z))) return false;
    }
    return true;
}
