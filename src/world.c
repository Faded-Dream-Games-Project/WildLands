#include "world.h"

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "blocks.h"
#include "noise.h"
#include "raymath.h"
#include "rlgl.h"
#include "settings.h"

#define SNOW_HEIGHT 44
#define TREE_CHANCE 0.013f

/* Alpha-tested render path for flora and torches: the tile art lives in the
 * same atlas as full blocks, but transparent texels must be discarded rather
 * than drawn as opaque quads. Uses the same attribute/uniform names as
 * raylib's default shader so DrawMesh() binds the mesh and material as usual. */
static const char *CUTOUT_VS =
    "#version 330\n"
    "in vec3 vertexPosition;\n"
    "in vec2 vertexTexCoord;\n"
    "in vec4 vertexColor;\n"
    "out vec2 fragTexCoord;\n"
    "out vec4 fragColor;\n"
    "uniform mat4 mvp;\n"
    "void main() {\n"
    "    fragTexCoord = vertexTexCoord;\n"
    "    fragColor = vertexColor;\n"
    "    gl_Position = mvp * vec4(vertexPosition, 1.0);\n"
    "}\n";

static const char *CUTOUT_FS =
    "#version 330\n"
    "in vec2 fragTexCoord;\n"
    "in vec4 fragColor;\n"
    "out vec4 finalColor;\n"
    "uniform sampler2D texture0;\n"
    "uniform vec4 colDiffuse;\n"
    "void main() {\n"
    "    vec4 texelColor = texture(texture0, fragTexCoord) * colDiffuse * fragColor;\n"
    "    if (texelColor.a < 0.5) discard;\n"
    "    finalColor = texelColor;\n"
    "}\n";

/* Emissive pass: full-bright unlit output (ember ore and torch crosses). The
 * alpha test keeps torch cross planes cut out while opaque emissive cubes stay
 * solid. Vertex colours are baked to white for this mesh. */
static const char *EMISSIVE_FS =
    "#version 330\n"
    "in vec2 fragTexCoord;\n"
    "in vec4 fragColor;\n"
    "out vec4 finalColor;\n"
    "uniform sampler2D texture0;\n"
    "uniform vec4 colDiffuse;\n"
    "void main() {\n"
    "    vec4 texelColor = texture(texture0, fragTexCoord) * colDiffuse * fragColor;\n"
    "    if (texelColor.a < 0.5) discard;\n"
    "    finalColor = vec4(texelColor.rgb, 1.0);\n"
    "}\n";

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
    if (!chunk_blocks_init(&c->blocks)) {
        free(c);
        return NULL;
    }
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

static Material load_shader_material(Texture2D atlas, const char *frag_src, const char *label) {
    Material mat = LoadMaterialDefault();
    Shader shader = LoadShaderFromMemory(CUTOUT_VS, frag_src);
    /* raylib silently falls back to the default shader id when compilation
     * fails, so compare against it explicitly. */
    if (shader.id != 0 && shader.id != rlGetShaderIdDefault() && shader.locs != NULL) {
        mat.shader = shader;
    } else {
        TraceLog(LOG_WARNING, "%s shader failed to compile; using the default shader", label);
    }
    mat.maps[MATERIAL_MAP_DIFFUSE].texture = atlas;
    return mat;
}

static void record_edit(World *w, int x, int y, int z, BlockId id) {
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
    if (c->has_cutout) UnloadMesh(c->cutout_mesh);
    if (c->has_emissive) UnloadMesh(c->emissive_mesh);
    if (c->has_transparent) UnloadMesh(c->transparent_mesh);
    if (c->has_water) UnloadMesh(c->water_mesh);
    chunk_blocks_free(&c->blocks);
    free(c);
    w->chunks[index] = w->chunks[w->chunk_count - 1];
    w->chunk_count--;
}

/* ------------------------------------------------------------------------- */
/* Climate, biomes, terrain                                                   */
/* ------------------------------------------------------------------------- */

/* Continental base terrain: height, then temperature/humidity climate maps. */
static int terrain_height(uint32_t seed, int wx, int wz) {
    float base = fbm2((float)wx * 0.0075f, (float)wz * 0.0075f, 4, seed);
    float detail = fbm2((float)wx * 0.035f + 31.7f, (float)wz * 0.035f - 17.3f, 3, seed + 99u);
    float ridge = fbm2((float)wx * 0.013f - 80.0f, (float)wz * 0.013f + 45.0f, 2, seed + 7u);
    float m = 0.0f;
    if (ridge > 0.62f) m = (ridge - 0.62f) / 0.38f;
    float h = 15.0f + base * 24.0f + (detail - 0.5f) * 7.0f + m * m * 24.0f;

    /* Rivers: winding valleys where a ridged noise crosses zero. The valley
     * floor is pulled to just below sea level so water fills it. */
    float rn = fbm2((float)wx * 0.004f + 900.1f, (float)wz * 0.004f - 700.5f, 3, seed ^ 0x51ed270bu);
    float rd = fabsf(rn - 0.5f);          /* 0 at the river centerline */
    if (rd < 0.018f && h > SEA_LEVEL - 2.0f) {
        float t = 1.0f - rd / 0.018f;      /* 1 at center */
        float depth = t * t * 9.0f;
        h -= depth;
        if (h < SEA_LEVEL - 2.0f) h = SEA_LEVEL - 2.0f;
    }

    int ih = (int)h;
    if (ih < 1) ih = 1;
    if (ih > CHUNK_HEIGHT - 10) ih = CHUNK_HEIGHT - 10;
    return ih;
}

/* River water fills carved channels even outside ocean basins. */
static bool river_at(uint32_t seed, int wx, int wz) {
    int h = terrain_height(seed, wx, wz);
    if (h > SEA_LEVEL) return false;   /* channel not carved deep enough */
    float rn = fbm2((float)wx * 0.004f + 900.1f, (float)wz * 0.004f - 700.5f, 3, seed ^ 0x51ed270bu);
    return fabsf(rn - 0.5f) < 0.015f;
}

/* Ravines: rare steep cracks in the ground, deeper than the surface layer. */
static bool ravine_at(uint32_t seed, int wx, int wz) {
    float rn = fbm2((float)wx * 0.006f - 444.4f, (float)wz * 0.006f + 555.5f, 2, seed ^ 0x2545f491u);
    return fabsf(rn - 0.5f) < 0.006f;
}

/* Slow climate maps: 0..1 each; combined with height picks the biome. */
static float climate_temp(uint32_t seed, int wx, int wz) {
    return fbm2((float)wx * 0.0016f + 511.3f, (float)wz * 0.0016f - 300.7f, 2, seed ^ 0xa5f152f7u);
}

static float climate_humid(uint32_t seed, int wx, int wz) {
    return fbm2((float)wx * 0.0021f - 200.1f, (float)wz * 0.0021f + 412.9f, 2, seed ^ 0x1b873593u);
}

const char *BIOME_NAMES[BIOME_COUNT] = {
    "Plains", "Forest", "Desert", "Taiga", "Snowy Plains", "Mountains", "Beach", "Ocean",
    "Savanna", "Meadow", "Jungle", "Swamp"
};

const char *biome_name(BiomeId b) {
    if (b < 0 || b >= BIOME_COUNT) return "Unknown";
    return BIOME_NAMES[b];
}

BiomeId world_biome_at(const World *w, int x, int z) {
    int h = terrain_height(w->seed, x, z);
    float temp = climate_temp(w->seed, x, z);
    float humid = climate_humid(w->seed, x, z);

    if (h <= SEA_LEVEL - 3) return BIOME_OCEAN;
    if (river_at(w->seed, x, z)) return BIOME_OCEAN;   /* river channels read as water */
    if (h <= SEA_LEVEL + 1) return BIOME_BEACH;
    if (h >= 38) return BIOME_MOUNTAINS;

    if (temp > 0.68f && humid < 0.42f) return BIOME_DESERT;
    if (temp < 0.34f) {
        if (humid > 0.55f) return BIOME_TAIGA;
        return BIOME_SNOWY_PLAINS;
    }
    /* Hot and wet corners. */
    if (temp > 0.66f) {
        if (humid > 0.72f) return BIOME_JUNGLE;
        if (humid < 0.52f) return BIOME_SAVANNA;
    }
    /* Low wetlands near the water table. */
    if (humid > 0.74f && h < SEA_LEVEL + 5) return BIOME_SWAMP;
    if (humid > 0.62f) return BIOME_FOREST;
    /* Flowery meadows in mild, medium-humidity band. */
    if (temp > 0.45f && temp < 0.62f && humid > 0.45f && humid < 0.62f) return BIOME_MEADOW;
    return BIOME_PLAINS;
}

/* Surface material per biome: [top, sub] */
static void biome_surface(BiomeId b, int h, int *top, int *sub) {
    switch (b) {
    case BIOME_DESERT:
        /* Terracotta-red sands when the climate is extreme. */
        *top = BLOCK_SAND;
        *sub = BLOCK_SANDSTONE;
        return;
    case BIOME_BEACH:
    case BIOME_OCEAN:
        *top = BLOCK_SAND;
        *sub = BLOCK_SAND;
        return;
    case BIOME_TAIGA:
        *top = (h >= SNOW_HEIGHT) ? BLOCK_SNOW : BLOCK_GRASS;
        *sub = BLOCK_DIRT;
        return;
    case BIOME_SNOWY_PLAINS:
        *top = BLOCK_SNOW;
        *sub = BLOCK_DIRT;
        return;
    case BIOME_MOUNTAINS:
        *top = (h >= SNOW_HEIGHT) ? BLOCK_SNOW : BLOCK_STONE;
        *sub = BLOCK_STONE;
        return;
    case BIOME_SAVANNA:
        *top = BLOCK_GRASS;
        *sub = BLOCK_DIRT;
        return;
    case BIOME_MEADOW:
        *top = BLOCK_GRASS;
        *sub = BLOCK_DIRT;
        return;
    case BIOME_JUNGLE:
        *top = BLOCK_GRASS;
        *sub = BLOCK_DIRT;
        return;
    case BIOME_SWAMP:
        *top = (h <= SEA_LEVEL + 1) ? BLOCK_MUD : BLOCK_GRASS;
        *sub = BLOCK_CLAY;
        return;
    default:
        *top = BLOCK_GRASS;
        *sub = BLOCK_DIRT;
        return;
    }
}

/* ------------------------------------------------------------------ */
/* Caves: 3D noise worms carved out of the underground.               */
/* ------------------------------------------------------------------ */

static float cave_noise3(uint32_t seed, int x, int y, int z, int layer) {
    /* Two interleaved 2D fbm slices: cheap pseudo-3D noise, plenty for tunnels. */
    float a = fbm2((float)x * 0.045f + (float)y * 0.31f, (float)z * 0.045f - (float)y * 0.22f,
                   3, seed + (uint32_t)layer * 157u);
    float b = fbm2((float)x * 0.045f - 121.5f, (float)z * 0.045f + (float)y * 0.28f + 33.3f,
                   3, seed + 91u + (uint32_t)layer * 211u);
    float d = fabsf(a - b);
    return 1.0f - d;   /* near 1 where the two fields agree = tunnel center */
}

static bool is_cave(uint32_t seed, int x, int y, int z) {
    if (y < 2 || y > 46) return false;
    float n = cave_noise3(seed, x, y, z, 0);
    if (n < 0.86f) return false;   /* tunnel threshold */
    /* Larger cavern rooms deeper down. */
    float room = cave_noise3(seed, x, y, z, 1);
    return n >= 0.86f || (y < 24 && room >= 0.94f);
}

/* ------------------------------------------------------------------ */
/* Ores: hash-scattered veins in stone, richer deeper down.           */
/* ------------------------------------------------------------------ */

static BlockId ore_at(uint32_t seed, int x, int y, int z) {
    /* Cluster seed: 3D hash on a coarse grid so ores form small veins. */
    int gx = x >> 1, gy = y >> 1, gz = z >> 1;
    float v = hash_float(gx + gy * 57, gz - gy * 31, seed ^ 0x6d2b79f5u);
    float depth_boost = y < 18 ? 0.5f : 0.0f;   /* more ore deep down */
    if (v > 0.965f - depth_boost) {
        float pick = hash_float(gx, gz, seed ^ 0x27d4eb2fu);
        if (y < 12 && pick > 0.90f) return BLOCK_EMBER_ORE;      /* rare, deep, glowing */
        if (y < 14 && pick > 0.86f) return BLOCK_GEM_ORE;
        if (y < 22 && pick > 0.66f) return BLOCK_GOLD_ORE;
        if (y < 20 && pick > 0.56f) return BLOCK_COPPER_ORE;
        if (y < 26 && pick > 0.36f) return BLOCK_IRON_ORE;
        return BLOCK_COAL_ORE;
    }
    /* Additional M4 ore veins use a separate hash so the classic distribution
     * above stays familiar. Rarer metals and crystals only spawn deeper. */
    float extra = hash_float(gx * 3 + 11, gz * 5 - gy, seed ^ 0x1b873593u);
    if (extra > 0.96f) {
        if (y < 9  && extra > 0.9990f) return BLOCK_STARSTONE_ORE;
        if (y < 14 && extra > 0.9982f) return BLOCK_AZURITE_ORE;
        if (y < 20 && extra > 0.9965f) return BLOCK_VERDITE_ORE;
        if (y < 24 && extra > 0.9920f) return BLOCK_SILVER_ORE;
        if (y < 34 && extra > 0.9800f) return BLOCK_TIN_ORE;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Structures: villages, watchtowers, ruins, lakes. Deterministic.   */
/* ------------------------------------------------------------------ */

/* A village lands in roughly 1/48 of 128-block cells; each village has a few
 * plank-and-cobble huts around a well on flat-ish terrain. */
static bool village_cell(uint32_t seed, int wx, int wz, int *vx, int *vz) {
    int cx = floor_div(wx, 128);
    int cz = floor_div(wz, 128);
    if (hash_float(cx, cz, seed ^ 0x524fca3bu) > 1.0f / 48.0f) return false;

    int base_x = cx * 128;
    int base_z = cz * 128;
    int ox = 24 + (int)(hash_float(cx, cz, seed ^ 0x1f2e3d4cu) * 80.0f);
    int oz = 24 + (int)(hash_float(cx + 3, cz - 7, seed ^ 0x1f2e3d4cu) * 80.0f);
    *vx = base_x + ox;
    *vz = base_z + oz;
    return true;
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

static void local_set(Chunk *c, int lx, int y, int lz, BlockId id) {
    if (lx < 0 || lx >= CHUNK_SIZE || lz < 0 || lz >= CHUNK_SIZE) return;
    if (y < 0 || y >= CHUNK_HEIGHT) return;
    chunk_set(&c->blocks, chunk_index(lx, y, lz), id);
}

static BlockId local_get(const Chunk *c, int lx, int y, int lz) {
    if (lx < 0 || lx >= CHUNK_SIZE || lz < 0 || lz >= CHUNK_SIZE) return BLOCK_AIR;
    if (y < 0 || y >= CHUNK_HEIGHT) return BLOCK_AIR;
    return chunk_get(&c->blocks, chunk_index(lx, y, lz));
}

/* Spruce-shaped tree for taiga: taller trunk, tiered canopy. */
static void place_spruce(Chunk *c, int lx, int lz, int ground, int trunk_h) {
    int top_y = ground + trunk_h;
    for (int y = ground + 1; y <= top_y; y++) local_set(c, lx, y, lz, BLOCK_SPRUCE_LOG);
    local_set(c, lx, top_y + 1, lz, BLOCK_SPRUCE_LEAVES);
    for (int dy = 3; dy >= 1; dy--) {
        int rad = dy;   /* wider tiers lower */
        for (int dz = -rad; dz <= rad; dz++) {
            for (int dx = -rad; dx <= rad; dx++) {
                if (abs(dx) + abs(dz) > rad + 1) continue;
                int y = top_y - dy;
                if (local_get(c, lx + dx, y, lz + dz) == BLOCK_AIR) {
                    local_set(c, lx + dx, y, lz + dz, BLOCK_SPRUCE_LEAVES);
                }
            }
        }
    }
}

/* Small desert cactus. */
static void place_cactus(Chunk *c, int lx, int lz, int ground, uint32_t seed, int wx, int wz) {
    int h = 2 + (int)(hash_float(wx, wz, seed ^ 0x9e3779b9u) * 2.0f);
    for (int y = ground + 1; y <= ground + h && y < CHUNK_HEIGHT; y++) {
        local_set(c, lx, y, lz, BLOCK_CACTUS);
    }
}

/* Village hut: 5x4x5 plank house with cobble corners, door gap, plank roof. */
static void place_hut(Chunk *c, int base_x, int base_z, int wx, int wz, int ground) {
    for (int dz = 0; dz < 5; dz++) {
        for (int dx = 0; dx < 5; dx++) {
            int lx = wx + dx - base_x;
            int lz = wz + dz - base_z;
            if (lx < 0 || lx >= CHUNK_SIZE || lz < 0 || lz >= CHUNK_SIZE) continue;
            /* Clear above and lay a stone foundation up to ground. */
            for (int y = ground + 1; y <= ground + 5; y++) local_set(c, lx, y, lz, BLOCK_AIR);
            for (int y = ground - 2; y <= ground; y++) {
                if (y >= 0) local_set(c, lx, y, lz, (y == ground) ? BLOCK_COBBLESTONE : BLOCK_STONE);
            }
            bool edge = (dx == 0 || dx == 4 || dz == 0 || dz == 4);
            bool corner = (dx == 0 || dx == 4) && (dz == 0 || dz == 4);
            for (int y = ground + 1; y <= ground + 3; y++) {
                BlockId wall = corner ? BLOCK_COBBLESTONE : BLOCK_PLANKS;
                /* Door on the -z side, middle; window gaps leave planks at mid-height. */
                if (dz == 0 && dx == 2 && (y <= ground + 2)) wall = BLOCK_AIR;
                if (edge && !corner && y == ground + 2) wall = BLOCK_AIR;
                if (edge) local_set(c, lx, y, lz, wall);
            }
            /* Roof */
            local_set(c, lx, ground + 4, lz, BLOCK_PLANKS);
        }
    }
    /* Torch by the door lights the entrance. */
    int lx = wx + 2 - base_x;
    int lz = wz - 1 - base_z;
    if (lx >= 0 && lx < CHUNK_SIZE && lz >= 0 && lz < CHUNK_SIZE) {
        local_set(c, lx, ground + 1, lz, BLOCK_TORCH);
    }
    /* Torch inside, back wall. */
    int ilx = wx + 2 - base_x;
    int ilz = wz + 3 - base_z;
    if (ilx >= 0 && ilx < CHUNK_SIZE && ilz >= 0 && ilz < CHUNK_SIZE) {
        local_set(c, ilx, ground + 3, ilz, BLOCK_TORCH);
    }
    /* A crafting table in the far corner gives villages a useful workstation. */
    int clx = wx + 3 - base_x;
    int clz = wz + 3 - base_z;
    if (clx >= 0 && clx < CHUNK_SIZE && clz >= 0 && clz < CHUNK_SIZE) {
        local_set(c, clx, ground + 1, clz, BLOCK_CRAFTING_TABLE);
    }
}

/* Watchtower: a 3x3 cobble column with stone-brick top, arrow slits, torch. */
static void place_watchtower(Chunk *c, int base_x, int base_z, int wx, int wz, int ground) {
    int height = 7 + (int)(hash_float(wx, wz, 0x51ed270bu) * 4.0f);
    for (int dz = 0; dz < 3; dz++) {
        for (int dx = 0; dx < 3; dx++) {
            int lx = wx + dx - base_x;
            int lz = wz + dz - base_z;
            if (lx < 0 || lx >= CHUNK_SIZE || lz < 0 || lz >= CHUNK_SIZE) continue;
            bool pillar = (dx == 1 && dz == 1);
            for (int y = ground + 1; y <= ground + height; y++) {
                if (pillar) local_set(c, lx, y, lz, BLOCK_COBBLESTONE);
                else if (y == ground + height) local_set(c, lx, y, lz, BLOCK_STONE_BRICKS);
                else local_set(c, lx, y, lz, BLOCK_AIR);
            }
            if (pillar) {
                /* Torch at the top of the pillar. */
                local_set(c, lx, ground + height + 1, lz, BLOCK_TORCH);
            }
            /* Foundation. */
            for (int y = ground - 2; y <= ground; y++) {
                if (y >= 0) local_set(c, lx, y, lz, (y == ground) ? BLOCK_STONE_BRICKS : BLOCK_STONE);
            }
        }
    }
}

/* Ruin: broken stone-brick walls of a small fallen house, partially collapsed. */
static void place_ruin(Chunk *c, int base_x, int base_z, int wx, int wz, int ground, uint32_t seed) {
    int w = 5 + (int)(hash_float(wx, wz, seed ^ 0x74e15ee1u) * 3.0f);
    int d = 5;
    int h_max = 3;
    for (int dz = 0; dz < d; dz++) {
        for (int dx = 0; dx < w; dx++) {
            int lx = wx + dx - base_x;
            int lz = wz + dz - base_z;
            if (lx < 0 || lx >= CHUNK_SIZE || lz < 0 || lz >= CHUNK_SIZE) continue;
            bool edge = (dx == 0 || dx == w - 1 || dz == 0 || dz == d - 1);
            /* Mossy floor. */
            if (hash_float(wx + dx, wz + dz, seed ^ 0x1f2e3d4cu) > 0.5f) {
                local_set(c, lx, ground, lz, BLOCK_MOSS);
            } else {
                local_set(c, lx, ground, lz, BLOCK_STONE_BRICKS);
            }
            if (!edge) continue;
            /* Wall height decays with distance from the "intact" corner. */
            float decay = hash_float(wx + dx * 3, wz + dz * 7, seed ^ 0x9e3779b9u);
            int wall_h = (int)((float)h_max * decay);
            for (int y = 1; y <= wall_h; y++) {
                float wall_roll = hash_float(wx + dx * y, wz + dz * y, seed);
                BlockId b = (wall_roll > 0.75f) ? BLOCK_COBBLESTONE : BLOCK_STONE_BRICKS;
                if (wall_roll > 0.90f) b = BLOCK_MOSSY_COBBLESTONE;
                else if (wall_roll < 0.08f) b = BLOCK_CRACKED_STONE_BRICKS;
                local_set(c, lx, ground + y, lz, b);
            }
        }
    }
}

static void generate_chunk(World *w, Chunk *c) {
    int base_x = c->cx * CHUNK_SIZE;
    int base_z = c->cz * CHUNK_SIZE;

    /* Village anchor for the containing 128-block cell, if any. */
    int village_x = 0, village_z = 0;
    bool has_village = village_cell(w->seed, base_x + CHUNK_SIZE / 2, base_z + CHUNK_SIZE / 2,
                                     &village_x, &village_z);

    for (int lz = 0; lz < CHUNK_SIZE; lz++) {
        for (int lx = 0; lx < CHUNK_SIZE; lx++) {
            int wx = base_x + lx;
            int wz = base_z + lz;
            int h = terrain_height(w->seed, wx, wz);

            BiomeId biome = world_biome_at(w, wx, wz);
            int top, sub;
            biome_surface(biome, h, &top, &sub);

            local_set(c, lx, 0, lz, BLOCK_BEDROCK);
            for (int y = 1; y < h - 3; y++) {
                BlockId id = BLOCK_STONE;
                if (y < 12 && hash_float(wx * 3 + y, wz * 5 - y, w->seed ^ 0x3c6ef372u) > 0.92f) {
                    id = BLOCK_GRANITE;
                }
                BlockId ore = ore_at(w->seed, wx, y, wz);
                if (ore) id = ore;
                local_set(c, lx, y, lz, id);
            }
            for (int y = h - 3; y < h; y++) {
                if (y >= 1) {
                    BlockId id = (BlockId)sub;
                    /* sandy beaches only top out of water */
                    local_set(c, lx, y, lz, id);
                }
            }
            if (h >= 1) local_set(c, lx, h, lz, (BlockId)top);

            /* Extra biome sub-surface flavor. */
            if (biome == BIOME_DESERT) {
                for (int y = h - 4; y >= h - 7 && y > 2; y--) {
                    if (local_get(c, lx, y, lz) == BLOCK_STONE) local_set(c, lx, y, lz, BLOCK_SANDSTONE);
                }
                /* Terracotta strata in hot bone-dry pockets. */
                if (climate_temp(w->seed, wx, wz) > 0.78f && climate_humid(w->seed, wx, wz) < 0.30f) {
                    local_set(c, lx, h - 1, lz, BLOCK_TERRACOTTA);
                    if (hash_float(wx * 7, wz * 3, w->seed ^ 0x74e15ee1u) > 0.72f) {
                        local_set(c, lx, h, lz, BLOCK_RED_SAND);
                    }
                }
            }
            if (biome == BIOME_SWAMP) {
                /* Clay pockets under the swamp floor. */
                if (hash_float(wx * 3, wz * 7, w->seed ^ 0x1f2e3d4cu) > 0.62f) {
                    for (int y = h - 2; y < h && y > 1; y++) {
                        local_set(c, lx, y, lz, BLOCK_CLAY);
                    }
                }
            }
            if (biome == BIOME_JUNGLE || biome == BIOME_SWAMP) {
                /* Mossy stone patching under lush biomes. */
                if (hash_float(wx * 5, wz * 11, w->seed ^ 0x27d4eb2fu) > 0.85f && h - 4 > 2) {
                    local_set(c, lx, h - 4, lz, BLOCK_MOSS);
                }
            }

            /* Ores can also appear in the sub-surface layers. */
            for (int y = h - 3; y < h; y++) {
                BlockId ore = ore_at(w->seed, wx, y, wz);
                if (ore && local_get(c, lx, y, lz) == sub) local_set(c, lx, y, lz, ore);
            }

            /* Ocean/lake fill: everything below sea level that is not carved. */
            for (int y = h + 1; y <= SEA_LEVEL && y < CHUNK_HEIGHT; y++) {
                local_set(c, lx, y, lz, BLOCK_WATER);
            }
            /* River channels fill with water where the valley floor is deepest. */
            if (river_at(w->seed, wx, wz)) {
                for (int y = h + 1; y <= SEA_LEVEL && y < CHUNK_HEIGHT; y++) {
                    local_set(c, lx, y, lz, BLOCK_WATER);
                }
            }

            /* Ravines: deep cracks that cut through the surface layers. */
            if (ravine_at(w->seed, wx, wz) && h > SEA_LEVEL + 3) {
                int depth = 8 + (int)(hash_float(wx, wz, w->seed ^ 0x9e3779b9u) * 12.0f);
                for (int y = h; y > h - depth && y > 2; y--) {
                    local_set(c, lx, y, lz, BLOCK_AIR);
                }
            }

            /* Carve caves through solid ground (not under the sea floor).
             * Stop three layers below the surface: the old per-column
             * "surface opening" check removed h-1/h independently of the
             * carved cave at h-3, leaving isolated random holes in the
             * ground. Caves now stay safely roofed underground. */
            if (h > SEA_LEVEL + 2) {
                for (int y = 2; y < h - 2; y++) {
                    if (is_cave(w->seed, wx, y, wz)) {
                        local_set(c, lx, y, lz, BLOCK_AIR);
                    }
                }
            }
        }
    }

    /* Vegetation: evaluate source columns around this chunk so canopies cross borders. */
    for (int wz = base_z - 2; wz < base_z + CHUNK_SIZE + 2; wz++) {
        for (int wx = base_x - 2; wx < base_x + CHUNK_SIZE + 2; wx++) {
            BiomeId biome = world_biome_at(w, wx, wz);
            int g = terrain_height(w->seed, wx, wz);
            if (g <= SEA_LEVEL + 1 || g >= 42) continue;

            int lx = wx - base_x;
            int lz = wz - base_z;

            /* Surface flora first (short, so trees can overwrite). */
            float flora_roll = hash_float(wx, wz, w->seed ^ 0x6c078937u);
            float flora_pick = hash_float(wx * 3 + 17, wz * 5 - 11, w->seed ^ 0x4f1bbcdcu);
            BlockId flora = BLOCK_AIR;
            if (biome == BIOME_MEADOW || biome == BIOME_PLAINS || biome == BIOME_SAVANNA) {
                if (flora_roll < 0.050f) {
                    if (biome == BIOME_SAVANNA) {
                        if (flora_pick < 0.15f) flora = BLOCK_DEAD_BUSH;
                        else if (flora_pick < 0.38f) flora = BLOCK_YELLOW_FLOWER;
                        else flora = BLOCK_TALL_GRASS;
                    } else if (biome == BIOME_MEADOW && flora_pick < 0.25f) {
                        flora = BLOCK_FERN;
                    } else if (flora_pick < 0.30f) {
                        flora = BLOCK_YELLOW_FLOWER;
                    } else if (flora_pick < 0.55f) {
                        flora = BLOCK_BLUE_FLOWER;
                    } else if (flora_pick < 0.70f) {
                        flora = BLOCK_FLOWER;
                    } else {
                        flora = BLOCK_TALL_GRASS;
                    }
                }
            } else if (biome == BIOME_JUNGLE) {
                if (flora_roll < 0.10f) flora = flora_pick < 0.35f ? BLOCK_FERN : BLOCK_TALL_GRASS;
            } else if (biome == BIOME_SWAMP) {
                if (flora_roll < 0.065f && g <= SEA_LEVEL + 2) {
                    if (flora_pick < 0.22f) flora = BLOCK_BROWN_MUSHROOM;
                    else if (flora_pick < 0.36f) flora = BLOCK_RED_MUSHROOM;
                    else if (flora_pick < 0.60f) flora = BLOCK_FERN;
                    else flora = BLOCK_TALL_GRASS;
                }
            } else if (biome == BIOME_FOREST) {
                if (flora_roll < 0.035f) {
                    if (flora_pick < 0.30f) flora = BLOCK_FERN;
                    else if (flora_pick < 0.46f) flora = BLOCK_RED_MUSHROOM;
                    else if (flora_pick < 0.60f) flora = BLOCK_BROWN_MUSHROOM;
                    else if (flora_pick < 0.72f) flora = BLOCK_BLUE_FLOWER;
                    else flora = BLOCK_TALL_GRASS;
                }
            } else if (biome == BIOME_TAIGA) {
                if (flora_roll < 0.030f) {
                    if (flora_pick < 0.35f) flora = BLOCK_FERN;
                    else if (flora_pick < 0.65f) flora = BLOCK_BROWN_MUSHROOM;
                    else flora = BLOCK_RED_MUSHROOM;
                }
            } else if (biome == BIOME_DESERT) {
                if (flora_roll < 0.010f) flora = BLOCK_DEAD_BUSH;
            }
            if (flora != BLOCK_AIR && local_get(c, lx, g + 1, lz) == BLOCK_AIR) {
                local_set(c, lx, g + 1, lz, flora);
            }

            /* Reeds along river and swamp water edges. */
            if (river_at(w->seed, wx, wz) && g == SEA_LEVEL - 1 && flora_roll > 0.5f && flora_roll < 0.56f) {
                if (local_get(c, lx, g + 2, lz) == BLOCK_AIR && local_get(c, lx, g + 1, lz) == BLOCK_AIR) {
                    local_set(c, lx, g + 1, lz, BLOCK_REED);
                }
            }

            if (biome == BIOME_TAIGA) {
                /* Denser, taller spruces. */
                if (hash_float(wx, wz, w->seed ^ 0x7e9f2c1u) < 0.05f) {
                    int trunk = 6 + (int)(hash_float(wx, wz, w->seed ^ 0x2545f491u) * 4.0f);
                    if (trunk > 9) trunk = 9;
                    place_spruce(c, lx, lz, g, trunk);
                }
                continue;
            }
            if (biome == BIOME_DESERT) {
                if (hash_float(wx, wz, w->seed ^ 0x7e9f2c1u) < 0.006f) {
                    place_cactus(c, lx, lz, g, w->seed, wx, wz);
                }
                continue;
            }
            if (biome == BIOME_SNOWY_PLAINS) continue;   /* sparse: no trees */

            if (biome == BIOME_JUNGLE) {
                /* Big jungle trees: tall trunks, wide canopies, vines skip for now. */
                if (hash_float(wx, wz, w->seed ^ 0x7e9f2c1u) < 0.028f) {
                    int trunk = 7 + (int)(hash_float(wx, wz, w->seed ^ 0x2545f491u) * 4.0f);
                    if (trunk > 10) trunk = 10;
                    int top_y = g + trunk;
                    for (int y = g + 1; y <= top_y; y++) {
                        BlockId cur = local_get(c, lx, y, lz);
                        if (cur == BLOCK_AIR || block_is_flora(cur)) {
                            local_set(c, lx, y, lz, BLOCK_JUNGLE_LOG);
                        }
                    }
                    for (int dy = -2; dy <= 1; dy++) {
                        int y = top_y + dy;
                        int rad = (dy <= -1) ? 3 : 2;
                        for (int dz = -rad; dz <= rad; dz++) {
                            for (int dx = -rad; dx <= rad; dx++) {
                                if (abs(dx) + abs(dz) > rad + 1) continue;
                                int tx = lx + dx;
                                int tz = lz + dz;
                                if (tx < 0 || tx >= CHUNK_SIZE || tz < 0 || tz >= CHUNK_SIZE) continue;
                                if (y < 0 || y >= CHUNK_HEIGHT) continue;
                                if (local_get(c, tx, y, tz) == BLOCK_AIR) local_set(c, tx, y, tz, BLOCK_JUNGLE_LEAVES);
                            }
                        }
                    }
                }
                continue;
            }
            if (biome == BIOME_SAVANNA) {
                /* Flat-topped acacia-like trees, sparse. */
                if (hash_float(wx, wz, w->seed ^ 0x7e9f2c1u) < 0.004f) {
                    int trunk = 5 + (int)(hash_float(wx, wz, w->seed ^ 0x2545f491u) * 2.0f);
                    int top_y = g + trunk;
                    for (int y = g + 1; y <= top_y; y++) {
                        BlockId cur = local_get(c, lx, y, lz);
                        if (cur == BLOCK_AIR || block_is_flora(cur)) {
                            local_set(c, lx, y, lz, BLOCK_ACACIA_LOG);
                        }
                    }
                    for (int dz = -2; dz <= 2; dz++) {
                        for (int dx = -2; dx <= 2; dx++) {
                            int tx = lx + dx;
                            int tz = lz + dz;
                            if (tx < 0 || tx >= CHUNK_SIZE || tz < 0 || tz >= CHUNK_SIZE) continue;
                            if (local_get(c, tx, top_y + 1, tz) == BLOCK_AIR) {
                                local_set(c, tx, top_y + 1, tz, BLOCK_ACACIA_LEAVES);
                            }
                        }
                    }
                }
                continue;
            }
            if (biome == BIOME_SWAMP || biome == BIOME_MEADOW) {
                /* Swamp/meadow birches: lighter trunks, moderate height. */
                if (hash_float(wx, wz, w->seed ^ 0x7e9f2c1u) < (biome == BIOME_SWAMP ? 0.015f : 0.012f)) {
                    int trunk = 5 + (int)(hash_float(wx, wz, w->seed ^ 0x2545f491u) * 3.0f);
                    int top_y = g + trunk;
                    for (int y = g + 1; y <= top_y; y++) {
                        BlockId cur = local_get(c, lx, y, lz);
                        if (cur == BLOCK_AIR || block_is_flora(cur)) {
                            local_set(c, lx, y, lz, BLOCK_BIRCH_LOG);
                        }
                    }
                    for (int dy = -2; dy <= 1; dy++) {
                        int y = top_y + dy;
                        int rad = (dy <= -1) ? 2 : 1;
                        for (int dz = -rad; dz <= rad; dz++) {
                            for (int dx = -rad; dx <= rad; dx++) {
                                if (rad == 2 && abs(dx) == 2 && abs(dz) == 2) continue;
                                int tx = lx + dx;
                                int tz = lz + dz;
                                if (tx < 0 || tx >= CHUNK_SIZE || tz < 0 || tz >= CHUNK_SIZE) continue;
                                if (y < 0 || y >= CHUNK_HEIGHT) continue;
                                if (local_get(c, tx, y, tz) == BLOCK_AIR) local_set(c, tx, y, tz, BLOCK_BIRCH_LEAVES);
                            }
                        }
                    }
                }
                continue;
            }

            int trunk, ground;
            if (!tree_at(w->seed, wx, wz, &trunk, &ground)) continue;
            if (biome == BIOME_FOREST && hash_float(wx, wz, w->seed ^ 0x11457f11u) > 0.45f) {
                /* Forest keeps ~55% of the tree chance, denser than plains. */
                continue;
            }
            /* Meadows mix birches into the oak population. */
            bool birch = (biome == BIOME_MEADOW || biome == BIOME_JUNGLE) &&
                         hash_float(wx, wz, w->seed ^ 0x68bc21ebu) < 0.5f;
            (void)birch;
            int top_y = ground + trunk;

            /* Trunk */
            for (int y = ground + 1; y <= top_y; y++) {
                if (lx < 0 || lx >= CHUNK_SIZE || lz < 0 || lz >= CHUNK_SIZE) continue;
                BlockId cur = local_get(c, lx, y, lz);
                bool soft = cur == BLOCK_LEAVES || cur == BLOCK_BIRCH_LEAVES ||
                            cur == BLOCK_SPRUCE_LEAVES || cur == BLOCK_JUNGLE_LEAVES ||
                            cur == BLOCK_ACACIA_LEAVES;
                if (cur == BLOCK_AIR || soft || block_is_flora(cur)) {
                    local_set(c, lx, y, lz, BLOCK_LOG);
                }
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

    /* Village: a few huts plus a cobble well, on flat terrain near the anchor. */
    if (has_village) {
        int huts = 3;
        for (int i = 0; i < huts; i++) {
            int hx = village_x + (int)(hash_float(village_x + i, village_z, w->seed ^ 0x3f1u) * 30.0f) - 8;
            int hz = village_z + (int)(hash_float(village_x, village_z + i, w->seed ^ 0x5e2u) * 30.0f) - 8;
            int g1 = terrain_height(w->seed, hx, hz);
            int g2 = terrain_height(w->seed, hx + 4, hz);
            int g3 = terrain_height(w->seed, hx, hz + 4);
            int g4 = terrain_height(w->seed, hx + 4, hz + 4);
            if (g1 <= SEA_LEVEL + 1) continue;   /* no huts on beaches/water */
            /* Require reasonably flat ground. */
            int max_h = g1, min_h = g1;
            int gs[4] = { g1, g2, g3, g4 };
            for (int k = 0; k < 4; k++) {
                if (gs[k] > max_h) max_h = gs[k];
                if (gs[k] < min_h) min_h = gs[k];
            }
            if (max_h - min_h > 2) continue;
            int ground = max_h;
            int lx = hx - base_x;
            int lz = hz - base_z;
            if (lx < -5 || lx > CHUNK_SIZE || lz < -5 || lz > CHUNK_SIZE) continue;
            place_hut(c, base_x, base_z, hx, hz, ground);
        }
        /* A watchtower watches over the village center when the land allows. */
        int tx = village_x + 10;
        int tz = village_z + 10;
        int tg = terrain_height(w->seed, tx, tz);
        int tlx = tx - base_x;
        int tlz = tz - base_z;
        if (tg > SEA_LEVEL + 1 && tlx > -3 && tlx < CHUNK_SIZE - 3 && tlz > -3 && tlz < CHUNK_SIZE - 3) {
            place_watchtower(c, base_x, base_z, tx, tz, tg);
        }
    }

    /* Scattered ruins and standalone watchtowers in roughly 1/96 of 96-block cells. */
    {
        int cell = 96;
        int rux = floor_div(base_x + CHUNK_SIZE / 2, cell) * cell;
        int ruz = floor_div(base_z + CHUNK_SIZE / 2, cell) * cell;
        float roll = hash_float(rux, ruz, w->seed ^ 0x5f1e3a77u);
        if (roll < 1.0f / 96.0f) {
            int ox = rux + 20 + (int)(hash_float(rux, ruz, w->seed ^ 0x9e3779b9u) * 56.0f);
            int oz = ruz + 20 + (int)(hash_float(rux + 5, ruz - 3, w->seed ^ 0x9e3779b9u) * 56.0f);
            int g = terrain_height(w->seed, ox, oz);
            int lx = ox - base_x;
            int lz = oz - base_z;
            if (g > SEA_LEVEL + 2 && lx > -6 && lx < CHUNK_SIZE && lz > -6 && lz < CHUNK_SIZE) {
                place_ruin(c, base_x, base_z, ox, oz, g, w->seed);
            }
        } else if (roll > 1.0f - 1.0f / 96.0f) {
            /* Standalone watchtower on a hill. */
            int ox = rux + 20 + (int)(hash_float(rux, ruz, w->seed ^ 0x51ed270bu) * 56.0f);
            int oz = ruz + 20 + (int)(hash_float(rux - 7, ruz + 2, w->seed ^ 0x51ed270bu) * 56.0f);
            int g = terrain_height(w->seed, ox, oz);
            int lx = ox - base_x;
            int lz = oz - base_z;
            if (g > SEA_LEVEL + 3 && lx > -3 && lx < CHUNK_SIZE - 3 && lz > -3 && lz < CHUNK_SIZE - 3) {
                place_watchtower(c, base_x, base_z, ox, oz, g);
            }
        }
    }

    /* Re-apply saved player edits that fall inside this chunk. */
    for (int i = 0; i < w->edit_count; i++) {
        const BlockEdit *e = &w->edits[i];
        if (e->y < 0 || e->y >= CHUNK_HEIGHT) continue;
        if (e->x < base_x || e->x >= base_x + CHUNK_SIZE) continue;
        if (e->z < base_z || e->z >= base_z + CHUNK_SIZE) continue;
        local_set(c, e->x - base_x, e->y, e->z - base_z, e->id);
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

static BlockId block_ex(const World *w, int x, int y, int z, bool *loaded) {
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
    return chunk_get(&c->blocks, chunk_index(lx, y, lz));
}

BlockId world_block(const World *w, int x, int y, int z) {
    bool loaded = false;
    BlockId b = block_ex(w, x, y, z, &loaded);
    return loaded ? b : BLOCK_AIR;
}

void world_set_block(World *w, int x, int y, int z, BlockId id) {
    if (y < 0 || y >= CHUNK_HEIGHT) return;
    int cx = floor_div(x, CHUNK_SIZE);
    int cz = floor_div(z, CHUNK_SIZE);
    Chunk *c = find_chunk(w, cx, cz);
    if (!c) return;
    int lx = x - cx * CHUNK_SIZE;
    int lz = z - cz * CHUNK_SIZE;
    int idx = chunk_index(lx, y, lz);
    if (id >= BLOCK_COUNT || chunk_get(&c->blocks, idx) == id) return;
    if (!chunk_set(&c->blocks, idx, id)) return;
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

static void mb_add_quad_ao(MeshBuilder *mb, const float pos[4][3], const float uv[4][2],
                           const int normal[3], const unsigned char shade[4]) {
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
        mb->colors[v * 4 + 1] = shade[k];
        mb->colors[v * 4 + 2] = shade[k];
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

/* Single plane rendered from both sides (cross-shaped plants are visible from
 * every angle without relying on backface-culling state). */
static void mb_add_plane_double(MeshBuilder *mb, const float pos[4][3],
                                const float uv[4][2], const unsigned char shade[4]) {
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
static void emit_cross(MeshBuilder *mb, int wx, int y, int wz, int tile,
                       float half, float y0_off, float y1_off,
                       unsigned char shade_top, unsigned char shade_bottom) {
    float u0, u1, v0, v1;
    tile_uv_bounds(tile, &u0, &u1, &v0, &v1);
    float uv[4][2] = {
        { u0, v1 }, { u1, v1 }, { u1, v0 }, { u0, v0 }
    };
    unsigned char shade[4] = { shade_bottom, shade_bottom, shade_top, shade_top };
    float cx = (float)wx + 0.5f;
    float cz = (float)wz + 0.5f;
    /* Most plant/torch tiles keep the bottom pixel row transparent; sink the
     * quad by one texel so the visible stem meets the ground cleanly. */
    float y0 = (float)y + y0_off;
    float y1 = (float)y + y1_off;
    float p1[4][3] = {
        { cx - half, y0, cz - half },
        { cx + half, y0, cz + half },
        { cx + half, y1, cz + half },
        { cx - half, y1, cz - half }
    };
    float p2[4][3] = {
        { cx - half, y0, cz + half },
        { cx + half, y0, cz - half },
        { cx + half, y1, cz - half },
        { cx - half, y1, cz + half }
    };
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
    *target = m;
    *has_target = true;
    /* Arrays now belong to the uploaded mesh (freed by UnloadMesh). */
}

/* The mesher bakes directional face shade + per-vertex ambient occlusion. */
/* Torch light: brightness boost from emissive blocks within a small radius.
 * Linear scan over a 13x13x13 box; only reached when the chunk actually
 * contains a light block (checked once per mesh via the chunk flag). */
static float light_at(const World *w, int x, int y, int z) {
    float best = 0.0f;
    int r = 6;
    for (int dy = -r; dy <= r; dy += 2) {
        for (int dz = -r; dz <= r; dz += 2) {
            for (int dx = -r; dx <= r; dx += 2) {
                int bx = x + dx, by = y + dy, bz = z + dz;
                if (by < 0 || by >= CHUNK_HEIGHT) continue;
                bool loaded = true;
                BlockId b = block_ex(w, bx, by, bz, &loaded);
                if (!loaded || !block_is_light(b)) continue;
                int dist = abs(dx) + abs(dy) + abs(dz);
                float lv = 1.0f - (float)dist / (float)(3 * r);
                if (lv > best) best = lv;
            }
        }
    }
    return best;
}

/* Quick scan: does this chunk (plus one block border) contain light blocks? */
static bool chunk_has_lights(const World *w, const Chunk *c) {
    for (int y = 0; y < CHUNK_HEIGHT; y++) {
        for (int lz = -1; lz <= CHUNK_SIZE; lz += 1) {
            for (int lx = -1; lx <= CHUNK_SIZE; lx += 1) {
                if (lx < 0 || lx >= CHUNK_SIZE || lz < 0 || lz >= CHUNK_SIZE) {
                    /* neighbour chunks: only probe the border columns */
                    if (lx != -1 && lx != CHUNK_SIZE && lz != -1 && lz != CHUNK_SIZE) continue;
                    if ((lx == -1 || lx == CHUNK_SIZE) && (lz == -1 || lz == CHUNK_SIZE)) continue;
                    int wx = c->cx * CHUNK_SIZE + lx;
                    int wz = c->cz * CHUNK_SIZE + lz;
                    for (int yy = 0; yy < CHUNK_HEIGHT; yy++) {
                        bool loaded = true;
                        BlockId b = block_ex((World *)w, wx, yy, wz, &loaded);
                        if (loaded && block_is_light(b)) return true;
                    }
                    continue;
                }
                BlockId b = chunk_get(&c->blocks, chunk_index(lx, y, lz));
                if (block_is_light(b)) return true;
            }
        }
    }
    return false;
}

static void compute_face_shade(const World *w, int wx, int y, int wz, int face,
                               bool lights_nearby, unsigned char corner_shade[4]) {
    int nx = wx + FACE_N[face][0];
    int ny = y + FACE_N[face][1];
    int nz = wz + FACE_N[face][2];
    /* Face-local axes for corner probing. */
    int axis = face >> 1;                 /* 0 = x, 1 = y, 2 = z */
    int a1 = (axis == 0) ? 1 : 0;         /* first tangential axis */
    int a2 = (axis == 2) ? 1 : 2;         /* second tangential axis */
    int outward[3] = { FACE_N[face][0], FACE_N[face][1], FACE_N[face][2] };
    int base_pos[3] = { wx, y, wz };
    /* Torch contribution is per-face (cheap), sampled at face center. */
    float torch = 0.0f;
    if (lights_nearby) torch = light_at(w, nx, ny, nz);
    for (int corner = 0; corner < 4; corner++) {
        /* Corner offsets in tangential axes: (-,-), (+,-), (+,+), (-,+)
         * matching FACE_CORNERS order for each face. */
        int s1 = (corner == 1 || corner == 2) ? 1 : -1;
        int s2 = (corner >= 2) ? 1 : -1;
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

static void emit_face_quad(MeshBuilder *mb, int wx, int y, int wz,
                           const float from[3], const float to[3], int face, int tile,
                           const unsigned char shade[4]) {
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

static void mesh_cross_block(const World *w, int wx, int y, int wz, BlockId b,
                             const BlockModel *model, MeshBuilder *mb, bool lights_nearby) {
    bool emissive = block_is_emissive(b);
    int tile = model ? model_face_tile(model, b, FACE_PY) : block_face_tile(b, FACE_PY);
    float half = model ? model->cross_half : ((b == BLOCK_TORCH) ? 0.26f : 0.34f);
    float y0 = model ? model->cross_y0 : -0.0625f;
    float y1 = model ? model->cross_y1 : 1.0f;
    float boost = (!emissive && lights_nearby) ? light_at(w, wx, y, wz) : 0.0f;
    unsigned char top = emissive ? 255 : 250;
    unsigned char bottom = emissive
        ? 255
        : (unsigned char)(255.0f * (0.88f + 0.12f * boost) + 0.5f);
    emit_cross(mb, wx, y, wz, tile, half, y0, y1, top, bottom);
}

static void mesh_cube_block(const World *w, int wx, int y, int wz, BlockId b,
                            const BlockModel *model, bool lights_nearby,
                            MeshBuilder *opaque, MeshBuilder *emissive,
                            MeshBuilder *transparent) {
    static const float unit_from[3] = { 0.0f, 0.0f, 0.0f };
    static const float unit_to[3] = { 1.0f, 1.0f, 1.0f };
    bool is_emissive = block_is_emissive(b);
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
        } else if (is_transparent && nb == b) {
            /* Adjacent glass panes share a face; keep only the outside shell. */
            show = false;
        } else {
            show = !block_is_opaque(nb);
        }
        if (!show) continue;
        int tile = model_face_tile(model, b, face);
        unsigned char shade[4];
        if (is_emissive) {
            for (int k = 0; k < 4; k++) shade[k] = 255;
        } else {
            compute_face_shade(w, wx, y, wz, face, lights_nearby, shade);
        }
        emit_face_quad(mb, wx, y, wz, unit_from, unit_to, face, tile, shade);
        if (mb->overflow) break;
    }
}

static void mesh_box_block(const World *w, int wx, int y, int wz, BlockId b,
                           const BlockModel *model, bool lights_nearby,
                           MeshBuilder *opaque, MeshBuilder *emissive,
                           MeshBuilder *transparent) {
    bool is_emissive = block_is_emissive(b);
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
                if (!loaded) show = false;
                else if (is_transparent && nb == b) show = false;
                else show = !block_is_opaque(nb);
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
            emit_face_quad(mb, wx, y, wz, box->from, box->to, face, tile, shade);
            if (mb->overflow) break;
        }
        if (mb->overflow) break;
    }
}

static void mesh_water_block(const World *w, int wx, int y, int wz, BlockId b,
                             bool lights_nearby, MeshBuilder *water) {
    static const float unit_from[3] = { 0.0f, 0.0f, 0.0f };
    static const float unit_to[3] = { 1.0f, 1.0f, 1.0f };
    for (int face = 0; face < FACE_COUNT; face++) {
        int nx = wx + FACE_N[face][0];
        int ny = y + FACE_N[face][1];
        int nz = wz + FACE_N[face][2];
        bool loaded = true;
        BlockId nb = block_ex(w, nx, ny, nz, &loaded);
        if (!loaded || nb != BLOCK_AIR) continue;
        unsigned char shade[4];
        compute_face_shade(w, wx, y, wz, face, lights_nearby, shade);
        emit_face_quad(water, wx, y, wz, unit_from, unit_to, face,
                       block_face_tile(b, face), shade);
        if (water->overflow) break;
    }
}

static void rebuild_chunk_mesh(World *w, Chunk *c) {
    MeshBuilder opaque, cutout, emissive, transparent, water;
    mb_init(&opaque);
    mb_init(&cutout);
    mb_init(&emissive);
    mb_init(&transparent);
    mb_init(&water);

    int base_x = c->cx * CHUNK_SIZE;
    int base_z = c->cz * CHUNK_SIZE;
    /* Torch lighting is expensive; only run light probes when the area has any. */
    bool lights_nearby = chunk_has_lights(w, c);

    for (int y = 0; y < CHUNK_HEIGHT && !opaque.overflow && !cutout.overflow &&
                    !emissive.overflow && !transparent.overflow && !water.overflow; y++) {
        for (int lz = 0; lz < CHUNK_SIZE; lz++) {
            for (int lx = 0; lx < CHUNK_SIZE; lx++) {
                BlockId b = chunk_get(&c->blocks, chunk_index(lx, y, lz));
                if (b == BLOCK_AIR) continue;
                int wx = base_x + lx;
                int wz = base_z + lz;

                if (b == BLOCK_WATER) {
                    mesh_water_block(w, wx, y, wz, b, lights_nearby, &water);
                    continue;
                }

                const BlockModel *model = block_models_get(w->models, b);
                BlockModelKind kind = model ? model->kind
                    : ((block_is_flora(b) || b == BLOCK_TORCH) ? BLOCK_MODEL_CROSS : BLOCK_MODEL_CUBE);
                if (kind == BLOCK_MODEL_CROSS) {
                    mesh_cross_block(w, wx, y, wz, b, model,
                                     block_is_emissive(b) ? &emissive : &cutout,
                                     lights_nearby);
                } else if (kind == BLOCK_MODEL_BOXES && model && model->box_count > 0) {
                    mesh_box_block(w, wx, y, wz, b, model, lights_nearby,
                                   &opaque, &emissive, &transparent);
                } else {
                    mesh_cube_block(w, wx, y, wz, b, model, lights_nearby,
                                    &opaque, &emissive, &transparent);
                }
            }
        }
    }

    mb_upload(&opaque, &c->mesh, &c->has_mesh);
    mb_upload(&cutout, &c->cutout_mesh, &c->has_cutout);
    mb_upload(&emissive, &c->emissive_mesh, &c->has_emissive);
    mb_upload(&transparent, &c->transparent_mesh, &c->has_transparent);
    mb_upload(&water, &c->water_mesh, &c->has_water);
    c->dirty = false;
}

/* ------------------------------------------------------------------------- */
/* Init / shutdown / spawn                                                   */
/* ------------------------------------------------------------------------- */

void world_init(World *w, uint32_t seed, Texture2D atlas, const BlockModels *models) {
    memset(w, 0, sizeof(*w));
    w->seed = seed;
    w->load_radius = LOAD_RADIUS_DEFAULT;
    if (!models) {
        static BlockModels fallback_models;
        static bool fallback_ready = false;
        if (!fallback_ready) {
            block_models_init(&fallback_models);
            fallback_ready = true;
        }
        models = &fallback_models;
    }
    w->models = models;
    w->opaque_material = LoadMaterialDefault();
    w->cutout_material = load_shader_material(atlas, CUTOUT_FS, "Cutout");
    w->emissive_material = load_shader_material(atlas, EMISSIVE_FS, "Emissive");
    w->transparent_material = LoadMaterialDefault();
    w->water_material = LoadMaterialDefault();
    w->opaque_material.maps[MATERIAL_MAP_DIFFUSE].texture = atlas;
    w->transparent_material.maps[MATERIAL_MAP_DIFFUSE].texture = atlas;
    w->water_material.maps[MATERIAL_MAP_DIFFUSE].texture = atlas;
}

void world_set_load_radius(World *w, int radius) {
    if (radius < SETTINGS_RENDER_MIN) radius = SETTINGS_RENDER_MIN;
    if (radius > SETTINGS_RENDER_MAX) radius = SETTINGS_RENDER_MAX;
    w->load_radius = radius;
    /* Next world_update() unloads chunks beyond the new radius. */
}

void world_shutdown(World *w) {
    for (int i = w->chunk_count - 1; i >= 0; i--) remove_chunk(w, i);
    unload_material_keep_textures(&w->opaque_material);
    unload_material_keep_textures(&w->cutout_material);
    unload_material_keep_textures(&w->emissive_material);
    unload_material_keep_textures(&w->transparent_material);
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
    int load_r = world_load_radius(w);
    for (int dz = -load_r; dz <= load_r; dz++) {
        for (int dx = -load_r; dx <= load_r; dx++) {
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
    int load_r = world_load_radius(w);

    for (int i = w->chunk_count - 1; i >= 0; i--) {
        Chunk *c = w->chunks[i];
        if (abs(c->cx - pcx) > load_r + 2 || abs(c->cz - pcz) > load_r + 2) {
            remove_chunk(w, i);
        }
    }

    /* Generate a couple of nearby missing chunks per call. */
    for (int n = 0; n < 2; n++) {
        if (w->chunk_count >= MAX_CHUNKS) break;
        int best_d = INT_MAX, bcx = 0, bcz = 0;
        bool found = false;
        for (int dz = -load_r; dz <= load_r; dz++) {
            for (int dx = -load_r; dx <= load_r; dx++) {
                int d2 = dx * dx + dz * dz;
                if (d2 > load_r * load_r + load_r) continue;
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
    /* Unlit full-bright pass for ember ore and torch crosses. */
    for (int i = 0; i < w->chunk_count; i++) {
        const Chunk *c = w->chunks[i];
        if (c->has_emissive) DrawMesh(c->emissive_mesh, w->emissive_material, transform);
    }
    for (int i = 0; i < w->chunk_count; i++) {
        const Chunk *c = w->chunks[i];
        if (c->has_cutout) DrawMesh(c->cutout_mesh, w->cutout_material, transform);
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

void world_render_transparent(const World *w) {
    Matrix transform = MatrixTranslate(0.0f, 0.0f, 0.0f);
    BeginBlendMode(BLEND_ALPHA);
    rlDisableDepthMask();
    for (int i = 0; i < w->chunk_count; i++) {
        const Chunk *c = w->chunks[i];
        if (c->has_transparent) DrawMesh(c->transparent_mesh, w->transparent_material, transform);
    }
    rlEnableDepthMask();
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
            BlockId b = world_block(w, x, y, z);
            if (block_is_targetable(b)) {
                if (hit) {
                    hit->hit = true;
                    hit->x = x; hit->y = y; hit->z = z;
                    hit->px = px; hit->py = py; hit->pz = pz;
                    hit->block = b;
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
