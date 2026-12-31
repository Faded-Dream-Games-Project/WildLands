#include "ecology.h"
#include "noise.h"
#include <math.h>

static float smooth(float a, float b, float value) {
    float t = fmaxf(0, fminf(1, (value - a) / (b - a)));
    return t * t * (3 - 2 * t);
}
static double radius(int64_t x, int64_t z) {
    return fmax(fabs((double)x), fabs((double)z));
}
static BiomeId classify(Climate p, float channel, float basin) {
    float t = p.temperature, r = p.humidity, v = p.weirdness, e = p.erosion;
    int h = p.height;
    if (h <= SEA_LEVEL) {
        if (p.continent > .43f && (channel < .035f || basin > .76f)) return BIOME_RIVER;
        if (t < .25f) return BIOME_FROZEN_OCEAN;
        if (h < 8) return BIOME_DEEP_SEA;
        if (t < .43f) return BIOME_COLD_OCEAN;
        if (t > .62f) return h > 12 && r > .46f ? BIOME_CORAL_REEF : BIOME_WARM_OCEAN;
        return BIOME_OCEAN;
    }
    if (v > .83f) return BIOME_CORRUPTED_LANDS;
    if (v < .17f) return BIOME_CRYSTAL_FIELDS;
    if (p.continent < .435f && v > .61f) return BIOME_MUSHROOM_ISLAND;
    if (t > .61f && v > .66f) return h < 33 ? BIOME_BASALT_DELTA : BIOME_VOLCANIC_WASTES;
    if (h <= 23) return e < .36f ? BIOME_STONY_SHORE : BIOME_BEACH;
    if (h > 84) return BIOME_ALPINE_PEAKS;
    if (h > 58) return t < .51f ? BIOME_SNOWY_SLOPES : BIOME_MOUNTAINS;
    if (t > .62f && r < .38f) return e < .5f ? BIOME_BADLANDS : BIOME_DESERT;
    if (h > 43) return BIOME_HIGHLANDS;
    if (t < .29f) {
        if (v > .61f) return BIOME_ICE_SPIKES;
        if (r > .5f) return BIOME_SNOWY_TAIGA;
        return r < .34f ? BIOME_TUNDRA : BIOME_SNOWY_PLAINS;
    }
    if (t < .4f) return BIOME_TAIGA;
    if (h <= 31 && r > .61f) return t > .57f ? BIOME_MANGROVE_SWAMP : BIOME_SWAMP;
    if (t > .61f) {
        if (r > .57f) return v < .47f ? BIOME_BAMBOO_JUNGLE : BIOME_JUNGLE;
        return BIOME_SAVANNA;
    }
    if (r > .53f) {
        if (v < .315f) return BIOME_ENCHANTED_GROVE;
        if (v > .64f) return BIOME_DARK_FOREST;
        if (e < .36f) return BIOME_AUTUMN_FOREST;
        if (e > .61f) return BIOME_BIRCH_FOREST;
        return BIOME_FOREST;
    }
    if (r < .34f) return BIOME_SHRUBLAND;
    if (v > .61f) return BIOME_SUNFLOWER_FIELDS;
    return r > .46f ? BIOME_MEADOW : BIOME_PLAINS;
}

Climate climate_at(uint32_t seed, int64_t x, int64_t z) {
    Climate p;
    p.continent = fbm2(x * .00048, z * .00048, 4, seed ^ 0x36108);
    p.temperature = fbm2(x * .002 + 15, z * .002, 2, seed + 43);
    p.humidity = fbm2(x * .0023, z * .0023 - 71, 2, seed + 142);
    p.erosion = fbm2(x * .004, z * .004, 3, seed + 13);
    p.weirdness = fbm2(x * .0031 - 23, z * .0031, 2, seed + 112);
    float continent = p.continent, e = p.erosion, v = p.weirdness;
    float ridge = 1 - fabsf(2 * fbm2(x * .006, z * .006, 3, seed + 23) - 1);
    float h = 28 + (continent - .5f) * 82 + (fbm2(x * .025, z * .025, 3, seed) - .5f) * 9;
    h += smooth(.5f, .79f, continent) * ridge * ridge * (1 - e) * 129;
    float arid = smooth(.52f, .68f, p.temperature) * (1 - smooth(.3f, .49f, p.humidity));
    float terrace = roundf(h / 6) * 6;
    h += (terrace - h) * arid * (1 - smooth(.39f, .56f, e));
    h += arid * smooth(.42f, .61f, e) * (2 + 3 * sin(x * .21 + z * .10 + v * 5));
    float cliff = smooth(.55f, .61f, v) * (1 - smooth(.24f, .43f, e));
    h += cliff * 17;
    float spire = value_noise2(x * .039, z * .039, seed + 58);
    h += smooth(.84f, .99f, spire) * cliff * 26;
    if (continent < .46f) h += smooth(.58f, .72f, v) * 14 * (1 - smooth(.42f, .46f, continent));
    float channel = fabsf(fbm2(x * .0034, z * .0034, 3, seed ^ 0x51ed27) - .5f);
    float lake = fbm2(x * .009, z * .009, 2, seed + 101);
    float wet = fmaxf(1 - smooth(.008f, .038f, channel), smooth(.735f, .84f, lake));
    h -= fmaxf(0, h - 17) * wet;
    // A flat, dry landing and gate court at the origin blend into the watershed.
    h = 28 + (h - 28) * smooth(9, 65, radius(x, z));
    p.height = (int)fmaxf(2, fminf(186, h));
    p.biome = classify(p, channel, lake);
    return p;
}

BiomeId cave_biome(uint32_t seed, int64_t x, int64_t y, int64_t z) {
    float t = value_noise2(x * .006 + y * .002, z * .006, seed + 981);
    return BIOME_LUSH_CAVES + (int)fminf(t * 7, 6);
}
int realm_base(Realm realm) {
    static const int base[] = { 0, AETHER_BASE, -4096, 8192 };
    return base[realm];
}
Realm realm_at(int64_t y) {
    for (int r = AETHER; r <= BEYOND; r++)
        if (y >= realm_base(r) - 192 && y < realm_base(r) + 192) return r;
    return SURFACE;
}
const char *realm_name(Realm realm) {
    static const char *names[] = { "Surface", "The Aether", "The Hollow", "The Beyond" };
    return names[realm];
}
int realm_ground(uint32_t seed, int64_t x, int64_t z, Realm r) {
    if (r == SURFACE) return climate_at(seed, x, z).height;
    if (radius(x, z) < 24) return realm_base(r) + 28;
    float n = fbm2(x * .013, z * .013, 3, seed + 790 * r);
    return realm_base(r) + 10 + (int)(n * 38);
}

// Isolated peaks above low terrain. The same field drives the HUD and
// generation so a column can contain both an ocean and a sky island.
int sky_island_height(uint32_t seed, int64_t x, int64_t z, int surface) {
    if (surface >= 96 || radius(x, z) < 48) return 0;
    float mass = fbm2(x * .017, z * .017, 3, seed + 0xb731);
    return mass > .765f ? 134 + (int)((mass - .765f) * 61) : 0;
}
BiomeId biome_at_height(const World *w, int64_t x, int64_t y, int64_t z) {
    if (w->classic) return world_biome_at(w, x, z);
    Realm r = realm_at(y);
    if (r != SURFACE) return (BiomeId)(BIOME_THE_AETHER + r - 1);
    Climate cl = climate_at(w->seed, x, z);
    if (y < cl.height - 5) return cave_biome(w->seed, x, y, z);
    if (y >= 118 && y < 160 && sky_island_height(w->seed, x, z, cl.height)) return BIOME_SKY_ISLANDS;
    return cl.biome;
}
static BlockId ground(BiomeId b, int depth) {
    switch (b) {
    case BIOME_BASALT_DELTA:
    case BIOME_VOLCANIC_WASTES: return depth ? BLOCK_BASALT : BLOCK_ASH;
    case BIOME_BADLANDS: return depth ? BLOCK_TERRACOTTA : BLOCK_RED_SAND;
    case BIOME_BEACH:
    case BIOME_DESERT:
    case BIOME_WARM_OCEAN:
    case BIOME_CORAL_REEF: return BLOCK_SAND;
    case BIOME_TUNDRA:
    case BIOME_ICE_SPIKES:
    case BIOME_SNOWY_TAIGA:
    case BIOME_SNOWY_PLAINS:
    case BIOME_ALPINE_PEAKS:
    case BIOME_SNOWY_SLOPES: return depth ? BLOCK_STONE : BLOCK_SNOW;
    case BIOME_FROZEN_OCEAN:
    case BIOME_COLD_OCEAN:
    case BIOME_MOUNTAINS:
    case BIOME_STONY_SHORE: return depth ? BLOCK_STONE : BLOCK_GRAVEL;
    case BIOME_RIVER:
    case BIOME_MANGROVE_SWAMP:
    case BIOME_SWAMP: return depth ? BLOCK_CLAY : BLOCK_SILT;
    case BIOME_OCEAN:
    case BIOME_DEEP_SEA: return depth ? BLOCK_SALT : BLOCK_SILT;
    case BIOME_CRYSTAL_FIELDS: return BLOCK_QUARTZ;
    case BIOME_CORRUPTED_LANDS: return BLOCK_OBSIDIAN;
    case BIOME_MUSHROOM_ISLAND:
    case BIOME_ENCHANTED_GROVE: return depth ? BLOCK_DIRT : BLOCK_MOSS;
    default: return depth ? BLOCK_DIRT : BLOCK_GRASS;
    }
}

static BlockId mineral(uint32_t seed, int64_t x, int64_t y, int64_t z) {
    uint64_t k = coord_hash((Coord){ floor_div(x, 2), floor_div(y, 2), floor_div(z, 2) }) ^ seed;
    unsigned ore = hash_u32(k ^ (k >> 32)) % 10000;
    if (y < -85 && ore < 28) return BLOCK_VOIDSTEEL_ORE;
    if (y < -42 && ore < 52) return BLOCK_VOLTAIC_ORE;
    if (y < -30 && ore < 84) return BLOCK_PLATINUM_ORE;
    if (y < -15 && ore < 105) return BLOCK_STARSTONE_ORE;
    if (y < 7 && ore < 130) return BLOCK_GEM_ORE;
    if (y < 9 && ore < 155) return BLOCK_VERDITE_ORE;
    if (y < 12 && ore < 183) return BLOCK_AZURITE_ORE;
    if (y < 14 && ore < 223) return BLOCK_EMBER_ORE;
    if (y < 19 && ore < 275) return BLOCK_GOLD_ORE;
    if (y < 22 && ore < 335) return BLOCK_SILVER_ORE;
    if (ore < 395) return BLOCK_TIN_ORE;
    if (ore < 509) return BLOCK_COPPER_ORE;
    if (ore < 650) return BLOCK_IRON_ORE;
    if (ore < 800) return BLOCK_COAL_ORE;
    if (ore < 905) return BLOCK_QUARTZ;
    if (ore < 990) return BLOCK_GRANITE;
    return y < -100 ? BLOCK_BASALT : BLOCK_STONE;
}

// Trilinear value noise sampled at integer lattice corners for coherent caves.
static float field(int64_t x, int64_t y, int64_t z, int span, uint32_t seed) {
    int64_t ix = floor_div(x, span), iy = floor_div(y, span), iz = floor_div(z, span);
    float ax = (x - ix * span) / (float)span, ay = (y - iy * span) / (float)span,
          az = (z - iz * span) / (float)span;
    float n = 0;
    for (int j = 0; j < 2; j++)
        for (int k = 0; k < 2; k++)
            for (int i = 0; i < 2; i++) {
                uint64_t key = coord_hash((Coord){ ix + i, iy + j, iz + k });
                float value = (hash_u32(key ^ (key >> 32) ^ seed) & 0xffff) / 65536.f;
                n += value * (i ? ax : 1 - ax) * (j ? ay : 1 - ay) * (k ? az : 1 - az);
            }
    return n;
}
static BlockId underground(const World *w, int64_t x, int64_t y, int64_t z, BiomeId biome) {
    float a = field(x, y, z, 24, w->seed + 152), b = field(x, y, z, 13, w->seed + 762);
    float tunnel = fabsf(a - .5f), thread = fabsf(b - .5f);
    float dy = (y % 96) + 38 + 15 * sin(x * .035), dz = (z % 128) - 40 * cos(x * .021);
    bool drill = dy * dy + dz * dz < 60;
    bool hollow = a > .68f || (tunnel < .075f && thread < .09f) || (thread < .024f && tunnel < .16f) || drill;
    if (!hollow) {
        if (biome == BIOME_CRYSTAL_HOLLOWS && a > .635f) return BLOCK_CRYSTAL;
        if (biome == BIOME_FROZEN_CAVERNS && a > .65f) return BLOCK_ICE;
        if (biome == BIOME_LUSH_CAVES && a > .66f) return BLOCK_MOSS;
        if (biome == BIOME_DEEP_DARK && a > .64f) return BLOCK_OBSIDIAN;
        if (biome == BIOME_FORGOTTEN_CATACOMBS && a > .66f) return BLOCK_STONE_BRICKS;
        return mineral(w->seed, x, y, z);
    }
    int level = (int)(y - floor_div(y, 48) * 48);
    if (level < 6 && (a > .68f || drill))
        return biome == BIOME_MAGMA_CHAMBERS || y < -120 ? BLOCK_LAVA
               : biome == BIOME_FROZEN_CAVERNS           ? BLOCK_ICE
                                                         : BLOCK_WATER;
    if (biome == BIOME_DRIPSTONE_CAVES && a > .68f && a < .74f && hash_float(x, z, w->seed) > .87f)
        return BLOCK_DRIPSTONE;
    if (biome == BIOME_LUSH_CAVES && a > .68f && a < .71f && hash_float(x, z, w->seed) < .13f)
        return b > .52f ? BLOCK_RED_MUSHROOM : BLOCK_SPORE;
    return BLOCK_AIR;
}

static void column(const World *w, Chunk *c, int64_t x, int64_t z, Realm r) {
    int64_t bottom = c->key.y * 16;
    if (r != SURFACE) {
        int base = realm_base(r), h = realm_ground(w->seed, x, z, r);
        float mass = fbm2(x * .013, z * .013, 3, w->seed + 790 * r);
        bool landing = radius(x, z) < 24;
        bool island = landing || mass > (r == BEYOND ? .49f : .435f);
        for (int64_t y = bottom; y < bottom + 16; y++) {
            BlockId b = BLOCK_AIR;
            if (r == HOLLOW) {
                if (y <= h - 7 || y > base + 74 + (int)(mass * 32)) b = mineral(w->seed, x, y, z);
                if (y <= h && island)
                    b = hash_float(x + y, z, w->seed) < .025f ? BLOCK_VOIDSTEEL_ORE : BLOCK_BASALT;
                else if (y <= base + 28 && y > h - 7)
                    b = BLOCK_LAVA;
                if (!landing && mass > .68f && mass < .708f && y < h + 28) b = BLOCK_OBSIDIAN;
            } else if (island && y <= h && y >= h - 4 - (int)fmaxf(0, (mass - .4f) * 40))
                b = y == h ? (r == BEYOND ? BLOCK_OBSIDIAN : BLOCK_MOSS) : BLOCK_GRANITE;
            if (b) put(c, x, y, z, b);
        }
        if (island && !landing && r != HOLLOW && hash_float(x, z, w->seed) < .09f) {
            for (int y = 1; y <= (r == BEYOND ? 6 : 1); y++)
                put(c, x, h + y, z, r == BEYOND ? BLOCK_CHORUS : BLOCK_SKY_FLOWER);
            if (r == BEYOND) put(c, x, h + 7, z, BLOCK_CRYSTAL);
        }
        return;
    }
    Climate p = climate_at(w->seed, x, z);
    int h = p.height;
    if (bottom >= 112 && bottom < 160) {
        int island = sky_island_height(w->seed, x, z, h);
        if (island) {
            for (int y = 132 - (island - 134); y <= island; y++)
                put(c, x, y, z, y == island ? BLOCK_MOSS : BLOCK_GRANITE);
            if (hash_float(x, z, w->seed + 871) < .13f) put(c, x, island + 1, z, BLOCK_SKY_FLOWER);
        }
    }
    // Use a nearby climate sample for a fraction of topsoil columns so
    // material boundaries feather across several blocks without moving water.
    BiomeId soil = p.biome;
    if (bottom <= h && bottom + 16 > h - 3 && h > SEA_LEVEL && hash_float(x, z, w->seed + 599) < .45f) {
        int dx = (int)(hash_float(x, z, w->seed + 503) * 11) - 5;
        int dz = (int)(hash_float(x, z, w->seed + 507) * 11) - 5;
        Climate adjacent = climate_at(w->seed, x + dx, z + dz);
        if (adjacent.height > SEA_LEVEL) soil = adjacent.biome;
    }
    bool wild = radius(x, z) > 15;
    float edge = hash_float(x, z, w->seed + 119);
    bool ravine = wild && h > 25 && fabsf(value_noise2(x * .006, z * .006, w->seed + 469) - .5f) < .006f;
    bool shaft = wild && value_noise2(x * .032, z * .032, w->seed + 61) > .951f;
    bool frozen =
        p.biome == BIOME_FROZEN_OCEAN || (w->seasons && w->season == WINTER && p.temperature < .62f);
    BiomeId cave = cave_biome(w->seed, x, bottom, z);
    for (int64_t y = bottom; y < bottom + 16; y++) {
        BlockId b = BLOCK_AIR;
        if (y < h - 3)
            b = underground(w, x, y, z, cave);
        else if (y <= h)
            b = ground(soil, h - y);
        else if (y <= SEA_LEVEL)
            b = frozen && y == SEA_LEVEL ? BLOCK_ICE : BLOCK_WATER;
        if (h > 32 && y > h - 15 && y < h - 4 && p.erosion < .4f && field(x, y, z, 14, w->seed + 99) > .64f)
            b = BLOCK_AIR;
        if ((ravine && y > h - 25) || (shaft && y > h - 40)) b = BLOCK_AIR;
        if (y == h && h > SEA_LEVEL && frozen && p.temperature < .57f) b = BLOCK_SNOW;
        if (y == h && p.biome == BIOME_BASALT_DELTA && edge < .2f) b = BLOCK_LAVA;
        if (h < SEA_LEVEL && y == h + 1 && edge < .17f && !frozen)
            b = p.biome == BIOME_CORAL_REEF ? BLOCK_CORAL : BLOCK_KELP;
        if (y == SEA_LEVEL + 1 && h < SEA_LEVEL && edge < .045f && p.humidity > .6f && !frozen)
            b = BLOCK_LILY;
        if (b) put(c, x, y, z, b);
    }
    if (!wild || h <= SEA_LEVEL || ravine || shaft || bottom > h + 15 || bottom + 16 <= h) return;
    if (p.biome == BIOME_ICE_SPIKES || p.biome == BIOME_CRYSTAL_FIELDS) {
        if (edge < .07f)
            for (int j = 1; j < 3 + (int)(edge * 110); j++)
                put(c, x, h + j, z, p.biome == BIOME_ICE_SPIKES ? BLOCK_ICE : BLOCK_CRYSTAL);
        return;
    }
    if (p.biome == BIOME_DESERT || p.biome == BIOME_BADLANDS) {
        if (edge < .018f)
            for (int j = 1; j <= 3; j++) put(c, x, h + j, z, BLOCK_CACTUS);
        else if (edge < .04f)
            put(c, x, h + 1, z, BLOCK_DEAD_BUSH);
        return;
    }
    if (p.biome == BIOME_BAMBOO_JUNGLE && edge < .13f) {
        for (int j = 1; j < 6 + (int)(edge * 34); j++) put(c, x, h + j, z, BLOCK_BAMBOO);
        return;
    }
    if (h < 24 && edge < .12f) {
        put(c, x, h + 1, z, BLOCK_REED);
        return;
    }
    if (ground(soil, 0) != BLOCK_GRASS && ground(soil, 0) != BLOCK_MOSS) return;
    if (w->seasons && w->season == WINTER && frozen) return;
    if (edge < (w->seasons && w->season == SPRING ? .23f : .115f)) {
        BlockId b = p.biome == BIOME_SUNFLOWER_FIELDS  ? BLOCK_SUNFLOWER
                    : p.biome == BIOME_MUSHROOM_ISLAND ? BLOCK_RED_MUSHROOM
                    : p.biome == BIOME_ENCHANTED_GROVE ? BLOCK_SPORE
                    : edge < .01f                      ? BLOCK_BERRY
                    : edge < .022f                     ? BLOCK_FERN
                    : edge < .035f                     ? BLOCK_BLUE_FLOWER
                    : edge < .047f                     ? BLOCK_FLOWER
                    : edge < .055f                     ? BLOCK_YELLOW_FLOWER
                                                       : BLOCK_TALL_GRASS;
        put(c, x, h + 1, z, b);
    }
}

static void forest(const World *w, Chunk *c, int64_t x, int64_t z, Realm realm) {
    float roll = hash_float(x, z, w->seed + 307);
    if (roll > .063f || radius(x, z) < 15) return;
    Climate p = climate_at(w->seed, x, z);
    BiomeId b = p.biome;
    int h = p.height;
    if (realm == AETHER) {
        h = realm_ground(w->seed, x, z, realm);
        if (h < realm_base(realm) + 28 || radius(x, z) < 24) return;
        b = BIOME_THE_AETHER;
    }
    if (h <= SEA_LEVEL || c->key.y * 16 > h + 16 || c->key.y * 16 + 16 <= h) return;
    int height = 4 + (int)(hash_float(x, z, w->seed + 34) * 3), width = 2;
    BlockId log = BLOCK_LOG, leaf = BLOCK_LEAVES;
    bool conifer = false, palm = false, hang = false;
    switch (b) {
    case BIOME_TAIGA:
    case BIOME_SNOWY_TAIGA:
    case BIOME_HIGHLANDS:
        log = BLOCK_SPRUCE_LOG;
        leaf = BLOCK_SPRUCE_LEAVES;
        conifer = true;
        height += h % 4;
        break;
    case BIOME_BIRCH_FOREST:
        log = BLOCK_BIRCH_LOG;
        leaf = BLOCK_BIRCH_LEAVES;
        break;
    case BIOME_AUTUMN_FOREST: leaf = BLOCK_AUTUMN_LEAVES; break;
    case BIOME_DARK_FOREST:
        leaf = BLOCK_DARK_LEAVES;
        width = 3;
        height += 2;
        break;
    case BIOME_MUSHROOM_ISLAND:
        log = BLOCK_BONE;
        leaf = BLOCK_MUSHROOM_CAP;
        break;
    case BIOME_ENCHANTED_GROVE: leaf = BLOCK_BLOSSOM; break;
    case BIOME_JUNGLE:
    case BIOME_BAMBOO_JUNGLE:
        log = BLOCK_JUNGLE_LOG;
        leaf = BLOCK_JUNGLE_LEAVES;
        hang = true;
        height += 5;
        width = 3;
        break;
    case BIOME_SWAMP:
    case BIOME_MANGROVE_SWAMP:
        hang = true;
        leaf = BLOCK_DARK_LEAVES;
        break;
    case BIOME_BEACH:
        if (roll > .01f) return;
        palm = true;
        height += 2;
        break;
    case BIOME_SAVANNA:
        if (roll > .016f) return;
        log = BLOCK_ACACIA_LOG;
        leaf = BLOCK_ACACIA_LEAVES;
        width = 3;
        break;
    case BIOME_THE_AETHER: leaf = BLOCK_SKY_LEAVES; break;
    case BIOME_FOREST:
        if (roll < .01f) leaf = BLOCK_FRUIT_LEAVES;
        break;
    case BIOME_SHRUBLAND:
        height = 2;
        width = 1;
        break;
    case BIOME_MEADOW:
    case BIOME_PLAINS:
        if (roll > .005f) return;
        leaf = BLOCK_FRUIT_LEAVES;
        break;
    default: return;
    }
    if (w->seasons && w->season == AUTUMN && !conifer && (leaf == BLOCK_LEAVES || leaf == BLOCK_BIRCH_LEAVES))
        leaf = BLOCK_AUTUMN_LEAVES;
    int top = h + height;
    for (int j = 1; j <= height; j++) {
        put(c, x, h + j, z, log);
        if (b == BIOME_SAVANNA && roll < .004f && j < height) {
            put(c, x + 1, h + j, z, log);
            put(c, x, h + j, z + 1, log);
            put(c, x + 1, h + j, z + 1, log);
        }
    }
    bool pine = b == BIOME_HIGHLANDS || (b == BIOME_TAIGA && roll < .021f);
    for (int dy = conifer && !pine ? -4 : -1; dy <= 1; dy++) {
        int r = pine ? 1 - dy : conifer ? (dy >= 0 ? 0 : 1 + (-dy) % 2) : width - (dy == 1);
        for (int i = -r; i <= r; i++)
            for (int k = -r; k <= r; k++) {
                if (!i && !k && dy <= 0) continue;
                if (palm && ((i && k) || dy == -1)) continue;
                if (i * i + k * k > r * r + 1) continue;
                put(c, x + i, top + dy, z + k, leaf);
                if (hang && dy == -1 && abs(i) + abs(k) == r + 1)
                    for (int l = 2; l <= 4; l++) put(c, x + i, top - l, z + k, BLOCK_VINE);
            }
    }
}

void ecology_generate(const World *w, Chunk *c) {
    int64_t x0 = c->key.x * 16, z0 = c->key.z * 16, y0 = c->key.y * 16;
    Realm realm = realm_at(y0);
    if (realm == SURFACE && y0 > 208) return;
    if (realm == SURFACE && y0 < -512) {
        c->blocks.palette[0] = floor_div(y0, 64) & 1 ? BLOCK_BASALT : BLOCK_GRANITE;
        if (hash_float(c->key.x, c->key.z, w->seed + (uint32_t)c->key.y) > .12f) return;
        c->blocks.palette[0] = BLOCK_AIR;
    }
    for (int i = 0; i < 16; i++)
        for (int k = 0; k < 16; k++) column(w, c, x0 + i, z0 + k, realm);
    if ((realm == SURFACE || realm == AETHER) && y0 >= 16 && y0 < realm_base(realm) + 128)
        for (int i = -3; i < 19; i++)
            for (int k = -3; k < 19; k++) forest(w, c, x0 + i, z0 + k, realm);
    if (realm == SURFACE && y0 >= 0 && y0 <= 192) terrain_villages(w, c);
    landmarks_generate(w, c, realm);
}
