#ifndef WILDLANDS_COORDS_H
#define WILDLANDS_COORDS_H
#include <stdint.h>
#include <stdbool.h>

#define CHUNK_SIZE 16
#define CHUNK_HEIGHT CHUNK_SIZE
#define CHUNK_VOLUME (CHUNK_SIZE * CHUNK_SIZE * CHUNK_SIZE)
/* Leave headroom for terrain sampling, neighborhood and structure offsets. */
#define WORLD_LIMIT (INT64_C(1) << 55)
typedef struct Coord {
    int64_t x, y, z;
} Coord;

static inline bool world_coordinate(int64_t v) {
    return v >= -WORLD_LIMIT && v < WORLD_LIMIT;
}
static inline int64_t floor_div(int64_t a, int b) {
    return a / b - (a % b < 0);
}
static inline Coord chunk_of(int64_t x, int64_t y, int64_t z) {
    return (Coord){ floor_div(x, 16), floor_div(y, 16), floor_div(z, 16) };
}
static inline bool coord_equal(Coord a, Coord b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
static inline uint64_t coord_hash(Coord p) {
    uint64_t h = (uint64_t)p.x * UINT64_C(0x9e3779b185ebca87) ^ (uint64_t)p.y * UINT64_C(0x85ebca77c2b2ae63) ^
                 (uint64_t)p.z * UINT64_C(0xc2b2ae3d27d4eb4f);
    h ^= h >> 31;
    h *= UINT64_C(0xbf58476d1ce4e5b9);
    return h ^ (h >> 32);
}
static inline int chunk_index(int64_t x, int64_t y, int64_t z) {
    return (int)((x & 15) | ((z & 15) << 4) | ((y & 15) << 8));
}
#endif
