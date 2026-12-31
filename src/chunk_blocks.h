#ifndef WILDLANDS_CHUNK_BLOCKS_H
#define WILDLANDS_CHUNK_BLOCKS_H

#include <stdbool.h>
#include <stdlib.h>
#include "blocks.h"

#include "coords.h"

typedef struct ChunkBlocks {
    BlockId palette[256];
    unsigned count;
    uint8_t *indices;
    BlockId *direct;
    uint16_t *states;
} ChunkBlocks;

static inline bool chunk_blocks_init(ChunkBlocks *b) {
    *b = (ChunkBlocks){ .palette = { BLOCK_AIR }, .count = 1 };
    return true;
}

static inline void chunk_blocks_free(ChunkBlocks *b) {
    free(b->indices);
    free(b->direct);
    free(b->states);
}

static inline BlockId chunk_get(const ChunkBlocks *b, int i) {
    return b->direct ? b->direct[i] : b->palette[b->indices ? b->indices[i] : 0];
}

static inline bool chunk_set(ChunkBlocks *b, int i, BlockId id) {
    if (!b->direct) {
        if (!b->indices) {
            if (id == b->palette[0]) return true;
            b->indices = calloc(CHUNK_VOLUME, 1);
            if (!b->indices) return false;
        }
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
static inline bool chunk_set_state(ChunkBlocks *b, int i, BlockId id, uint16_t state) {
    if (state && !b->states) {
        b->states = calloc(CHUNK_VOLUME, sizeof(*b->states));
        if (!b->states) return false;
    }
    if (!chunk_set(b, i, id)) return false;
    if (b->states) b->states[i] = state;
    return true;
}
#endif
