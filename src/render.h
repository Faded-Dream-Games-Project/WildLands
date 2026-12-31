#ifndef WILDLANDS_RENDER_H
#define WILDLANDS_RENDER_H
#include "weather.h"
void render_init(const char *root, Texture2D atlas);
void render_close(void);
Material render_material(Texture2D atlas, int pass);
void render_prepare(World *world, const Sky *sky, const Weather *wx, Camera3D camera, int width, int height);
void render_begin(int width, int height);
void render_capture(void);
void render_end(const Sky *sky, float hurt);
#endif
