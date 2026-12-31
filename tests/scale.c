#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <dirent.h>
#include "world.h"
#include "mesher.h"
#include "horizon.h"
#include "simulation.h"
#include "background_save.h"

static void test_generation(void) {
    assert(CHUNK_VOLUME == 4096);
    assert(coord_equal(chunk_of(-1, -16, -17), (Coord){ -1, -1, -2 }));
    assert(chunk_index(-1, -1, -1) == 4095);
    World w = { .seed = 41 };
    int64_t x = -7000000007LL, z = 12000000111LL;
    int top = terrain_height(&w, x, z);
    int64_t depths[] = { top, -7400001, 99000007 };
    for (int j = 0; j < 3; j++) {
        Coord key = chunk_of(x, depths[j], z);
        Chunk a = { .key = key }, b = { .key = key };
        terrain_generate(&w, &a);
        terrain_generate(&w, &b);
        for (int i = 0; i < 4096; i++) assert(chunk_get(&a.blocks, i) == chunk_get(&b.blocks, i));
        if (j == 0) assert(chunk_get(&a.blocks, chunk_index(x, top, z)) != BLOCK_AIR);
        if (j == 2) assert(a.blocks.indices == NULL && a.blocks.palette[0] == BLOCK_AIR);
        chunk_blocks_free(&a.blocks);
        chunk_blocks_free(&b.blocks);
    }
    Horizon *h = horizon_build(&w, chunk_of(x, 80, z));
    assert(h && h->mesh.triangleCount >= 10000);
    float far = 0;
    for (int i = 0; i < h->mesh.vertexCount; i++)
        if (h->mesh.vertices[i * 3] > far) far = h->mesh.vertices[i * 3];
    assert(far >= 4000);
    horizon_free(h);
}

static void test_travel(void) {
    World w;
    world_init(&w, 41, (Texture2D){ 0 }, NULL);
    Vector3 pos = { -.25f, 16.125f, -32.75f };
    w.origin = (Coord){ -500000000, 400000000, 300000000 };
    Vector3 shift = world_rebase(&w, &pos);
    assert(pos.x == 15.75f && pos.y == .125f && pos.z == 15.25f && shift.x == -16 && shift.z == -48);
    Coord start = w.origin;
    world_prepare_area(&w, pos);
    int64_t x = start.x * 16 + 15, y = start.y * 16, z = start.z * 16 + 12;
    assert(world_edit(&w, (BlockEdit){ x, y, z, 5000, 4321 }));
    uint16_t state = 0;
    assert(world_get(&w, x, y, z, &state) == 5000 && state == 4321);
    BlockRayHit hit;
    assert(world_raycast(&w, pos, (Vector3){ 0, 0, -1 }, 6, &hit));
    assert(hit.x == 15 && hit.z == 12 && hit.y == 0);
    MeshWork *job = mesh_snapshot(&w, start);
    assert(job);
    mesh_build(job);
    assert(mesh_size(job) > 0 && mesh_size(job) < SIZE_MAX);
    mesh_discard(job);
    w.origin = (Coord){ -800000, -900000, -2000000 };
    world_prepare_area(&w, pos);
    world_set_block(&w, 0, -1, -1, BLOCK_TORCH);
    assert(world_block(&w, 0, -1, -1) == BLOCK_TORCH);
    assert(world_edit(&w, (BlockEdit){ -12800000, -14400001, -32000001, BLOCK_STONE, 15 }));
    assert(w.edit_count == 2);
    world_prepare_area(&w, pos);
    assert(world_block(&w, 0, -1, -1) == BLOCK_STONE);
    w.origin = start;
    world_prepare_area(&w, pos);
    assert(world_get(&w, x, y, z, &state) == 5000 && state == 4321);
    /* Let generation jobs race with an edit, then throw away the view. */
    struct timespec delay = { 0, 500000 };
    for (int i = 0; i < 600 && w.chunk_count < 750; i++) {
        world_update(&w, pos, (Vector3){ 1, 0, 0 }, (Vector3){ 20, 0, 0 }, .016f);
        nanosleep(&delay, NULL);
    }
    assert(w.chunk_count > 512 && w.capacity >= 1024);
    assert(world_edit(&w, (BlockEdit){ x + 64, y, z, 5010, 87 }));
    Coord before = w.origin;
    w.origin = (Coord){ 9999999, 5000000, 8888888 };
    for (int i = 0; i < 50; i++) {
        world_update(&w, pos, (Vector3){ 1, 0, 0 }, (Vector3){ -12, 0, 0 }, .016f);
        nanosleep(&delay, NULL);
    }
    assert(!world_chunk(&w, before));
    w.byte_limit = 1024 * 1024;
    world_prepare_area(&w, pos);
    assert(w.resident_bytes <= w.byte_limit && w.chunk_count < 125);
    assert(world_chunk(&w, w.origin));
    world_shutdown(&w);
}

static void test_regions(void) {
    SaveData data = { .file = "large.wlw",
                      .name = "Large",
                      .seed = 77,
                      .planet = 11,
                      .dimension = 22,
                      .sim_seconds = 535,
                      .origin = { -999999, 456, 789 },
                      .px = .375f };
    char err[512];
    int64_t x = -9900000012LL, y = -5000000999LL, z = 13000000112LL;
    assert(save_data_add_edit(&data, x, y, z, 50000));
    data.edits[0].state = 65535;
    assert(save_data_add_edit(&data, x + 1, y, z, BLOCK_AIR));
    assert(save_data_add_edit(&data, 0, 65000000, 17, BLOCK_GEM_ORE));
    BackgroundSave *bg = save_begin(".", &data);
    assert(bg);
    data.edits[0].id = BLOCK_GRASS;
    assert(save_finish(&bg, true, err, sizeof err) == 1);
    save_data_free(&data);
    assert(!save_open(".", "large.wlw", &data, err, sizeof err));
    assert(data.planet == 11 && data.dimension == 22 && data.sim_seconds == 535);
    assert(data.origin.x == -999999 && data.px == .375f);
    assert(data.regions && !data.edits && save_region_edits(data.regions) == 3);
    World w;
    world_init(&w, data.seed, (Texture2D){ 0 }, NULL);
    w.regions = data.regions;
    w.origin = chunk_of(x, y, z);
    world_prepare_area(&w, (Vector3){ 0 });
    uint16_t state;
    assert(!w.region_error && world_get(&w, x, y, z, &state) == 50000 && state == 65535);
    assert(world_get(&w, x + 1, y, z, NULL) == BLOCK_AIR);
    world_shutdown(&w);
    assert(save_data_add_edit(&data, x, y, z, BLOCK_TORCH));
    assert(save_data_add_edit(&data, x - 2, y, z, BLOCK_COBBLESTONE));
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    assert(!save_read(".", "large.wlw", &data, err, sizeof err));
    assert(data.edit_count == 4);
    assert(data.edits[1].id == BLOCK_TORCH && !data.edits[1].state);
    assert(data.edits[3].id == BLOCK_GEM_ORE);
    save_data_free(&data);
    assert(!save_read(".", "large.wlw.bak", &data, err, sizeof err));
    assert(data.edit_count == 3 && data.edits[0].state == 65535);
    save_data_free(&data);
}

static void test_corruption(void) {
    SaveData data = { .file = "check.wlw", .name = "Check", .planet = 9, .dimension = 5 };
    char err[256];
    assert(save_data_add_edit(&data, 0, 0, 0, BLOCK_GRASS));
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    const char *folder = "check.wlw.regions/p9/d5";
    DIR *dir = opendir(folder);
    assert(dir);
    char path[512] = { 0 };
    for (struct dirent *entry; (entry = readdir(dir));)
        if (strstr(entry->d_name, ".wlr")) snprintf(path, sizeof path, "%s/%s", folder, entry->d_name);
    closedir(dir);
    FILE *blob = fopen(path, "r+b");
    assert(blob && fputc(0, blob) != EOF && !fclose(blob));
    assert(save_read(".", "check.wlw", &data, err, sizeof err) != 0);
    assert(!save_open(".", "check.wlw", &data, err, sizeof err));
    ChunkBlocks blocks;
    assert(chunk_blocks_init(&blocks));
    assert(!save_apply_chunk(data.regions, (Coord){ 0 }, &blocks));
    chunk_blocks_free(&blocks);
    save_data_free(&data);
    assert(!rename("check.wlw", "check.wlw.tmp"));
    assert(!save_recover_tmp(".", "check.wlw", err, sizeof err));
}
static void test_simulation(void) {
    World w = { .seed = 42 };
    simulation_update(&w, (Coord){ 0 }, 0);
    assert(w.simulation && w.simulation->count);
    Settlement s = w.simulation->sites[0];
    Coord home = chunk_of(s.x, s.ground, s.z);
    simulation_update(&w, home, 0);
    Settlement expected = s;
    for (int i = 0; i < 1087; i++) settlement_at(&expected, 42, i + 1);
    simulation_update(&w, (Coord){ 123456, 0, -987654 }, 1087);
    simulation_update(&w, home, 0);
    const Settlement *actual = &w.simulation->sites[0];
    assert(actual->x == expected.x && actual->z == expected.z);
    assert(actual->deliveries == expected.deliveries && actual->deliveries > 0);
    assert(actual->grain == expected.grain && actual->crop_percent == expected.crop_percent);
    assert(actual->route == expected.route && actual->caravan_cargo == expected.caravan_cargo);
    assert(w.simulation->faction_goods[actual->faction] >= actual->deliveries);
    world_shutdown(&w);
}
int main(void) {
    test_generation();
    test_travel();
    test_regions();
    test_corruption();
    test_simulation();
    puts("Scale, streaming, regional saves and simulation tests passed");
    return 0;
}
