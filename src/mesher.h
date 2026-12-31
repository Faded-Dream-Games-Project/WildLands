#ifndef WILDLANDS_MESHER_H
#define WILDLANDS_MESHER_H
#include "world.h"

typedef struct MeshWork MeshWork;
MeshWork *mesh_snapshot(const World *w, Coord key);
void mesh_build(MeshWork *job);
size_t mesh_size(const MeshWork *job);
void mesh_install(MeshWork *job, Chunk *c);
void mesh_discard(MeshWork *job);
void mesh_release(Chunk *c);
Chunk *world_chunk(const World *w, Coord key);
#endif
