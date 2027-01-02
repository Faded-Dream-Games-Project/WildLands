#include <zlib.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <math.h>
#include <stdint.h>
#include "chunk_blocks.h"
#include "creatures.h"
#include "save.h"
#include "creatures.h"

static void test_palette(void) {
    ChunkBlocks b;
    assert(chunk_blocks_init(&b));
    assert(chunk_get(&b, CHUNK_VOLUME - 1) == BLOCK_AIR);
    for (int i = 1; i <= 255; i++)
        assert(chunk_set(&b, i, 1000 + i));
    assert(chunk_set(&b, 0, 1001));
    assert(b.count == 256 && b.indices && !b.direct);
    assert(chunk_set(&b, CHUNK_VOLUME - 1, UINT16_MAX));
    assert(b.direct && !b.indices);
    assert(chunk_get(&b, 0) == 1001);
    for (int i = 1; i <= 255; i++)
        assert(chunk_get(&b, i) == 1000 + i);
    assert(chunk_get(&b, 256) == BLOCK_AIR);
    assert(chunk_get(&b, CHUNK_VOLUME - 1) == UINT16_MAX);
    assert(chunk_set(&b, 0, BLOCK_AIR));
    assert(chunk_get(&b, 0) == BLOCK_AIR);
    chunk_blocks_free(&b);
}

static void test_v1_and_v2_compat(void) {
    /* Version 1, one-character name, two 13-byte edit records. */
    unsigned char legacy[93] = {
        'W','L','D','W', 1, [8] = 42, [12] = 1, [16] = 'A',
        [63] = 2, [67] = 7, [79] = 255, [80] = 8, [92] = 3
    };
    FILE *f = fopen("test.wlw", "wb");
    assert(f && fwrite(legacy, 1, sizeof legacy, f) == sizeof legacy);
    assert(fclose(f) == 0);
    SaveData s;
    save_data_init(&s);
    char err[256];
    assert(save_read(".", "test.wlw", &s, err, sizeof err) == 0);
    assert(s.seed == 42 && s.edit_count == 2);
    assert(s.edits[0].id == 255 && s.edits[1].x == 8 && s.edits[1].id == 3);
    assert(save_data_add_edit(&s, -17, 5, -1, 0xabcd));
    s.inv[0].id = BLOCK_STONE;
    s.inv[0].count = 42;
    s.inv[10].id = ITEM_STICK;
    s.inv[10].count = 12;
    assert(save_write(".", &s, err, sizeof err) == 0);
    save_data_free(&s);
    assert(save_read(".", "test.wlw", &s, err, sizeof err) == 0);
    /* V4 records are ordered by region, cube, then local cell. */
    assert(s.edit_count == 3 && s.edits[1].id == 255);
    assert(s.edits[0].x == -17 && s.edits[0].y == 5 && s.edits[0].z == -1 && s.edits[0].id == 0xabcd);
    assert(s.inv[0].id == BLOCK_STONE && s.inv[0].count == 42);
    assert(s.inv[10].id == ITEM_STICK && s.inv[10].count == 12);
    assert(s.inv[1].id == 0 && s.inv[1].count == 0);
    save_data_free(&s);

    /* The rewritten file must be the current version and report its edits to the list. */
    f = fopen("test.wlw", "rb");
    assert(f);
    unsigned char hdr[8];
    assert(fread(hdr, 1, sizeof hdr, f) == sizeof hdr);
    fclose(f);
    assert(memcmp(hdr, "WLDW", 4) == 0);
    assert(hdr[4] == SAVE_VERSION && hdr[5] == 0 && hdr[6] == 0 && hdr[7] == 0);
    SaveInfo info;
    assert(save_read_info(".", "test.wlw", &info) == 0);
    assert(info.edit_count == 3);

    /* Version 2: 16-bit edit IDs in the legacy edit-list layout. */
    unsigned char v2[81];
    memset(v2, 0, sizeof v2);
    memcpy(v2, "WLDW", 4);
    v2[4] = 2;
    v2[8] = 7;                /* seed 7 */
    v2[12] = 1;               /* name length */
    v2[16] = 'B';
    v2[63] = 1;               /* one edit */
    v2[67] = 0xfe; v2[68] = 0xff; v2[69] = 0xff; v2[70] = 0xff; /* x = -2 */
    v2[71] = 6;               /* y = 6 */
    v2[75] = 9;               /* z = 9 */
    v2[79] = 0x34; v2[80] = 0x12; /* id = 0x1234 */
    f = fopen("v2.wlw", "wb");
    assert(f && fwrite(v2, 1, sizeof v2, f) == sizeof v2);
    assert(fclose(f) == 0);
    assert(save_read(".", "v2.wlw", &s, err, sizeof err) == 0);
    assert(s.seed == 7 && s.edit_count == 1);
    assert(s.edits[0].x == -2 && s.edits[0].y == 6 && s.edits[0].z == 9 &&
           s.edits[0].id == 0x1234);
    save_data_free(&s);

    legacy[4] = 2; /* Too short for two wide IDs. */
    f = fopen("short.wlw", "wb");
    assert(f && fwrite(legacy, 1, sizeof legacy, f) == sizeof legacy);
    assert(fclose(f) == 0);
    assert(save_read(".", "short.wlw", &s, err, sizeof err) != 0);
    save_data_free(&s);
}

static void test_v3_compat(void) {
    /* V3's topmost block in a negative column used a 14-bit local index. */
    unsigned char legacy[93 + 4 * INVENTORY_SLOTS] = { 'W',
                                                       'L',
                                                       'D',
                                                       'W',
                                                       3,
                                                       [8] = 37,
                                                       [12] = 1,
                                                       [16] = 'C',
                                                       [63] = 1,
                                                       [67] = 1, /* one column, one edit */
                                                       [71] = 255,
                                                       [72] = 255,
                                                       [73] = 255,
                                                       [74] = 255, /* cx=-1 */
                                                       [79] = 1,
                                                       [81] = 0xcd,
                                                       [82] = 0xab,
                                                       [83] = 1,
                                                       [87] = 255,
                                                       [88] = 63,
                                                       [91] = INVENTORY_SLOTS,
                                                       [93] = BLOCK_GRASS,
                                                       [95] = 7,
                                                       [97] = 62,
                                                       [99] = 2 };
    FILE *f = fopen("v3.wlw", "wb");
    assert(f && fwrite(legacy, 1, sizeof legacy, f) == sizeof legacy);
    assert(!fclose(f));
    SaveData data;
    char err[256];
    assert(!save_open(".", "v3.wlw", &data, err, sizeof err));
    assert(data.legacy_terrain && data.edit_count == 1 && data.edits[0].id == 0xabcd);
    assert(data.edits[0].x == -1 && data.edits[0].y == 63 && data.edits[0].z == 15);
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    assert(!save_read(".", "v3.wlw", &data, err, sizeof err));
    assert(data.classic && data.inv[1].id == ITEM_STICK && data.inv[1].count == 2);
    assert(data.legacy_terrain && data.inv[0].count == 7 && data.edits[0].y == 63);
    assert(data.edits[0].id == 0xabcd && !data.edits[0].state);
    save_data_free(&data);
    assert(!save_read(".", "v3.wlw.bak", &data, err, sizeof err));
    assert(data.edit_count == 1 && data.edits[0].y == 63);
    save_data_free(&data);
}

static void test_v5_item_upgrade(void) {
    unsigned char v5[129 + 4 * INVENTORY_SLOTS] = { 'W',        'L',         'D',
                                                    'W',        5,           [8] = 37,
                                                    [12] = 1,   [16] = 'D',  [123] = INVENTORY_SLOTS,
                                                    [125] = 95, [127] = 2,   [129] = 96,
                                                    [131] = 4,  [133] = 107, [135] = 6 };
    size_t body = sizeof v5 - 4;
    uint32_t crc = crc32(0, v5, body);
    for (int i = 0; i < 4; i++) v5[body + i] = crc >> (8 * i);
    FILE *f = fopen("v5.wlw", "wb");
    assert(f && fwrite(v5, 1, sizeof v5, f) == sizeof v5 && !fclose(f));
    SaveData data;
    char err[256];
    assert(!save_open(".", "v5.wlw", &data, err, sizeof err));
    assert(data.inv[0].id == 95 && data.inv[1].id == ITEM_STICK && data.inv[2].id == ITEM_PLANT_FIBER);
    assert(!data.workshop.store_count && !data.workshop.creative);
    save_data_free(&data);
}

static void test_v4_climate_upgrade(void) {
    // A one-letter name, no regions, and the old last non-block item.
    unsigned char v4[119 + 4 * INVENTORY_SLOTS] = {
        'W', 'L', 'D', 'W', 4, [8] = 37, [12] = 1, [16] = 'D', [113] = INVENTORY_SLOTS, [115] = 73, [117] = 4
    };
    size_t body = sizeof v4 - 4;
    uint32_t crc = crc32(0, v4, body);
    for (int i = 0; i < 4; i++) v4[body + i] = crc >> (8 * i);
    FILE *f = fopen("v4.wlw", "wb");
    assert(f && fwrite(v4, 1, sizeof v4, f) == sizeof v4 && !fclose(f));
    SaveData data;
    char err[256];
    assert(!save_open(".", "v4.wlw", &data, err, sizeof err));
    assert(data.classic && !data.legacy_terrain && !data.seasons && data.health == 100);
    assert(data.inv[0].id == ITEM_STICK + 11 && data.inv[0].count == 4);
    data.days = 14.75f;
    data.health = 37.5f;
    data.classic = false;
    data.seasons = true;
    data.origin = (Coord){ 0, -256, 0 };
    data.inv[1] = (ItemStack){ BLOCK_LAVA, 1 };
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    assert(!save_read(".", "v4.wlw", &data, err, sizeof err));
    assert(!data.classic && data.seasons && data.days == 14.75f && data.health == 37.5f);
    assert(data.inv[0].id == ITEM_STICK + 11 && data.inv[1].id == BLOCK_LAVA && data.origin.y == -256);
    save_data_free(&data);
}

/* Every save since version 13 ends with the quest section (four quests and
 * the completed count) before the CRC; version 14 appends the wand-cast
 * statistic after it. */
#define QUEST_TAIL (4 * (1 + 1 + 1 + 1 + 2 + 2 + 24 + QUEST_NAME) + 4)
#define V14_TAIL (QUEST_TAIL + 8)

/* Version 8 adds the creature records; a version 7 file (none) still loads. */
static void test_creature_records(void) {
    SaveData data;
    char err[256];
    save_data_init(&data);
    snprintf(data.name, sizeof data.name, "Creatures");
    snprintf(data.file, sizeof data.file, "creatures.wlw");
    data.creature_count = 2;
    data.creatures[0] = (CreatureRecord){ CRE_WOLF, 12.5, 70.25, -3.75, 18, true, true, false, false, 1 };
    data.creatures[1] = (CreatureRecord){ CRE_SHEEP, -40, 64, 900, 7, false, false, true, true, .25f };
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    assert(!save_read(".", "creatures.wlw", &data, err, sizeof err));
    assert(data.creature_count == 2 && data.creatures[0].kind == CRE_WOLF && data.creatures[0].tamed);
    assert(data.creatures[0].sitting && !data.creatures[0].barding && data.creatures[0].health == 18);
    assert(data.creatures[0].x == 12.5 && data.creatures[0].y == 70.25 && data.creatures[0].z == -3.75);
    assert(data.creatures[1].kind == CRE_SHEEP && data.creatures[1].baby && data.creatures[1].barding);
    assert(fabsf(data.creatures[1].growth - .25f) < 1e-6f);
    /* Turn the file into a version 7 one: drop the creature section (a zero
     * count is two bytes) and the version 9 section that follows it (four
     * bytes), set the version, fix the CRC. */
    save_data_free(&data);
    /* A world without animals writes an empty section; that is the file to
     * turn into a version 7 one. */
    save_data_init(&data);
    snprintf(data.name, sizeof data.name, "Creatures");
    snprintf(data.file, sizeof data.file, "creatures.wlw");
    data.creature_count = 0;
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    FILE *f = fopen("creatures.wlw", "rb");
    assert(f);
    unsigned char bytes[64 * 1024];
    size_t n = fread(bytes, 1, sizeof bytes, f);
    fclose(f);
    /* Layout at the end: creature count (2), version 9 section (4), version
     * 10 section (statistics and flags, all zero here), CRC (4). */
    size_t v10 = PROGRESS_STATS_V10 * 8 + 4, tail = 2 + 4 + v10 + 8 + 2 + V14_TAIL,
           at = n - 4 - tail; /* at: first removed byte; +8: v11 boss stat, +2: v12 day length, quests */
    assert(n > tail + 4 && bytes[4] == SAVE_VERSION && bytes[at] == 0 && bytes[at + 1] == 0);
    assert(bytes[at + 2] == 100 && bytes[at + 3] == 0 && bytes[at + 4] == 0 && bytes[at + 5] == 0);
    bytes[4] = 7;
    memmove(bytes + n - tail, bytes + n - 4, 4);
    n -= tail;
    uint32_t crc = crc32(0, bytes, n - 4);
    for (int i = 0; i < 4; i++) bytes[n - 4 + i] = crc >> (8 * i);
    f = fopen("creatures.wlw", "wb");
    assert(f && fwrite(bytes, 1, n, f) == n && !fclose(f));
    assert(!save_read(".", "creatures.wlw", &data, err, sizeof err));
    assert(data.creature_count == 0 && data.creatures[0].kind == 0);
    save_data_free(&data);
}

/* Version 9 adds the village reputation and the NPC records; a version 8
 * file (neither) still loads. */
static void test_npc_records(void) {
    SaveData data;
    char err[256];
    save_data_init(&data);
    snprintf(data.name, sizeof data.name, "Village");
    snprintf(data.file, sizeof data.file, "npcs.wlw");
    data.workshop.reputation = 37;
    data.npc_count = 2;
    data.npcs[0] = (NpcRecord){ NPC_KIND_VILLAGER, 2, 12.5, 70.25, -3.75, 18, 10, 66, 20, 9, 66, 21 };
    data.npcs[1] = (NpcRecord){ NPC_KIND_GUARD, 0, -40, 64, 900, 30, 0, 0, 0, 1, 2, 3 };
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    assert(!save_read(".", "npcs.wlw", &data, err, sizeof err));
    assert(data.workshop.reputation == 37 && data.npc_count == 2);
    assert(data.npcs[0].kind == NPC_KIND_VILLAGER && data.npcs[0].profession == 2 && data.npcs[0].health == 18);
    assert(data.npcs[0].x == 12.5 && data.npcs[0].home_x == 10 && data.npcs[0].home_z == 20 && data.npcs[0].work_y == 66);
    assert(data.npcs[1].kind == NPC_KIND_GUARD && data.npcs[1].home_x == 0 && data.npcs[1].work_z == 3);
    save_data_free(&data);
    /* Turn the file into a version 8 one: drop the version 9 section (a
     * world without NPCs writes reputation 0 and no records: four bytes) and
     * the version 10 section after it, set the version, fix the CRC. */
    save_data_init(&data);
    snprintf(data.name, sizeof data.name, "Village");
    snprintf(data.file, sizeof data.file, "npcs.wlw");
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    FILE *f = fopen("npcs.wlw", "rb");
    assert(f);
    unsigned char bytes[64 * 1024];
    size_t n = fread(bytes, 1, sizeof bytes, f);
    fclose(f);
    size_t tail = 4 + PROGRESS_STATS_V10 * 8 + 4 + 8 + 2 + V14_TAIL,
           at = n - 4 - tail; /* v9 section, v10 progression, v11 boss stat, v12 day length */
    assert(n > tail + 4 && bytes[4] == SAVE_VERSION && bytes[at] == 100 && bytes[at + 1] == 0);
    assert(bytes[at + 2] == 0 && bytes[at + 3] == 0);
    bytes[4] = 8;
    memmove(bytes + n - tail, bytes + n - 4, 4);
    n -= tail;
    uint32_t crc = crc32(0, bytes, n - 4);
    for (int i = 0; i < 4; i++) bytes[n - 4 + i] = crc >> (8 * i);
    f = fopen("npcs.wlw", "wb");
    assert(f && fwrite(bytes, 1, n, f) == n && !fclose(f));
    assert(!save_read(".", "npcs.wlw", &data, err, sizeof err));
    assert(data.workshop.reputation == 0 && data.npc_count == 0 && data.npcs[0].kind == 0);
    save_data_free(&data);
}

/* Version 10 adds the statistics and advancement flags and version 11 the
 * boss statistic; files without them still load with empty progression. */
static void test_progress_records(void) {
    SaveData data;
    char err[256];
    save_data_init(&data);
    snprintf(data.name, sizeof data.name, "Progress");
    snprintf(data.file, sizeof data.file, "progress.wlw");
    data.progress.stats.v[STAT_BLOCKS_MINED] = 1234;
    data.progress.stats.v[STAT_REALMS_VISITED] = 5;
    data.progress.unlocked = (1u << 0) | (1u << 3) | (1u << 17);
    data.progress.stats.v[STAT_BOSSES_DEFEATED] = 2; /* version 11 */
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    assert(!save_read(".", "progress.wlw", &data, err, sizeof err));
    assert(data.progress.stats.v[STAT_BLOCKS_MINED] == 1234 && data.progress.stats.v[STAT_REALMS_VISITED] == 5);
    assert(data.progress.unlocked == ((1u << 0) | (1u << 3) | (1u << 17)) && progress_count(&data.progress) == 3);
    assert(data.progress.stats.v[STAT_BOSSES_DEFEATED] == 2);
    save_data_free(&data);
    /* Turn the file into a version 10 one: drop the version 11 statistic
     * (zero for a fresh world), set the version, fix the CRC. */
    save_data_init(&data);
    snprintf(data.name, sizeof data.name, "Progress");
    snprintf(data.file, sizeof data.file, "progress.wlw");
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    FILE *f = fopen("progress.wlw", "rb");
    assert(f);
    unsigned char bytes[64 * 1024];
    size_t n = fread(bytes, 1, sizeof bytes, f);
    fclose(f);
    size_t tail = 8 + 2 + V14_TAIL; /* v11 boss stat, v12 day length, quests, wand casts */
    assert(n > tail + 4 && bytes[4] == SAVE_VERSION);
    for (size_t i = n - tail; i < n - 4; i++) assert(bytes[i] == 0);
    bytes[4] = 10;
    memmove(bytes + n - tail, bytes + n - 4, 4);
    n -= tail;
    uint32_t crc = crc32(0, bytes, n - 4);
    for (int i = 0; i < 4; i++) bytes[n - 4 + i] = crc >> (8 * i);
    f = fopen("progress.wlw", "wb");
    assert(f && fwrite(bytes, 1, n, f) == n && !fclose(f));
    assert(!save_read(".", "progress.wlw", &data, err, sizeof err));
    assert(data.progress.unlocked == 0 && data.progress.stats.v[STAT_BLOCKS_MINED] == 0 && data.progress.stats.v[STAT_BOSSES_DEFEATED] == 0);
    save_data_free(&data);
}

/* Version 12 appends the per-world day length after the boss statistic;
 * a version 11 file (no field) loads with the Default (0). */
static void test_day_length(void) {
    SaveData data;
    char err[256];
    save_data_init(&data);
    snprintf(data.name, sizeof data.name, "Long Days");
    snprintf(data.file, sizeof data.file, "days.wlw");
    data.survival.rules.day_length_min = 15;
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    assert(!save_read(".", "days.wlw", &data, err, sizeof err));
    assert(data.survival.rules.day_length_min == 15);
    save_data_free(&data);
    /* Turn the file into a version 11 one: drop the two bytes, set the
     * version, fix the CRC; the day length falls back to Default. */
    save_data_init(&data);
    snprintf(data.name, sizeof data.name, "Long Days");
    snprintf(data.file, sizeof data.file, "days.wlw");
    data.survival.rules.day_length_min = 15; /* again, so the stripped bytes are visible */
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    FILE *f = fopen("days.wlw", "rb");
    assert(f);
    unsigned char bytes[64 * 1024];
    size_t n = fread(bytes, 1, sizeof bytes, f);
    fclose(f);
    assert(n > 6 && bytes[4] == SAVE_VERSION && bytes[n - 6 - V14_TAIL] == 15 && bytes[n - 5 - V14_TAIL] == 0);
    bytes[4] = 11;
    memmove(bytes + n - 2 - V14_TAIL, bytes + n - 4, 4);
    n -= 2 + V14_TAIL;
    uint32_t crc = crc32(0, bytes, n - 4);
    for (int i = 0; i < 4; i++) bytes[n - 4 + i] = crc >> (8 * i);
    f = fopen("days.wlw", "wb");
    assert(f && fwrite(bytes, 1, n, f) == n && !fclose(f));
    assert(!save_read(".", "days.wlw", &data, err, sizeof err));
    assert(data.survival.rules.day_length_min == 0);
    save_data_free(&data);
}

/* Version 13 appends the village errands after the day length; a version 12
 * file (no section) loads with an empty quest log, and a quest that fails
 * validation refuses the whole file. */
static void test_quests(void) {
    SaveData data;
    char err[256];
    save_data_init(&data);
    snprintf(data.name, sizeof data.name, "Errands");
    snprintf(data.file, sizeof data.file, "errands.wlw");
    data.workshop.quests.completed = 7;
    data.workshop.quests.q[0] = (Quest){ QUEST_GATHER, 0, 6, 0, ITEM_GRAIN, 24, { 0, 0, 0 }, "" };
    data.workshop.quests.q[1] =
        (Quest){ QUEST_DELIVER, 1, 3, 0, BLOCK_WOOL, 18, { -10, 300, 42 }, "Corin" };
    data.workshop.quests.q[3] = (Quest){ QUEST_HUNT, 3, 4, 2, CRE_CAVE_CRAWLER, 32, { 0, 0, 0 }, "" };
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    assert(!save_read(".", "errands.wlw", &data, err, sizeof err));
    QuestState *qs = &data.workshop.quests;
    assert(qs->completed == 7);
    assert(qs->q[0].kind == QUEST_GATHER && qs->q[0].giver == 0 && qs->q[0].need == 6);
    assert(qs->q[0].item == ITEM_GRAIN && qs->q[0].reward == 24 && qs->q[0].done == 0);
    assert(qs->q[1].kind == QUEST_DELIVER && qs->q[1].to.x == -10 && qs->q[1].to.y == 300 && qs->q[1].to.z == 42);
    assert(!strcmp(qs->q[1].to_name, "Corin") && qs->q[1].item == BLOCK_WOOL);
    assert(qs->q[3].kind == QUEST_HUNT && qs->q[3].done == 2 && qs->q[3].item == CRE_CAVE_CRAWLER);
    assert(qs->q[3].need == 4 && qs->q[3].reward == 32);
    assert(qs->q[2].kind == QUEST_NONE);
    save_data_free(&data);
    /* A fresh world writes an all-zero section; strip it to make a version 12
     * file, whose quest log then starts empty. */
    save_data_init(&data);
    snprintf(data.name, sizeof data.name, "Errands");
    snprintf(data.file, sizeof data.file, "errands.wlw");
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    FILE *f = fopen("errands.wlw", "rb");
    assert(f);
    unsigned char bytes[64 * 1024];
    size_t n = fread(bytes, 1, sizeof bytes, f);
    fclose(f);
    assert(n > QUEST_TAIL + 4 && bytes[4] == SAVE_VERSION);
    for (size_t i = n - V14_TAIL; i < n - 4; i++) assert(bytes[i] == 0);
    bytes[4] = 12;
    memmove(bytes + n - V14_TAIL, bytes + n - 4, 4);
    n -= V14_TAIL;
    uint32_t crc = crc32(0, bytes, n - 4);
    for (int i = 0; i < 4; i++) bytes[n - 4 + i] = crc >> (8 * i);
    f = fopen("errands.wlw", "wb");
    assert(f && fwrite(bytes, 1, n, f) == n && !fclose(f));
    assert(!save_read(".", "errands.wlw", &data, err, sizeof err));
    assert(data.workshop.quests.completed == 0);
    for (int i = 0; i < QUEST_GIVERS; i++) assert(data.workshop.quests.q[i].kind == QUEST_NONE);
    save_data_free(&data);
    /* A quest of an unknown kind is refused outright. */
    save_data_init(&data);
    snprintf(data.name, sizeof data.name, "Errands");
    snprintf(data.file, sizeof data.file, "errands.wlw");
    data.workshop.quests.q[2] = (Quest){ QUEST_GATHER, 2, 5, 0, ITEM_GRAIN, 20, { 0, 0, 0 }, "" };
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    f = fopen("errands.wlw", "rb");
    assert(f);
    n = fread(bytes, 1, sizeof bytes, f);
    fclose(f);
    assert(n > QUEST_TAIL + 4);
    bytes[n - 4 - QUEST_TAIL] = 99; /* the first slot's kind: not a QuestKind */
    f = fopen("errands.wlw", "wb");
    assert(f && fwrite(bytes, 1, n, f) == n && !fclose(f));
    assert(save_read(".", "errands.wlw", &data, err, sizeof err) != 0);
    save_data_free(&data);
}

/* Version 14 appends the wand-cast statistic (the Magic skill's food);
 * a version 13 file (none) loads with zero casts. */
static void test_wand_stat(void) {
    SaveData data;
    char err[256];
    save_data_init(&data);
    snprintf(data.name, sizeof data.name, "Wands");
    snprintf(data.file, sizeof data.file, "wands.wlw");
    data.progress.stats.v[STAT_WANDS_CAST] = 77;
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    assert(!save_read(".", "wands.wlw", &data, err, sizeof err));
    assert(data.progress.stats.v[STAT_WANDS_CAST] == 77);
    save_data_free(&data);
    /* Strip the eight bytes to make a version 13 file: the count reads 0. */
    save_data_init(&data);
    snprintf(data.name, sizeof data.name, "Wands");
    snprintf(data.file, sizeof data.file, "wands.wlw");
    data.progress.stats.v[STAT_WANDS_CAST] = 77; /* again, so the stripped bytes are visible */
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    FILE *f = fopen("wands.wlw", "rb");
    assert(f);
    unsigned char bytes[64 * 1024];
    size_t n = fread(bytes, 1, sizeof bytes, f);
    fclose(f);
    assert(n > V14_TAIL + 4 && bytes[4] == SAVE_VERSION && bytes[n - 12] == 77 && bytes[n - 13] == 0);
    bytes[4] = 13;
    memmove(bytes + n - 12, bytes + n - 4, 4);
    n -= 8;
    uint32_t crc = crc32(0, bytes, n - 4);
    for (int i = 0; i < 4; i++) bytes[n - 4 + i] = crc >> (8 * i);
    f = fopen("wands.wlw", "wb");
    assert(f && fwrite(bytes, 1, n, f) == n && !fclose(f));
    assert(!save_read(".", "wands.wlw", &data, err, sizeof err));
    assert(data.progress.stats.v[STAT_WANDS_CAST] == 0 && data.progress.stats.v[STAT_BLOCKS_MINED] == 0);
    save_data_free(&data);
}

static void test_manifest_truncation(void) {
    SaveData s;
    save_data_init(&s);
    char err[256];
    s.seed = 99;
    strcpy(s.name, "Trunc");
    strcpy(s.file, "trunc.wlw");
    s.inv[2].id = ITEM_COAL;
    s.inv[2].count = 5;
    for (int i = 0; i < 20; i++)
        assert(save_data_add_edit(&s, i * 3 - 30, i % 60, i * 5 - 40, (BlockId)(i % 50 + 1)));
    assert(save_write(".", &s, err, sizeof err) == 0);
    save_data_free(&s);

    FILE *f = fopen("trunc.wlw", "rb");
    assert(f);
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    assert(len > 16);
    fseek(f, 0, SEEK_SET);
    unsigned char *buf = (unsigned char *)malloc((size_t)len);
    assert(buf && fread(buf, 1, (size_t)len, f) == (size_t)len);
    fclose(f);

    /* Truncation anywhere in the records or inventory must be rejected cleanly. */
    long min_cut = len - 200;
    if (min_cut < 1) min_cut = 1;
    for (long cut = len - 1; cut >= min_cut; cut--) {
        f = fopen("trunc.wlw", "wb");
        assert(f && fwrite(buf, 1, (size_t)cut, f) == (size_t)cut);
        fclose(f);
        assert(save_read(".", "trunc.wlw", &s, err, sizeof err) != 0);
        save_data_free(&s);
    }
    /* Corrupt the manifest checksum. */
    unsigned char *corrupt = (unsigned char *)malloc((size_t)len);
    assert(corrupt);
    memcpy(corrupt, buf, (size_t)len);
    corrupt[len - 1] ^= 1;
    f = fopen("trunc.wlw", "wb");
    assert(f && fwrite(corrupt, 1, (size_t)len, f) == (size_t)len);
    fclose(f);
    assert(save_read(".", "trunc.wlw", &s, err, sizeof err) != 0);
    save_data_free(&s);
    free(corrupt);

    free(buf);
}

static void test_v6_survival_upgrade(void) {
    /* A version 6 file: one-letter name, no regions, health 60, an empty
     * inventory and an empty workshop section (36 stacks of attributes, five
     * equipment slots, flags, a waystone key, two counts and six blueprints). */
    enum { WORKSHOP_BYTES = INVENTORY_SLOTS * 6 + 5 * 10 + 6 + 24 + 4 + 6 * 38 };
    unsigned char v6[125 + 4 * INVENTORY_SLOTS + WORKSHOP_BYTES + 4] = { 'W', 'L', 'D', 'W', 6, [8] = 37,
                                                                         [12] = 1, [16] = 'S' };
    float health = 60, days = .5f;
    memcpy(v6 + 115, &days, 4);
    memcpy(v6 + 119, &health, 4);
    v6[123] = INVENTORY_SLOTS;
    size_t body = sizeof v6 - 4;
    uint32_t crc = crc32(0, v6, body);
    for (int i = 0; i < 4; i++) v6[body + i] = crc >> (8 * i);
    FILE *f = fopen("v6.wlw", "wb");
    assert(f && fwrite(v6, 1, sizeof v6, f) == sizeof v6 && !fclose(f));
    SaveData data;
    char err[256];
    assert(!save_open(".", "v6.wlw", &data, err, sizeof err));
    assert(data.health == 60 && data.survival.health == 60 && !data.survival.died);
    assert(data.survival.rules.difficulty == DIFF_NORMAL && data.survival.rules.hunger == HUNGER_SURVIVAL);
    assert(data.survival.food == SV_MAX_FOOD && !data.survival.has_spawn);
    /* The upgrade keeps the record and writes version 7. */
    data.survival.rules = (WorldRules){ DIFF_HARD, HUNGER_BRUTAL, true, false };
    data.survival.food = 7.25f;
    data.survival.stamina = 42;
    data.survival.wetness = .5f;
    data.survival.last_damage = DMG_LAVA;
    strcpy(data.survival.killer, "Hollow stalker");
    survival_apply_effect(&data.survival, FX_POISON, 12.5f, 2);
    survival_set_spawn(&data.survival, (Coord){ -3, 64, 900 });
    data.survival.deaths = 3;
    data.health = 33;
    assert(!save_write(".", &data, err, sizeof err));
    save_data_free(&data);
    assert(!save_read(".", "v6.wlw", &data, err, sizeof err));
    assert(data.survival.rules.difficulty == DIFF_HARD && data.survival.rules.hunger == HUNGER_BRUTAL);
    assert(data.survival.rules.keep_inventory && !data.survival.rules.mob_griefing);
    assert(data.survival.food == 7.25f && data.survival.stamina == 42 && data.survival.wetness == .5f);
    assert(data.survival.last_damage == DMG_LAVA && !strcmp(data.survival.killer, "Hollow stalker"));
    assert(survival_level(&data.survival, FX_POISON) == 3 && survival_effect_seconds(&data.survival, FX_POISON) == 12.5f);
    assert(data.survival.has_spawn && data.survival.spawn.z == 900 && data.survival.deaths == 3);
    assert(data.health == 33 && data.survival.health == 33);
    save_data_free(&data);
    /* A truncated or corrupt survival section is rejected. */
    f = fopen("v6.wlw", "rb");
    assert(f);
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    unsigned char *buf = malloc((size_t)len);
    assert(buf);
    fseek(f, 0, SEEK_SET);
    assert(fread(buf, 1, (size_t)len, f) == (size_t)len);
    fclose(f);
    for (long cut = len - 1; cut > len - 240; cut--) {
        f = fopen("cut.wlw", "wb");
        assert(f && fwrite(buf, 1, (size_t)cut, f) == (size_t)cut && !fclose(f));
        assert(save_read(".", "cut.wlw", &data, err, sizeof err) != 0);
        save_data_free(&data);
    }
    /* A rule byte outside the enumeration is rejected. */
    buf[125 + 4 * INVENTORY_SLOTS + WORKSHOP_BYTES] = DIFF_COUNT;
    body = len - 4;
    crc = crc32(0, buf, body);
    for (int i = 0; i < 4; i++) buf[body + i] = crc >> (8 * i);
    f = fopen("cut.wlw", "wb");
    assert(f && fwrite(buf, 1, (size_t)len, f) == (size_t)len && !fclose(f));
    assert(save_read(".", "cut.wlw", &data, err, sizeof err) != 0);
    save_data_free(&data);
    free(buf);
}

/* Truncates the first region blob it finds to garbage. */
static bool trash_one_region(const char *folder) {
    DIR *d = opendir(folder);
    if (!d) return false;
    struct dirent *e;
    char path[512] = "";
    while ((e = readdir(d)))
        if (strlen(e->d_name) > 4 && !strcmp(e->d_name + strlen(e->d_name) - 4, ".wlr")) {
            snprintf(path, sizeof path, "%s/%s", folder, e->d_name);
            break;
        }
    closedir(d);
    if (!path[0]) return false;
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fputs("garbage", f);
    return fclose(f) == 0;
}

/* The repair tool: damaged region blobs are dropped, a bad checksum alone is
 * survivable, and a destroyed header points at the backups. */
static void test_repair(void) {
    char err[256], report[512];
    SaveData s;
    save_data_init(&s);
    strcpy(s.file, "broken.wlw");
    strcpy(s.name, "Broken");
    s.seed = 99;
    /* Four edits in four different regions (a region is 64 blocks wide). */
    assert(save_data_add_edit(&s, 0, 1, 0, BLOCK_STONE));
    assert(save_data_add_edit(&s, 100, 1, 0, BLOCK_STONE));
    assert(save_data_add_edit(&s, 0, 1, 100, BLOCK_STONE));
    assert(save_data_add_edit(&s, 200, 1, 200, BLOCK_STONE));
    assert(save_write(".", &s, err, sizeof err) == 0);
    save_data_free(&s);
    assert(save_read(".", "broken.wlw", &s, err, sizeof err) == 0 && s.edit_count == 4);
    save_data_free(&s);
    /* A corrupted region blob stops the load; repair salvages the rest into
     * its own file and never touches the original. */
    assert(trash_one_region("broken.wlw.regions/p0/d0"));
    assert(save_read(".", "broken.wlw", &s, err, sizeof err) != 0);
    assert(save_repair(".", "broken.wlw", &s, report, sizeof report) == 0);
    assert(strstr(report, "lost 1 damaged region") && strstr(report, "broken (repaired).wlw"));
    assert(s.edit_count == 3 && !strcmp(s.name, "Broken (repaired)"));
    save_data_free(&s);
    assert(save_read(".", "broken (repaired).wlw", &s, err, sizeof err) == 0 && s.edit_count == 3);
    save_data_free(&s);
    assert(save_read(".", "broken.wlw", &s, err, sizeof err) != 0); /* still damaged */
    /* A checksum mismatch alone (a flipped play-time byte) keeps everything. */
    save_data_init(&s);
    strcpy(s.file, "crcbad.wlw");
    strcpy(s.name, "Crc");
    s.seed = 7;
    assert(save_data_add_edit(&s, 4, 2, 4, BLOCK_LOG));
    assert(save_write(".", &s, err, sizeof err) == 0);
    save_data_free(&s);
    assert(save_read(".", "crcbad.wlw", &s, err, sizeof err) == 0);
    save_data_free(&s);
    FILE *f = fopen("crcbad.wlw", "r+b");
    assert(f && fseek(f, 32 + strlen("Crc"), SEEK_SET) == 0 && fputc(0x11, f) != EOF && fclose(f) == 0);
    assert(save_read(".", "crcbad.wlw", &s, err, sizeof err) != 0);
    assert(save_repair(".", "crcbad.wlw", &s, report, sizeof report) == 0);
    assert(strstr(report, "checksum did not match") && s.edit_count == 1);
    save_data_free(&s);
    /* An unreadable header or a missing file refuses with the backup hint. */
    f = fopen("dead.wlw", "wb");
    assert(f && fputs("WLD", f) != EOF && fclose(f) == 0);
    assert(save_repair(".", "dead.wlw", &s, report, sizeof report) == -1);
    assert(strstr(report, ".bak") && strstr(report, "header"));
    assert(save_repair(".", "nope.wlw", &s, report, sizeof report) == -1);
    assert(strstr(report, "Could not open"));
    remove("broken.wlw");
    remove("broken (repaired).wlw");
    remove("crcbad.wlw");
    remove("Crc (repaired).wlw");
    remove("dead.wlw");
}

int main(void) {
    test_palette();
    test_repair();
    test_v1_and_v2_compat();
    test_v3_compat();
    test_v4_climate_upgrade();
    test_v5_item_upgrade();
    test_v6_survival_upgrade();
    test_creature_records();
    test_npc_records();
    test_progress_records();
    test_day_length();
    test_quests();
    test_wand_stat();
    test_manifest_truncation();
    puts("Storage tests passed");
    return 0;
}
