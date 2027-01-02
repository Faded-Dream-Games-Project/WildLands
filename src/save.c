#define _XOPEN_SOURCE 700

#include "save.h"

#include <limits.h>
#include <math.h>
#include <errno.h>
#include <sys/stat.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "chunk_blocks.h"
#include <zlib.h>
#include <fcntl.h>
#include <unistd.h>

#if defined(_WIN32)
    #include <windows.h>
#include <io.h>
#include <direct.h>
#define MKDIR_ONE(p) _mkdir(p)
#else
    #include <sys/types.h>
    #include <dirent.h>
    #define MKDIR_ONE(p) mkdir((p), 0755)
#endif

#define SAVE_MAGIC "WLDW"
#define LEGACY_MAX_EDITS 5000000u
#define LEGACY_MAX_CHUNKS 1000000u
#define LEGACY_CHUNK_EDITS (16 * 16 * 64)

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
    free(sd->regions);
    memset(sd, 0, sizeof(*sd));
}

bool save_data_add_edit(SaveData *sd, int64_t x, int64_t y, int64_t z, BlockId id) {
    if (!sd) return false;
    for (uint32_t i = 0; i < sd->edit_count; i++) {
        BlockEdit *e = &sd->edits[i];
        if (e->x == x && e->y == y && e->z == z) {
            e->id = id;
            e->state = 0;
            return true;
        }
    }
    if (sd->edit_count == sd->edit_cap) {
        if (sd->edit_cap > UINT32_MAX / 2) return false;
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
    e->state = 0;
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

static bool w_f64(FILE *f, double v) {
    uint64_t bits;
    memcpy(&bits, &v, 8);
    return w_u64(f, bits);
}

static bool r_f64(FILE *f, double *v) {
    uint64_t bits;
    if (!r_u64(f, &bits)) return false;
    memcpy(v, &bits, 8);
    return true;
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
    if (version < 1 || version > SAVE_VERSION) {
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
    if (version < 4 && h->edit_count > LEGACY_MAX_EDITS) {
        set_err(err, err_size, "World file has too many block edits");
        return -1;
    }
    if (version < 4 && h->chunk_count > LEGACY_MAX_CHUNKS) {
        set_err(err, err_size, "World file has too many modified chunks");
        return -1;
    }
    return 0;
}

/* ------------------------------------------------------------------------- */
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

/* Each immutable .wlr covers 4^3 cubes. A sparse record packs the cube
   and voxel indices into 18 bits followed by ID and state. A completed
   manifest is the commit record, so every retained backup still points
   at its original immutable data after a crash. */
#define REGION_CELLS (64u * 64u * 64u)
#define RECORD_BYTES 8u
typedef struct Region {
    Coord key;
    uint32_t count, size, crc;
} Region;
typedef struct RegionIndex {
    char folder[1500];
    uint32_t count, edits;
    Region items[];
} RegionIndex;

uint32_t save_region_edits(const struct RegionIndex *index) {
    return index ? index->edits : 0;
}
static Coord region_of(Coord c) {
    return (Coord){ floor_div(c.x, 4), floor_div(c.y, 4), floor_div(c.z, 4) };
}
static int compare_key(Coord a, Coord b) {
    if (a.x != b.x) return a.x < b.x ? -1 : 1;
    if (a.y != b.y) return a.y < b.y ? -1 : 1;
    return (a.z > b.z) - (a.z < b.z);
}
static uint32_t cube_offset(Coord c) {
    return ((c.x & 3) | ((c.z & 3) << 2) | ((c.y & 3) << 4)) * CHUNK_VOLUME;
}
static bool write_key(FILE *f, Coord c) {
    return w_u64(f, c.x) && w_u64(f, c.y) && w_u64(f, c.z);
}
static bool read_key(FILE *f, Coord *c, int64_t limit) {
    uint64_t x, y, z;
    if (!r_u64(f, &x) || !r_u64(f, &y) || !r_u64(f, &z)) return false;
    *c = (Coord){ (int64_t)x, (int64_t)y, (int64_t)z };
    return c->x >= -limit && c->x <= limit && c->y >= -limit && c->y <= limit && c->z >= -limit &&
           c->z <= limit;
}
static bool region_folder(char *out, size_t cap, const char *path, const SaveData *sd) {
    size_t n = strlen(path);
    if (n >= 4 && !strcmp(path + n - 4, ".bak"))
        n -= 4;
    else if (n >= 5 && !strcmp(path + n - 5, ".bak2"))
        n -= 5;
    return snprintf(out, cap, "%.*s.regions/p%u/d%u", (int)n, path, sd->planet, sd->dimension) < (int)cap;
}
static void region_path(char *out, const char *folder, const Region *r) {
    snprintf(out, 1650, "%s/r.%lld.%lld.%lld.%08x.%u.wlr", folder, (long long)r->key.x, (long long)r->key.y,
             (long long)r->key.z, r->crc, r->size);
}
static bool durable(FILE *f) {
    if (fflush(f)) return false;
#ifdef _WIN32
    return _commit(_fileno(f)) == 0;
#else
    return fsync(fileno(f)) == 0;
#endif
}
static bool sync_directory(const char *path) {
#ifdef _WIN32
    (void)path;
    return true;
#else
    int fd = open(path, O_RDONLY | O_DIRECTORY);
    if (fd < 0) return false;
    bool ok = fsync(fd) == 0;
    close(fd);
    return ok;
#endif
}
static uint32_t unpack(const unsigned char *p) {
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void pack(unsigned char *p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = v >> (i * 8);
}
static unsigned char *read_region(const char *folder, const Region *r, FILE *inline_data) {
    char path[1650];
    FILE *f = inline_data;
    if (!f) {
        region_path(path, folder, r);
        f = fopen(path, "rb");
    }
    if (!f) return NULL;
    unsigned char *compressed = malloc(r->size);
    uLongf bytes = r->count * RECORD_BYTES;
    unsigned char *raw = malloc(bytes);
    bool ok = compressed && raw && r_bytes(f, compressed, r->size) &&
              crc32(0, compressed, r->size) == r->crc &&
              uncompress(raw, &bytes, compressed, r->size) == Z_OK && bytes == r->count * RECORD_BYTES;
    if (!inline_data) {
        if (fgetc(f) != EOF) ok = false;
        fclose(f);
    }
    free(compressed);
    for (uint32_t i = 0; ok && i < r->count; i++) {
        uint32_t slot = unpack(raw + 8 * i);
        if (slot >= REGION_CELLS || (i && slot <= unpack(raw + 8 * (i - 1)))) ok = false;
    }
    if (!ok) {
        free(raw);
        return NULL;
    }
    return raw;
}
static const Region *lookup_region(const RegionIndex *idx, Coord target) {
    uint32_t first = 0, end = idx->count;
    while (first < end) {
        uint32_t mid = first + (end - first) / 2;
        if (compare_key(idx->items[mid].key, target) < 0)
            first = mid + 1;
        else
            end = mid;
    }
    if (first == idx->count || !coord_equal(target, idx->items[first].key)) return NULL;
    return &idx->items[first];
}
bool save_apply_chunk(const struct RegionIndex *idx, Coord key, ChunkBlocks *blocks) {
    if (!idx) return true;
    const Region *r = lookup_region(idx, region_of(key));
    if (!r) return true;
    unsigned char *raw = read_region(idx->folder, r, NULL);
    if (!raw) return false;
    uint32_t base = cube_offset(key);
    bool ok = true;
    for (uint32_t i = 0; i < r->count; i++) {
        uint32_t slot = unpack(raw + i * 8), value = unpack(raw + i * 8 + 4);
        if (slot < base) continue;
        if (slot >= base + CHUNK_VOLUME) break;
        if (!chunk_set_state(blocks, slot - base, (BlockId)value, value >> 16)) {
            ok = false;
            break;
        }
    }
    free(raw);
    return ok;
}

static bool store_region(const char *folder, const Region *r, const unsigned char *bytes) {
    char path[1650], tmp[1660];
    region_path(path, folder, r);
    if (file_exists(path)) {
        /* Verify content before reusing a region, including a possible CRC collision. */
        FILE *old = fopen(path, "rb");
        unsigned char *check = malloc(r->size);
        bool match = old && check && r_bytes(old, check, r->size) && fgetc(old) == EOF &&
                     !memcmp(check, bytes, r->size);
        free(check);
        if (old) fclose(old);
        return match;
    }
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *out = fopen(tmp, "wb");
    if (!out) return false;
    bool ok = w_bytes(out, bytes, r->size) && durable(out);
    if (fclose(out)) ok = false;
    if (!ok || !replace_file(tmp, path)) {
        remove(tmp);
        return false;
    }
    return true;
}
typedef struct Patch {
    Coord key;
    uint32_t slot, value;
} Patch;
static int patch_order(const void *p, const void *q) {
    const Patch *a = p, *b = q;
    int r = compare_key(a->key, b->key);
    return r ? r : (int)a->slot - (int)b->slot;
}
static bool write_reference(FILE *f, const Region *r) {
    return write_key(f, r->key) && w_u32(f, r->count) && w_u32(f, r->size) && w_u32(f, r->crc);
}
static bool write_region(FILE *f, const char *folder, Region *r, const RegionIndex *idx, const Region *old,
                         const Patch *patch, uint32_t n) {
    uint32_t prior = old ? old->count : 0;
    unsigned char *existing = old ? read_region(idx->folder, old, NULL) : NULL;
    if (old && !existing) return false;
    unsigned char *raw = malloc((size_t)(prior + n) * 8);
    if (!raw) {
        free(existing);
        return false;
    }
    uint32_t a = 0, b = 0;
    r->count = 0;
    while (a < prior || b < n) {
        uint32_t left = a < prior ? unpack(existing + 8 * a) : UINT32_MAX;
        uint32_t right = b < n ? patch[b].slot : UINT32_MAX;
        unsigned char *p = raw + 8 * r->count++;
        if (left < right)
            memcpy(p, existing + 8 * a++, 8);
        else {
            if (left == right) a++;
            pack(p, right);
            pack(p + 4, patch[b++].value);
        }
    }
    free(existing);
    uLongf size = compressBound(r->count * 8);
    unsigned char *compressed = malloc(size);
    bool ok = compressed && compress2(compressed, &size, raw, r->count * 8, Z_BEST_SPEED) == Z_OK;
    free(raw);
    if (ok) {
        r->size = size;
        r->crc = crc32(0, compressed, size);
        ok = write_reference(f, r) &&
             (folder ? store_region(folder, r, compressed) : w_bytes(f, compressed, size));
    }
    free(compressed);
    return ok;
}
static bool write_regions(FILE *f, const SaveData *sd, const char *path) {
    const RegionIndex *idx = sd->regions;
    char folder[1500];
    if (path && (!region_folder(folder, sizeof folder, path, sd) ||
                 (sd->edit_count && !save_ensure_dir(folder)) || (idx && strcmp(idx->folder, folder))))
        return false;
    long counts = ftell(f);
    if (counts < 0 || !w_u32(f, 0) || !w_u32(f, 0) || !write_key(f, sd->origin) ||
        !w_u64(f, sd->sim_seconds) || !w_u32(f, sd->planet) || !w_u32(f, sd->dimension) ||
        !w_u8(f, sd->legacy_terrain) || !w_u8(f, !path) || !w_u8(f, sd->classic) || !w_u8(f, sd->seasons) ||
        !w_f32(f, sd->days) || !w_f32(f, sd->health))
        return false;
    Patch *patch = sd->edit_count ? malloc(sd->edit_count * sizeof *patch) : NULL;
    if (sd->edit_count && !patch) return false;
    for (uint32_t i = 0; i < sd->edit_count; i++) {
        BlockEdit e = sd->edits[i];
        if (!world_coordinate(e.x) || !world_coordinate(e.y) || !world_coordinate(e.z)) {
            free(patch);
            return false;
        }
        Coord c = chunk_of(e.x, e.y, e.z);
        patch[i] = (Patch){ region_of(c), cube_offset(c) + chunk_index(e.x, e.y, e.z),
                            e.id | ((uint32_t)e.state << 16) };
    }
    if (sd->edit_count) qsort(patch, sd->edit_count, sizeof *patch, patch_order);
    uint32_t a = 0, b = 0, regions = 0, total = 0;
    bool ok = true;
    while (ok && (a < sd->edit_count || (idx && b < idx->count))) {
        const Region *old = (idx && b < idx->count) ? &idx->items[b] : NULL;
        Region r = { 0 };
        if (old && (a == sd->edit_count || compare_key(old->key, patch[a].key) < 0)) {
            r = *old;
            b++;
            ok = path && write_reference(f, &r);
        } else {
            r.key = patch[a].key;
            uint32_t first = a++;
            while (a < sd->edit_count && coord_equal(patch[a].key, r.key)) {
                if (patch[a - 1].slot == patch[a].slot) ok = false;
                a++;
            }
            if (old && coord_equal(old->key, r.key))
                b++;
            else
                old = NULL;
            ok = ok && write_region(f, path ? folder : NULL, &r, idx, old, patch + first, a - first);
        }
        if (UINT32_MAX - total < r.count) ok = false;
        total += r.count;
        regions++;
    }
    free(patch);
    if (ok && path && sd->edit_count) {
        /* Persist newly created namespace directories before publishing
           a journal that depends on their entries. */
        for (int level = 0; ok && level < 3; level++) {
            ok = sync_directory(folder);
            char *slash = strrchr(folder, '/');
            if (!slash) break;
            *slash = 0;
        }
    }
    return ok && !fseek(f, counts, SEEK_SET) && w_u32(f, regions) && w_u32(f, total) &&
           !fseek(f, 0, SEEK_END);
}

/* The checksum covers metadata, inventory and the entire reference list. */
// The workshop has an explicit, bounded little-endian wire format. Empty
// stores and unused template cells take no space. The manifest CRC covers it.
static bool write_stack(FILE *f, const ItemStack *s) {
    return w_u16(f, s->id) && w_u16(f, s->count) && w_u16(f, s->wear) && w_u16(f, s->mods) &&
           w_u16(f, s->tag);
}
static bool read_stack(FILE *f, ItemStack *s) {
    return r_u16(f, &s->id) && r_u16(f, &s->count) && r_u16(f, &s->wear) && r_u16(f, &s->mods) &&
           r_u16(f, &s->tag) && s->id < ITEM_COUNT && s->tag <= LABELS;
}
static bool write_workshop(FILE *f, const SaveData *sd) {
    const WorkshopData *a = &sd->workshop;
    if (a->store_count > STORE_LIMIT || a->label_count > LABELS) return false;
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        const ItemStack *s = sd->inv + i;
        if (!w_u16(f, s->wear) || !w_u16(f, s->mods) || !w_u16(f, s->tag)) return false;
    }
    for (int i = 0; i < EQUIP_SLOTS; i++)
        if (!write_stack(f, &a->gear[i])) return false;
    if (!w_u16(f, a->creative) || !w_u16(f, a->fishing) || !w_u16(f, a->known_waystone) ||
        !write_key(f, a->waystone) || !w_u16(f, a->label_count) ||
        !w_bytes(f, a->labels, a->label_count * LABEL_LEN) || !w_u16(f, a->store_count))
        return false;
    for (int i = 0; i < a->store_count; i++) {
        const Store *s = &a->stores[i];
        if (!write_key(f, s->key) || !w_u16(f, s->type) || !w_u16(f, s->note) || !w_u16(f, s->filter))
            return false;
        for (int j = 0; j < STORE_SLOTS; j++)
            if (!write_stack(f, s->slot + j)) return false;
    }
    for (int i = 0; i < PLAN_SLOTS; i++) {
        const Blueprint *p = &a->plans[i];
        size_t volume = (size_t)p->width * p->height * p->depth;
        if (volume > PLAN_VOLUME || !w_u16(f, p->width) || !w_u16(f, p->height) || !w_u16(f, p->depth) ||
            !w_bytes(f, p->name, sizeof p->name))
            return false;
        for (size_t j = 0; j < volume; j++)
            if (!w_u16(f, p->cell[j].id) || !w_u16(f, p->cell[j].state)) return false;
    }
    return true;
}
static bool read_workshop(FILE *f, SaveData *sd) {
    WorkshopData *a = &sd->workshop;
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        ItemStack *s = sd->inv + i;
        if (!r_u16(f, &s->wear) || !r_u16(f, &s->mods) || !r_u16(f, &s->tag) || s->tag > LABELS) return false;
    }
    for (int i = 0; i < EQUIP_SLOTS; i++)
        if (!read_stack(f, a->gear + i)) return false;
    if (!r_u16(f, &a->creative) || a->creative > 1 || !r_u16(f, &a->fishing) ||
        !r_u16(f, &a->known_waystone) || !read_key(f, &a->waystone, WORLD_LIMIT) ||
        !r_u16(f, &a->label_count) || a->label_count > LABELS ||
        !r_bytes(f, a->labels, a->label_count * LABEL_LEN) || !r_u16(f, &a->store_count) ||
        a->store_count > STORE_LIMIT)
        return false;
    for (int i = 0; i < a->label_count; i++) a->labels[i][LABEL_LEN - 1] = 0;
    for (int i = 0; i < a->store_count; i++) {
        Store *s = &a->stores[i];
        if (!read_key(f, &s->key, WORLD_LIMIT) || !r_u16(f, &s->type) || s->type >= ITEM_COUNT ||
            !r_u16(f, &s->note) || s->note > LABELS || !r_u16(f, &s->filter) || s->filter >= ITEM_COUNT)
            return false;
        for (int j = 0; j < STORE_SLOTS; j++)
            if (!read_stack(f, s->slot + j)) return false;
    }
    for (int i = 0; i < PLAN_SLOTS; i++) {
        Blueprint *p = &a->plans[i];
        if (!r_u16(f, &p->width) || !r_u16(f, &p->height) || !r_u16(f, &p->depth) ||
            !r_bytes(f, p->name, sizeof p->name))
            return false;
        p->name[sizeof p->name - 1] = 0;
        size_t volume = (size_t)p->width * p->height * p->depth;
        if (volume > PLAN_VOLUME || (!volume && (p->width || p->height || p->depth))) return false;
        for (size_t j = 0; j < volume; j++)
            if (!r_u16(f, &p->cell[j].id) || !r_u16(f, &p->cell[j].state)) return false;
    }
    return true;
}

// Version 7: the survival record follows the workshop data. Floats are
// written in a fixed order and validated on load; the scratch fields (fixed
// step carry, floating damage numbers) are rebuilt at runtime.
static float sv_clampf(float v, float lo, float hi) {
    return v < lo ? lo : v > hi ? hi : v;
}
#define SV_SAVED_FLOATS 10
#define SV_CLOCKS 13
static bool write_survival(FILE *f, const SaveData *sd) {
    const Survival *s = &sd->survival;
    const float values[SV_SAVED_FLOATS] = { s->food, s->saturation, s->exhaustion, s->thirst, s->stamina,
                                            s->air,   s->wetness,    s->body,      s->fall,  s->fire };
    const float *clocks[SV_CLOCKS] = { &s->lava_clock,      &s->burn_clock,      &s->drown_clock,
                                       &s->suffocate_clock, &s->thorn_clock,     &s->food_clock,
                                       &s->thirst_clock,    &s->regen_clock,     &s->starve_clock,
                                       &s->poison_clock,    &s->effect_clock,    &s->freeze_clock,
                                       &s->heat_clock };
    if (s->rules.difficulty >= DIFF_COUNT || s->rules.hunger >= HUNGER_COUNT || s->last_damage >= DMG_COUNT)
        return false;
    if (!w_u8(f, s->rules.difficulty) || !w_u8(f, s->rules.hunger) || !w_u8(f, s->rules.keep_inventory) ||
        !w_u8(f, s->rules.mob_griefing) || !w_u8(f, s->last_damage) || !w_bytes(f, s->killer, sizeof s->killer) ||
        !w_u8(f, s->has_spawn) || !w_u32(f, s->deaths) || !w_u32(f, s->tick))
        return false;
    for (int i = 0; i < SV_SAVED_FLOATS; i++)
        if (!w_f32(f, values[i])) return false;
    for (int i = 0; i < SV_CLOCKS; i++)
        if (!w_f32(f, *clocks[i])) return false;
    for (int i = 0; i < FX_COUNT; i++)
        if (!w_u16(f, s->ticks[i]) || !w_u8(f, s->amp[i])) return false;
    return write_key(f, s->spawn) && write_key(f, s->death);
}
static bool read_survival(FILE *f, SaveData *sd) {
    Survival *s = &sd->survival;
    survival_defaults(s);
    uint8_t rule[4], spawn;
    if (!r_bytes(f, rule, 4) || rule[0] >= DIFF_COUNT || rule[1] >= HUNGER_COUNT || rule[2] > 1 || rule[3] > 1)
        return false;
    s->rules = (WorldRules){ rule[0], rule[1], rule[2] != 0, rule[3] != 0 };
    float values[SV_SAVED_FLOATS];
    if (!r_u8(f, &s->last_damage) || s->last_damage >= DMG_COUNT || !r_bytes(f, s->killer, sizeof s->killer) ||
        !r_u8(f, &spawn) || spawn > 1 || !r_u32(f, &s->deaths) || !r_u32(f, &s->tick))
        return false;
    s->has_spawn = spawn != 0;
    s->killer[sizeof s->killer - 1] = 0;
    for (int i = 0; i < SV_SAVED_FLOATS; i++)
        if (!r_f32(f, values + i) || !isfinite(values[i])) return false;
    s->food = sv_clampf(values[0], 0, SV_MAX_FOOD);
    s->saturation = sv_clampf(values[1], 0, SV_MAX_FOOD);
    s->exhaustion = sv_clampf(values[2], 0, 16);
    s->thirst = sv_clampf(values[3], 0, SV_MAX_FOOD);
    s->stamina = sv_clampf(values[4], 0, SV_MAX_STAMINA);
    s->air = sv_clampf(values[5], 0, SV_MAX_AIR);
    s->wetness = sv_clampf(values[6], 0, 1);
    s->body = sv_clampf(values[7], 0, 1);
    s->fall = sv_clampf(values[8], 0, 300);
    s->fire = sv_clampf(values[9], 0, 8);
    float *clocks[SV_CLOCKS] = { &s->lava_clock,      &s->burn_clock,      &s->drown_clock,
                                 &s->suffocate_clock, &s->thorn_clock,     &s->food_clock,
                                 &s->thirst_clock,    &s->regen_clock,     &s->starve_clock,
                                 &s->poison_clock,    &s->effect_clock,    &s->freeze_clock,
                                 &s->heat_clock };
    for (int i = 0; i < SV_CLOCKS; i++) {
        if (!r_f32(f, clocks[i]) || !isfinite(*clocks[i])) return false;
        *clocks[i] = sv_clampf(*clocks[i], 0, 10);
    }
    for (int i = 0; i < FX_COUNT; i++)
        if (!r_u16(f, &s->ticks[i]) || !r_u8(f, &s->amp[i])) return false;
    return read_key(f, &s->spawn, WORLD_LIMIT) && read_key(f, &s->death, WORLD_LIMIT);
}

/* v8: creatures near the player. kind, world position, health, flags, growth. */
static bool write_creatures(FILE *f, const SaveData *sd) {
    int count = sd->creature_count < 0 ? 0 : sd->creature_count > CREATURE_RECORD_MAX ? CREATURE_RECORD_MAX
                                                                                      : sd->creature_count;
    if (!w_u16(f, (uint16_t)count)) return false;
    for (int i = 0; i < count; i++) {
        const CreatureRecord *r = &sd->creatures[i];
        uint8_t flags = (uint8_t)((r->tamed ? 1 : 0) | (r->sitting ? 2 : 0) | (r->barding ? 4 : 0) | (r->baby ? 8 : 0));
        if (!w_u8(f, (uint8_t)r->kind) || !w_f64(f, r->x) || !w_f64(f, r->y) || !w_f64(f, r->z) ||
            !w_f32(f, r->health) || !w_u8(f, flags) || !w_f32(f, r->growth))
            return false;
    }
    return true;
}

static bool read_creatures(FILE *f, SaveData *sd) {
    uint16_t count;
    if (!r_u16(f, &count) || count > CREATURE_RECORD_MAX) return false;
    sd->creature_count = count;
    for (int i = 0; i < count; i++) {
        CreatureRecord *r = &sd->creatures[i];
        uint8_t kind, flags;
        if (!r_u8(f, &kind) || !r_f64(f, &r->x) || !r_f64(f, &r->y) || !r_f64(f, &r->z) || !r_f32(f, &r->health) ||
            !r_u8(f, &flags) || !r_f32(f, &r->growth))
            return false;
        r->kind = kind < CREATURE_RECORD_KINDS ? kind : 0;
        r->tamed = (flags & 1) != 0;
        r->sitting = (flags & 2) != 0;
        r->barding = (flags & 4) != 0;
        r->baby = (flags & 8) != 0;
    }
    return true;
}

/* Version 9: the player's standing with the villages (biased into 0..200)
 * and the villagers and guards near the player. */
static bool write_npcs(FILE *f, const SaveData *sd) {
    int count = sd->npc_count < 0 ? 0 : sd->npc_count > NPC_RECORD_MAX ? NPC_RECORD_MAX : sd->npc_count;
    int reputation = sd->workshop.reputation < -100 ? -100 : sd->workshop.reputation > 100 ? 100 : sd->workshop.reputation;
    if (!w_u16(f, (uint16_t)(reputation + 100)) || !w_u16(f, (uint16_t)count)) return false;
    for (int i = 0; i < count; i++) {
        const NpcRecord *r = &sd->npcs[i];
        if (!w_u8(f, (uint8_t)r->kind) || !w_u8(f, (uint8_t)r->profession) || !w_f64(f, r->x) || !w_f64(f, r->y) ||
            !w_f64(f, r->z) || !w_f32(f, r->health))
            return false;
        const int64_t *cells[6] = { &r->home_x, &r->home_y, &r->home_z, &r->work_x, &r->work_y, &r->work_z };
        for (int k = 0; k < 6; k++)
            if (!w_u64(f, (uint64_t)*cells[k])) return false;
    }
    return true;
}

static bool read_npcs(FILE *f, SaveData *sd) {
    uint16_t reputation, count;
    if (!r_u16(f, &reputation) || !r_u16(f, &count) || count > NPC_RECORD_MAX) return false;
    sd->workshop.reputation = (int)reputation - 100;
    sd->npc_count = count;
    for (int i = 0; i < count; i++) {
        NpcRecord *r = &sd->npcs[i];
        uint8_t kind, profession;
        if (!r_u8(f, &kind) || !r_u8(f, &profession) || !r_f64(f, &r->x) || !r_f64(f, &r->y) || !r_f64(f, &r->z) ||
            !r_f32(f, &r->health))
            return false;
        int64_t *cells[6] = { &r->home_x, &r->home_y, &r->home_z, &r->work_x, &r->work_y, &r->work_z };
        for (int k = 0; k < 6; k++) {
            uint64_t v;
            if (!r_u64(f, &v)) return false;
            *cells[k] = (int64_t)v;
            if (*cells[k] < -WORLD_LIMIT || *cells[k] > WORLD_LIMIT) return false;
        }
        /* Unknown kinds or trades load as farmers rather than failing the file. */
        r->kind = kind == NPC_KIND_GUARD ? NPC_KIND_GUARD : NPC_KIND_VILLAGER;
        r->profession = profession < NPC_PROFESSIONS ? profession : 0;
    }
    return true;
}

/* Version 10: the statistics and the advancement flags. */
static bool write_progress(FILE *f, const SaveData *sd) {
    for (int i = 0; i < PROGRESS_STATS_V10; i++)
        if (!w_u64(f, sd->progress.stats.v[i])) return false;
    uint32_t flags = 0;
    for (int i = 0; i < ADVANCEMENT_COUNT && i < 32; i++)
        if (sd->progress.unlocked & (1u << i)) flags |= 1u << i;
    return w_u32(f, flags);
}

static bool read_progress(FILE *f, SaveData *sd) {
    for (int i = 0; i < PROGRESS_STATS_V10; i++)
        if (!r_u64(f, &sd->progress.stats.v[i])) return false;
    uint32_t flags;
    if (!r_u32(f, &flags)) return false;
    sd->progress.unlocked = flags & ((1u << ADVANCEMENT_COUNT) - 1u); /* unknown bits are dropped */
    return true;
}

static bool manifest_crc(FILE *f, bool writing) {
    long bytes = ftell(f);
    if (bytes < 0 || fseek(f, 0, SEEK_SET)) return false;
    uint32_t crc = 0, expected;
    unsigned char buf[8192];
    while (bytes) {
        size_t n = bytes > (long)sizeof buf ? sizeof buf : (size_t)bytes;
        if (!r_bytes(f, buf, n)) return false;
        crc = crc32(crc, buf, n);
        bytes -= n;
    }
    if (writing) return !fseek(f, 0, SEEK_END) && w_u32(f, crc);
    return r_u32(f, &expected) && expected == crc && fgetc(f) == EOF;
}
static bool read_quests(FILE *f, SaveData *sd);

/* The manifest's tail sections in order. Returns the name of the first one
 * that failed to parse, or NULL when all of them read. */
static const char *read_tail(FILE *f, SaveData *sd, HeaderInfo h) {
    if (!read_inventory_section(f, sd->inv)) return "inventory";
    if (h.version >= 6 && !read_workshop(f, sd)) return "workshop";
    if (h.version >= 7 && !read_survival(f, sd)) return "survival";
    if (h.version >= 8 && !read_creatures(f, sd)) return "creatures";
    if (h.version >= 9 && !read_npcs(f, sd)) return "villagers";
    if (h.version >= 10 && !read_progress(f, sd)) return "progress";
    if (h.version >= 11 && !r_u64(f, &sd->progress.stats.v[STAT_BOSSES_DEFEATED])) return "boss record";
    if (h.version >= 12 && !r_u16(f, &sd->survival.rules.day_length_min)) return "day length";
    if (h.version >= 13 && !read_quests(f, sd)) return "quests";
    if (h.version >= 14 && !r_u64(f, &sd->progress.stats.v[STAT_WANDS_CAST])) return "wand record";
    return NULL;
}

/* What a repair salvaged: damaged regions are skipped (their edits are lost),
 * a failing tail section resets everything after it, and a checksum
 * disagreement is reported instead of refusing the file. */
typedef struct Repair {
    int dropped;
    const char *stopped_at; /* the first tail section that failed, or NULL */
    bool crc_failed;
} Repair;

static bool read_regions_repair(FILE *f, SaveData *sd, HeaderInfo h, const char *path, bool lazy,
                                Repair *repair) {
    uint8_t legacy, embedded;
    if (!read_key(f, &sd->origin, WORLD_LIMIT / 16) || !r_u64(f, &sd->sim_seconds) ||
        sd->sim_seconds > INT64_MAX || !r_u32(f, &sd->planet) || !r_u32(f, &sd->dimension) ||
        !r_u8(f, &legacy) || !r_u8(f, &embedded) || legacy > 1 || embedded > 1 || (!embedded && !path) ||
        h.chunk_count > h.edit_count)
        return false;
    sd->legacy_terrain = legacy;
    if (h.version >= 5) {
        uint8_t classic, seasons;
        if (!r_u8(f, &classic) || !r_u8(f, &seasons) || classic > 1 || seasons > 1 || !r_f32(f, &sd->days) ||
            !r_f32(f, &sd->health) || !isfinite(sd->days) || !isfinite(sd->health) || sd->days < 0 ||
            sd->days > 10000000 || sd->health < 0 || sd->health > 100)
            return false;
        sd->classic = classic;
        sd->seasons = seasons;
    }
    /* Bound allocations by actual input. Portable imports also have a
       separate expansion limit since their contents are untrusted. */
    long pos = ftell(f);
    if (pos < 0 || fseek(f, 0, SEEK_END) || ftell(f) - pos < (int64_t)h.chunk_count * 36 ||
        fseek(f, pos, SEEK_SET))
        return false;
    if (embedded && h.edit_count > 96u * 1024 * 1024 / RECORD_BYTES) return false;
    if (embedded) lazy = false;
    RegionIndex *idx = calloc(1, sizeof *idx + sizeof(Region) * h.chunk_count);
    if (!idx) return false;
    sd->regions = idx;
    if (!embedded && !region_folder(idx->folder, sizeof idx->folder, path, sd)) return false;
    idx->count = h.chunk_count;
    int kept = 0; /* repair drops damaged regions from the index */
    for (uint32_t i = 0; i < idx->count; i++) {
        Region *r = &idx->items[i];
        if (!read_key(f, &r->key, WORLD_LIMIT / 64) ||
            (kept && compare_key(idx->items[kept - 1].key, r->key) >= 0) ||
            !r_u32(f, &r->count) || !r->count || r->count > REGION_CELLS ||
            r->count > h.edit_count - idx->edits || !r_u32(f, &r->size) || !r->size ||
            r->size > compressBound(8 * r->count) || !r_u32(f, &r->crc))
            return false;
        if (lazy) {
            idx->edits += r->count;
            idx->items[kept++] = *r;
            continue;
        }
        unsigned char *raw = read_region(idx->folder, r, embedded ? f : NULL);
        if (!raw) {
            if (repair) {
                repair->dropped++;
                continue; /* the region's edits are lost, the rest may live */
            }
            return false;
        }
        idx->edits += r->count;
        idx->items[kept++] = *r;
        if (idx->edits > sd->edit_cap) {
            uint32_t cap = idx->edits > h.edit_count / 2 ? h.edit_count : idx->edits * 2;
            BlockEdit *e = realloc(sd->edits, cap * sizeof *e);
            if (!e) {
                free(raw);
                return false;
            }
            sd->edits = e;
            sd->edit_cap = cap;
        }
        for (uint32_t j = 0; j < r->count; j++) {
            uint32_t slot = unpack(raw + 8 * j), v = unpack(raw + 8 * j + 4);
            sd->edits[sd->edit_count++] =
                (BlockEdit){ r->key.x * 64 + (slot & 15) + ((slot >> 12) & 3) * 16,
                             r->key.y * 64 + ((slot >> 8) & 15) + ((slot >> 16) & 3) * 16,
                             r->key.z * 64 + ((slot >> 4) & 15) + ((slot >> 14) & 3) * 16, (BlockId)v,
                             v >> 16 };
        }
        free(raw);
    }
    const char *stop = read_tail(f, sd, h);
    bool crc_ok = !stop && manifest_crc(f, false);
    if (!repair) {
        bool ok = idx->edits == h.edit_count && !stop && crc_ok;
        if (!lazy) {
            free(sd->regions);
            sd->regions = NULL;
        }
        return ok;
    }
    repair->stopped_at = stop;
    repair->crc_failed = !crc_ok;
    idx->count = (uint32_t)kept;
    if (!lazy) {
        free(sd->regions);
        sd->regions = NULL;
    }
    return true;
}

static bool read_regions(FILE *f, SaveData *sd, HeaderInfo h, const char *path, bool lazy) {
    return read_regions_repair(f, sd, h, path, lazy, NULL);
}

/* Backups share immutable region blobs. Only retire references belonging
   to the generation rotating out, and pin the open session's baseline.
   An invalid index or interrupted rotation skips collection entirely. */
static RegionIndex *read_index_only(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    HeaderInfo h;
    SaveData data = { 0 };
    bool ok = !read_header(f, &h, NULL, 0) && h.version >= 4 && read_regions(f, &data, h, path, true) &&
              data.regions;
    fclose(f);
    if (!ok) {
        save_data_free(&data);
        return NULL;
    }
    return data.regions;
}
static bool references(const RegionIndex *idx, const RegionIndex *expired, const Region *r) {
    if (!idx || strcmp(idx->folder, expired->folder)) return false;
    const Region *entry = lookup_region(idx, r->key);
    return entry && entry->size == r->size && entry->crc == r->crc;
}
static void retire(const RegionIndex *expired, const RegionIndex *baseline, const char *path, const char *bak,
                   const char *bak2) {
    RegionIndex *current = read_index_only(path), *a = read_index_only(bak), *b = read_index_only(bak2);
    if (current && a && b && !strcmp(current->folder, expired->folder)) {
        for (uint32_t i = 0; i < expired->count; i++) {
            const Region *r = &expired->items[i];
            if (references(current, expired, r) || references(a, expired, r) || references(b, expired, r) ||
                references(baseline, expired, r))
                continue;
            char blob[1650];
            region_path(blob, expired->folder, r);
            remove(blob);
        }
    }
    free(current);
    free(a);
    free(b);
}

/* Version 13: the village errands, one quest per giver plus the count of
 * finished ones. Older files simply have no section: the quests start empty. */
static bool write_quests(FILE *f, const SaveData *sd) {
    const QuestState *qs = &sd->workshop.quests;
    for (int i = 0; i < QUEST_GIVERS; i++) {
        const Quest *q = qs->q + i;
        if (q->kind > QUEST_HUNT || q->giver >= QUEST_GIVERS || q->done > q->need ||
            (q->kind == QUEST_NONE && (q->item || q->need || q->done)))
            return false;
        if (!w_u8(f, q->kind) || !w_u8(f, q->giver) || !w_u8(f, q->need) || !w_u8(f, q->done) ||
            !w_u16(f, q->item) || !w_u16(f, q->reward) || !write_key(f, q->to) ||
            !w_bytes(f, q->to_name, QUEST_NAME))
            return false;
    }
    return w_u32(f, qs->completed);
}

static bool read_quests(FILE *f, SaveData *sd) {
    QuestState *qs = &sd->workshop.quests;
    for (int i = 0; i < QUEST_GIVERS; i++) {
        Quest *q = qs->q + i;
        if (!r_u8(f, &q->kind) || !r_u8(f, &q->giver) || !r_u8(f, &q->need) || !r_u8(f, &q->done) ||
            !r_u16(f, &q->item) || !r_u16(f, &q->reward) || !read_key(f, &q->to, WORLD_LIMIT) ||
            !r_bytes(f, q->to_name, QUEST_NAME))
            return false;
        q->to_name[QUEST_NAME - 1] = 0;
        if (q->kind > QUEST_HUNT || q->giver >= QUEST_GIVERS || q->done > q->need || q->reward > 999 ||
            (q->kind == QUEST_NONE && (q->item || q->need)) ||
            (q->kind == QUEST_HUNT ? q->item >= 32 : q->item >= ITEM_COUNT) ||
            (q->kind != QUEST_NONE && q->need == 0))
            return false;
    }
    return r_u32(f, &qs->completed);
}

static bool write_manifest(FILE *f, const SaveData *sd, const char *path) {
    if (sd->origin.x < -WORLD_LIMIT / 16 || sd->origin.x >= WORLD_LIMIT / 16 ||
        sd->origin.y < -WORLD_LIMIT / 16 || sd->origin.y >= WORLD_LIMIT / 16 ||
        sd->origin.z < -WORLD_LIMIT / 16 || sd->origin.z >= WORLD_LIMIT / 16)
        return false;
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
    return ok && write_regions(f, sd, path) && write_inventory_section(f, sd->inv) && write_workshop(f, sd) &&
           write_survival(f, sd) && write_creatures(f, sd) && write_npcs(f, sd) && write_progress(f, sd) &&
           w_u64(f, sd->progress.stats.v[STAT_BOSSES_DEFEATED]) && w_u16(f, sd->survival.rules.day_length_min) &&
           write_quests(f, sd) && w_u64(f, sd->progress.stats.v[STAT_WANDS_CAST]) && manifest_crc(f, true);
}
bool save_portable(FILE *f, const SaveData *sd) {
    return write_manifest(f, sd, NULL) && !fseek(f, 0, SEEK_SET);
}
static int read_manifest(FILE *f, SaveData *sd, char *err, size_t err_size, const char *path, bool lazy);
int save_write(const char *dir, const SaveData *sd, char *err, size_t err_size) {
    if (!dir || !sd || !valid_save_file(sd->file)) {
        set_err(err, err_size, "Invalid world file name");
        return -1;
    }
    if (sd->edit_count > 0 && !sd->edits) {
        set_err(err, err_size, "Missing world edit data");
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

    FILE *f = fopen(tmp, "w+b");
    if (!f) {
        set_err(err, err_size, "Could not open world file for writing: %s", path);
        return -1;
    }

    bool ok = write_manifest(f, sd, path) && durable(f);
    if (fclose(f) != 0) ok = false;

    if (!ok) {
        remove(tmp);
        set_err(err, err_size, "Failed to write world file: %s", path);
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
    if (!sync_directory(dir)) {
        if (staged) remove(stage);
        set_err(err, err_size, "Could not sync world directory");
        return -1;
    }
    if (staged) {
        RegionIndex *expired = read_index_only(bak2);
        if ((file_exists(bak) && !replace_file(bak, bak2)) || !replace_file(stage, bak)) remove(stage);
        else if (expired && sync_directory(dir))
            retire(expired, sd->regions, path, bak, bak2);
        free(expired);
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
    bool ok = read_manifest(f, &data, err, err_size, path, false) == 0;
    fclose(f);
    save_data_free(&data);
    if (!ok) {
        remove(tmp);
        return false;
    }
    /* Leave both files alone if replacement fails. */
    return replace_file(tmp, path) && sync_directory(dir);
}

static int read_file(const char *dir, const char *file, SaveData *sd, char *err, size_t err_size, bool lazy) {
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

    int result = read_manifest(f, sd, err, err_size, path, lazy);
    fclose(f);
    if (!result) snprintf(sd->file, sizeof(sd->file), "%s", file);
    return result;
}

/* Adopts the header fields and the legacy-section defaults into the save
 * data; shared by the reader and the repair tool. */
static void adopt_header(SaveData *sd, HeaderInfo h) {
    if (h.version < 10) progress_default(&sd->progress);
    if (h.version < 11) sd->progress.stats.v[STAT_BOSSES_DEFEATED] = 0;
    sd->survival.health = sv_clampf(sd->health, 0, SV_MAX_HEALTH);
    if (h.version < 6)
        for (int i = 0; i < INVENTORY_SLOTS; i++) {
            ItemId id = sd->inv[i].id;
            int first = h.version == 5 ? 96 : 62;
            if (id >= first && id < first + 12) sd->inv[i].id = ITEM_STICK + (id - first);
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
}

/* Salvages what is readable from a damaged world and writes it as a new save
 * ("<name> (repaired).wlw"); the original file is never touched, so the
 * rotating backups keep their meaning. Regions whose blobs fail to load are
 * dropped (their edits are lost), the first tail section that fails resets
 * everything after it, and a checksum disagreement is reported but accepted.
 * Returns 0 on success (even with losses — see `report`), -1 when the header
 * or the region table itself is unreadable. */
int save_repair(const char *dir, const char *file, SaveData *sd, char *report, size_t report_size) {
    char err[256];
    char path[1400];
    if (!path_join(path, sizeof path, dir, file)) {
        snprintf(report, report_size, "World file name is too long");
        return -1;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(report, report_size, "Could not open world file: %s", path);
        return -1;
    }
    save_data_init(sd);
    HeaderInfo h;
    if (read_header(f, &h, err, sizeof err) != 0 || h.version < 4) {
        fclose(f);
        snprintf(report, report_size,
                 "The world header is unreadable. The .bak and .bak2 copies next to it may still load.");
        return -1;
    }
    Repair repair = { 0, NULL, false };
    bool ok = read_regions_repair(f, sd, h, path, false, &repair);
    fclose(f);
    if (!ok) {
        save_data_free(sd);
        snprintf(report, report_size,
                 "The region table is unreadable. The .bak and .bak2 copies next to it may still load.");
        return -1;
    }
    adopt_header(sd, h); /* the header itself parsed, so keep its fields */
    /* The salvaged edits become their own world, next to the damaged one. */
    char base[SAVE_FILE_MAX];
    size_t len = strlen(file), ext = strlen(SAVE_EXT);
    bool has_ext = len > ext && strcmp(file + len - ext, SAVE_EXT) == 0;
    size_t keep = has_ext ? len - ext : len;
    snprintf(base, sizeof base, "%.*s", (int)keep, file);
    char repaired[SAVE_FILE_MAX];
    snprintf(repaired, sizeof repaired, "%.40s (repaired)%s", base, SAVE_EXT);
    snprintf(sd->file, sizeof sd->file, "%s", repaired);
    char renamed[SAVE_NAME_MAX]; /* the name is its own source: format via a copy */
    snprintf(renamed, sizeof renamed, "%.28s (repaired)", sd->name[0] ? sd->name : "World");
    snprintf(sd->name, sizeof sd->name, "%s", renamed);
    sd->regions = NULL; /* write fresh region blobs from the salvaged edits */
    if (save_write(dir, sd, err, sizeof err) != 0) {
        save_data_free(sd);
        snprintf(report, report_size, "Could not write the repaired world: %s", err);
        return -1;
    }
    int n = snprintf(report, report_size, "Recovered %u edit%s", sd->edit_count,
                     sd->edit_count == 1 ? "" : "s");
    if (repair.dropped) n += snprintf(report + n, report_size - (size_t)n, ", lost %d damaged region%s", repair.dropped, repair.dropped == 1 ? "" : "s");
    if (repair.stopped_at)
        n += snprintf(report + n, report_size - (size_t)n, ", the %s section was reset", repair.stopped_at);
    if (repair.crc_failed) n += snprintf(report + n, report_size - (size_t)n, ", the checksum did not match");
    snprintf(report + n, report_size - (size_t)n, ". Saved as '%s'.", repaired);
    return 0;
}

int save_read(const char *dir, const char *file, SaveData *sd, char *err, size_t err_size) {
    return read_file(dir, file, sd, err, err_size, false);
}
int save_open(const char *dir, const char *file, SaveData *sd, char *err, size_t err_size) {
    return read_file(dir, file, sd, err, err_size, true);
}
int save_read_stream(FILE *f, SaveData *sd, char *err, size_t err_size) {
    return read_manifest(f, sd, err, err_size, NULL, false);
}
static int read_manifest(FILE *f, SaveData *sd, char *err, size_t err_size, const char *path, bool lazy) {
    save_data_init(sd);
    HeaderInfo h;
    if (read_header(f, &h, err, err_size) != 0) {
        return -1;
    }

    if (h.version < 4 && h.edit_count > 0) {
        sd->edits = calloc(h.edit_count, sizeof(BlockEdit));
        if (!sd->edits) {
            set_err(err, err_size, "Out of memory reading world file");
            return -1;
        }
        sd->edit_cap = h.edit_count;
    }

    bool ok = true;
    sd->legacy_terrain = h.version < 4;
    sd->classic = h.version < 5;
    sd->days = .22f;
    sd->health = 100;
    if (h.version >= 4) {
        ok = read_regions(f, sd, h, path, lazy);
    } else if (h.version >= 3) {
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
            if (ok && (ec > LEGACY_CHUNK_EDITS || ec > h.edit_count - written)) ok = false;
            for (uint32_t k = 0; ok && k < ec; k++) {
                uint16_t idx = 0, pidx = 0;
                if (!r_u16(f, &idx) || !r_u16(f, &pidx)) {
                    ok = false;
                    break;
                }
                if (idx >= (uint16_t)LEGACY_CHUNK_EDITS || pidx >= pal_count) {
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
            int32_t x, y, z;
            if (!r_i32(f, &x) || !r_i32(f, &y) || !r_i32(f, &z) || !read_block_id(f, h.version, &e->id)) {
                ok = false;
                break;
            }
            e->x = x;
            e->y = y;
            e->z = z;
            sd->edit_count++;
        }
    }

    if (!ok) {
        save_data_free(sd);
        set_err(err, err_size, "World file is corrupted or truncated");
        return -1;
    }

    if (h.version < 7) survival_defaults(&sd->survival);
    if (h.version < 8) sd->creature_count = 0;
    if (h.version < 9) {
        sd->workshop.reputation = 0;
        sd->npc_count = 0;
    }
    adopt_header(sd, h);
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
    if (save_open(dir, file, &sd, err, err_size) != 0) return -1;

    save_clean_name(new_name, sd.name, sizeof(sd.name));
    int rc = save_write(dir, &sd, err, err_size);
    save_data_free(&sd);
    return rc;
}
