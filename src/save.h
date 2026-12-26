#ifndef WILDLANDS_SAVE_H
#define WILDLANDS_SAVE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SAVE_NAME_MAX 40
#define SAVE_FILE_MAX 64
#define SAVE_DIR_NAME "saved_worlds"
#define SAVE_EXT ".wlw"
#define SAVE_VERSION 1u

/* One block changed by the player relative to the procedurally generated world. */
typedef struct BlockEdit {
    int32_t x, y, z;
    uint8_t id;
} BlockEdit;

/* Full contents of a world save file (pure data, no raylib dependency). */
typedef struct SaveData {
    char file[SAVE_FILE_MAX];       /* file name only, e.g. "My_World.wlw" */
    char name[SAVE_NAME_MAX];       /* display name */
    uint32_t seed;
    uint64_t created_at;            /* unix time */
    uint64_t last_played;           /* unix time */
    uint64_t play_seconds;
    float px, py, pz;               /* player feet position */
    float yaw, pitch;               /* view angles in radians */
    uint8_t flying;
    uint8_t hotbar;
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
bool save_data_add_edit(SaveData *sd, int x, int y, int z, uint8_t id);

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
