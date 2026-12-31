#ifndef WILDLANDS_FLUIDS_H
#define WILDLANDS_FLUIDS_H
#include "world.h"
void fluids_wake(World *w, Coord block);
void fluids_update(World *w, Vector3 position, float dt);
Vector3 fluid_current(const World *w, int x, int y, int z);
#endif
