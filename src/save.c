#define _XOPEN_SOURCE 700

#include "save.h"

#include <limits.h>
#include <errno.h>
#include <sys/stat.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "chunk_blocks.h"

#if defined(_WIN32)
    #include <windows.h>
    #include <direct.h>
    #define MKDIR_ONE(p) _mkdir(p)
#else
    #include <sys/types.h>
    #include <dirent.h>
    #define MKDIR_ONE(p) mkdir((p), 0755)
#endif

#define SAVE_MAGIC "WLDW"
#define SAVE_MAX_EDITS 5000000u
#define SAVE_MAX_CHUNKS 1000000u
#define SAVE_CHUNK_EDITS CHUNK_VOLUME

/* ------------------------------------------------------------------------- */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------- */

static void set_err(char *err, size_t err_size, const char *fmt, ...) {
    if (!err || err_size == 0) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, err_size, fmt, ap);
    va_end(ap);
}

static bool path_join(char *out, size_t out_size, const char *dir, const char *file) {
    int n = snprintf(out, out_size, "%s/%s", dir, file);
    return n > 0 && (size_t)n < out_size;
}

static bool is_directory(const char *path) {
#if defined(_WIN32)
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static bool file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f) {
        fclose(f);
        return true;
    }
    return false;
}

static bool valid_save_file(const char *file) {
    if (!file || !file[0]) return false;
    if (strlen(file) >= SAVE_FILE_MAX) return false;
    if (strchr(file, '/') || strchr(file, '\\')) return false;
    if (strcmp(file, ".") == 0 || strcmp(file, "..") == 0) return false;
    return true;
}

static bool has_save_ext(const char *file) {
    size_t len = strlen(file);
    size_t ext = strlen(SAVE_EXT);
    return len > ext && strcmp(file + len - ext, SAVE_EXT) == 0;
}

/* ------------------------------------------------------------------------- */
/* SaveData helpers                                                          */
/* ------------------------------------------------------------------------- */

void save_data_init(SaveData *sd) {
    memset(sd, 0, sizeof(*sd));
    sd->hotbar = 0;
}

void save_data_free(SaveData *sd) {
    if (!sd) return;
    free(sd->edits);
    memset(sd, 0, sizeof(*sd));
}

bool save_data_add_edit(SaveData *sd, int x, int y, int z, BlockId id) {
    if (!sd) return false;
    for (uint32_t i = 0; i < sd->edit_count; i++) {
        BlockEdit *e = &sd->edits[i];
        if (e->x == x && e->y == y && e->z == z) {
            e->id = id;
            return true;
        }
    }
    if (sd->edit_count == sd->edit_cap) {
        uint32_t ncap = sd->edit_cap ? sd->edit_cap * 2 : 64;
        BlockEdit *ne = (BlockEdit *)realloc(sd->edits, (size_t)ncap * sizeof(BlockEdit));
        if (!ne) return false;
        sd->edits = ne;
        sd->edit_cap = ncap;
    }
    BlockEdit *e = &sd->edits[sd->edit_count++];
    e->x = x;
    e->y = y;
    e->z = z;
    e->id = id;
    return true;
}

void save_clean_name(const char *in, char *out, size_t out_size) {
    if (!out || out_size == 0) return;
    if (!in) {
        snprintf(out, out_size, "New World");
        return;
    }
    while (*in == ' ' || *in == '\t' || *in == '\r' || *in == '\n') in++;
    const char *end = in + strlen(in);
    while (end > in && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) end--;

    size_t o = 0;
    for (const char *p = in; p < end && o + 1 < out_size; p++) {
        unsigned char c = (unsigned char)*p;
        if (c < 32 || c == 127) c = ' ';
        out[o++] = (char)c;
    }
    while (o > 0 && out[o - 1] == ' ') o--;
    out[o] = '\0';
    if (o == 0) snprintf(out, out_size, "New World");
}

static void slugify(const char *name, char *out, size_t out_size) {
    size_t o = 0;
    bool last_sep = false;
    char last = 0;
    for (const unsigned char *p = (const unsigned char *)name; *p && o + 1 < out_size; p++) {
        unsigned char c = *p;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            out[o++] = (char)c;
            last_sep = false;
            last = (char)c;
        } else if ((c == ' ' || c == '-' || c == '_') && !last_sep && o > 0 && o + 1 < out_size) {
            out[o++] = '_';
            last_sep = true;
            last = '_';
        }
    }
    if (o > 0 && last == '_') o--;
    out[o] = '\0';
    if (o == 0) snprintf(out, out_size, "world");
}

void save_make_unique_file(const char *dir, const char *display_name, char *out_file, size_t out_size) {
    char name[SAVE_NAME_MAX];
    save_clean_name(display_name, name, sizeof(name));
    char slug[48];
    slugify(name, slug, sizeof(slug));

    char candidate[SAVE_FILE_MAX];
    candidate[0] = '\0';
    char path[1400];
    for (int n = 1; n < 10000; n++) {
        if (n == 1) snprintf(candidate, sizeof(candidate), "%s%s", slug, SAVE_EXT);
        else snprintf(candidate, sizeof(candidate), "%s_%d%s", slug, n, SAVE_EXT);
        if (!dir) break;
        if (!path_join(path, sizeof(path), dir, candidate)) {
            candidate[0] = 0;
            break;
        }
        struct stat st;
        if (stat(path, &st) != 0) {
            if (errno != ENOENT) candidate[0] = 0;
            break;
        }
        candidate[0] = 0;
    }
    snprintf(out_file, out_size, "%s", candidate);
}

bool save_ensure_dir(const char *dir) {
    if (!dir || !dir[0]) return false;
    char buf[1400];
    size_t len = strlen(dir);
    if (len >= sizeof(buf)) return false;
    memcpy(buf, dir, len + 1);
    while (len > 1 && (buf[len - 1] == '/' || buf[len - 1] == '\\')) buf[--len] = '\0';

    for (size_t i = 1; i < len; i++) {
        if (buf[i] == '/' || buf[i] == '\\') {
            char sep = buf[i];
            buf[i] = '\0';
            if (!is_directory(buf)) MKDIR_ONE(buf);
            buf[i] = sep;
        }
    }
    if (!is_directory(buf)) MKDIR_ONE(buf);
    return is_directory(buf);
}

/* ------------------------------------------------------------------------- */
/* Little-endian binary IO                                                   */
/* ------------------------------------------------------------------------- */

static bool w_bytes(FILE *f, const void *p, size_t n) { return fwrite(p, 1, n, f) == n; }
static bool r_bytes(FILE *f, void *p, size_t n) { return fread(p, 1, n, f) == n; }

static bool w_u8(FILE *f, uint8_t v) { return fwrite(&v, 1, 1, f) == 1; }
static bool r_u8(FILE *f, uint8_t *v) { return r_bytes(f, v, 1); }

static bool w_u16(FILE *f, uint16_t v) {
    unsigned char b[2] = { (unsigned char)(v & 0xffu), (unsigned char)((v >> 8) & 0xffu) };
    return w_bytes(f, b, 2);
}

static bool r_u16(FILE *f, uint16_t *v) {
    unsigned char b[2];
    if (!r_bytes(f, b, 2)) return false;
    *v = (uint16_t)((uint16_t)b[0] | ((uint16_t)b[1] << 8));
    return true;
}

static bool w_u32(FILE *f, uint32_t v) {
    unsigned char b[4] = { (unsigned char)(v & 0xffu), (unsigned char)((v >> 8) & 0xffu),
                           (unsigned char)((v >> 16) & 0xffu), (unsigned char)((v >> 24) & 0xffu) };
    return w_bytes(f, b, 4);
}

static bool r_u32(FILE *f, uint32_t *v) {
    unsigned char b[4];
    if (!r_bytes(f, b, 4)) return false;
    *v = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
    return true;
}

static bool w_i32(FILE *f, int32_t v) { return w_u32(f, (uint32_t)v); }
static bool r_i32(FILE *f, int32_t *v) {
    uint32_t u;
    if (!r_u32(f, &u)) return false;
    *v = (int32_t)u;
    return true;
}

static bool w_u64(FILE *f, uint64_t v) {
    unsigned char b[8];
    for (int i = 0; i < 8; i++) b[i] = (unsigned char)((v >> (8 * i)) & 0xffu);
    return w_bytes(f, b, 8);
}

static bool r_u64(FILE *f, uint64_t *v) {
    unsigned char b[8];
    if (!r_bytes(f, b, 8)) return false;
    uint64_t out = 0;
    for (int i = 0; i < 8; i++) out |= (uint64_t)b[i] << (8 * i);
    *v = out;
    return true;
}

static bool w_f32(FILE *f, float v) {
    uint32_t bits;
    memcpy(&bits, &v, 4);
    return w_u32(f, bits);
}

static bool r_f32(FILE *f, float *v) {
    uint32_t bits;
    if (!r_u32(f, &bits)) return false;
    memcpy(v, &bits, 4);
    return true;
}

/* ------------------------------------------------------------------------- */
/* Header reading / writing                                                  */
/* ------------------------------------------------------------------------- */

static bool read_block_id(FILE *f, uint32_t version, BlockId *id) {
    uint8_t low, high = 0;
    if (!r_u8(f, &low) || (version >= 2 && !r_u8(f, &high))) return false;
    *id = (BlockId)(low | (high << 8));
    return true;
}

typedef struct HeaderInfo {
    uint32_t version;
    char name[SAVE_NAME_MAX];
    uint32_t seed;
    uint64_t created_at, last_played, play_seconds;
    float px, py, pz, yaw, pitch;
    uint8_t flying, hotbar;
    uint32_t edit_count;
    uint32_t chunk_count;
} HeaderInfo;

static int read_header(FILE *f, HeaderInfo *h, char *err, size_t err_size) {
    memset(h, 0, sizeof(*h));
    char magic[4];
    if (!r_bytes(f, magic, 4) || memcmp(magic, SAVE_MAGIC, 4) != 0) {
        set_err(err, err_size, "Not a WildLands world file");
        return -1;
    }
    uint32_t version = 0;
    if (!r_u32(f, &version)) {
        set_err(err, err_size, "World file is truncated");
        return -1;
    }
    h->version = version;
    if (version != 1 && version != 2 && version != SAVE_VERSION) {
        set_err(err, err_size, "Unsupported world file version %u", version);
        return -1;
    }
    uint32_t name_len = 0;
    if (!r_u32(f, &h->seed) || !r_u32(f, &name_len)) {
        set_err(err, err_size, "World file is truncated");
        return -1;
    }
    if (name_len == 0 || name_len >= SAVE_NAME_MAX) {
        set_err(err, err_size, "World file has an invalid name");
        return -1;
    }
    if (!r_bytes(f, h->name, name_len)) {
        set_err(err, err_size, "World file is truncated");
        return -1;
    }
    h->name[name_len] = '\0';
    if (!r_u64(f, &h->created_at) || !r_u64(f, &h->last_played) || !r_u64(f, &h->play_seconds) ||
        !r_f32(f, &h->px) || !r_f32(f, &h->py) || !r_f32(f, &h->pz) ||
        !r_f32(f, &h->yaw) || !r_f32(f, &h->pitch) ||
        !r_u8(f, &h->flying) || !r_u8(f, &h->hotbar)) {
        set_err(err, err_size, "World file is truncated");
        return -1;
    }
    if (version >= 3) {
        if (!r_u32(f, &h->chunk_count) || !r_u32(f, &h->edit_count)) {
            set_err(err, err_size, "World file is truncated");
            return -1;
        }
    } else {
        if (!r_u32(f, &h->edit_count)) {
            set_err(err, err_size, "World file is truncated");
            return -1;
        }
        h->chunk_count = 0;
    }
    if (h->edit_count > SAVE_MAX_EDITS) {
        set_err(err, err_size, "World file has too many block edits");
        return -1;
    }
    if (h->chunk_count > SAVE_MAX_CHUNKS) {
        set_err(err, err_size, "World file has too many modified chunks");
        return -1;
    }
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Version 3 chunk-based block edits                                         */
/* ------------------------------------------------------------------------- */

typedef struct ChunkGroup {
    int32_t cx, cz;
    uint32_t count;
    uint32_t start;
} ChunkGroup;

typedef struct ChunkGroupMap {
    ChunkGroup *groups;
    uint32_t count, cap;
    uint32_t *slots;       /* group index + 1, 0 = empty */
    uint32_t slot_cap;
} ChunkGroupMap;

static int32_t floor_div16(int32_t v) {
    int32_t q = v / 16;
    if (v % 16 != 0 && v < 0) q--;
    return q;
}

static uint32_t chunk_key_hash(int32_t cx, int32_t cz) {
    uint32_t h = (uint32_t)cx * 0x9e3779b1u ^ (uint32_t)cz * 0x85ebca6bu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    return h;
}

static void chunk_map_free(ChunkGroupMap *m) {
    free(m->groups);
    free(m->slots);
    memset(m, 0, sizeof(*m));
}

static bool chunk_map_rehash(ChunkGroupMap *m, uint32_t new_cap) {
    uint32_t *slots = (uint32_t *)calloc(new_cap, sizeof(uint32_t));
    if (!slots) return false;
    uint32_t mask = new_cap - 1;
    for (uint32_t i = 0; i < m->count; i++) {
        uint32_t h = chunk_key_hash(m->groups[i].cx, m->groups[i].cz) & mask;
        while (slots[h]) h = (h + 1) & mask;
        slots[h] = i + 1;
    }
    free(m->slots);
    m->slots = slots;
    m->slot_cap = new_cap;
    return true;
}

static int chunk_map_add(ChunkGroupMap *m, int32_t cx, int32_t cz) {
    if (m->slot_cap == 0 && !chunk_map_rehash(m, 256)) return -1;
    if ((m->count + 1) * 2 > m->slot_cap) {
        if (m->slot_cap > (UINT32_MAX / 2) || !chunk_map_rehash(m, m->slot_cap * 2)) return -1;
    }
    uint32_t mask = m->slot_cap - 1;
    uint32_t h = chunk_key_hash(cx, cz) & mask;
    while (m->slots[h]) {
        ChunkGroup *g = &m->groups[m->slots[h] - 1];
        if (g->cx == cx && g->cz == cz) return (int)(m->slots[h] - 1);
        h = (h + 1) & mask;
    }
    if (m->count >= SAVE_MAX_CHUNKS) return -1;
    if (m->count == m->cap) {
        uint32_t ncap = m->cap ? m->cap * 2 : 64;
        ChunkGroup *ng = (ChunkGroup *)realloc(m->groups, (size_t)ncap * sizeof(ChunkGroup));
        if (!ng) return -1;
        m->groups = ng;
        m->cap = ncap;
    }
    uint32_t idx = m->count++;
    m->groups[idx].cx = cx;
    m->groups[idx].cz = cz;
    m->groups[idx].count = 0;
    m->groups[idx].start = 0;
    m->slots[h] = idx + 1;
    return (int)idx;
}

static bool write_chunk_section(FILE *f, const BlockEdit *edits, uint32_t count,
                                char *err, size_t err_size) {
    if (err && err_size > 0) err[0] = '\0';
    uint32_t valid_count = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (edits[i].y >= 0 && edits[i].y < CHUNK_HEIGHT) valid_count++;
    }

    ChunkGroupMap map;
    memset(&map, 0, sizeof(map));
    uint32_t *valid = NULL, *grp_of = NULL, *order = NULL, *cursor = NULL;
    uint16_t *pal = NULL, *lookup = NULL;
    bool ok = true;

    if (valid_count > 0) {
        valid = (uint32_t *)malloc((size_t)valid_count * sizeof(uint32_t));
        grp_of = (uint32_t *)malloc((size_t)valid_count * sizeof(uint32_t));
        if (!valid || !grp_of) {
            ok = false;
            goto done;
        }
    }

    uint32_t n = 0;
    for (uint32_t i = 0; i < count; i++) {
        const BlockEdit *e = &edits[i];
        if (e->y < 0 || e->y >= CHUNK_HEIGHT) continue;
        int32_t cx = floor_div16(e->x);
        int32_t cz = floor_div16(e->z);
        int gi = chunk_map_add(&map, cx, cz);
        if (gi < 0) {
            ok = false;
            goto done;
        }
        valid[n] = i;
        grp_of[n] = (uint32_t)gi;
        map.groups[gi].count++;
        n++;
    }

    uint32_t pos = 0;
    for (uint32_t g = 0; g < map.count; g++) {
        map.groups[g].start = pos;
        pos += map.groups[g].count;
    }

    if (valid_count > 0) {
        order = (uint32_t *)malloc((size_t)valid_count * sizeof(uint32_t));
        cursor = (uint32_t *)malloc((size_t)map.count * sizeof(uint32_t));
        pal = (uint16_t *)malloc(65536u * sizeof(uint16_t));
        lookup = (uint16_t *)malloc(65536u * sizeof(uint16_t));
        if (!order || !cursor || !pal || !lookup) {
            ok = false;
            goto done;
        }
        for (uint32_t g = 0; g < map.count; g++) cursor[g] = map.groups[g].start;
        for (uint32_t i = 0; i < valid_count; i++) {
            uint32_t g = grp_of[i];
            order[cursor[g]++] = i;
        }
        memset(lookup, 0xFF, 65536u * sizeof(uint16_t));
    }

    ok = ok && w_u32(f, map.count) && w_u32(f, valid_count);
    for (uint32_t g = 0; ok && g < map.count; g++) {
        ChunkGroup *grp = &map.groups[g];
        uint32_t pal_count = 0;
        for (uint32_t k = 0; k < grp->count; k++) {
            const BlockEdit *e = &edits[valid[order[grp->start + k]]];
            if (lookup[e->id] == 0xFFFFu) {
                if (pal_count >= 65535u) {
                    set_err(err, err_size, "Too many distinct block types in one chunk");
                    ok = false;
                    break;
                }
                lookup[e->id] = (uint16_t)pal_count;
                pal[pal_count++] = e->id;
            }
        }
        if (!ok) break;
        ok = w_i32(f, grp->cx) && w_i32(f, grp->cz);
        ok = ok && w_u16(f, (uint16_t)pal_count);
        for (uint32_t j = 0; ok && j < pal_count; j++) ok = w_u16(f, pal[j]);
        ok = ok && w_u32(f, grp->count);
        for (uint32_t k = 0; ok && k < grp->count; k++) {
            const BlockEdit *e = &edits[valid[order[grp->start + k]]];
            int lx = (int)(e->x - grp->cx * 16);
            int lz = (int)(e->z - grp->cz * 16);
            uint16_t idx = (uint16_t)(((uint32_t)e->y * CHUNK_SIZE + (uint32_t)lz) * CHUNK_SIZE + (uint32_t)lx);
            uint16_t pidx = lookup[e->id];
            ok = w_u16(f, idx) && w_u16(f, pidx);
        }
        for (uint32_t j = 0; j < pal_count; j++) lookup[pal[j]] = 0xFFFFu;
    }

done:
    if (!ok && err && err_size > 0 && err[0] == '\0') {
        set_err(err, err_size, "Out of memory or too many block edits");
    }
    free(valid);
    free(grp_of);
    free(order);
    free(cursor);
    free(pal);
    free(lookup);
    chunk_map_free(&map);
    return ok;
}

static bool write_inventory_section(FILE *f, const ItemStack *inv) {
    if (!w_u16(f, (uint16_t)INVENTORY_SLOTS)) return false;
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        uint16_t id = inv[i].id;
        uint16_t cnt = inv[i].count;
        if (id == 0 || cnt == 0) {
            id = 0;
            cnt = 0;
        }
        if (!w_u16(f, id) || !w_u16(f, cnt)) return false;
    }
    return true;
}

static bool read_inventory_section(FILE *f, ItemStack *inv) {
    uint16_t slots = 0;
    if (!r_u16(f, &slots) || slots != (uint16_t)INVENTORY_SLOTS) return false;
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        uint16_t id = 0, cnt = 0;
        if (!r_u16(f, &id) || !r_u16(f, &cnt)) return false;
        if (id == 0 || cnt == 0) {
            inv[i].id = ITEM_NONE;
            inv[i].count = 0;
        } else {
            inv[i].id = (ItemId)id;
            inv[i].count = cnt;
        }
    }
    return true;
}

static bool replace_file(const char *source, const char *target) {
#ifdef _WIN32
    return MoveFileExA(source, target, MOVEFILE_REPLACE_EXISTING) != 0;
#else
    return rename(source, target) == 0;
#endif
}

/* Stage the previous generation before replacing it. An incomplete copy must
 * never displace either backup, even if the drive fills up during a save. */
static bool stage_backup(const char *source, const char *stage) {
    FILE *src = fopen(source, "rb");
    if (!src) return false;
    FILE *dst = fopen(stage, "wb");
    if (!dst) {
        fclose(src);
        return false;
    }
    unsigned char buf[32768];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), src)) > 0) {
        if (fwrite(buf, 1, n, dst) != n) break;
    }
    bool ok = n == 0 && !ferror(src);
    fclose(src);
    if (fclose(dst) != 0) ok = false;
    if (!ok) remove(stage);
    return ok;
}

int save_write(const char *dir, const SaveData *sd, char *err, size_t err_size) {
    if (!dir || !sd || !valid_save_file(sd->file)) {
        set_err(err, err_size, "Invalid world file name");
        return -1;
    }
    if (sd->edit_count > SAVE_MAX_EDITS || (sd->edit_count > 0 && !sd->edits)) {
        set_err(err, err_size, "World has too many block edits to save");
        return -1;
    }
    if (!save_ensure_dir(dir)) {
        set_err(err, err_size, "Could not create saves folder: %s", dir);
        return -1;
    }

    char path[1400];
    char tmp[1420];
    if (!path_join(path, sizeof(path), dir, sd->file)) {
        set_err(err, err_size, "Saves path is too long");
        return -1;
    }
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);

    FILE *f = fopen(tmp, "wb");
    if (!f) {
        set_err(err, err_size, "Could not open world file for writing: %s", path);
        return -1;
    }

    char name[SAVE_NAME_MAX];
    save_clean_name(sd->name, name, sizeof(name));
    uint32_t name_len = (uint32_t)strlen(name);

    bool ok = true;
    ok = ok && w_bytes(f, SAVE_MAGIC, 4);
    ok = ok && w_u32(f, SAVE_VERSION);
    ok = ok && w_u32(f, sd->seed);
    ok = ok && w_u32(f, name_len);
    ok = ok && w_bytes(f, name, name_len);
    ok = ok && w_u64(f, sd->created_at);
    ok = ok && w_u64(f, sd->last_played);
    ok = ok && w_u64(f, sd->play_seconds);
    ok = ok && w_f32(f, sd->px) && w_f32(f, sd->py) && w_f32(f, sd->pz);
    ok = ok && w_f32(f, sd->yaw) && w_f32(f, sd->pitch);
    ok = ok && w_u8(f, sd->flying) && w_u8(f, sd->hotbar);
    bool sections_ok = true;
    if (ok) {
        sections_ok = write_chunk_section(f, sd->edits, sd->edit_count, err, err_size);
        ok = sections_ok;
    }
    if (ok) ok = write_inventory_section(f, sd->inv);
    if (ok) ok = (fflush(f) == 0);
    if (fclose(f) != 0) ok = false;

    if (!ok) {
        remove(tmp);
        if (sections_ok) set_err(err, err_size, "Failed to write world file: %s", path);
        return -1;
    }

    char bak[1420], bak2[1420], stage[1420];
    snprintf(bak, sizeof(bak), "%s.bak", path);
    snprintf(bak2, sizeof(bak2), "%s.bak2", path);
    snprintf(stage, sizeof(stage), "%s.bak.new", path);
    bool staged = stage_backup(file_exists(path) ? path : tmp, stage);
    if (!replace_file(tmp, path)) {
        if (staged) remove(stage);
        remove(tmp);
        set_err(err, err_size, "Failed to finalize world file: %s", path);
        return -1;
    }
    if (staged) {
        if ((file_exists(bak) && !replace_file(bak, bak2)) || !replace_file(stage, bak)) remove(stage);
    }
    return 0;
}

/* Recovers a crashed write: if "<file>.tmp" exists and parses, the game was
 * interrupted mid-save; .tmp is promoted over the possibly-stale main file. */
bool save_recover_tmp(const char *dir, const char *file, char *err, size_t err_size) {
    char path[1400], tmp[1420];
    if (!dir || !valid_save_file(file) ||
        !path_join(path, sizeof(path), dir, file)) {
        return false;
    }
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (!file_exists(tmp)) return false;

    FILE *f = fopen(tmp, "rb");
    if (!f) return false;
    SaveData data;
    bool ok = save_read_stream(f, &data, err, err_size) == 0;
    fclose(f);
    save_data_free(&data);
    if (!ok) {
        remove(tmp);
        return false;
    }
    /* Leave both files alone if replacement fails. */
    return replace_file(tmp, path);
}

int save_read(const char *dir, const char *file, SaveData *sd, char *err, size_t err_size) {
    if (!sd) return -1;
    save_data_init(sd);
    if (!dir || !valid_save_file(file)) {
        set_err(err, err_size, "Invalid world file name");
        return -1;
    }
    char path[1400];
    if (!path_join(path, sizeof(path), dir, file)) {
        set_err(err, err_size, "Saves path is too long");
        return -1;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        set_err(err, err_size, "World file not found: %s", path);
        return -1;
    }

    int result = save_read_stream(f, sd, err, err_size);
    fclose(f);
    if (!result) snprintf(sd->file, sizeof(sd->file), "%s", file);
    return result;
}

int save_read_stream(FILE *f, SaveData *sd, char *err, size_t err_size) {
    save_data_init(sd);
    HeaderInfo h;
    if (read_header(f, &h, err, err_size) != 0) {
        return -1;
    }

    if (h.edit_count > 0) {
        sd->edits = (BlockEdit *)malloc((size_t)h.edit_count * sizeof(BlockEdit));
        if (!sd->edits) {
            set_err(err, err_size, "Out of memory reading world file");
            return -1;
        }
        sd->edit_cap = h.edit_count;
    }

    bool ok = true;
    if (h.version >= 3) {
        /* Inventory slots not stored in version 1/2 stay empty. */
        uint32_t written = 0;
        for (uint32_t ci = 0; ok && ci < h.chunk_count; ci++) {
            int32_t cx = 0, cz = 0;
            uint16_t pal_count = 0;
            if (!r_i32(f, &cx) || !r_i32(f, &cz) || !r_u16(f, &pal_count) ||
                pal_count == 0) {
                ok = false;
                break;
            }
            BlockId *pal = (BlockId *)malloc((size_t)pal_count * sizeof(BlockId));
            if (!pal) {
                ok = false;
                break;
            }
            for (uint32_t j = 0; j < pal_count; j++) {
                uint16_t id = 0;
                if (!r_u16(f, &id)) {
                    ok = false;
                    break;
                }
                pal[j] = (BlockId)id;
            }
            uint32_t ec = 0;
            if (ok && !r_u32(f, &ec)) ok = false;
            if (ok && (ec > SAVE_CHUNK_EDITS || ec > h.edit_count - written)) ok = false;
            for (uint32_t k = 0; ok && k < ec; k++) {
                uint16_t idx = 0, pidx = 0;
                if (!r_u16(f, &idx) || !r_u16(f, &pidx)) {
                    ok = false;
                    break;
                }
                if (idx >= (uint16_t)CHUNK_VOLUME || pidx >= pal_count) {
                    ok = false;
                    break;
                }
                int lx = idx % CHUNK_SIZE;
                int lz = (idx / CHUNK_SIZE) % CHUNK_SIZE;
                int ly = idx / (CHUNK_SIZE * CHUNK_SIZE);
                int64_t gx = (int64_t)cx * CHUNK_SIZE + lx;
                int64_t gz = (int64_t)cz * CHUNK_SIZE + lz;
                if (gx < INT32_MIN || gx > INT32_MAX || gz < INT32_MIN || gz > INT32_MAX) {
                    ok = false;
                    break;
                }
                BlockEdit *e = &sd->edits[written++];
                e->x = (int32_t)gx;
                e->y = ly;
                e->z = (int32_t)gz;
                e->id = pal[pidx];
            }
            free(pal);
        }
        if (ok && written != h.edit_count) ok = false;
        if (ok) {
            sd->edit_count = written;
            if (!read_inventory_section(f, sd->inv)) ok = false;
        }
    } else {
        for (uint32_t i = 0; ok && i < h.edit_count; i++) {
            BlockEdit *e = &sd->edits[i];
            if (!r_i32(f, &e->x) || !r_i32(f, &e->y) || !r_i32(f, &e->z) ||
                !read_block_id(f, h.version, &e->id)) {
                ok = false;
                break;
            }
            sd->edit_count++;
        }
    }

    if (!ok) {
        save_data_free(sd);
        set_err(err, err_size, "World file is corrupted or truncated");
        return -1;
    }

    snprintf(sd->name, sizeof(sd->name), "%s", h.name);
    sd->seed = h.seed;
    sd->created_at = h.created_at;
    sd->last_played = h.last_played;
    sd->play_seconds = h.play_seconds;
    sd->px = h.px;
    sd->py = h.py;
    sd->pz = h.pz;
    sd->yaw = h.yaw;
    sd->pitch = h.pitch;
    sd->flying = h.flying;
    sd->hotbar = h.hotbar;
    return 0;
}

int save_read_info(const char *dir, const char *file, SaveInfo *info) {
    if (!dir || !info || !valid_save_file(file)) return -1;
    char path[1400];
    if (!path_join(path, sizeof(path), dir, file)) return -1;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    HeaderInfo h;
    if (read_header(f, &h, NULL, 0) != 0) {
        fclose(f);
        return -1;
    }
    fclose(f);
    memset(info, 0, sizeof(*info));
    snprintf(info->file, sizeof(info->file), "%s", file);
    snprintf(info->name, sizeof(info->name), "%s", h.name);
    info->seed = h.seed;
    info->last_played = h.last_played;
    info->play_seconds = h.play_seconds;
    info->edit_count = h.edit_count;
    return 0;
}

static int info_cmp(const void *a, const void *b) {
    const SaveInfo *x = (const SaveInfo *)a;
    const SaveInfo *y = (const SaveInfo *)b;
    if (x->last_played != y->last_played) return (x->last_played > y->last_played) ? -1 : 1;
    if (x->play_seconds != y->play_seconds) return (x->play_seconds > y->play_seconds) ? -1 : 1;
    return strcmp(x->name, y->name);
}

static void collect_info(SaveInfo **arr, int *count, int *cap, const char *dir, const char *file) {
    if (!has_save_ext(file)) return;
    SaveInfo info;
    if (save_read_info(dir, file, &info) != 0) return;
    if (*count == *cap) {
        int ncap = *cap ? *cap * 2 : 16;
        SaveInfo *na = (SaveInfo *)realloc(*arr, (size_t)ncap * sizeof(SaveInfo));
        if (!na) return;
        *arr = na;
        *cap = ncap;
    }
    (*arr)[(*count)++] = info;
}

int save_list(const char *dir, SaveInfo *infos, int max_infos) {
    if (!dir || !infos || max_infos <= 0) return 0;
    if (!is_directory(dir)) return 0;

    SaveInfo *arr = NULL;
    int count = 0, cap = 0;

#if defined(_WIN32)
    char pattern[1400];
    if (snprintf(pattern, sizeof(pattern), "%s/*%s", dir, SAVE_EXT) < (int)sizeof(pattern)) {
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(pattern, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                    collect_info(&arr, &count, &cap, dir, fd.cFileName);
                }
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
    }
#else
    DIR *d = opendir(dir);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            collect_info(&arr, &count, &cap, dir, ent->d_name);
        }
        closedir(d);
    }
#endif

    if (count > 1) qsort(arr, (size_t)count, sizeof(SaveInfo), info_cmp);
    int n = count < max_infos ? count : max_infos;
    for (int i = 0; i < n; i++) infos[i] = arr[i];
    free(arr);
    return n;
}

int save_delete(const char *dir, const char *file, char *err, size_t err_size) {
    if (!dir || !valid_save_file(file)) {
        set_err(err, err_size, "Invalid world file name");
        return -1;
    }
    char path[1400];
    if (!path_join(path, sizeof(path), dir, file)) {
        set_err(err, err_size, "Saves path is too long");
        return -1;
    }
    if (remove(path) != 0) {
        set_err(err, err_size, "Could not delete world file: %s", path);
        return -1;
    }
    return 0;
}

int save_rename(const char *dir, const char *file, const char *new_name,
                char *err, size_t err_size) {
    if (!dir || !valid_save_file(file)) {
        set_err(err, err_size, "Invalid world file name");
        return -1;
    }
    SaveData sd;
    if (save_read(dir, file, &sd, err, err_size) != 0) return -1;

    save_clean_name(new_name, sd.name, sizeof(sd.name));
    int rc = save_write(dir, &sd, err, err_size);
    save_data_free(&sd);
    return rc;
}
