#include "noise.h"

#include <math.h>

uint32_t hash_u32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

float hash_float(int x, int z, uint32_t seed) {
    uint32_t h = hash_u32((uint32_t)x * 0x9e3779b1u ^ (uint32_t)z * 0x85ebca6bu ^ seed);
    return (float)(h & 0x00ffffffu) / 16777216.0f;
}

static float fade(float t) {
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

static float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

float value_noise2(float x, float y, uint32_t seed) {
    float fx = floorf(x);
    float fy = floorf(y);
    int xi = (int)fx;
    int yi = (int)fy;
    float tx = fade(x - fx);
    float ty = fade(y - fy);

    float a = hash_float(xi, yi, seed);
    float b = hash_float(xi + 1, yi, seed);
    float c = hash_float(xi, yi + 1, seed);
    float d = hash_float(xi + 1, yi + 1, seed);

    return lerpf(lerpf(a, b, tx), lerpf(c, d, tx), ty);
}

float fbm2(float x, float y, int octaves, uint32_t seed) {
    float sum = 0.0f;
    float amp = 0.5f;
    float norm = 0.0f;
    for (int i = 0; i < octaves; i++) {
        sum += value_noise2(x, y, seed + (uint32_t)i * 131u) * amp;
        norm += amp;
        amp *= 0.5f;
        x *= 2.02f;
        y *= 2.02f;
    }
    return norm > 0.0f ? sum / norm : 0.0f;
}
