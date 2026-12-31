#ifndef WILDLANDS_HORIZON_H
#define WILDLANDS_HORIZON_H
#include "world.h"
typedef struct Horizon {
    Coord center;
    Mesh mesh;
    Material material;
    bool uploaded;
} Horizon;
Horizon *horizon_build(const World *w, Coord center);
void horizon_install(World *w, Horizon *h);
void horizon_free(Horizon *h);
void horizon_draw(const World *w);
#endif
