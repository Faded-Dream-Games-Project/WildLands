#ifndef WILDLANDS_BLOCK_MODELS_H
#define WILDLANDS_BLOCK_MODELS_H

#include <stdbool.h>
#include <stddef.h>

#include "blocks.h"

/*
 * External block model definitions.
 *
 * Models are loaded at startup from .model files in assets/models/blocks/ (see
 * assets/README.md for the text format). Every block starts with a built-in
 * default model: full cubes using the block face textures, plus cross-shaped
 * plants/torches. A data file of the same block name can override geometry,
 * face textures, or cross dimensions. Missing files or a missing models folder
 * simply keep the built-in defaults.
 */
#define BLOCK_MODEL_MAX_BOXES 8

typedef enum BlockModelKind {
    BLOCK_MODEL_CUBE = 0,  /* full 1x1x1 cube from FACE_TILES (textures overridable) */
    BLOCK_MODEL_CROSS,     /* two double-sided diagonal quads for plants/torches */
    BLOCK_MODEL_BOXES      /* custom cuboids in 0..16 block units */
} BlockModelKind;

typedef struct BlockModelBox {
    float from[3];               /* normalized 0..1 block coordinates, min corner */
    float to[3];                 /* normalized 0..1 block coordinates, max corner */
    int tile[FACE_COUNT];        /* per-face tile override, -1 = model/block default */
} BlockModelBox;

typedef struct BlockModel {
    BlockModelKind kind;
    int tile[FACE_COUNT];        /* model-level face tile override, -1 = block default */
    float cross_half;            /* half-width of a cross plane (0..0.5) */
    float cross_y0;              /* bottom offset in block units (e.g. -0.0625) */
    float cross_y1;              /* top offset in block units (normally 1.0) */
    int box_count;
    BlockModelBox boxes[BLOCK_MODEL_MAX_BOXES];
    bool custom;                 /* defined by an external data file */
} BlockModel;

typedef struct BlockModels {
    BlockModel model[BLOCK_COUNT];
    int custom_count;
} BlockModels;

/* Fill every block slot with its built-in default model. */
void block_models_init(BlockModels *set);

/* Parse one model file, committing each valid `block` section. Returns the
 * number of blocks defined, or -1 if the file could not be opened. Parse
 * problems are appended to err and the affected section is left unchanged. */
int block_models_load_file(BlockModels *set, const char *path, char *err, size_t err_size);

/* Load every *.model file in dir. Returns the total number of blocks defined.
 * A missing directory is not an error (built-in defaults remain). */
int block_models_load_dir(BlockModels *set, const char *dir, char *err, size_t err_size);

const BlockModel *block_models_get(const BlockModels *set, int block);

const BlockModel *block_resolve(const BlockModels *set, BlockId id, uint16_t state, BlockModel *scratch);
#endif
