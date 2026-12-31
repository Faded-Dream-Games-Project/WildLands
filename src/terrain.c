#include "world.h"
#include "noise.h"
#include "ecology.h"
#include <math.h>
#include <stdlib.h>

#define SNOW_HEIGHT 44
#define TREE_CHANCE 0.013f

int terrain_height(const World *w, int64_t wx, int64_t wz) {
    if (!w->classic) return climate_at(w->seed, wx, wz).height;
    uint32_t seed = w->seed;
    float base = fbm2((double)wx * 0.0075f, (double)wz * 0.0075f, 4, seed);
    float detail = fbm2((double)wx * 0.035f + 31.7f, (double)wz * 0.035f - 17.3f, 3, seed + 99u);
    float ridge = fbm2((double)wx * 0.013f - 80.0f, (double)wz * 0.013f + 45.0f, 2, seed + 7u);
    float m = 0.0f;
    if (ridge > 0.62f) m = (ridge - 0.62f) / 0.38f;
    float h = 15.0f + base * 24.0f + (detail - 0.5f) * 7.0f + m * m * 24.0f;

    /* Rivers: winding valleys where a ridged noise crosses zero. The valley
     * floor is pulled to just below sea level so water fills it. */
    float rn = fbm2((double)wx * 0.004f + 900.1f, (double)wz * 0.004f - 700.5f, 3, seed ^ 0x51ed270bu);
    float rd = fabsf(rn - 0.5f); /* 0 at the river centerline */
    if (rd < 0.018f && h > SEA_LEVEL - 2.0f) {
        float t = 1.0f - rd / 0.018f; /* 1 at center */
        float depth = t * t * 9.0f;
        h -= depth;
        if (h < SEA_LEVEL - 2.0f) h = SEA_LEVEL - 2.0f;
    }

    int ih = (int)h;
    if (ih < 1) ih = 1;
    if (ih > 54) ih = 54;
    if (!w->legacy_terrain) {
        /* Keep the starter valley. Low frequencies cut ocean basins and
           raise broad ranges beyond it. The horizon samples this same field. */
        float blend = fmin(1.0, fmax(0.0, (fmax(fabs((double)wx), fabs((double)wz)) - 256) / 512));
        float land = fbm2(wx * .00037, wz * .00037, 4, seed ^ 0x36108u);
        float uplift = fmaxf(0, land - .52f);
        ih += (int)(blend * (uplift * (170 + 130 * m) - fmaxf(0, .48f - land) * 112));
        if (ih < 2) ih = 2;
    }
    return ih;
}

/* River water fills carved channels even outside ocean basins. */
static bool river_at(const World *w, int64_t wx, int64_t wz) {
    uint32_t seed = w->seed;
    int h = terrain_height(w, wx, wz);
    if (h > SEA_LEVEL) return false; /* channel not carved deep enough */
    float rn = fbm2((double)wx * 0.004f + 900.1f, (double)wz * 0.004f - 700.5f, 3, seed ^ 0x51ed270bu);
    return fabsf(rn - 0.5f) < 0.015f;
}

/* Ravines: rare steep cracks in the ground, deeper than the surface layer. */
static bool ravine_at(uint32_t seed, int64_t wx, int64_t wz) {
    float rn = fbm2((double)wx * 0.006f - 444.4f, (double)wz * 0.006f + 555.5f, 2, seed ^ 0x2545f491u);
    return fabsf(rn - 0.5f) < 0.006f;
}

/* Slow climate maps: 0..1 each; combined with height picks the biome. */
static float climate_temp(uint32_t seed, int64_t wx, int64_t wz) {
    return fbm2((double)wx * 0.0016f + 511.3f, (double)wz * 0.0016f - 300.7f, 2, seed ^ 0xa5f152f7u);
}

static float climate_humid(uint32_t seed, int64_t wx, int64_t wz) {
    return fbm2((double)wx * 0.0021f - 200.1f, (double)wz * 0.0021f + 412.9f, 2, seed ^ 0x1b873593u);
}

const char *BIOME_NAMES[BIOME_COUNT] = { "Plains",
                                         "Forest",
                                         "Desert",
                                         "Taiga",
                                         "Snowy Plains",
                                         "Mountains",
                                         "Beach",
                                         "Ocean",
                                         "Savanna",
                                         "Meadow",
                                         "Jungle",
                                         "Swamp",
                                         "Sunflower Fields",
                                         "Birch Forest",
                                         "Autumn Forest",
                                         "Dark Forest",
                                         "Bamboo Jungle",
                                         "Shrubland",
                                         "Badlands",
                                         "Stony Shore",
                                         "River",
                                         "Cold Ocean",
                                         "Warm Ocean",
                                         "Frozen Ocean",
                                         "Deep Sea",
                                         "Coral Reef",
                                         "Mangrove Swamp",
                                         "Snowy Taiga",
                                         "Ice Spikes",
                                         "Tundra",
                                         "Alpine Peaks",
                                         "Snowy Slopes",
                                         "Highlands",
                                         "Volcanic Wastes",
                                         "Basalt Delta",
                                         "Crystal Fields",
                                         "Mushroom Island",
                                         "Enchanted Grove",
                                         "Corrupted Lands",
                                         "Sky Islands",
                                         "Lush Caves",
                                         "Dripstone Caves",
                                         "Deep Dark",
                                         "Crystal Hollows",
                                         "Frozen Caverns",
                                         "Magma Chambers",
                                         "Forgotten Catacombs",
                                         "The Aether",
                                         "The Hollow",
                                         "The Beyond" };

const char *biome_name(BiomeId b) {
    if (b < 0 || b >= BIOME_COUNT) return "Unknown";
    return BIOME_NAMES[b];
}

BiomeId world_biome_at(const World *w, int64_t x, int64_t z) {
    if (!w->classic) return climate_at(w->seed, x, z).biome;
    int h = terrain_height(w, x, z);
    float temp = climate_temp(w->seed, x, z);
    float humid = climate_humid(w->seed, x, z);

    if (h <= SEA_LEVEL - 3) return BIOME_OCEAN;
    if (river_at(w, x, z)) return BIOME_OCEAN; /* river channels read as water */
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

static float cave_noise3(uint32_t seed, int64_t x, int64_t y, int64_t z, int layer) {
    /* Two interleaved 2D fbm slices: cheap pseudo-3D noise, plenty for tunnels. */
    float a = fbm2((double)x * 0.045f + (double)y * 0.31f, (double)z * 0.045f - (double)y * 0.22f, 3,
                   seed + (uint32_t)layer * 157u);
    float b = fbm2((double)x * 0.045f - 121.5f, (double)z * 0.045f + (double)y * 0.28f + 33.3f, 3,
                   seed + 91u + (uint32_t)layer * 211u);
    float d = fabsf(a - b);
    return 1.0f - d; /* near 1 where the two fields agree = tunnel center */
}

static bool is_cave(uint32_t seed, int64_t x, int64_t y, int64_t z) {
    if (y < 2 || y > 46) return false;
    float n = cave_noise3(seed, x, y, z, 0);
    if (n < 0.86f) return false; /* tunnel threshold */
    /* Larger cavern rooms deeper down. */
    float room = cave_noise3(seed, x, y, z, 1);
    return n >= 0.86f || (y < 24 && room >= 0.94f);
}

/* ------------------------------------------------------------------ */
/* Ores: hash-scattered veins in stone, richer deeper down.           */
/* ------------------------------------------------------------------ */

static BlockId ore_at(uint32_t seed, int64_t x, int64_t y, int64_t z) {
    /* Cluster seed: 3D hash on a coarse grid so ores form small veins. */
    int64_t gx = x >> 1, gy = y >> 1, gz = z >> 1;
    float v = hash_float(gx + gy * 57, gz - gy * 31, seed ^ 0x6d2b79f5u);
    float depth_boost = y < 18 ? 0.5f : 0.0f; /* more ore deep down */
    if (v > 0.965f - depth_boost) {
        float pick = hash_float(gx, gz, seed ^ 0x27d4eb2fu);
        if (y < 12 && pick > 0.90f) return BLOCK_EMBER_ORE; /* rare, deep, glowing */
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
        if (y < 9 && extra > 0.9990f) return BLOCK_STARSTONE_ORE;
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
bool village_cell(uint32_t seed, int64_t wx, int64_t wz, int64_t *vx, int64_t *vz) {
    int64_t cx = floor_div(wx, 128);
    int64_t cz = floor_div(wz, 128);
    if (hash_float(cx, cz, seed ^ 0x524fca3bu) > 1.0f / 48.0f) return false;

    int64_t base_x = cx * 128;
    int64_t base_z = cz * 128;
    int ox = 24 + (int)(hash_float(cx, cz, seed ^ 0x1f2e3d4cu) * 80.0f);
    int oz = 24 + (int)(hash_float(cx + 3, cz - 7, seed ^ 0x1f2e3d4cu) * 80.0f);
    *vx = base_x + ox;
    *vz = base_z + oz;
    return true;
}

bool village_hut(const World *w, int64_t village_x, int64_t village_z, int i, Coord *position) {
    int64_t hx = village_x + (int)(hash_float(village_x + i, village_z, w->seed ^ 0x3f1u) * 30.0f) - 8;
    int64_t hz = village_z + (int)(hash_float(village_x, village_z + i, w->seed ^ 0x5e2u) * 30.0f) - 8;
    int g1 = terrain_height(w, hx, hz);
    int g2 = terrain_height(w, hx + 4, hz);
    int g3 = terrain_height(w, hx, hz + 4);
    int g4 = terrain_height(w, hx + 4, hz + 4);
    if (g1 <= SEA_LEVEL + 1) return false; /* no huts on beaches/water */
    /* Require reasonably flat ground. */
    int max_h = g1, min_h = g1;
    int gs[4] = { g1, g2, g3, g4 };
    for (int k = 0; k < 4; k++) {
        if (gs[k] > max_h) max_h = gs[k];
        if (gs[k] < min_h) min_h = gs[k];
    }
    if (max_h - min_h > 2) return false;
    *position = (Coord){ hx, max_h, hz };
    return true;
}
static bool tree_at(const World *w, int64_t wx, int64_t wz, int *out_trunk, int *out_ground) {
    uint32_t seed = w->seed;
    int g = terrain_height(w, wx, wz);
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
    y -= (int)(c->key.y * CHUNK_SIZE);
    if (y < 0 || y >= CHUNK_HEIGHT) return;
    chunk_set(&c->blocks, chunk_index(lx, y, lz), id);
}

static BlockId local_get(const Chunk *c, int lx, int y, int lz) {
    if (lx < 0 || lx >= CHUNK_SIZE || lz < 0 || lz >= CHUNK_SIZE) return BLOCK_AIR;
    y -= (int)(c->key.y * CHUNK_SIZE);
    if (y < 0 || y >= CHUNK_HEIGHT) return BLOCK_AIR;
    return chunk_get(&c->blocks, chunk_index(lx, y, lz));
}

/* Spruce-shaped tree for taiga: taller trunk, tiered canopy. */
static void place_spruce(Chunk *c, int lx, int lz, int ground, int trunk_h) {
    int top_y = ground + trunk_h;
    for (int y = ground + 1; y <= top_y; y++) local_set(c, lx, y, lz, BLOCK_SPRUCE_LOG);
    local_set(c, lx, top_y + 1, lz, BLOCK_SPRUCE_LEAVES);
    for (int dy = 3; dy >= 1; dy--) {
        int rad = dy; /* wider tiers lower */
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
static void place_cactus(Chunk *c, int lx, int lz, int ground, uint32_t seed, int64_t wx, int64_t wz) {
    int h = 2 + (int)(hash_float(wx, wz, seed ^ 0x9e3779b9u) * 2.0f);
    for (int y = ground + 1; y <= ground + h; y++) {
        local_set(c, lx, y, lz, BLOCK_CACTUS);
    }
}

/* Village hut: 5x4x5 plank house with cobble corners, door gap, plank roof. */
static void place_hut(Chunk *c, int64_t base_x, int64_t base_z, int64_t wx, int64_t wz, int ground) {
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
static void place_watchtower(Chunk *c, int64_t base_x, int64_t base_z, int64_t wx, int64_t wz, int ground) {
    int height = 7 + (int)(hash_float(wx, wz, 0x51ed270bu) * 4.0f);
    for (int dz = 0; dz < 3; dz++) {
        for (int dx = 0; dx < 3; dx++) {
            int lx = wx + dx - base_x;
            int lz = wz + dz - base_z;
            if (lx < 0 || lx >= CHUNK_SIZE || lz < 0 || lz >= CHUNK_SIZE) continue;
            bool pillar = (dx == 1 && dz == 1);
            for (int y = ground + 1; y <= ground + height; y++) {
                if (pillar)
                    local_set(c, lx, y, lz, BLOCK_COBBLESTONE);
                else if (y == ground + height)
                    local_set(c, lx, y, lz, BLOCK_STONE_BRICKS);
                else
                    local_set(c, lx, y, lz, BLOCK_AIR);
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
static void place_ruin(Chunk *c, int64_t base_x, int64_t base_z, int64_t wx, int64_t wz, int ground,
                       uint32_t seed) {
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
                if (wall_roll > 0.90f)
                    b = BLOCK_MOSSY_COBBLESTONE;
                else if (wall_roll < 0.08f)
                    b = BLOCK_CRACKED_STONE_BRICKS;
                local_set(c, lx, ground + y, lz, b);
            }
        }
    }
}

void terrain_generate(const World *w, Chunk *c) {
    chunk_blocks_init(&c->blocks);
    if (!w->classic) {
        ecology_generate(w, c);
        return;
    }
    if (c->key.y > 13) return;
    if (c->key.y > 4 && (w->legacy_terrain || (llabs(c->key.x) < 15 && llabs(c->key.z) < 15))) return;
    if (c->key.y < 0) {
        /* Deep strata have a constant representation except where a
           cavern crosses the cube. Test the coarse field before sampling. */
        int64_t x = c->key.x * 16, y = c->key.y * 16, z = c->key.z * 16;
        BlockId rock = (floor_div(y, 128) & 3) == 1 ? BLOCK_GRANITE : BLOCK_STONE;
        c->blocks.palette[0] = rock;
        double u = (x + .63 * y) / 128, v = (z - .74 * y) / 128;
        uint32_t cave_seed = w->seed ^ 0xadfd3u;
        float center = value_noise2(u + .1, v + .02, cave_seed);
        if (center < .34f) return;
        for (int j = 0; j < 16; j++)
            for (int k = 0; k < 16; k++)
                for (int i = 0; i < 16; i++) {
                    float n = value_noise2(u + (i + .63 * j) / 128, v + (k - .74 * j) / 128, cave_seed);
                    if (n > .77f)
                        chunk_set(&c->blocks, chunk_index(i, j, k), BLOCK_AIR);
                    else if (n > .71f && hash_float(x + i, z + k, cave_seed + (uint32_t)(y + j)) > .95f)
                        chunk_set(&c->blocks, chunk_index(i, j, k), BLOCK_GEM_ORE);
                }
        return;
    }
    int bottom = (int)c->key.y * CHUNK_SIZE, end = bottom + CHUNK_SIZE;
    int64_t base_x = c->key.x * CHUNK_SIZE;
    int64_t base_z = c->key.z * CHUNK_SIZE;

    for (int lz = 0; lz < CHUNK_SIZE; lz++) {
        for (int lx = 0; lx < CHUNK_SIZE; lx++) {
            int64_t wx = base_x + lx;
            int64_t wz = base_z + lz;
            int h = terrain_height(w, wx, wz);

            if (bottom > h && bottom > SEA_LEVEL) continue;
            BiomeId biome = world_biome_at(w, wx, wz);
            int top, sub;
            biome_surface(biome, h, &top, &sub);

            local_set(c, lx, 0, lz, w->legacy_terrain ? BLOCK_BEDROCK : BLOCK_STONE);
            for (int y = bottom > 1 ? bottom : 1; y < h - 3 && y < end; y++) {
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
            for (int y = h + 1; y <= SEA_LEVEL; y++) {
                local_set(c, lx, y, lz, BLOCK_WATER);
            }
            /* River channels fill with water where the valley floor is deepest. */
            if (river_at(w, wx, wz)) {
                for (int y = h + 1; y <= SEA_LEVEL; y++) {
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
                for (int y = bottom > 2 ? bottom : 2; y < h - 2 && y < end; y++) {
                    if (is_cave(w->seed, wx, y, wz)) {
                        local_set(c, lx, y, lz, BLOCK_AIR);
                    }
                }
            }
        }
    }

    if (end < SEA_LEVEL) return;
    /* Vegetation: evaluate source columns around this chunk so canopies cross borders. */
    for (int64_t wz = base_z - 3; bottom < 56 && wz < base_z + CHUNK_SIZE + 3; wz++) {
        for (int64_t wx = base_x - 3; wx < base_x + CHUNK_SIZE + 3; wx++) {
            int g = terrain_height(w, wx, wz);
            if (g <= SEA_LEVEL + 1 || g >= 42 || g >= end || g + 14 < bottom) continue;
            BiomeId biome = world_biome_at(w, wx, wz);

            int lx = wx - base_x;
            int lz = wz - base_z;

            /* Surface flora first (short, so trees can overwrite). */
            float flora_roll = hash_float(wx, wz, w->seed ^ 0x6c078937u);
            float flora_pick = hash_float(wx * 3 + 17, wz * 5 - 11, w->seed ^ 0x4f1bbcdcu);
            BlockId flora = BLOCK_AIR;
            if (biome == BIOME_MEADOW || biome == BIOME_PLAINS || biome == BIOME_SAVANNA) {
                if (flora_roll < 0.050f) {
                    if (biome == BIOME_SAVANNA) {
                        if (flora_pick < 0.15f)
                            flora = BLOCK_DEAD_BUSH;
                        else if (flora_pick < 0.38f)
                            flora = BLOCK_YELLOW_FLOWER;
                        else
                            flora = BLOCK_TALL_GRASS;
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
                    if (flora_pick < 0.22f)
                        flora = BLOCK_BROWN_MUSHROOM;
                    else if (flora_pick < 0.36f)
                        flora = BLOCK_RED_MUSHROOM;
                    else if (flora_pick < 0.60f)
                        flora = BLOCK_FERN;
                    else
                        flora = BLOCK_TALL_GRASS;
                }
            } else if (biome == BIOME_FOREST) {
                if (flora_roll < 0.035f) {
                    if (flora_pick < 0.30f)
                        flora = BLOCK_FERN;
                    else if (flora_pick < 0.46f)
                        flora = BLOCK_RED_MUSHROOM;
                    else if (flora_pick < 0.60f)
                        flora = BLOCK_BROWN_MUSHROOM;
                    else if (flora_pick < 0.72f)
                        flora = BLOCK_BLUE_FLOWER;
                    else
                        flora = BLOCK_TALL_GRASS;
                }
            } else if (biome == BIOME_TAIGA) {
                if (flora_roll < 0.030f) {
                    if (flora_pick < 0.35f)
                        flora = BLOCK_FERN;
                    else if (flora_pick < 0.65f)
                        flora = BLOCK_BROWN_MUSHROOM;
                    else
                        flora = BLOCK_RED_MUSHROOM;
                }
            } else if (biome == BIOME_DESERT) {
                if (flora_roll < 0.010f) flora = BLOCK_DEAD_BUSH;
            }
            if (flora != BLOCK_AIR && local_get(c, lx, g + 1, lz) == BLOCK_AIR) {
                local_set(c, lx, g + 1, lz, flora);
            }

            /* Reeds along river and swamp water edges. */
            if (river_at(w, wx, wz) && g == SEA_LEVEL - 1 && flora_roll > 0.5f && flora_roll < 0.56f) {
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
            if (biome == BIOME_SNOWY_PLAINS) continue; /* sparse: no trees */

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
                                if (local_get(c, tx, y, tz) == BLOCK_AIR)
                                    local_set(c, tx, y, tz, BLOCK_JUNGLE_LEAVES);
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
                                if (local_get(c, tx, y, tz) == BLOCK_AIR)
                                    local_set(c, tx, y, tz, BLOCK_BIRCH_LEAVES);
                            }
                        }
                    }
                }
                continue;
            }

            int trunk, ground;
            if (!tree_at(w, wx, wz, &trunk, &ground)) continue;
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
                bool soft = cur == BLOCK_LEAVES || cur == BLOCK_BIRCH_LEAVES || cur == BLOCK_SPRUCE_LEAVES ||
                            cur == BLOCK_JUNGLE_LEAVES || cur == BLOCK_ACACIA_LEAVES;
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
                        if (local_get(c, tx, y, tz) == BLOCK_AIR) local_set(c, tx, y, tz, BLOCK_LEAVES);
                    }
                }
            }
        }
    }

    terrain_villages(w, c);
}

void terrain_villages(const World *w, Chunk *c) {
    int64_t base_x = c->key.x * 16, base_z = c->key.z * 16;
    /* Village anchor for the containing 128-block cell, if any. */
    int64_t village_x = 0, village_z = 0;
    bool has_village =
        village_cell(w->seed, base_x + CHUNK_SIZE / 2, base_z + CHUNK_SIZE / 2, &village_x, &village_z);

    /* Village: a few huts plus a cobble well, on flat terrain near the anchor. */
    if (has_village) {
        int huts = 3;
        for (int i = 0; i < huts; i++) {
            Coord hut;
            if (!village_hut(w, village_x, village_z, i, &hut)) continue;
            int64_t hx = hut.x, hz = hut.z;
            int ground = hut.y;
            int lx = hx - base_x;
            int lz = hz - base_z;
            if (lx < -5 || lx > CHUNK_SIZE || lz < -5 || lz > CHUNK_SIZE) continue;
            place_hut(c, base_x, base_z, hx, hz, ground);
            if (!w->classic) {
                // Stall and vendor occupy the two cells left of the workbench.
                int64_t x = hx + 1, z = hz + 2, y = ground + 1;
                if (coord_equal(chunk_of(x, y, z), c->key))
                    chunk_set_state(&c->blocks, chunk_index(x, y, z), BLOCK_MARKET, (i % 3) * ST_DATA);
            }
        }
        /* A watchtower watches over the village center when the land allows. */
        int64_t tx = village_x + 10;
        int64_t tz = village_z + 10;
        int tg = terrain_height(w, tx, tz);
        int tlx = tx - base_x;
        int tlz = tz - base_z;
        if (tg > SEA_LEVEL + 1 && tlx > -3 && tlx < CHUNK_SIZE - 3 && tlz > -3 && tlz < CHUNK_SIZE - 3) {
            place_watchtower(c, base_x, base_z, tx, tz, tg);
        }
    }

    /* Scattered ruins and standalone watchtowers in roughly 1/96 of 96-block cells. */
    {
        int cell = 96;
        int64_t rux = floor_div(base_x + CHUNK_SIZE / 2, cell) * cell;
        int64_t ruz = floor_div(base_z + CHUNK_SIZE / 2, cell) * cell;
        float roll = hash_float(rux, ruz, w->seed ^ 0x5f1e3a77u);
        if (roll < 1.0f / 96.0f) {
            int64_t ox = rux + 20 + (int)(hash_float(rux, ruz, w->seed ^ 0x9e3779b9u) * 56.0f);
            int64_t oz = ruz + 20 + (int)(hash_float(rux + 5, ruz - 3, w->seed ^ 0x9e3779b9u) * 56.0f);
            int g = terrain_height(w, ox, oz);
            int lx = ox - base_x;
            int lz = oz - base_z;
            if (g > SEA_LEVEL + 2 && lx > -6 && lx < CHUNK_SIZE && lz > -6 && lz < CHUNK_SIZE) {
                place_ruin(c, base_x, base_z, ox, oz, g, w->seed);
            }
        } else if (roll > 1.0f - 1.0f / 96.0f) {
            /* Standalone watchtower on a hill. */
            int64_t ox = rux + 20 + (int)(hash_float(rux, ruz, w->seed ^ 0x51ed270bu) * 56.0f);
            int64_t oz = ruz + 20 + (int)(hash_float(rux - 7, ruz + 2, w->seed ^ 0x51ed270bu) * 56.0f);
            int g = terrain_height(w, ox, oz);
            int lx = ox - base_x;
            int lz = oz - base_z;
            if (g > SEA_LEVEL + 3 && lx > -3 && lx < CHUNK_SIZE - 3 && lz > -3 && lz < CHUNK_SIZE - 3) {
                place_watchtower(c, base_x, base_z, ox, oz, g);
            }
        }
    }
}

bool world_find_spawn(const World *w, float *spawn_x, float *spawn_y, float *spawn_z) {
    if (!w->classic) {
        if (spawn_x) *spawn_x = .5f;
        if (spawn_y) *spawn_y = 29;
        if (spawn_z) *spawn_z = .5f;
        return true;
    }
    int spawn_wx = 0, spawn_wz = 0;
    bool found = false;
    for (int r = 0; r <= 96 && !found; r++) {
        for (int dz = -r; dz <= r && !found; dz++) {
            for (int dx = -r; dx <= r && !found; dx++) {
                if (abs(dx) != r && abs(dz) != r) continue;
                int h = terrain_height(w, dx, dz);
                if (h <= SEA_LEVEL + 2 || h >= 40) continue;
                /* Keep trees far enough that canopies do not block the spawning view. */
                bool near_tree = false;
                for (int oz = -4; oz <= 4 && !near_tree; oz++) {
                    for (int ox = -4; ox <= 4 && !near_tree; ox++) {
                        int trunk, g;
                        if (tree_at(w, dx + ox, dz + oz, &trunk, &g)) near_tree = true;
                    }
                }
                if (near_tree) continue;
                spawn_wx = dx;
                spawn_wz = dz;
                found = true;
            }
        }
    }

    int top = terrain_height(w, spawn_wx, spawn_wz);
    if (spawn_x) *spawn_x = (float)spawn_wx + 0.5f;
    if (spawn_y) *spawn_y = (float)(top + 1);
    if (spawn_z) *spawn_z = (float)spawn_wz + 0.5f;
    return found;
}
