#ifndef WILDLANDS_NOISE_H
#define WILDLANDS_NOISE_H

#include <stdint.h>

uint32_t hash_u32(uint32_t x);
float hash_float(int64_t x, int64_t z, uint32_t seed);
float value_noise2(double x, double y, uint32_t seed);
float fbm2(double x, double y, int octaves, uint32_t seed);

#endif
