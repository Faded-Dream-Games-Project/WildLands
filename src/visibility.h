#ifndef WILDLANDS_VISIBILITY_H
#define WILDLANDS_VISIBILITY_H
#include "world.h"
void visibility_links(Chunk *c);
void visibility_update(World *w, Camera3D camera, float aspect);
#endif
