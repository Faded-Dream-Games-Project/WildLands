#include "world.h"

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "blocks.h"
#include "noise.h"
#include "raymath.h"
#include "rlgl.h"

#define SNOW_HEIGHT 44
#define TREE_CHANCE 0.013f

static const int FACE_N[FACE_COUNT][3] = {
    { 1, 0, 0}, {-1, 0, 0}, { 0, 1, 0}, { 0,-1, 0}, { 0, 0, 1}, { 0, 0,-1}
};

static const float FACE_SHADE[FACE_COUNT] = {
    0.86f, 0.78f, 1.00f, 0.55f, 0.92f, 0.80f
};

/* Quad corners in CCW order starting at bottom-left (as seen from outside). */
static const float FACE_CORNERS[FACE_COUNT][4][3] = {
    /* +X */ {{1, 0, 1}, {1, 0, 0}, {1, 1, 0}, {1, 1, 1}},
    /* -X */ {{0, 0, 0}, {0, 0, 1}, {0, 1, 1}, {0, 1, 0}},
    /* +Y */ {{0, 1, 1}, {1, 1, 1}, {1, 1, 0}, {0, 1, 0}},
    /* -Y */ {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}},
    /* +Z */ {{0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}},
    /* -Z */ {{1, 0, 0}, {0, 0, 0}, {0, 1, 0}, {1, 1, 0}}
};

/* UV inside a tile for the quad corners: bottom-left, bottom-right, top-right, top-left.
 * Tile space: x from left, y from top of the PNG. */
static const float FACE_UV[4][2] = {
    {0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}
};

/* ------------------------------------------------------------------------- */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------- */

static int floor_div(int a, int b) {
    int q = a / b;
    int r = a % b;
    if (r < 0) q--;
    return q;
}

static int chunk_index(int lx, int y, int lz) {
    return lx + CHUNK_SIZE * (lz + CHUNK_SIZE * y);
}

static unsigned chunk_hash(int cx, int cz) {
    return (((unsigned)cx * 73856093u) ^ ((unsigned)cz * 19349663u)) & (CHUNK_HASH_BUCKETS - 1);
}

static Chunk *find_chunk(const World *w, int cx, int cz) {
    Chunk *c = w->buckets[chunk_hash(cx, cz)];
    while (c) {
        if (c->cx == cx && c->cz == cz) return c;
        c = c->next_hash;
    }
    return NULL;
}

static Chunk *add_chunk(World *w, int cx, int cz) {
    if (w->chunk_count >= MAX_CHUNKS) return NULL;
    Chunk *c = (Chunk *)calloc(1, sizeof(Chunk));
    if (!c) return NULL;
    c->cx = cx;
    c->cz = cz;
    c->dirty = true;
    unsigned h = chunk_hash(cx, cz);
    c->next_hash = w->buckets[h];
    w->buckets[h] = c;
    w->chunks[w->chunk_count++] = c;
    return c;
}

static void mark_dirty(World *w, int cx, int cz) {
    Chunk *c = find_chunk(w, cx, cz);
    if (c) c->dirty = true;
}

/* Materials in this game point at textures owned by Assets. UnloadMaterial() would
 * also unload those textures, so detach them first (switching worlds reuses them). */
static void unload_material_keep_textures(Material *mat) {
    if (mat->maps != NULL && mat->maps[MATERIAL_MAP_DIFFUSE].texture.id != 0) {
        mat->maps[MATERIAL_MAP_DIFFUSE].texture.id = rlGetTextureIdDefault();
    }
    UnloadMaterial(*mat);
    memset(mat, 0, sizeof(*mat));
}

static void record_edit(World *w, int x, int y, int z, uint8_t id) {
    if (id >= BLOCK_COUNT) return;
    for (int i = 0; i < w->edit_count; i++) {
        BlockEdit *e = &w->edits[i];
        if (e->x == x && e->y == y && e->z == z) {
            e->id = id;
            return;
        }
    }
    if (w->edit_count == w->edit_cap) {
        int ncap = w->edit_cap ? w->edit_cap * 2 : 64;
        BlockEdit *ne = (BlockEdit *)realloc(w->edits, (size_t)ncap * sizeof(BlockEdit));
        if (!ne) return;
        w->edits = ne;
        w->edit_cap = ncap;
    }
    BlockEdit *e = &w->edits[w->edit_count++];
    e->x = x;
    e->y = y;
    e->z = z;
    e->id = id;
}

static void remove_chunk(World *w, int index) {
    Chunk *c = w->chunks[index];
    unsigned h = chunk_hash(c->cx, c->cz);
    Chunk **pp = &w->buckets[h];
    while (*pp) {
        if (*pp == c) {
            *pp = c->next_hash;
            break;
        }
        pp = &(*pp)->next_hash;
    }
    if (c->has_mesh) UnloadMesh(c->mesh);
    if (c->has_water) UnloadMesh(c->water_mesh);
    free(c);
    w->chunks[index] = w->chunks[w->chunk_count - 1];
    w->chunk_count--;
}

/* ------------------------------------------------------------------------- */
/* Procedural world generation                                               */
/* ------------------------------------------------------------------------- */

static int terrain_height(uint32_t seed, int wx, int wz) {
    float base = fbm2((float)wx * 0.0075f, (float)wz * 0.0075f, 4, seed);
    float detail = fbm2((float)wx * 0.035f + 31.7f, (float)wz * 0.035f - 17.3f, 3, seed + 99u);
    float ridge = fbm2((float)wx * 0.013f - 80.0f, (float)wz * 0.013f + 45.0f, 2, seed + 7u);
    float m = 0.0f;
    if (ridge > 0.62f) m = (ridge - 0.62f) / 0.38f;
    float h = 15.0f + base * 24.0f + (detail - 0.5f) * 7.0f + m * m * 24.0f;
    int ih = (int)h;
    if (ih < 1) ih = 1;
    if (ih > CHUNK_HEIGHT - 10) ih = CHUNK_HEIGHT - 10;
    return ih;
}

static bool tree_at(uint32_t seed, int wx, int wz, int *out_trunk, int *out_ground) {
    int g = terrain_height(seed, wx, wz);
    if (g <= SEA_LEVEL + 1 || g >= 42) return false;
    if (hash_float(wx, wz, seed ^ 0x5bd1e995u) >= TREE_CHANCE) return false;
    int trunk = 4 + (int)(hash_float(wx, wz, seed ^ 0x2545f491u) * 3.0f);
    if (trunk > 6) trunk = 6;
    if (out_trunk) *out_trunk = trunk;
    if (out_ground) *out_ground = g;
    return true;
}

static void local_set(Chunk *c, int lx, int y, int lz, uint8_t id) {
    if (lx < 0 || lx >= CHUNK_SIZE || lz < 0 || lz >= CHUNK_SIZE) return;
    if (y < 0 || y >= CHUNK_HEIGHT) return;
    c->blocks[chunk_index(lx, y, lz)] = id;
}

static uint8_t local_get(const Chunk *c, int lx, int y, int lz) {
    if (lx < 0 || lx >= CHUNK_SIZE || lz < 0 || lz >= CHUNK_SIZE) return BLOCK_AIR;
    if (y < 0 || y >= CHUNK_HEIGHT) return BLOCK_AIR;
    return c->blocks[chunk_index(lx, y, lz)];
}

static void generate_chunk(World *w, Chunk *c) {
    memset(c->blocks, 0, sizeof(c->blocks));
    int base_x = c->cx * CHUNK_SIZE;
    int base_z = c->cz * CHUNK_SIZE;

    for (int lz = 0; lz < CHUNK_SIZE; lz++) {
        for (int lx = 0; lx < CHUNK_SIZE; lx++) {
            int wx = base_x + lx;
            int wz = base_z + lz;
            int h = terrain_height(w->seed, wx, wz);

            int top, sub;
            if (h <= SEA_LEVEL + 1) {
                top = BLOCK_SAND;
                sub = BLOCK_SAND;
            } else if (h >= SNOW_HEIGHT) {
                top = BLOCK_SNOW;
                sub = BLOCK_STONE;
            } else {
                top = BLOCK_GRASS;
                sub = BLOCK_DIRT;
            }

            local_set(c, lx, 0, lz, BLOCK_BEDROCK);
            for (int y = 1; y < h - 3; y++) local_set(c, lx, y, lz, BLOCK_STONE);
            for (int y = h - 3; y < h; y++) {
                if (y >= 1) local_set(c, lx, y, lz, (uint8_t)sub);
            }
            if (h >= 1) local_set(c, lx, h, lz, (uint8_t)top);
            for (int y = h + 1; y <= SEA_LEVEL && y < CHUNK_HEIGHT; y++) {
                local_set(c, lx, y, lz, BLOCK_WATER);
            }
        }
    }

    /* Trees: evaluate source columns around this chunk so canopies cross borders. */
    for (int wz = base_z - 2; wz < base_z + CHUNK_SIZE + 2; wz++) {
        for (int wx = base_x - 2; wx < base_x + CHUNK_SIZE + 2; wx++) {
            int trunk, ground;
            if (!tree_at(w->seed, wx, wz, &trunk, &ground)) continue;
            int top_y = ground + trunk;
            int lx = wx - base_x;
            int lz = wz - base_z;

            /* Trunk */
            for (int y = ground + 1; y <= top_y; y++) {
                if (lx < 0 || lx >= CHUNK_SIZE || lz < 0 || lz >= CHUNK_SIZE) continue;
                uint8_t cur = local_get(c, lx, y, lz);
                if (cur == BLOCK_AIR || cur == BLOCK_LEAVES) local_set(c, lx, y, lz, BLOCK_LOG);
            }

            /* Canopy */
            for (int dy = -2; dy <= 1; dy++) {
                int y = top_y + dy;
                int rad = (dy <= -1) ? 2 : 1;
                for (int dz = -rad; dz <= rad; dz++) {
                    for (int dx = -rad; dx <= rad; dx++) {
                        if (rad == 2 && abs(dx) == 2 && abs(dz) == 2) continue;
                        if (dy == 1 && abs(dx) == 1 && abs(dz) == 1) continue;
                        int tx = lx + dx;
                        int tz = lz + dz;
                        if (tx < 0 || tx >= CHUNK_SIZE || tz < 0 || tz >= CHUNK_SIZE) continue;
                        if (y < 0 || y >= CHUNK_HEIGHT) continue;
                        if (local_get(c, tx, y, tz) == BLOCK_AIR) local_set(c, tx, y, tz, BLOCK_LEAVES);
                    }
                }
            }
        }
    }

    /* Re-apply saved player edits that fall inside this chunk. */
    for (int i = 0; i < w->edit_count; i++) {
        const BlockEdit *e = &w->edits[i];
        if (e->y < 0 || e->y >= CHUNK_HEIGHT) continue;
        if (e->x < base_x || e->x >= base_x + CHUNK_SIZE) continue;
        if (e->z < base_z || e->z >= base_z + CHUNK_SIZE) continue;
        c->blocks[chunk_index(e->x - base_x, e->y, e->z - base_z)] = (uint8_t)e->id;
    }

    c->dirty = true;
}

/* ------------------------------------------------------------------------- */
/* Block access / edits                                                      */
/* ------------------------------------------------------------------------- */

void world_set_edits(World *w, const BlockEdit *edits, int count) {
    free(w->edits);
    w->edits = NULL;
    w->edit_count = 0;
    w->edit_cap = 0;
    if (!edits || count <= 0) return;
    w->edits = (BlockEdit *)malloc((size_t)count * sizeof(BlockEdit));
    if (!w->edits) return;
    /* Copy only edits with a valid block id; ignore garbage from damaged files. */
    for (int i = 0; i < count; i++) {
        if (edits[i].y < 0 || edits[i].y >= CHUNK_HEIGHT) continue;
        if (edits[i].id >= BLOCK_COUNT) continue;
        w->edits[w->edit_count++] = edits[i];
    }
    w->edit_cap = count;
}

const BlockEdit *world_edits(const World *w, int *count) {
    if (count) *count = w->edit_count;
    return w->edits;
}

static uint8_t block_ex(const World *w, int x, int y, int z, bool *loaded) {
    if (y < 0) {
        if (loaded) *loaded = true;
        return BLOCK_BEDROCK;
    }
    if (y >= CHUNK_HEIGHT) {
        if (loaded) *loaded = true;
        return BLOCK_AIR;
    }
    int cx = floor_div(x, CHUNK_SIZE);
    int cz = floor_div(z, CHUNK_SIZE);
    Chunk *c = find_chunk(w, cx, cz);
    if (!c) {
        if (loaded) *loaded = false;
        return BLOCK_AIR;
    }
    if (loaded) *loaded = true;
    int lx = x - cx * CHUNK_SIZE;
    int lz = z - cz * CHUNK_SIZE;
    return c->blocks[chunk_index(lx, y, lz)];
}

uint8_t world_block(const World *w, int x, int y, int z) {
    bool loaded = false;
    uint8_t b = block_ex(w, x, y, z, &loaded);
    return loaded ? b : BLOCK_AIR;
}

void world_set_block(World *w, int x, int y, int z, uint8_t id) {
    if (y < 0 || y >= CHUNK_HEIGHT) return;
    int cx = floor_div(x, CHUNK_SIZE);
    int cz = floor_div(z, CHUNK_SIZE);
    Chunk *c = find_chunk(w, cx, cz);
    if (!c) return;
    int lx = x - cx * CHUNK_SIZE;
    int lz = z - cz * CHUNK_SIZE;
    int idx = chunk_index(lx, y, lz);
    if (c->blocks[idx] == id) return;
    c->blocks[idx] = id;
    c->dirty = true;
    record_edit(w, x, y, z, id);

    if (lx == 0) mark_dirty(w, cx - 1, cz);
    else if (lx == CHUNK_SIZE - 1) mark_dirty(w, cx + 1, cz);
    if (lz == 0) mark_dirty(w, cx, cz - 1);
    else if (lz == CHUNK_SIZE - 1) mark_dirty(w, cx, cz + 1);
}

int world_top_solid_y(const World *w, int x, int z) {
    for (int y = CHUNK_HEIGHT - 1; y >= 0; y--) {
        if (block_is_solid(world_block(w, x, y, z))) return y;
    }
    return -1;
}

/* ------------------------------------------------------------------------- */
/* Chunk meshing                                                             */
/* ------------------------------------------------------------------------- */

typedef struct MeshBuilder {
    float *vertices;
    float *texcoords;
    float *normals;
    unsigned char *colors;
    unsigned short *indices;
    int vcount, icount;
    int vcap, icap;
    bool overflow;
} MeshBuilder;

static void mb_init(MeshBuilder *mb) {
    memset(mb, 0, sizeof(*mb));
}

static void mb_free(MeshBuilder *mb) {
    free(mb->vertices);
    free(mb->texcoords);
    free(mb->normals);
    free(mb->colors);
    free(mb->indices);
    memset(mb, 0, sizeof(*mb));
}

static bool mb_reserve(MeshBuilder *mb, int add_v, int add_i) {
    if (mb->vcount + add_v > 65535) {
        mb->overflow = true;
        return false;
    }
    if (mb->vcount + add_v > mb->vcap) {
        int ncap = mb->vcap ? mb->vcap * 2 : 2048;
        while (ncap < mb->vcount + add_v) ncap *= 2;
        float *v = (float *)realloc(mb->vertices, (size_t)ncap * 3 * sizeof(float));
        float *t = (float *)realloc(mb->texcoords, (size_t)ncap * 2 * sizeof(float));
        float *n = (float *)realloc(mb->normals, (size_t)ncap * 3 * sizeof(float));
        unsigned char *c = (unsigned char *)realloc(mb->colors, (size_t)ncap * 4);
        if (!v || !t || !n || !c) {
            /* Keep old pointers if one realloc failed would be unsafe; bail out safely. */
            if (v) mb->vertices = v;
            if (t) mb->texcoords = t;
            if (n) mb->normals = n;
            if (c) mb->colors = c;
            mb->overflow = true;
            return false;
        }
        mb->vertices = v;
        mb->texcoords = t;
        mb->normals = n;
        mb->colors = c;
        mb->vcap = ncap;
    }
    if (mb->icount + add_i > mb->icap) {
        int ncap = mb->icap ? mb->icap * 2 : 4096;
        while (ncap < mb->icount + add_i) ncap *= 2;
        unsigned short *ix = (unsigned short *)realloc(mb->indices, (size_t)ncap * sizeof(unsigned short));
        if (!ix) {
            mb->overflow = true;
            return false;
        }
        mb->indices = ix;
        mb->icap = ncap;
    }
    return true;
}

static void mb_add_quad(MeshBuilder *mb, const float pos[4][3], const float uv[4][2],
                        const int normal[3], unsigned char shade) {
    if (!mb_reserve(mb, 4, 6)) return;
    unsigned short base = (unsigned short)mb->vcount;
    for (int k = 0; k < 4; k++) {
        int v = mb->vcount++;
        mb->vertices[v * 3 + 0] = pos[k][0];
        mb->vertices[v * 3 + 1] = pos[k][1];
        mb->vertices[v * 3 + 2] = pos[k][2];
        mb->texcoords[v * 2 + 0] = uv[k][0];
        mb->texcoords[v * 2 + 1] = uv[k][1];
        mb->normals[v * 3 + 0] = (float)normal[0];
        mb->normals[v * 3 + 1] = (float)normal[1];
        mb->normals[v * 3 + 2] = (float)normal[2];
        mb->colors[v * 4 + 0] = shade;
        mb->colors[v * 4 + 1] = shade;
        mb->colors[v * 4 + 2] = shade;
        mb->colors[v * 4 + 3] = 255;
    }
    int i = mb->icount;
    mb->indices[i + 0] = base;
    mb->indices[i + 1] = (unsigned short)(base + 1);
    mb->indices[i + 2] = (unsigned short)(base + 2);
    mb->indices[i + 3] = base;
    mb->indices[i + 4] = (unsigned short)(base + 2);
    mb->indices[i + 5] = (unsigned short)(base + 3);
    mb->icount += 6;
}

static void mb_upload(MeshBuilder *mb, Mesh *target, bool *has_target) {
    if (*has_target) {
        UnloadMesh(*target);
        memset(target, 0, sizeof(*target));
        *has_target = false;
    }
    if (mb->vcount == 0 || mb->icount == 0) {
        mb_free(mb);
        return;
    }
    Mesh m;
    memset(&m, 0, sizeof(m));
    m.vertexCount = mb->vcount;
    m.triangleCount = mb->icount / 3;
    m.vertices = mb->vertices;
    m.texcoords = mb->texcoords;
    m.normals = mb->normals;
    m.colors = mb->colors;
    m.indices = mb->indices;
    UploadMesh(&m, false);
    *target = m;
    *has_target = true;
    /* Arrays now belong to the uploaded mesh (freed by UnloadMesh). */
}

static void rebuild_chunk_mesh(World *w, Chunk *c) {
    MeshBuilder opaque, water;
    mb_init(&opaque);
    mb_init(&water);

    int base_x = c->cx * CHUNK_SIZE;
    int base_z = c->cz * CHUNK_SIZE;
    const float eps = 0.0006f;

    for (int y = 0; y < CHUNK_HEIGHT && !opaque.overflow && !water.overflow; y++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            for (int lx = 0; lx < CHUNK_SIZE; lx++) {
                uint8_t b = c->blocks[chunk_index(lx, y, lz)];
                if (b == BLOCK_AIR) continue;
                bool is_water = (b == BLOCK_WATER);
                MeshBuilder *mb = is_water ? &water : &opaque;
                int wx = base_x + lx;
                int wz = base_z + lz;

                for (int face = 0; face < FACE_COUNT; face++) {
                    int nx = wx + FACE_N[face][0];
                    int ny = y + FACE_N[face][1];
                    int nz = wz + FACE_N[face][2];
                    bool loaded = true;
                    uint8_t nb = block_ex(w, nx, ny, nz, &loaded);

                    bool show;
                    if (!loaded) {
                        /* Hide the cut face at the edge of the loaded world. */
                        show = false;
                    } else if (is_water) {
                        show = (nb == BLOCK_AIR);
                    } else {
                        show = !block_is_opaque(nb);
                    }
                    if (!show) continue;

                    int tile = block_face_tile(b, face);
                    int tc = tile % ATLAS_COLS;
                    int tr = tile / ATLAS_COLS;
                    float u0 = (float)tc / ATLAS_COLS + eps;
                    float u1 = (float)(tc + 1) / ATLAS_COLS - eps;
                    float v0 = (float)tr / ATLAS_ROWS + eps;
                    float v1 = (float)(tr + 1) / ATLAS_ROWS - eps;

                    float pos[4][3];
                    float uv[4][2];
                    for (int k = 0; k < 4; k++) {
                        pos[k][0] = (float)(wx + (int)FACE_CORNERS[face][k][0]);
                        pos[k][1] = (float)(y + (int)FACE_CORNERS[face][k][1]);
                        pos[k][2] = (float)(wz + (int)FACE_CORNERS[face][k][2]);
                        uv[k][0] = u0 + FACE_UV[k][0] * (u1 - u0);
                        uv[k][1] = v0 + FACE_UV[k][1] * (v1 - v0);
                    }
                    unsigned char shade = (unsigned char)(255.0f * FACE_SHADE[face] + 0.5f);
                    mb_add_quad(mb, pos, uv, FACE_N[face], shade);
                    if (mb->overflow) break;
                }
            }
        }
    }

    mb_upload(&opaque, &c->mesh, &c->has_mesh);
    mb_upload(&water, &c->water_mesh, &c->has_water);
    c->dirty = false;
}

/* ------------------------------------------------------------------------- */
/* Init / shutdown / spawn                                                   */
/* ------------------------------------------------------------------------- */

void world_init(World *w, uint32_t seed, Texture2D atlas) {
    memset(w, 0, sizeof(*w));
    w->seed = seed;
    w->opaque_material = LoadMaterialDefault();
    w->water_material = LoadMaterialDefault();
    w->opaque_material.maps[MATERIAL_MAP_DIFFUSE].texture = atlas;
    w->water_material.maps[MATERIAL_MAP_DIFFUSE].texture = atlas;
}

void world_shutdown(World *w) {
    for (int i = w->chunk_count - 1; i >= 0; i--) remove_chunk(w, i);
    unload_material_keep_textures(&w->opaque_material);
    unload_material_keep_textures(&w->water_material);
    free(w->edits);
    memset(w, 0, sizeof(*w));
}

bool world_find_spawn(const World *w, float *spawn_x, float *spawn_y, float *spawn_z) {
    int spawn_wx = 0, spawn_wz = 0;
    bool found = false;
    for (int r = 0; r <= 96 && !found; r++) {
        for (int dz = -r; dz <= r && !found; dz++) {
            for (int dx = -r; dx <= r && !found; dx++) {
                if (abs(dx) != r && abs(dz) != r) continue;
                int h = terrain_height(w->seed, dx, dz);
                if (h <= SEA_LEVEL + 2 || h >= 40) continue;
                /* Keep trees far enough that canopies do not block the spawning view. */
                bool near_tree = false;
                for (int oz = -4; oz <= 4 && !near_tree; oz++) {
                    for (int ox = -4; ox <= 4 && !near_tree; ox++) {
                        int trunk, g;
                        if (tree_at(w->seed, dx + ox, dz + oz, &trunk, &g)) near_tree = true;
                    }
                }
                if (near_tree) continue;
                spawn_wx = dx;
                spawn_wz = dz;
                found = true;
            }
        }
    }

    int top = terrain_height(w->seed, spawn_wx, spawn_wz);
    if (spawn_x) *spawn_x = (float)spawn_wx + 0.5f;
    if (spawn_y) *spawn_y = (float)(top + 1);
    if (spawn_z) *spawn_z = (float)spawn_wz + 0.5f;
    return found;
}

void world_prepare_area(World *w, float center_x, float center_z) {
    int pcx = floor_div((int)floorf(center_x), CHUNK_SIZE);
    int pcz = floor_div((int)floorf(center_z), CHUNK_SIZE);
    for (int dz = -LOAD_RADIUS; dz <= LOAD_RADIUS; dz++) {
        for (int dx = -LOAD_RADIUS; dx <= LOAD_RADIUS; dx++) {
            Chunk *c = add_chunk(w, pcx + dx, pcz + dz);
            if (c) generate_chunk(w, c);
        }
    }
    for (int i = 0; i < w->chunk_count; i++) rebuild_chunk_mesh(w, w->chunks[i]);
}

/* ------------------------------------------------------------------------- */
/* Streaming update                                                          */
/* ------------------------------------------------------------------------- */

void world_update(World *w, float px, float pz) {
    int pcx = floor_div((int)floorf(px), CHUNK_SIZE);
    int pcz = floor_div((int)floorf(pz), CHUNK_SIZE);

    for (int i = w->chunk_count - 1; i >= 0; i--) {
        Chunk *c = w->chunks[i];
        if (abs(c->cx - pcx) > UNLOAD_RADIUS || abs(c->cz - pcz) > UNLOAD_RADIUS) {
            remove_chunk(w, i);
        }
    }

    /* Generate a couple of nearby missing chunks per call. */
    for (int n = 0; n < 2; n++) {
        if (w->chunk_count >= MAX_CHUNKS) break;
        int best_d = INT_MAX, bcx = 0, bcz = 0;
        bool found = false;
        for (int dz = -LOAD_RADIUS; dz <= LOAD_RADIUS; dz++) {
            for (int dx = -LOAD_RADIUS; dx <= LOAD_RADIUS; dx++) {
                int d2 = dx * dx + dz * dz;
                if (d2 > LOAD_RADIUS * LOAD_RADIUS + LOAD_RADIUS) continue;
                int cx = pcx + dx;
                int cz = pcz + dz;
                if (find_chunk(w, cx, cz)) continue;
                if (d2 < best_d) {
                    best_d = d2;
                    bcx = cx;
                    bcz = cz;
                    found = true;
                }
            }
        }
        if (!found) break;
        Chunk *c = add_chunk(w, bcx, bcz);
        if (!c) break;
        generate_chunk(w, c);
        mark_dirty(w, bcx - 1, bcz);
        mark_dirty(w, bcx + 1, bcz);
        mark_dirty(w, bcx, bcz - 1);
        mark_dirty(w, bcx, bcz + 1);
    }

    /* Remesh a few dirty chunks per call, nearest first. */
    for (int n = 0; n < 3; n++) {
        Chunk *best = NULL;
        int best_d = INT_MAX;
        for (int i = 0; i < w->chunk_count; i++) {
            Chunk *c = w->chunks[i];
            if (!c->dirty) continue;
            int dx = c->cx - pcx;
            int dz = c->cz - pcz;
            int d2 = dx * dx + dz * dz;
            if (d2 < best_d) {
                best_d = d2;
                best = c;
            }
        }
        if (!best) break;
        rebuild_chunk_mesh(w, best);
    }
}

/* ------------------------------------------------------------------------- */
/* Rendering                                                                 */
/* ------------------------------------------------------------------------- */

void world_render_opaque(const World *w) {
    Matrix transform = MatrixTranslate(0.0f, 0.0f, 0.0f);
    for (int i = 0; i < w->chunk_count; i++) {
        const Chunk *c = w->chunks[i];
        if (c->has_mesh) DrawMesh(c->mesh, w->opaque_material, transform);
    }
}

void world_render_water(const World *w) {
    Matrix transform = MatrixTranslate(0.0f, 0.0f, 0.0f);
    BeginBlendMode(BLEND_ALPHA);
    for (int i = 0; i < w->chunk_count; i++) {
        const Chunk *c = w->chunks[i];
        if (c->has_water) DrawMesh(c->water_mesh, w->water_material, transform);
    }
    EndBlendMode();
}

/* ------------------------------------------------------------------------- */
/* Voxel ray casting (Amanatides & Woo)                                      */
/* ------------------------------------------------------------------------- */

bool world_raycast(const World *w, Vector3 origin, Vector3 dir, float max_dist, BlockRayHit *hit) {
    if (hit) memset(hit, 0, sizeof(*hit));
    float len = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (len < 1e-6f) return false;
    dir.x /= len;
    dir.y /= len;
    dir.z /= len;

    int x = (int)floorf(origin.x);
    int y = (int)floorf(origin.y);
    int z = (int)floorf(origin.z);

    int step_x = dir.x > 0.0f ? 1 : -1;
    int step_y = dir.y > 0.0f ? 1 : -1;
    int step_z = dir.z > 0.0f ? 1 : -1;

    float t_delta_x = dir.x != 0.0f ? fabsf(1.0f / dir.x) : INFINITY;
    float t_delta_y = dir.y != 0.0f ? fabsf(1.0f / dir.y) : INFINITY;
    float t_delta_z = dir.z != 0.0f ? fabsf(1.0f / dir.z) : INFINITY;

    float t_max_x = dir.x != 0.0f
        ? (step_x > 0 ? ((float)(x + 1) - origin.x) : (origin.x - (float)x)) * t_delta_x
        : INFINITY;
    float t_max_y = dir.y != 0.0f
        ? (step_y > 0 ? ((float)(y + 1) - origin.y) : (origin.y - (float)y)) * t_delta_y
        : INFINITY;
    float t_max_z = dir.z != 0.0f
        ? (step_z > 0 ? ((float)(z + 1) - origin.z) : (origin.z - (float)z)) * t_delta_z
        : INFINITY;

    int px = x, py = y, pz = z;
    float t = 0.0f;

    while (t <= max_dist) {
        if (y >= 0 && y < CHUNK_HEIGHT) {
            uint8_t b = world_block(w, x, y, z);
            if (block_is_solid(b)) {
                if (hit) {
                    hit->hit = true;
                    hit->x = x; hit->y = y; hit->z = z;
                    hit->px = px; hit->py = py; hit->pz = pz;
                }
                return true;
            }
        }
        if (t_max_x < t_max_y && t_max_x < t_max_z) {
            px = x; py = y; pz = z;
            t = t_max_x;
            x += step_x;
            t_max_x += t_delta_x;
        } else if (t_max_y < t_max_z) {
            px = x; py = y; pz = z;
            t = t_max_y;
            y += step_y;
            t_max_y += t_delta_y;
        } else {
            px = x; py = y; pz = z;
            t = t_max_z;
            z += step_z;
            t_max_z += t_delta_z;
        }
    }
    return false;
}
