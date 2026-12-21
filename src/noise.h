#ifndef WILDLANDS_NOISE_H
#define WILDLANDS_NOISE_H

#include <stdint.h>

uint32_t hash_u32(uint32_t x);
float hash_float(int x, int z, uint32_t seed);
float value_noise2(float x, float y, uint32_t seed);
float fbm2(float x, float y, int octaves, uint32_t seed);

#endif
