/* Optional stress test. Stream one region at a time so the test itself
   never needs a five-million-element edit array. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "chunk_blocks.h"
#include "save.h"

int main(void) {
    SaveData data = { .file = "stress.wlw", .name = "Stress test", .seed = 17 };
    char err[512];
    const uint32_t total = 5000001;
    for (uint32_t done = 0; done < total;) {
        uint32_t n = 64 * 64 * 64;
        if (n > total - done) n = total - done;
        data.edits = malloc(n * sizeof *data.edits);
        assert(data.edits);
        data.edit_count = n;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t p = done + i;
            data.edits[i] = (BlockEdit){ -10000000 + (int)(p / 4096), -16000000 + (int)(p % 64),
                                         24000000 + (int)(p / 64 % 64), BLOCK_STONE, (uint16_t)p };
        }
        assert(!save_write(".", &data, err, sizeof err));
        save_data_free(&data);
        assert(!save_open(".", "stress.wlw", &data, err, sizeof err));
        done += n;
        assert(!data.edits && save_region_edits(data.regions) == done);
    }
    for (uint32_t p = 0; p < total; p += 500000) {
        int x = -10000000 + (int)(p / 4096), y = -16000000 + (int)(p % 64), z = 24000000 + (int)(p / 64 % 64);
        ChunkBlocks b;
        assert(chunk_blocks_init(&b));
        assert(save_apply_chunk(data.regions, chunk_of(x, y, z), &b));
        int i = chunk_index(x, y, z);
        assert(chunk_get(&b, i) == BLOCK_STONE && b.states && b.states[i] == (uint16_t)p);
        chunk_blocks_free(&b);
    }
    save_data_free(&data);
    puts("5,000,001 edits committed and streamed successfully");
    return 0;
}
