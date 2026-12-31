#include "horizon.h"
#include "raymath.h"
#include <stdlib.h>
#include <string.h>

/* Seven nested grids, from 4-block spacing out to 4,096 blocks.
   At a transition the fine boundary follows the coarse edge exactly. */
#define RADIUS 16
#define VERTICES (7 * 32 * 32 * 6 + 512 * 30)
typedef struct Sample {
    Vector3 pos;
    Color tint;
} Sample;

static float elevation(const World *w, int64_t x, int64_t z) {
    int h = terrain_height(w, x, z);
    return (h < SEA_LEVEL ? SEA_LEVEL : h) + 1;
}
static Sample sample(const World *w, Coord center, int i, int j, int step) {
    int x = i * step, z = j * step;
    int64_t wx = center.x * 16 + 8 + x, wz = center.z * 16 + 8 + z;
    float h = elevation(w, wx, wz);
    if (abs(i) == RADIUS && (j & 1)) h = (elevation(w, wx, wz - step) + elevation(w, wx, wz + step)) * .5f;
    if (abs(j) == RADIUS && (i & 1)) h = (elevation(w, wx - step, wz) + elevation(w, wx + step, wz)) * .5f;
    Color c = h <= SEA_LEVEL + 1 ? (Color){ 60, 123, 185, 255 }
              : h > 55           ? (Color){ 219, 222, 228, 255 }
              : h > 38           ? (Color){ 112, 120, 112, 255 }
              : h < 24           ? (Color){ 196, 184, 128, 255 }
                                 : (Color){ 92, 142, 69, 255 };
    float d = fmaxf(abs(x), abs(z));
    float haze = .1f + .82f * (1 - expf(-d / 1000));
    c = ColorLerp(c, (Color){ 172, 207, 230, 255 }, haze);
    /* Tuck the inner edge under the voxel terrain. */
    h -= fmaxf(.25f, 1 - d / 112) * 6;
    return (Sample){ { x, h, z }, c };
}
static void vertex(Mesh *mesh, Sample p, float shade) {
    int i = mesh->vertexCount++;
    memcpy(mesh->vertices + i * 3, &p.pos, 3 * sizeof(float));
    unsigned char *c = mesh->colors + i * 4;
    c[0] = p.tint.r * shade;
    c[1] = p.tint.g * shade;
    c[2] = p.tint.b * shade;
    c[3] = 255;
}

/* Project the same village footprints used by the voxel generator onto
   the coarse surface. Keep their foundations buried across ring seams. */
static void silhouette(Mesh *mesh, Coord center, Coord building, float width, float height, Color tint) {
    if (mesh->vertexCount + 30 > VERTICES) return;
    float x = building.x - center.x * 16 - 8, z = building.z - center.z * 16 - 8;
    float d = fmaxf(fabsf(x), fabsf(z));
    if (d < 112 || d > 4096) return;
    float y = building.y + height;
    Color c = ColorLerp(tint, (Color){ 172, 207, 230, 255 }, .1f + .82f * (1 - expf(-d / 1000)));
    Sample roof[4] = { { { x, y, z }, c },
                       { { x, y, z + width }, c },
                       { { x + width, y, z + width }, c },
                       { { x + width, y, z }, c } };
    for (int k = 0; k < 4; k++) {
        Sample a = roof[k], b = roof[(k + 1) % 4], bottom_a = a, bottom_b = b;
        bottom_a.pos.y = bottom_b.pos.y = y - height - 6;
        float shade = k % 2 ? .85f : .72f;
        vertex(mesh, b, shade);
        vertex(mesh, a, shade);
        vertex(mesh, bottom_a, shade);
        vertex(mesh, b, shade);
        vertex(mesh, bottom_a, shade);
        vertex(mesh, bottom_b, shade);
    }
    for (int k = 1; k < 3; k++) {
        vertex(mesh, roof[0], 1);
        vertex(mesh, roof[k], 1);
        vertex(mesh, roof[k + 1], 1);
    }
}
static void settlements(Mesh *mesh, const World *w, Coord center) {
    for (int i = -32; i <= 32; i++)
        for (int j = -32; j <= 32; j++) {
            int64_t x, z;
            if (!village_cell(w->seed, center.x * 16 + i * 128, center.z * 16 + j * 128, &x, &z)) continue;
            for (int k = 0; k < 3; k++) {
                Coord hut;
                if (village_hut(w, x, z, k, &hut))
                    silhouette(mesh, center, hut, 5, 5, (Color){ 147, 96, 55, 255 });
            }
            int g = terrain_height(w, x + 10, z + 10);
            if (g > SEA_LEVEL + 1)
                silhouette(mesh, center, (Coord){ x + 10, g, z + 10 }, 3, 10, (Color){ 99, 101, 103, 255 });
        }
}
Horizon *horizon_build(const World *w, Coord center) {
    Horizon *h = calloc(1, sizeof *h);
    if (!h) return NULL;
    h->center = center;
    Mesh *mesh = &h->mesh;
    mesh->vertices = malloc(VERTICES * 3 * sizeof(float));
    mesh->colors = malloc(VERTICES * 4);
    mesh->texcoords = calloc(VERTICES * 2, sizeof(float));
    if (!mesh->vertices || !mesh->colors || !mesh->texcoords) {
        horizon_free(h);
        return NULL;
    }
    bool above = center.y * 16 > terrain_height(w, center.x * 16 + 8, center.z * 16 + 8) + 20;
    Sample grid[33][33];
    for (int step = 4; step <= 256; step *= 2) {
        for (int i = 0; i <= 32; i++)
            for (int j = 0; j <= 32; j++) grid[i][j] = sample(w, center, i - 16, j - 16, step);
        for (int i = 0; i < 32; i++)
            for (int j = 0; j < 32; j++) {
                if (i >= 8 && i < 24 && j >= 8 && j < 24 && (step > 4 || !above)) continue;
                Sample a = grid[i][j], b = grid[i][j + 1], c = grid[i + 1][j + 1], d = grid[i + 1][j];
                float shade = Clamp(.91f + .19f * (c.pos.y - a.pos.y) / step, .7f, 1.05f);
                vertex(mesh, a, shade);
                vertex(mesh, b, shade);
                vertex(mesh, c, shade);
                vertex(mesh, a, shade);
                vertex(mesh, c, shade);
                vertex(mesh, d, shade);
            }
    }
    settlements(mesh, w, center);
    mesh->triangleCount = mesh->vertexCount / 3;
    return h;
}
void horizon_free(Horizon *h) {
    if (!h) return;
    if (h->uploaded) {
        UnloadMesh(h->mesh);
        UnloadMaterial(h->material);
    } else {
        free(h->mesh.vertices);
        free(h->mesh.colors);
        free(h->mesh.texcoords);
    }
    free(h);
}
void horizon_install(World *w, Horizon *h) {
    if (!h) return;
    horizon_free(w->horizon);
    w->horizon = h;
    h->material = LoadMaterialDefault();
    UploadMesh(&h->mesh, false);
    h->uploaded = true;
}
void horizon_draw(const World *w) {
    const Horizon *h = w->horizon;
    if (!h || llabs(w->origin.y) > 200) return;
    Matrix m = MatrixTranslate((h->center.x - w->origin.x) * 16 + 8, -w->origin.y * 16,
                               (h->center.z - w->origin.z) * 16 + 8);
    DrawMesh(h->mesh, h->material, m);
}
