#include "mesher.h"
#include "rlgl.h"
#include <string.h>
#include <math.h>

static const int FACE_N[FACE_COUNT][3] = { { 1, 0, 0 },  { -1, 0, 0 }, { 0, 1, 0 },
                                           { 0, -1, 0 }, { 0, 0, 1 },  { 0, 0, -1 } };

static const float FACE_SHADE[FACE_COUNT] = { 0.86f, 0.78f, 1.00f, 0.55f, 0.92f, 0.80f };

/* Quad corners in CCW order starting at bottom-left (as seen from outside). */
static const float FACE_CORNERS[FACE_COUNT][4][3] = {
    /* +X */ { { 1, 0, 1 }, { 1, 0, 0 }, { 1, 1, 0 }, { 1, 1, 1 } },
    /* -X */ { { 0, 0, 0 }, { 0, 0, 1 }, { 0, 1, 1 }, { 0, 1, 0 } },
    /* +Y */ { { 0, 1, 1 }, { 1, 1, 1 }, { 1, 1, 0 }, { 0, 1, 0 } },
    /* -Y */ { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 0, 1 }, { 0, 0, 1 } },
    /* +Z */ { { 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 } },
    /* -Z */ { { 1, 0, 0 }, { 0, 0, 0 }, { 0, 1, 0 }, { 1, 1, 0 } }
};

/* UV inside a tile for the quad corners: bottom-left, bottom-right, top-right, top-left.
 * Tile space: x from left, y from top of the PNG. */
static const float FACE_UV[4][2] = { { 0.0f, 1.0f }, { 1.0f, 1.0f }, { 1.0f, 0.0f }, { 0.0f, 0.0f } };

/* ------------------------------------------------------------------------- */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------- */

typedef struct Lighting {
    uint8_t sky, power, hue;
} Lighting;
typedef struct MeshBuilder {
    Lighting lit;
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

static void mb_add_quad_ao(MeshBuilder *mb, const float pos[4][3], const float uv[4][2], const int normal[3],
                           const unsigned char shade[4]) {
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
        mb->colors[v * 4 + 0] = shade[k];
        mb->colors[v * 4 + 1] = mb->lit.sky;
        mb->colors[v * 4 + 2] = mb->lit.power;
        mb->colors[v * 4 + 3] = mb->lit.hue;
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

/* Single plane rendered from both sides (cross-shaped plants are visible from
 * every angle without relying on backface-culling state). */
static void mb_add_plane_double(MeshBuilder *mb, const float pos[4][3], const float uv[4][2],
                                const unsigned char shade[4]) {
    static const int normal[3] = { 0, 1, 0 };
    mb_add_quad_ao(mb, pos, uv, normal, shade);
    float rpos[4][3];
    float ruv[4][2];
    unsigned char rshade[4];
    for (int k = 0; k < 4; k++) {
        int s = 3 - k;
        rpos[k][0] = pos[s][0];
        rpos[k][1] = pos[s][1];
        rpos[k][2] = pos[s][2];
        ruv[k][0] = uv[s][0];
        ruv[k][1] = uv[s][1];
        rshade[k] = shade[s];
    }
    mb_add_quad_ao(mb, rpos, ruv, normal, rshade);
}

static void tile_uv_bounds(int tile, float *u0, float *u1, float *v0, float *v1) {
    const float eps = 0.0006f;
    int tc = tile % ATLAS_COLS;
    int tr = tile / ATLAS_COLS;
    *u0 = (float)tc / ATLAS_COLS + eps;
    *u1 = (float)(tc + 1) / ATLAS_COLS - eps;
    *v0 = (float)tr / ATLAS_ROWS + eps;
    *v1 = (float)(tr + 1) / ATLAS_ROWS - eps;
}

/* Two diagonal quads forming the usual X-shaped plant silhouette. The full
 * tile (including its transparent margins) is mapped onto a block; the
 * alpha-tested shader removes the background, so the visible stem/flower keeps
 * the proportions painted in the tile. Bounds come from the block model. */
static void emit_cross(MeshBuilder *mb, int wx, int y, int wz, int tile, float half, float y0_off,
                       float y1_off, unsigned char shade_top, unsigned char shade_bottom) {
    float u0, u1, v0, v1;
    tile_uv_bounds(tile, &u0, &u1, &v0, &v1);
    float uv[4][2] = { { u0, v1 }, { u1, v1 }, { u1, v0 }, { u0, v0 } };
    unsigned char shade[4] = { shade_bottom, shade_bottom, shade_top, shade_top };
    float cx = (float)wx + 0.5f;
    float cz = (float)wz + 0.5f;
    /* Most plant/torch tiles keep the bottom pixel row transparent; sink the
     * quad by one texel so the visible stem meets the ground cleanly. */
    float y0 = (float)y + y0_off;
    float y1 = (float)y + y1_off;
    float p1[4][3] = { { cx - half, y0, cz - half },
                       { cx + half, y0, cz + half },
                       { cx + half, y1, cz + half },
                       { cx - half, y1, cz - half } };
    float p2[4][3] = { { cx - half, y0, cz + half },
                       { cx + half, y0, cz - half },
                       { cx + half, y1, cz - half },
                       { cx - half, y1, cz + half } };
    mb_add_plane_double(mb, p1, uv, shade);
    mb_add_plane_double(mb, p2, uv, shade);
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
    /* On the VBO renderer only the index pointer is still consulted by
       DrawMesh. Keep CPU arrays for the fixed function fallback. */
    if (rlGetVersion() != RL_OPENGL_11) {
        free(m.vertices);
        m.vertices = NULL;
        free(m.normals);
        m.normals = NULL;
        free(m.texcoords);
        m.texcoords = NULL;
        free(m.colors);
        m.colors = NULL;
    }
    *target = m;
    *has_target = true;
    memset(mb, 0, sizeof(*mb));
}

/* One immutable, six-block halo for AO, face culling and illumination.
 * Worker threads never access mutable chunks or call the graphics API. */
#define PAD 6
#define SIDE (16 + 2 * PAD)
#define CELLS (SIDE * SIDE * SIDE)
struct MeshWork {
    const BlockModels *models;
    bool underground;
    BlockId block[CELLS];
    uint16_t state[CELLS];
    uint8_t present[CELLS], light[CELLS], sky[CELLS], hue[CELLS];
    MeshBuilder parts[5];
};
static int offset(int x, int y, int z) {
    return ((y + PAD) * SIDE + z + PAD) * SIDE + x + PAD;
}
static BlockId block_ex(const MeshWork *m, int x, int y, int z, bool *loaded) {
    int i = offset(x, y, z);
    *loaded = m->present[i];
    return m->block[i];
}

MeshWork *mesh_snapshot(const World *w, Coord key) {
    MeshWork *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    m->models = w->models;
    // Do not seed skylight at the top of a deep cave's snapshot.
    m->underground = key.y < -1;
    for (int y = -1; y <= 1; y++)
        for (int z = -1; z <= 1; z++)
            for (int x = -1; x <= 1; x++) {
                Chunk *c = world_chunk(w, (Coord){ key.x + x, key.y + y, key.z + z });
                if (!c || c->generating) continue;
                int x0 = x < 0 ? -PAD : x * 16, x1 = x > 0 ? 16 + PAD : (x + 1) * 16;
                int y0 = y < 0 ? -PAD : y * 16, y1 = y > 0 ? 16 + PAD : (y + 1) * 16;
                int z0 = z < 0 ? -PAD : z * 16, z1 = z > 0 ? 16 + PAD : (z + 1) * 16;
                for (int j = y0; j < y1; j++)
                    for (int k = z0; k < z1; k++) {
                        int index = offset(x0, j, k);
                        memset(m->present + index, 1, x1 - x0);
                        if (c->blocks.states)
                            memcpy(m->state + index, c->blocks.states + chunk_index(x0, j, k),
                                   (x1 - x0) * sizeof(uint16_t));
                        for (int i = x0; i < x1; i++)
                            m->block[index++] = chunk_get(&c->blocks, chunk_index(i, j, k));
                    }
            }
    return m;
}

// Sunlight enters open columns and diffuses into neighboring tunnels. Keep
// a separate flood for artificial lights so day/night can change per frame.
static bool flood(MeshWork *m, bool sky) {
    uint16_t queue[CELLS];
    uint8_t *values = sky ? m->sky : m->light;
    int tail = 0;
    if (sky) {
        for (int z = 0; z < SIDE; z++)
            for (int x = 0; x < SIDE; x++)
                for (int y = SIDE - 1; y >= 0; y--) {
                    int i = (y * SIDE + z) * SIDE + x;
                    if (block_is_opaque(m->block[i])) break;
                    values[i] = 7;
                    queue[tail++] = i;
                }
    } else
        for (int i = 0; i < CELLS; i++)
            if (block_bright(m->block[i], m->state[i])) {
                values[i] = 7;
                m->hue[i] = m->block[i] == BLOCK_PORTAL || m->block[i] == BLOCK_CRYSTAL           ? 130
                            : m->block[i] == BLOCK_VOLTAIC_ORE || m->block[i] == BLOCK_SKY_FLOWER ? 240
                                                                                                  : 30;
                queue[tail++] = i;
            }
    const int steps[] = { 1, -1, SIDE, -SIDE, SIDE * SIDE, -SIDE * SIDE };
    for (int head = 0; head < tail; head++) {
        int i = queue[head], level = values[i] - 1;
        if (!level) continue;
        int xyz[] = { i % SIDE, (i / SIDE) % SIDE, i / (SIDE * SIDE) };
        for (int k = 0; k < 6; k++) {
            if (xyz[k / 2] == ((k & 1) ? 0 : SIDE - 1)) continue;
            int n = i + steps[k];
            if (!values[n] && m->present[n] && !block_is_opaque(m->block[n])) {
                values[n] = level;
                if (!sky) m->hue[n] = m->hue[i];
                queue[tail++] = n;
            }
        }
    }
    return tail > 0;
}
static Lighting illumination(const MeshWork *w, int x, int y, int z) {
    int i = offset(x, y, z);
    int sky = w->sky[i] * 36;
    // Trace an angled ray towards the open sky through the snapshot halo.
    for (int k = 1; k <= 5 && sky; k++)
        if (block_is_opaque(w->block[offset(x + k / 2, y + k, z)])) {
            sky = sky * 2 / 3;
            break;
        }
    return (Lighting){ sky, w->light[i] * 36, w->hue[i] };
}
static float light_at(const MeshWork *w, int x, int y, int z) {
    return w->light[offset(x, y, z)] / 7.0f;
}

static void compute_face_shade(const MeshWork *w, int wx, int y, int wz, int face, bool lights_nearby,
                               unsigned char corner_shade[4]) {
    int nx = wx + FACE_N[face][0];
    int ny = y + FACE_N[face][1];
    int nz = wz + FACE_N[face][2];
    /* Face-local axes for corner probing. */
    int axis = face >> 1;         /* 0 = x, 1 = y, 2 = z */
    int a1 = (axis == 0) ? 1 : 0; /* first tangential axis */
    int a2 = (axis == 2) ? 1 : 2; /* second tangential axis */
    int outward[3] = { FACE_N[face][0], FACE_N[face][1], FACE_N[face][2] };
    int base_pos[3] = { wx, y, wz };
    /* Torch contribution is per-face (cheap), sampled at face center. */
    float torch = 0.0f;
    if (lights_nearby) torch = light_at(w, nx, ny, nz);
    for (int corner = 0; corner < 4; corner++) {
        /* Corner offsets in tangential axes: (-,-), (+,-), (+,+), (-,+)
         * matching FACE_CORNERS order for each face. */
        int s1 = FACE_CORNERS[face][corner][a1] ? 1 : -1;
        int s2 = FACE_CORNERS[face][corner][a2] ? 1 : -1;
        int p1[3], p2[3], pc[3];
        for (int k = 0; k < 3; k++) {
            p1[k] = base_pos[k] + outward[k];
            p2[k] = p1[k];
            pc[k] = p1[k];
        }
        p1[a1] += s1;
        p2[a2] += s2;
        pc[a1] += s1;
        pc[a2] += s2;
        bool l1 = true, l2 = true, lc = true;
        BlockId b1 = block_ex(w, p1[0], p1[1], p1[2], &l1);
        BlockId b2 = block_ex(w, p2[0], p2[1], p2[2], &l2);
        BlockId bc = block_ex(w, pc[0], pc[1], pc[2], &lc);
        int occ = 0;
        if (l1 && block_is_opaque(b1)) occ++;
        if (l2 && block_is_opaque(b2)) occ++;
        if (lc && block_is_opaque(bc) && !(l1 && block_is_opaque(b1)) && !(l2 && block_is_opaque(b2))) occ++;
        float dim = 1.0f - 0.18f * (float)occ;
        /* Torch light lifts the face toward fully bright. */
        dim = dim + torch * (1.0f - dim) * 0.85f;
        corner_shade[corner] = (unsigned char)(255.0f * dim * FACE_SHADE[face] + 0.5f);
    }
}

static int model_face_tile(const BlockModel *model, BlockId b, int face) {
    if (model && model->tile[face] >= 0) return model->tile[face];
    return block_face_tile(b, face);
}

static int box_face_tile(const BlockModel *model, const BlockModelBox *box, BlockId b, int face) {
    if (box->tile[face] >= 0) return box->tile[face];
    return model_face_tile(model, b, face);
}

static void emit_face_quad(MeshBuilder *mb, int wx, int y, int wz, const float from[3], const float to[3],
                           int face, int tile, const unsigned char shade[4]) {
    float u0, u1, v0, v1;
    tile_uv_bounds(tile, &u0, &u1, &v0, &v1);
    float pos[4][3];
    float uv[4][2];
    for (int k = 0; k < 4; k++) {
        for (int axis = 0; axis < 3; axis++) {
            float rel = from[axis] + (float)FACE_CORNERS[face][k][axis] * (to[axis] - from[axis]);
            int base = (axis == 0) ? wx : (axis == 1) ? y : wz;
            pos[k][axis] = (float)base + rel;
        }
        uv[k][0] = u0 + FACE_UV[k][0] * (u1 - u0);
        uv[k][1] = v0 + FACE_UV[k][1] * (v1 - v0);
    }
    mb_add_quad_ao(mb, pos, uv, FACE_N[face], shade);
}

static void mesh_cross_block(const MeshWork *w, int wx, int y, int wz, BlockId b, const BlockModel *model,
                             MeshBuilder *mb, bool lights_nearby) {
    bool emissive = block_is_emissive(b);
    int tile = model ? model_face_tile(model, b, FACE_PY) : block_face_tile(b, FACE_PY);
    float half = model ? model->cross_half : ((b == BLOCK_TORCH) ? 0.26f : 0.34f);
    float y0 = model ? model->cross_y0 : -0.0625f;
    float y1 = model ? model->cross_y1 : 1.0f;
    float boost = (!emissive && lights_nearby) ? light_at(w, wx, y, wz) : 0.0f;
    unsigned char top = emissive ? 255 : 250;
    unsigned char bottom = emissive ? 255 : (unsigned char)(255.0f * (0.88f + 0.12f * boost) + 0.5f);
    mb->lit = illumination(w, wx, y, wz);
    emit_cross(mb, wx, y, wz, tile, half, y0, y1, top, bottom);
}

/* Coalesce only flat, equally lit faces. A merged rectangle carries its
   repeat count in the integer part of each atlas UV. */
typedef struct PatchFace {
    uint8_t tile, shade;
    Lighting light;
} PatchFace;
static bool same(PatchFace a, PatchFace b) {
    return !memcmp(&a, &b, sizeof a);
}
static void flush_faces(PatchFace *faces, MeshBuilder *mb) {
    for (int face = 0; face < 6; face++)
        for (int plane = 0; plane < 16; plane++) {
            int axis = face / 2, u = axis == 0 ? 2 : 0, v = axis == 1 ? 2 : 1;
            PatchFace *slice = faces + (face * 16 + plane) * 256;
            for (int j = 0; j < 16; j++)
                for (int i = 0; i < 16; i++) {
                    PatchFace *p = slice + j * 16 + i;
                    if (!p->tile) continue;
                    int width = 1, height = 1;
                    while (i + width < 16 && same(*p, p[width])) width++;
                    while (j + height < 16) {
                        int k = 0;
                        while (k < width && same(*p, p[height * 16 + k])) k++;
                        if (k != width) break;
                        height++;
                    }
                    int base[3];
                    base[axis] = plane;
                    base[u] = i;
                    base[v] = j;
                    float from[3] = { 0 }, to[3] = { 1, 1, 1 };
                    to[u] = width;
                    to[v] = height;
                    unsigned char shade[4];
                    memset(shade, p->shade, sizeof shade);
                    mb->lit = p->light;
                    int first = mb->vcount;
                    emit_face_quad(mb, base[0], base[1], base[2], from, to, face, p->tile - 1, shade);
                    for (int k = first; k < mb->vcount; k++) {
                        mb->texcoords[2 * k] += width - 1;
                        mb->texcoords[2 * k + 1] += height - 1;
                    }
                    for (int k = 0; k < height; k++) memset(p + 16 * k, 0, width * sizeof *p);
                }
        }
}
static void smooth_block_light(const MeshWork *w, MeshBuilder *mb, int x, int y, int z, int face) {
    int axis = face / 2, u = axis == 0 ? 1 : 0, v = axis == 2 ? 1 : 2;
    const int stride[] = { 1, SIDE * SIDE, SIDE };
    int a = offset(x, y, z);
    for (int k = 0; k < 4; k++) {
        int dx = FACE_CORNERS[face][k][u] ? stride[u] : -stride[u];
        int dy = FACE_CORNERS[face][k][v] ? stride[v] : -stride[v];
        int light = w->light[a] + w->light[a + dx] + w->light[a + dy] + w->light[a + dx + dy];
        mb->colors[4 * (mb->vcount - 4 + k) + 2] = light * 9;
    }
}

static void mesh_cube_block(PatchFace *faces, const MeshWork *w, int wx, int y, int wz, BlockId b,
                            const BlockModel *model, bool lights_nearby, MeshBuilder *opaque,
                            MeshBuilder *emissive, MeshBuilder *transparent) {
    static const float unit_from[3] = { 0.0f, 0.0f, 0.0f };
    static const float unit_to[3] = { 1.0f, 1.0f, 1.0f };
    bool is_emissive = block_bright(b, w->state[offset(wx, y, wz)]);
    bool is_transparent = block_is_transparent(b);
    MeshBuilder *mb = is_transparent ? transparent : (is_emissive ? emissive : opaque);
    for (int face = 0; face < FACE_COUNT; face++) {
        int nx = wx + FACE_N[face][0];
        int ny = y + FACE_N[face][1];
        int nz = wz + FACE_N[face][2];
        bool loaded = true;
        BlockId nb = block_ex(w, nx, ny, nz, &loaded);
        bool show;
        if (!loaded) {
            /* Hide the cut face at the edge of the loaded world. */
            show = false;
        } else if (nb == b) {
            /* Adjacent identical blocks share a face. Keep only the outside shell. */
            show = false;
        } else {
            show = !block_is_opaque(nb);
        }
        if (!show) continue;
        int tile = model_face_tile(model, b, face);
        if (b == BLOCK_LAMP && is_emissive) tile = TILE_LANTERN;
        unsigned char shade[4];
        if (is_emissive) {
            for (int k = 0; k < 4; k++) shade[k] = 255;
        } else {
            compute_face_shade(w, wx, y, wz, face, lights_nearby, shade);
        }
        mb->lit = illumination(w, nx, ny, nz);
        if (!is_emissive && !is_transparent && !mb->lit.power && shade[0] == shade[1] &&
            shade[1] == shade[2] && shade[2] == shade[3]) {
            int axes[] = { wx, y, wz }, axis = face / 2;
            int index = face * 4096 + axes[axis] * 256 + (axis == 1 ? wz : y) * 16 + (axis == 0 ? wz : wx);
            faces[index] = (PatchFace){ tile + 1, shade[0], mb->lit };
        } else {
            emit_face_quad(mb, wx, y, wz, unit_from, unit_to, face, tile, shade);
            if (!mb->overflow && !is_emissive && mb->lit.power) smooth_block_light(w, mb, nx, ny, nz, face);
        }
        if (mb->overflow) break;
    }
}

static void mesh_box_block(const MeshWork *w, int wx, int y, int wz, BlockId b, const BlockModel *model,
                           bool lights_nearby, MeshBuilder *opaque, MeshBuilder *emissive,
                           MeshBuilder *transparent) {
    bool is_emissive = block_bright(b, w->state[offset(wx, y, wz)]);
    bool is_transparent = block_is_transparent(b);
    MeshBuilder *mb = is_transparent ? transparent : (is_emissive ? emissive : opaque);
    for (int bi = 0; bi < model->box_count; bi++) {
        const BlockModelBox *box = &model->boxes[bi];
        for (int face = 0; face < FACE_COUNT; face++) {
            int axis = face >> 1;
            bool positive = FACE_N[face][axis] > 0;
            float plane = positive ? box->to[axis] : box->from[axis];
            bool on_boundary = positive ? (plane >= 1.0f - 1e-4f) : (plane <= 1e-4f);
            bool show = true;
            if (on_boundary) {
                int nx = wx + FACE_N[face][0];
                int ny = y + FACE_N[face][1];
                int nz = wz + FACE_N[face][2];
                bool loaded = true;
                BlockId nb = block_ex(w, nx, ny, nz, &loaded);
                if (!loaded)
                    show = false;
                else if ((is_transparent || b == BLOCK_LAVA || b == BLOCK_PORTAL) && nb == b)
                    show = false;
                else
                    show = !block_is_opaque(nb);
            }
            if (!show) continue;
            int tile = box_face_tile(model, box, b, face);
            unsigned char shade[4];
            if (is_emissive) {
                for (int k = 0; k < 4; k++) shade[k] = 255;
            } else if (on_boundary) {
                compute_face_shade(w, wx, y, wz, face, lights_nearby, shade);
            } else {
                unsigned char s = (unsigned char)(255.0f * FACE_SHADE[face] + 0.5f);
                for (int k = 0; k < 4; k++) shade[k] = s;
            }
            mb->lit = illumination(w, wx + FACE_N[face][0], y + FACE_N[face][1], wz + FACE_N[face][2]);
            emit_face_quad(mb, wx, y, wz, box->from, box->to, face, tile, shade);
            if (mb->overflow) break;
        }
        if (mb->overflow) break;
    }
}

static void mesh_water_block(const MeshWork *w, int wx, int y, int wz, BlockId b, bool lights_nearby,
                             MeshBuilder *water) {
    static const float unit_from[3] = { 0.0f, 0.0f, 0.0f };
    static const float unit_to[3] = { 1.0f, 1.0f, 1.0f };
    for (int face = 0; face < FACE_COUNT; face++) {
        int nx = wx + FACE_N[face][0];
        int ny = y + FACE_N[face][1];
        int nz = wz + FACE_N[face][2];
        bool loaded = true;
        BlockId nb = block_ex(w, nx, ny, nz, &loaded);
        if (!loaded || block_has_water(nb) || (nb != BLOCK_AIR && !block_is_flora(nb))) continue;
        water->lit = illumination(w, nx, ny, nz);
        unsigned char shade[4];
        compute_face_shade(w, wx, y, wz, face, lights_nearby, shade);
        emit_face_quad(water, wx, y, wz, unit_from, unit_to, face, block_face_tile(b, face), shade);
        if (water->overflow) break;
    }
}

void mesh_build(MeshWork *w) {
    MeshBuilder opaque, cutout, emissive, transparent, water;
    mb_init(&opaque);
    mb_init(&cutout);
    mb_init(&emissive);
    mb_init(&transparent);
    mb_init(&water);

    /* Bake all lighting against the same snapshot used for face culling. */
    if (!w->underground) flood(w, true);
    bool lights_nearby = flood(w, false);
    PatchFace faces[6 * 4096] = { 0 };

    for (int y = 0; y < CHUNK_HEIGHT && !opaque.overflow && !cutout.overflow && !emissive.overflow &&
                    !transparent.overflow && !water.overflow;
         y++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            for (int lx = 0; lx < CHUNK_SIZE; lx++) {
                BlockId b = w->block[offset(lx, y, lz)];
                if (b == BLOCK_AIR) continue;
                int wx = lx;
                int wz = lz;

                uint16_t state = w->state[offset(lx, y, lz)];
                if (block_has_water(b) || (state & ST_WET && b >= BLOCK_STONE_SLAB)) {
                    mesh_water_block(w, wx, y, wz, BLOCK_WATER, lights_nearby, &water);
                    if (b == BLOCK_WATER) continue;
                }

                BlockModel resolved;
                const BlockModel *model = block_resolve(w->models, b, state, &resolved);
                BlockModelKind kind =
                    model ? model->kind
                          : ((block_is_flora(b) || b == BLOCK_TORCH) ? BLOCK_MODEL_CROSS : BLOCK_MODEL_CUBE);
                if (kind == BLOCK_MODEL_CROSS) {
                    mesh_cross_block(w, wx, y, wz, b, model, block_is_emissive(b) ? &emissive : &cutout,
                                     lights_nearby);
                } else if (kind == BLOCK_MODEL_BOXES && model && model->box_count > 0) {
                    mesh_box_block(w, wx, y, wz, b, model, lights_nearby, &opaque, &emissive, &transparent);
                } else {
                    mesh_cube_block(faces, w, wx, y, wz, b, model, lights_nearby, &opaque, &emissive,
                                    &transparent);
                }
            }
        }
    }

    flush_faces(faces, &opaque);
    w->parts[0] = opaque;
    w->parts[1] = cutout;
    w->parts[2] = emissive;
    w->parts[3] = transparent;
    w->parts[4] = water;
}

size_t mesh_size(const MeshWork *job) {
    size_t bytes = 0;
    for (int i = 0; i < 5; i++) {
        const MeshBuilder *b = &job->parts[i];
        if (b->overflow) return SIZE_MAX;
        size_t vertices = rlGetVersion() == RL_OPENGL_11 ? b->vcap : b->vcount;
        bytes += vertices * 36 + (b->icap + b->icount) * 2;
    }
    return bytes;
}
void mesh_install(MeshWork *job, Chunk *c) {
    mb_upload(&job->parts[0], &c->mesh, &c->has_mesh);
    mb_upload(&job->parts[1], &c->cutout_mesh, &c->has_cutout);
    mb_upload(&job->parts[2], &c->emissive_mesh, &c->has_emissive);
    mb_upload(&job->parts[3], &c->transparent_mesh, &c->has_transparent);
    mb_upload(&job->parts[4], &c->water_mesh, &c->has_water);
}
void mesh_discard(MeshWork *job) {
    if (!job) return;
    for (int i = 0; i < 5; i++) mb_free(&job->parts[i]);
    free(job);
}
void mesh_release(Chunk *c) {
    if (c->has_mesh) UnloadMesh(c->mesh);
    if (c->has_cutout) UnloadMesh(c->cutout_mesh);
    if (c->has_emissive) UnloadMesh(c->emissive_mesh);
    if (c->has_transparent) UnloadMesh(c->transparent_mesh);
    if (c->has_water) UnloadMesh(c->water_mesh);
    c->has_mesh = c->has_cutout = c->has_emissive = c->has_transparent = c->has_water = false;
}
