#include "ecology.h"
#include "noise.h"
#include <math.h>

/* Clip each feature against this cube. A neighboring worker will evaluate
   the same anchor, including when a roof straddles the vertical seam. */
typedef struct Site {
    Chunk *c;
    int64_t x, y, z;
} Site;
static int max(int a, int b) {
    return a > b ? a : b;
}
static int min(int a, int b) {
    return a < b ? a : b;
}
static void box(Site s, int x, int y, int z, int w, int h, int d, BlockId block) {
    int dx = s.x + x - s.c->key.x * 16, dy = s.y + y - s.c->key.y * 16, dz = s.z + z - s.c->key.z * 16;
    for (int j = max(dy, 0); j < min(16, dy + h); j++)
        for (int k = max(dz, 0); k < min(16, dz + d); k++)
            for (int i = max(dx, 0); i < min(16, dx + w); i++)
                chunk_set(&s.c->blocks, chunk_index(i, j, k), block);
}
static void ring(Site s, int r, int y, int height, BlockId b) {
    for (int i = -r; i <= r; i++)
        for (int k = -r; k <= r; k++)
            if (abs(i * i + k * k - r * r) <= r) box(s, i, y, k, 1, height, 1, b);
}
static void arch(Site s, BlockId b) {
    for (int i = -1; i <= 1; i += 2) {
        box(s, i * 5, -6, 0, 2, 14, 3, b);
        box(s, i * 4, 7, 0, 2, 3, 3, b);
        box(s, i * 3, 9, 0, 2, 2, 3, b);
    }
    box(s, -2, 10, 0, 6, 2, 3, b);
}
static void room(Site s, int r, int height, BlockId wall, BlockId roof) {
    box(s, -r, -2, -r, 2 * r + 1, height + 3, 2 * r + 1, wall);
    box(s, 1 - r, 1, 1 - r, 2 * r - 1, height, 2 * r - 1, BLOCK_AIR);
    box(s, -1, 1, -r, 2, 3, 1, BLOCK_AIR);
    for (int i = -1; i <= 1; i += 2) box(s, i * r, 2, -1, 1, 2, 3, BLOCK_GLASS);
    box(s, -r - 1, height + 1, -r - 1, 2 * r + 3, 1, 2 * r + 3, roof);
    box(s, 0, height, 0, 1, 1, 1, BLOCK_LANTERN);
}
static void gate(Site s) {
    box(s, -2, -1, 0, 5, 7, 1, BLOCK_OBSIDIAN);
    box(s, -1, 1, 0, 3, 4, 1, BLOCK_PORTAL);
    box(s, -2, 5, 0, 1, 1, 1, BLOCK_CRYSTAL);
    box(s, 2, 5, 0, 1, 1, 1, BLOCK_CRYSTAL);
    box(s, -2, 1, 1, 5, 4, 3, BLOCK_AIR);
}
static void temple(Site s, BlockId b) {
    for (int y = 0; y < 3; y++) box(s, y - 7, y - 1, y - 7, 15 - y * 2, 1, 15 - y * 2, b);
    box(s, -5, 2, -5, 11, 6, 11, BLOCK_AIR);
    for (int x = -5; x <= 5; x += 5)
        for (int z = -5; z <= 5; z += 5)
            if (x || z) box(s, x, 2, z, 1, 6, 1, b);
    box(s, -6, 8, -6, 13, 1, 13, b);
    box(s, -4, 9, -4, 9, 1, 9, b);
    box(s, 0, 2, 0, 1, 2, 1, BLOCK_CRYSTAL);
}
static void village(Site s, BiomeId b) {
    bool sand = b == BIOME_DESERT || b == BIOME_BADLANDS;
    BlockId wall = sand ? BLOCK_SANDSTONE : b == BIOME_TAIGA ? BLOCK_SPRUCE_LOG : BLOCK_PLANKS;
    BlockId roof = sand ? BLOCK_RED_SAND : b == BIOME_SNOWY_TAIGA ? BLOCK_SNOW : BLOCK_SPRUCE_PLANKS;
    room(s, 3, 4, wall, roof);
    box(s, 1, 1, 1, 1, 1, 1, BLOCK_CRAFTING_TABLE);
    box(s, 6, 0, -4, 9, 1, 9, BLOCK_DIRT);
    box(s, 6, 1, -4, 9, 4, 9, BLOCK_AIR);
    for (int x = 6; x < 15; x++) {
        if (x == 10)
            box(s, x, 0, -4, 1, 1, 9, BLOCK_WATER);
        else
            box(s, x, 1, -4, 1, 1, 9, BLOCK_WHEAT);
    }
    box(s, -1, 0, 6, 3, 1, 3, BLOCK_COBBLESTONE);
    box(s, 0, 0, 7, 1, 1, 1, BLOCK_WATER);
    for (int dx = -1; dx <= 1; dx += 2) box(s, dx, 1, 7, 1, 3, 1, wall);
    box(s, -2, 4, 5, 5, 1, 5, roof);
    s.x -= 10;
    room(s, 2, 9, wall, roof);
    box(s, 0, 3, -4, 1, 11, 1, BLOCK_WOOL);
    box(s, -5, 8, -4, 11, 1, 1, BLOCK_WOOL);
    box(s, 0, 8, -4, 1, 1, 3, BLOCK_LOG);
}
static void surface_site(Site s, int type, BiomeId biome) {
    switch (type) {
    case 0: // Raider palisade and lookout
        room(s, 3, 8, BLOCK_SPRUCE_LOG, BLOCK_STONE_BRICKS);
        ring(s, 8, 0, 4, BLOCK_LOG);
        box(s, -1, 1, -9, 3, 3, 3, BLOCK_AIR);
        box(s, 0, 10, 0, 1, 6, 1, BLOCK_LOG);
        box(s, 1, 13, 0, 3, 2, 1, BLOCK_RED_SAND);
        break;
    case 1: village(s, biome); break;
    case 2: // Tent and hearth
        for (int i = -3; i <= 3; i++) box(s, i, 4 - abs(i), -2, 1, 1, 6, BLOCK_WOOL);
        box(s, 0, 1, -2, 1, 3, 1, BLOCK_LOG);
        box(s, 0, 1, 6, 1, 1, 1, BLOCK_TORCH);
        box(s, -2, 1, 7, 5, 1, 1, BLOCK_LOG);
        break;
    case 3: // Shipwreck, split keel and mast
        for (int i = 0; i < 4; i++) box(s, -i, i, -6, 2 * i + 1, 1, 13, BLOCK_PLANKS);
        box(s, -2, 2, -5, 5, 3, 11, BLOCK_AIR);
        box(s, 0, 1, 0, 1, 10, 1, BLOCK_LOG);
        box(s, -4, 8, 0, 9, 1, 1, BLOCK_LOG);
        box(s, -3, 6, 1, 5, 3, 1, BLOCK_WOOL);
        box(s, 2, 1, -5, 2, 4, 4, BLOCK_AIR);
        break;
    case 4: temple(s, BLOCK_MOSSY_COBBLESTONE); break;
    case 5: temple(s, BLOCK_CHISELED_STONE_BRICKS); break;
    case 6:
        for (int i = 0; i < 10; i++) box(s, i - 9, i, i - 9, 19 - 2 * i, 1, 19 - 2 * i, BLOCK_SANDSTONE);
        box(s, -2, 1, -2, 5, 4, 5, BLOCK_AIR);
        box(s, 0, 1, -10, 1, 2, 10, BLOCK_AIR);
        box(s, 1, 1, 1, 1, 1, 1, BLOCK_GOLD_ORE);
        break;
    case 7: // Stilt hut
        for (int i = -2; i <= 2; i += 4)
            for (int k = -2; k <= 2; k += 4) box(s, i, -4, k, 1, 9, 1, BLOCK_LOG);
        s.y += 5;
        room(s, 3, 4, BLOCK_SPRUCE_PLANKS, BLOCK_MOSS);
        box(s, 0, 1, 2, 1, 1, 1, BLOCK_SPORE);
        break;
    case 8:
        for (int i = 0; i <= 4; i++) ring(s, 4 - i * i / 5, i + 1, 1, BLOCK_SNOW);
        box(s, -1, 1, -5, 3, 2, 3, BLOCK_AIR);
        box(s, -1, 2, 3, 3, 1, 1, BLOCK_ICE);
        break;
    case 9:
        room(s, 4, 4, BLOCK_SPRUCE_LOG, BLOCK_SPRUCE_PLANKS);
        for (int i = 0; i < 5; i++) box(s, i - 4, i + 6, -5, 9 - 2 * i, 1, 11, BLOCK_SPRUCE_PLANKS);
        box(s, 2, 4, 2, 1, 8, 1, BLOCK_COBBLESTONE);
        break;
    case 10:
        box(s, -14, 2, -2, 29, 1, 5, BLOCK_PLANKS);
        for (int i = -12; i <= 12; i += 6)
            for (int k = -2; k <= 2; k += 4) box(s, i, -9, k, 1, 13, 1, BLOCK_LOG);
        for (int k = -2; k <= 2; k += 4) box(s, -14, 4, k, 29, 1, 1, BLOCK_LOG);
        break;
    case 11:
        ring(s, 6, 1, 1, BLOCK_MOSS);
        box(s, 0, 0, 0, 1, 3, 1, BLOCK_CHISELED_STONE_BRICKS);
        box(s, 0, 3, 0, 1, 1, 1, BLOCK_LANTERN);
        break;
    case 12: gate(s); break;
    case 13:
        for (int i = -9; i <= 9; i++)
            for (int k = -9; k <= 9; k++) {
                int depth = 6 - (i * i + k * k) / 14;
                if (depth > 0) box(s, i, -depth, k, 1, depth + 5, 1, BLOCK_AIR);
            }
        box(s, -1, -6, -1, 3, 3, 3, BLOCK_VOLTAIC_ORE);
        break;
    case 14:
        box(s, -1, -3, -1, 3, 17, 3, BLOCK_OBSIDIAN);
        box(s, 0, 14, 0, 1, 3, 1, BLOCK_CRYSTAL);
        break;
    case 15:
        box(s, -1, -4, -1, 3, 27, 3, BLOCK_LOG);
        for (int i = 1; i <= 7; i++) ring(s, i, 20 - i / 3, 6 - i / 2, BLOCK_LEAVES);
        break;
    case 16:
        for (int i = 0; i < 12; i++)
            box(s, roundf(9 * cosf(i * PI / 6)), 0, roundf(9 * sinf(i * PI / 6)), 2, 5, 2, BLOCK_GRANITE);
        break;
    case 17: arch(s, BLOCK_STONE); break;
    case 18: // Spring on an exposed ledge, with a plunge pool
        box(s, -3, 0, 0, 7, 12, 4, BLOCK_STONE);
        box(s, -1, 0, -3, 3, 1, 3, BLOCK_WATER);
        box(s, 0, 1, -1, 1, 12, 1, BLOCK_WATER);
        box(s, 0, 12, 0, 1, 1, 3, BLOCK_WATER);
        break;
    case 19: // Biome-specific ruins
        for (int i = -4; i <= 4; i += 2)
            box(s, i, -1, 0, 1, 3 + abs(i), 1,
                biome == BIOME_DESERT   ? BLOCK_SANDSTONE
                : biome == BIOME_JUNGLE ? BLOCK_MOSS
                                        : BLOCK_CRACKED_STONE_BRICKS);
        break;
    }
}
static void buried(Site s, int type) {
    box(s, -12, 1, -12, 25, 11, 25, BLOCK_AIR);
    box(s, -12, 0, -12, 25, 1, 25, BLOCK_STONE);
    switch (type) {
    case 0: // timbered mine
        box(s, -17, 1, -2, 35, 4, 5, BLOCK_AIR);
        for (int i = -15; i <= 15; i += 5) {
            box(s, i, 1, -2, 1, 4, 1, BLOCK_LOG);
            box(s, i, 1, 2, 1, 4, 1, BLOCK_LOG);
            box(s, i, 4, -2, 1, 1, 5, BLOCK_PLANKS);
            box(s, i, 3, 1, 1, 1, 1, BLOCK_TORCH);
        }
        break;
    case 1:
        room(s, 9, 7, BLOCK_STONE_BRICKS, BLOCK_CHISELED_STONE_BRICKS);
        ring(s, 5, 1, 3, BLOCK_MOSSY_COBBLESTONE);
        box(s, 0, 1, 0, 1, 4, 1, BLOCK_PORTAL);
        break;
    case 2: // Dungeon cells
        room(s, 7, 5, BLOCK_COBBLESTONE, BLOCK_MOSSY_COBBLESTONE);
        for (int i = -5; i <= 5; i += 2) box(s, i, 1, 2, 1, 5, 1, BLOCK_BASALT);
        box(s, 0, 1, 4, 1, 1, 1, BLOCK_BONE);
        break;
    case 3: // Subterranean district
        for (int i = -8; i <= 8; i += 8)
            for (int j = -8; j <= 8; j += 8) {
                Site house = s;
                house.x += i;
                house.z += j;
                room(house, 2, 3 + abs(i + j) / 3, BLOCK_BASALT, BLOCK_STONE_BRICKS);
            }
        break;
    case 4:
        room(s, 8, 7, BLOCK_CHISELED_STONE_BRICKS, BLOCK_PLANKS);
        for (int i = -5; i <= 5; i += 3) box(s, i, 1, -5, 1, 5, 10, BLOCK_BOOKS);
        break;
    case 5:
        room(s, 8, 5, BLOCK_QUARTZ, BLOCK_GLASS);
        for (int i = -5; i <= 5; i += 5) {
            box(s, i, 1, 0, 3, 4, 3, BLOCK_GLASS);
            box(s, i + 1, 1, 1, 1, 3, 1, BLOCK_VOLTAIC_ORE);
        }
        break;
    case 6:
        room(s, 7, 4, BLOCK_BASALT, BLOCK_STONE_BRICKS);
        box(s, 0, 1, 0, 1, 20, 1, BLOCK_AIR);
        box(s, -3, 1, 3, 1, 1, 1, BLOCK_CRAFTING_TABLE);
        break;
    case 7: // Amethyst geode with a hollow center
        for (int y = -7; y <= 7; y++)
            for (int x = -7; x <= 7; x++)
                for (int z = -7; z <= 7; z++) {
                    int d = x * x + y * y + z * z;
                    if (d <= 49)
                        box(s, x, y + 5, z, 1, 1, 1,
                            d < 25   ? BLOCK_AIR
                            : d < 38 ? BLOCK_CRYSTAL
                                     : BLOCK_BASALT);
                }
        break;
    case 8: // Petrified spine and ribs
        box(s, -8, 1, 0, 17, 1, 1, BLOCK_BONE);
        for (int i = -6; i <= 6; i += 2)
            for (int k = -1; k <= 1; k += 2) box(s, i, 1, 2 * k, 1, 4, 1, BLOCK_BONE);
        box(s, 6, 1, 0, 3, 3, 3, BLOCK_BONE);
        break;
    case 9: // Root cavern and subterranean grove
        box(s, -10, 0, -10, 21, 1, 21, BLOCK_MOSS);
        for (int i = -8; i <= 8; i += 4)
            for (int j = -8; j <= 8; j += 4) {
                box(s, i, 1, j, 1, 4, 1, BLOCK_LOG);
                box(s, i - 1, 5, j - 1, 3, 2, 3, BLOCK_MUSHROOM_CAP);
                box(s, i + 1, 8, j + 1, 1, 4, 1, BLOCK_VINE);
                box(s, i + 1, 1, j, 1, 1, 1, BLOCK_SPORE);
            }
        break;
    }
}
/* The warden arena of the 128-block cell holding (wx, wz): one in about a
 * third of the cells, on a seeded spot. False for cells without one. */
bool warden_arena_at(const World *w, int64_t wx, int64_t wz, int64_t *ax, int64_t *ay, int64_t *az) {
    int64_t u = floor_div(wx, 128), v = floor_div(wz, 128);
    if (hash_float(u, v, w->seed + 991) > .34f) return false;
    int64_t x = u * 128 + 16 + (int)(hash_float(u, v, w->seed + 771) * 96);
    int64_t z = v * 128 + 16 + (int)(hash_float(u, v, w->seed + 772) * 96);
    if (llabs(x) < 64 && llabs(z) < 64) return false; /* the arrival court owns this ground */
    *ax = x;
    *az = z;
    *ay = realm_ground(w->seed, x, z, HOLLOW) + 1;
    return true;
}

/* The colossus arena of the 128-block cell holding (wx, wz): one in about a
 * third of the Aether's cells, on its own seeded spot. */
bool colossus_arena_at(const World *w, int64_t wx, int64_t wz, int64_t *ax, int64_t *ay, int64_t *az) {
    int64_t u = floor_div(wx, 128), v = floor_div(wz, 128);
    if (hash_float(u, v, w->seed + 997) > .34f) return false;
    int64_t x = u * 128 + 16 + (int)(hash_float(u, v, w->seed + 881) * 96);
    int64_t z = v * 128 + 16 + (int)(hash_float(u, v, w->seed + 883) * 96);
    if (llabs(x) < 64 && llabs(z) < 64) return false; /* the arrival court owns this ground */
    *ax = x;
    *az = z;
    *ay = realm_ground(w->seed, x, z, AETHER) + 1;
    return true;
}

void landmarks_generate(const World *w, Chunk *c, Realm realm) {
    int64_t bx = c->key.x * 16, by = c->key.y * 16, bz = c->key.z * 16;
    int base = realm_base(realm);
    if (llabs(bx) <= 32 && llabs(bz) <= 32 && llabs(by - base - 28) < 40) {
        Site arrival = { c, 0, base + 28, -5 };
        if (realm == HOLLOW) {
            // Molten moat around the arrival court, crossed by four paths.
            Site court = { c, 0, base + 28, 0 };
            for (int r = 11; r <= 15; r++) ring(court, r, -1, 2, BLOCK_LAVA);
            box(court, -1, 0, -17, 3, 1, 35, BLOCK_STONE_BRICKS);
            box(court, -17, 0, -1, 35, 1, 3, BLOCK_STONE_BRICKS);
            for (int i = 0; i < 8; i++) {
                float angle = (i + .5f) * PI / 4;
                int x = roundf(13 * sinf(angle)), z = roundf(13 * cosf(angle));
                int h = 6 + (int)(hash_float(x, z, w->seed) * 9);
                box(court, x - 1, 0, z - 1, 3, h, 3, BLOCK_OBSIDIAN);
                box(court, x - 1, h, z - 1, 3, 1, 3, BLOCK_EMBER_ORE);
                box(court, x, h + 1, z, 1, 3, 1, BLOCK_OBSIDIAN);
                box(court, x, h + 4, z, 1, 1, 1, BLOCK_LANTERN);
            }
        }
        if (realm == BEYOND) {
            Site arena = { c, 0, base + 28, 0 };
            ring(arena, 18, 0, 3, BLOCK_CRYSTAL);
            for (int i = 0; i < 8; i++)
                box(arena, round(16 * sin(i * PI / 4)), 1, round(16 * cos(i * PI / 4)), 2, 13, 2,
                    BLOCK_OBSIDIAN);
        }
        if (realm == AETHER) temple((Site){ c, 12, base + 28, 9 }, BLOCK_QUARTZ);
        gate(arrival);
        return;
    }
    const int size = 128;
    int64_t u = floor_div(bx, size), v = floor_div(bz, size);
    int64_t x = u * size + 28 + (int)(hash_float(u, v, w->seed + 72) * 72);
    int64_t z = v * size + 28 + (int)(hash_float(u, v, w->seed + 58) * 72);
    /* Boss arenas pick their own spots in the cell and generate wherever
     * that is — the generic landmark gate below must not silence them. */
    int64_t ax, ay, az;
    if (realm == HOLLOW && warden_arena_at(w, bx, bz, &ax, &ay, &az)) {
        Site arena = { c, ax, ay, az };
        for (int r = -10; r <= 10; r++)
            for (int q = -10; q <= 10; q++)
                if (r * r + q * q <= 100) box(arena, r, -1, q, 1, 1, 1, BLOCK_STONE_BRICKS);
        for (int i = 0; i < 4; i++) {
            int px = i < 2 ? -8 : 8, pz = i % 2 ? -8 : 8;
            box(arena, px, 0, pz, 2, 5, 2, BLOCK_OBSIDIAN);
            box(arena, px, 5, pz, 2, 1, 2, BLOCK_EMBER_ORE);
        }
        box(arena, -1, 0, -1, 3, 1, 3, BLOCK_OBSIDIAN);
        box(arena, -1, 1, -1, 3, 1, 3, BLOCK_RUNIC_STONE);
    }
    if (realm == AETHER && colossus_arena_at(w, bx, bz, &ax, &ay, &az)) {
        Site arena = { c, ax, ay, az };
        for (int r = -9; r <= 9; r++)
            for (int q = -9; q <= 9; q++)
                if (r * r + q * q <= 81) box(arena, r, -1, q, 1, 1, 1, BLOCK_QUARTZ);
        for (int i = 0; i < 6; i++) {
            float angle = i * PI / 3;
            int px = (int)roundf(7 * sinf(angle)), pz = (int)roundf(7 * cosf(angle));
            box(arena, px, 0, pz, 1, 4, 1, BLOCK_CRYSTAL);
        }
        box(arena, -1, 0, -1, 3, 1, 3, BLOCK_QUARTZ);
        box(arena, -1, 1, -1, 3, 1, 3, BLOCK_CRYSTAL);
    }
    if (llabs(bx + 8 - x) > 26 || llabs(bz + 8 - z) > 26) return;
    float pick = hash_float(u, v, w->seed + 557);
    if (realm != SURFACE) {
        int h = realm_ground(w->seed, x, z, realm);
        if (h > base + 29 && realm == AETHER) temple((Site){ c, x, h, z }, BLOCK_QUARTZ);
        if (realm == HOLLOW) surface_site((Site){ c, x, h, z }, 14, BIOME_THE_HOLLOW);
        return;
    }
    if (by < 0) {
        int y = -24 - (int)(hash_float(u, v, w->seed + 122) * 100);
        if (by <= y + 20 && by + 15 >= y - 2) buried((Site){ c, x, y, z }, (int)(pick * 10));
        return;
    }
    Climate p = climate_at(w->seed, x, z);
    if (by > p.height + 32 || by + 15 < p.height - 12) return;
    int t = (int)(pick * 20);
    if (p.height < SEA_LEVEL - 2)
        t = pick < .5f ? 3 : 4;
    else if (p.biome == BIOME_RIVER)
        t = 10;
    else if (t == 3 || t == 4)
        t = 19;
    surface_site((Site){ c, x, p.height, z }, t, p.biome);
}
