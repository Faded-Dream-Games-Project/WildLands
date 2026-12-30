#ifndef WILDLANDS_CHUNK_BLOCKS_H
#define WILDLANDS_CHUNK_BLOCKS_H

#include <stdbool.h>
#include <stdlib.h>
#include "blocks.h"

#define CHUNK_SIZE 16
#define CHUNK_HEIGHT 64
#define CHUNK_VOLUME (CHUNK_SIZE * CHUNK_SIZE * CHUNK_HEIGHT)

typedef struct ChunkBlocks {
    BlockId palette[256];
    unsigned count;
    uint8_t *indices;
    BlockId *direct;
} ChunkBlocks;

static inline bool chunk_blocks_init(ChunkBlocks *b) {
    *b = (ChunkBlocks){ .palette = { BLOCK_AIR }, .count = 1 };
    b->indices = calloc(CHUNK_VOLUME, sizeof(*b->indices));
    return b->indices != NULL;
}

static inline void chunk_blocks_free(ChunkBlocks *b) {
    free(b->indices);
    free(b->direct);
}

static inline BlockId chunk_get(const ChunkBlocks *b, int i) {
    return b->direct ? b->direct[i] : b->palette[b->indices[i]];
}

static inline bool chunk_set(ChunkBlocks *b, int i, BlockId id) {
    if (!b->direct) {
        unsigned slot = 0;
        while (slot < b->count && b->palette[slot] != id) slot++;
        if (slot < 256) {
            if (slot == b->count) b->palette[b->count++] = id;
            b->indices[i] = (uint8_t)slot;
            return true;
        }
        /* The 257th distinct ID needs more than a byte. Keep the old
           representation intact if allocation fails. */
        BlockId *direct = malloc(CHUNK_VOLUME * sizeof(*direct));
        if (!direct) return false;
        for (int j = 0; j < CHUNK_VOLUME; j++)
            direct[j] = b->palette[b->indices[j]];
        free(b->indices);
        b->indices = NULL;
        b->direct = direct;
    }
    b->direct[i] = id;
    return true;
}
#endif
