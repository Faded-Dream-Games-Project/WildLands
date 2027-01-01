#ifndef WILDLANDS_ASSETS_H
#define WILDLANDS_ASSETS_H

#include <stdbool.h>
#include <stddef.h>

#include "raylib.h"
#include "block_models.h"
#include "blocks.h"
#include "items.h"

/*
 * Runtime assets. Nothing in assets/ is compiled into the executable: the game
 * looks for an "assets" folder next to the executable (for example
 * build/bin/assets) and loads every texture from disk at startup.
 */
typedef struct Assets {
    char exe_dir[1000];       /* folder containing the executable */
    char root[1100];          /* resolved assets folder (exe_dir/assets by default) */
    Texture2D atlas;          /* block texture atlas assembled at runtime from PNGs */
    Texture2D item_atlas;     /* non-block item icons assembled at runtime */
    Texture2D critter_white;
    Texture2D critter_pink;
    Texture2D hud;           /* 16x16 icon sheet for the survival HUD, see HudIcon in hud.h */
    BlockModels block_models; /* external data files with built-in fallbacks */
    bool loaded;
} Assets;

/* Loads all runtime assets. Returns false and fills err on failure. */
bool assets_load(Assets *a, const char *argv0, char *err, size_t err_size);
void assets_unload(Assets *a);

#endif
