#ifndef WILDLANDS_SAVE_H
#define WILDLANDS_SAVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>

#include "blocks.h"
#include "coords.h"
#include "inventory.h"
#include "survival.h"
#include "workshop_data.h"

#define SAVE_NAME_MAX 40
#define SAVE_FILE_MAX 64
#define SAVE_DIR_NAME "saved_worlds"
#define SAVE_EXT ".wlw"
#define SAVE_VERSION 14u

/*
 * World file format (all integers little-endian):
 *
 * Common header:
 *   "WLDW"  u32 version  u32 seed  u32 name_len  name[name_len]
 *   u64 created_at  u64 last_played  u64 play_seconds
 *   f32 px py pz yaw pitch
 *   u8 flying  u8 hotbar
 *
 * Version 1: u32 edit_count, then each edit:
 *   i32 x, i32 y, i32 z, u8 block id
 * Version 2: u32 edit_count, then each edit:
 *   i32 x, i32 y, i32 z, u16 block id
 * Version 3: u32 chunk_count, u32 total_edit_count, then
 *   chunk_count modified-chunk records:
 *     i32 chunk_x, i32 chunk_z, u16 palette_count, u16 palette[palette_count],
 *     u32 edit_count, then per edit: u16 local_index (y*256 + z*16 + x),
 *     u16 palette_index.
 *   Followed by the inventory: u16 slot_count, then slot_count * (u16 item, u16 count).
 * Version 4: region count, edit count, origin chunk, simulation clock,
 *   planet/dimension, terrain version and compressed region references.
 *   Portable exports inline the blobs. Inventory follows the region index.
 * Version 5 also saves the generator, seasons, clock and health before
 *   region references. The 12 original non-block items move after new blocks.
 * Version 6 appends stack attributes, equipment, stores and blueprints before the CRC.
 * Version 7 appends the survival section after the workshop data: world
 *   rules, hunger, stamina, air, temperature, status effects, bed spawn and
 *   death records. The header still carries the health value.
 */

/* One block changed by the player relative to the procedurally generated world. */
typedef struct BlockEdit {
    int64_t x, y, z;
    BlockId id;
    uint16_t state;
} BlockEdit;

/* Full contents of a world save file (pure data, no raylib dependency). */
#include "creature_record.h"
#include "npc_record.h"
#include "progress.h"

typedef struct SaveData {
    char file[SAVE_FILE_MAX];       /* file name only, e.g. "My_World.wlw" */
    char name[SAVE_NAME_MAX];       /* display name */
    uint32_t seed;
    uint64_t created_at;            /* unix time */
    uint64_t last_played;           /* unix time */
    uint64_t play_seconds;
    Coord origin;
    uint64_t sim_seconds;
    uint32_t planet, dimension;
    bool legacy_terrain, classic, seasons;
    float days, health;
    float px, py, pz;               /* player feet position */
    float yaw, pitch;               /* view angles in radians */
    uint8_t flying;
    uint8_t hotbar;
    ItemStack inv[INVENTORY_SLOTS];
    WorkshopData workshop;
    Survival survival;
    int creature_count;                      /* creatures near the player (v8) */
    CreatureRecord creatures[CREATURE_RECORD_MAX];
    int npc_count;                           /* villagers and guards near the player (v9) */
    NpcRecord npcs[NPC_RECORD_MAX];
    Progress progress;                       /* statistics and advancements (v10) */
    struct RegionIndex *regions; /* immutable baseline when streaming */
    BlockEdit *edits;
    uint32_t edit_count;
    uint32_t edit_cap;
} SaveData;

/* Lightweight metadata shown in the world list. */
typedef struct SaveInfo {
    char file[SAVE_FILE_MAX];
    char name[SAVE_NAME_MAX];
    uint32_t seed;
    uint64_t last_played;
    uint64_t play_seconds;
    uint32_t edit_count;
} SaveInfo;

void save_data_init(SaveData *sd);
void save_data_free(SaveData *sd);
bool save_data_add_edit(SaveData *sd, int64_t x, int64_t y, int64_t z, BlockId id);

/* Normalizes a user-entered world name (trims spaces, strips control chars).
 * An empty name becomes "New World". */
void save_clean_name(const char *in, char *out, size_t out_size);

/* Creates a unique file name (not a full path) for a new world in dir. */
void save_make_unique_file(const char *dir, const char *display_name, char *out_file, size_t out_size);

/* Creates dir and any missing parents. Returns true when the folder exists. */
bool save_ensure_dir(const char *dir);

/* Write/read a world file under dir. Return 0 on success, -1 on failure. */
int save_write(const char *dir, const SaveData *sd, char *err, size_t err_size);
int save_read(const char *dir, const char *file, SaveData *sd, char *err, size_t err_size);
/* Salvages a damaged world into "<name> (repaired).wlw" (see save.c). */
int save_repair(const char *dir, const char *file, SaveData *sd, char *report, size_t report_size);
/* Load only the index in v4 and later. Legacy files are decoded in full for conversion. */
int save_open(const char *dir, const char *file, SaveData *sd, char *err, size_t err_size);
struct ChunkBlocks;
bool save_apply_chunk(const struct RegionIndex *index, Coord key, struct ChunkBlocks *blocks);
uint32_t save_region_edits(const struct RegionIndex *index);
bool save_portable(FILE *f, const SaveData *sd);
/* Parse an already opened stream. The caller retains ownership of f. */
int save_read_stream(FILE *f, SaveData *sd, char *err, size_t err_size);
int save_read_info(const char *dir, const char *file, SaveInfo *info);

/* Lists all valid *.wlw saves in dir, newest first. Returns the number copied. */
int save_list(const char *dir, SaveInfo *infos, int max_infos);

int save_delete(const char *dir, const char *file, char *err, size_t err_size);

/* Rewrites just the display name of a saved world (file name is untouched). */
int save_rename(const char *dir, const char *file, const char *new_name,
                char *err, size_t err_size);

/* Crash recovery: promotes a valid "<file>.tmp" over the main file. Returns
 * true when a world was recovered. */
bool save_recover_tmp(const char *dir, const char *file, char *err, size_t err_size);

#endif
