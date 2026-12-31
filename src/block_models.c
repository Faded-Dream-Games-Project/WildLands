#include "block_models.h"

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void append_err(char *err, size_t err_size, const char *fmt, ...) {
    if (!err || err_size == 0) return;
    size_t used = strlen(err);
    if (used >= err_size - 1) return;
    if (used > 0) {
        int n = snprintf(err + used, err_size - used, "; ");
        if (n > 0) used += (size_t)n;
        if (used >= err_size) return;
    }
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err + used, err_size - used, fmt, ap);
    va_end(ap);
}

static void reset_model(BlockModel *m, int block) {
    memset(m, 0, sizeof(*m));
    m->kind = (block == BLOCK_TORCH || block_is_flora(block))
        ? BLOCK_MODEL_CROSS : BLOCK_MODEL_CUBE;
    for (int f = 0; f < FACE_COUNT; f++) m->tile[f] = -1;
    m->cross_half = (block == BLOCK_TORCH) ? 0.26f : 0.34f;
    m->cross_y0 = -0.0625f;
    m->cross_y1 = 1.0f;
    for (int b = 0; b < BLOCK_MODEL_MAX_BOXES; b++) {
        for (int f = 0; f < FACE_COUNT; f++) m->boxes[b].tile[f] = -1;
    }
}

void block_models_init(BlockModels *set) {
    if (!set) return;
    memset(set, 0, sizeof(*set));
    for (int b = 0; b < BLOCK_COUNT; b++) reset_model(&set->model[b], b);
}

const BlockModel *block_models_get(const BlockModels *set, int block) {
    if (!set || block < 0 || block >= BLOCK_COUNT) return NULL;
    return &set->model[block];
}

static bool parse_float(const char *s, float *out) {
    char *end = NULL;
    float v = strtof(s, &end);
    if (end == s || !end || *end != '\0') return false;
    *out = v;
    return true;
}

static unsigned face_mask_for_selector(const char *selector) {
    if (strcmp(selector, "all") == 0) return (1u << FACE_COUNT) - 1u;
    if (strcmp(selector, "side") == 0 || strcmp(selector, "sides") == 0) {
        return (1u << FACE_PX) | (1u << FACE_NX) | (1u << FACE_PZ) | (1u << FACE_NZ);
    }
    if (strcmp(selector, "up") == 0 || strcmp(selector, "top") == 0 || strcmp(selector, "py") == 0)
        return 1u << FACE_PY;
    if (strcmp(selector, "down") == 0 || strcmp(selector, "bottom") == 0 || strcmp(selector, "ny") == 0)
        return 1u << FACE_NY;
    if (strcmp(selector, "east") == 0 || strcmp(selector, "px") == 0 || strcmp(selector, "+x") == 0)
        return 1u << FACE_PX;
    if (strcmp(selector, "west") == 0 || strcmp(selector, "nx") == 0 || strcmp(selector, "-x") == 0)
        return 1u << FACE_NX;
    if (strcmp(selector, "south") == 0 || strcmp(selector, "pz") == 0 || strcmp(selector, "+z") == 0)
        return 1u << FACE_PZ;
    if (strcmp(selector, "north") == 0 || strcmp(selector, "nz") == 0 || strcmp(selector, "-z") == 0)
        return 1u << FACE_NZ;
    return 0;
}

static int commit_section(BlockModels *set, int block, const BlockModel *work, bool had_error) {
    if (block < 0 || block >= BLOCK_COUNT || had_error) return 0;
    bool was_custom = set->model[block].custom;
    set->model[block] = *work;
    set->model[block].custom = true;
    if (!was_custom) set->custom_count++;
    return 1;
}

int block_models_load_file(BlockModels *set, const char *path, char *err, size_t err_size) {
    if (err && err_size > 0) err[0] = '\0';
    if (!set || !path) return -1;
    FILE *f = fopen(path, "r");
    if (!f) {
        append_err(err, err_size, "%s: could not open file", path);
        return -1;
    }

    int loaded = 0;
    int cur_block = -1;
    int cur_box = -1;
    bool in_section = false;
    bool had_error = false;
    BlockModel work;
    memset(&work, 0, sizeof(work));
    char line[512];
    int lineno = 0;

    while (fgets(line, sizeof(line), f)) {
        lineno++;
        char *hash = strchr(line, '#');
        if (hash) *hash = '\0';

        char *tokens[8];
        int nt = 0;
        bool too_many = false;
        for (char *t = strtok(line, " \t\r\n"); t; t = strtok(NULL, " \t\r\n")) {
            if (nt < 8) tokens[nt++] = t;
            else too_many = true;
        }
        if (nt == 0 && !too_many) continue;

        if (too_many) {
            append_err(err, err_size, "%s:%d: too many tokens", path, lineno);
            if (in_section) had_error = true;
            continue;
        }

        const char *cmd = tokens[0];

        if (strcmp(cmd, "block") == 0) {
            if (in_section && cur_block >= 0)
                loaded += commit_section(set, cur_block, &work, had_error);
            in_section = true;
            had_error = false;
            cur_box = -1;
            cur_block = -1;
            if (nt != 2) {
                append_err(err, err_size, "%s:%d: block expects a block name", path, lineno);
                had_error = true;
                continue;
            }
            cur_block = block_from_key(tokens[1]);
            if (cur_block < 0) {
                append_err(err, err_size, "%s:%d: unknown block '%s'", path, lineno, tokens[1]);
                had_error = true;
                continue;
            }
            reset_model(&work, cur_block);
            continue;
        }

        if (!in_section) {
            append_err(err, err_size, "%s:%d: directive before 'block'", path, lineno);
            continue;
        }
        if (cur_block < 0) continue;

        if (strcmp(cmd, "type") == 0) {
            if (nt != 2) {
                append_err(err, err_size, "%s:%d: type expects cube|cross|boxes", path, lineno);
                had_error = true;
            } else if (strcmp(tokens[1], "cube") == 0 || strcmp(tokens[1], "default") == 0) {
                work.kind = BLOCK_MODEL_CUBE;
                cur_box = -1;
            } else if (strcmp(tokens[1], "cross") == 0) {
                work.kind = BLOCK_MODEL_CROSS;
                cur_box = -1;
            } else if (strcmp(tokens[1], "boxes") == 0 || strcmp(tokens[1], "box") == 0) {
                work.kind = BLOCK_MODEL_BOXES;
                work.box_count = 0;
                cur_box = -1;
            } else {
                append_err(err, err_size, "%s:%d: unknown model type '%s'", path, lineno, tokens[1]);
                had_error = true;
            }
            continue;
        }

        if (strcmp(cmd, "texture") == 0) {
            const char *selector = "all";
            const char *tile_name_str = NULL;
            if (nt == 2) {
                tile_name_str = tokens[1];
            } else if (nt == 3) {
                selector = tokens[1];
                tile_name_str = tokens[2];
            } else {
                append_err(err, err_size, "%s:%d: texture expects [face] <tile>", path, lineno);
                had_error = true;
                continue;
            }
            unsigned mask = face_mask_for_selector(selector);
            if (mask == 0) {
                append_err(err, err_size, "%s:%d: unknown face selector '%s'", path, lineno, selector);
                had_error = true;
                continue;
            }
            int tile = tile_from_name(tile_name_str);
            if (tile < 0) {
                append_err(err, err_size, "%s:%d: unknown tile '%s'", path, lineno, tile_name_str);
                had_error = true;
                continue;
            }
            for (int face = 0; face < FACE_COUNT; face++) {
                if (!(mask & (1u << face))) continue;
                if (cur_box >= 0 && cur_box < work.box_count)
                    work.boxes[cur_box].tile[face] = tile;
                else
                    work.tile[face] = tile;
            }
            continue;
        }

        if (strcmp(cmd, "box") == 0) {
            if (nt != 7) {
                append_err(err, err_size, "%s:%d: box expects x0 y0 z0 x1 y1 z1 (0..16)", path, lineno);
                had_error = true;
                continue;
            }
            float v[6];
            bool ok = true;
            for (int i = 0; i < 6; i++) {
                if (!parse_float(tokens[i + 1], &v[i]) || v[i] < 0.0f || v[i] > 16.0f) ok = false;
            }
            if (ok && (v[0] >= v[3] || v[1] >= v[4] || v[2] >= v[5])) ok = false;
            if (!ok) {
                append_err(err, err_size, "%s:%d: invalid box coordinates", path, lineno);
                had_error = true;
                continue;
            }
            if (work.kind != BLOCK_MODEL_BOXES) {
                work.kind = BLOCK_MODEL_BOXES;
                work.box_count = 0;
                cur_box = -1;
            }
            if (work.box_count >= BLOCK_MODEL_MAX_BOXES) {
                append_err(err, err_size, "%s:%d: too many boxes (max %d)", path, lineno,
                           BLOCK_MODEL_MAX_BOXES);
                had_error = true;
                continue;
            }
            int idx = work.box_count++;
            BlockModelBox *box = &work.boxes[idx];
            box->from[0] = v[0] / 16.0f;
            box->from[1] = v[1] / 16.0f;
            box->from[2] = v[2] / 16.0f;
            box->to[0] = v[3] / 16.0f;
            box->to[1] = v[4] / 16.0f;
            box->to[2] = v[5] / 16.0f;
            for (int face = 0; face < FACE_COUNT; face++) box->tile[face] = -1;
            cur_box = idx;
            continue;
        }

        if (strcmp(cmd, "half") == 0 || strcmp(cmd, "y0") == 0 || strcmp(cmd, "y1") == 0) {
            float v;
            if (nt != 2 || !parse_float(tokens[1], &v)) {
                append_err(err, err_size, "%s:%d: %s expects a number", path, lineno, cmd);
                had_error = true;
                continue;
            }
            if (strcmp(cmd, "half") == 0) {
                if (v <= 0.0f || v > 0.5f) {
                    append_err(err, err_size, "%s:%d: half must be in (0, 0.5]", path, lineno);
                    had_error = true;
                } else {
                    work.cross_half = v;
                }
            } else {
                if (v < -1.0f || v > 2.0f) {
                    append_err(err, err_size, "%s:%d: %s is out of range", path, lineno, cmd);
                    had_error = true;
                } else if (strcmp(cmd, "y0") == 0) {
                    work.cross_y0 = v;
                } else {
                    work.cross_y1 = v;
                }
            }
            continue;
        }

        append_err(err, err_size, "%s:%d: unknown directive '%s'", path, lineno, cmd);
        had_error = true;
    }

    if (in_section && cur_block >= 0)
        loaded += commit_section(set, cur_block, &work, had_error);
    fclose(f);
    return loaded;
}

int block_models_load_dir(BlockModels *set, const char *dir, char *err, size_t err_size) {
    if (err && err_size > 0) err[0] = '\0';
    if (!set || !dir) return 0;
    DIR *d = opendir(dir);
    if (!d) return 0;

    int total = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        size_t len = strlen(ent->d_name);
        if (len <= 6 || strcmp(ent->d_name + len - 6, ".model") != 0) continue;
        char path[1400];
        int n = snprintf(path, sizeof(path), "%s/%s", dir, ent->d_name);
        if (n <= 0 || (size_t)n >= sizeof(path)) continue;
        char file_err[512];
        file_err[0] = '\0';
        int loaded = block_models_load_file(set, path, file_err, sizeof(file_err));
        if (loaded > 0) total += loaded;
        if (file_err[0]) append_err(err, err_size, "%s", file_err);
    }
    closedir(d);
    return total;
}

// Resolve the same local boxes for collision, selection and mesh workers.
// Distances here are in sixteenths of a voxel.
static void part(BlockModel *m, int x, int y, int z, int w, int h, int d, int tile) {
    if (m->box_count >= BLOCK_MODEL_MAX_BOXES) return;
    BlockModelBox *b = &m->boxes[m->box_count++];
    int p[] = { x, y, z }, q[] = { w, h, d };
    for (int i = 0; i < 3; i++) {
        b->from[i] = p[i] / 16.f;
        b->to[i] = (p[i] + q[i]) / 16.f;
    }
    for (int f = 0; f < 6; f++) b->tile[f] = tile;
}
static void turn_box(BlockModelBox *b, int rotation) {
    while (rotation-- > 0) {
        float x = b->from[0], x1 = b->to[0];
        b->from[0] = 1 - b->to[2];
        b->to[0] = 1 - b->from[2];
        b->from[2] = x;
        b->to[2] = x1;
        int *t = b->tile, old = t[0];
        t[0] = t[5];
        t[5] = t[1];
        t[1] = t[4];
        t[4] = old;
    }
}
const BlockModel *block_resolve(const BlockModels *set, BlockId id, uint16_t state, BlockModel *tmp) {
    const BlockModel *source = block_models_get(set, id);
    Shape shape = block_info(id).shape;
    bool opened = state & ST_OPEN, powered = state & ST_POWER, upper = state & ST_UPPER;
    int face = state & ST_FACE;
    if (source && source->custom) {
        if (!face || source->kind != BLOCK_MODEL_BOXES) return source;
        *tmp = *source;
        for (int i = 0; i < tmp->box_count; i++) turn_box(&tmp->boxes[i], face);
        return tmp;
    }
    if (shape == SH_CUBE && id != BLOCK_LANTERN && id != BLOCK_PISTON && id != BLOCK_STICKY_PISTON &&
        id != BLOCK_LAMP)
        return source;
    reset_model(tmp, id);
    if (shape == SH_LOG) {
        if (block_is_log(id) && face) {
            int end = face == 1 ? 0 : 2;
            for (int f = 0; f < 6; f++) tmp->tile[f] = block_face_tile(id, f / 2 == end ? FACE_PY : FACE_PX);
        }
        return tmp;
    }
    if (shape == SH_CROP) {
        tmp->kind = BLOCK_MODEL_CROSS;
        tmp->cross_y1 = .25f + .25f * ((state / ST_DATA) & 3);
        if (id != BLOCK_ORCHARD && state / ST_DATA < 3) tmp->tile[FACE_PY] = TILE_FERN;
        return tmp;
    }
    tmp->kind = BLOCK_MODEL_BOXES;
#define BOX(x, y, z, w, h, d) part(tmp, x, y, z, w, h, d, -1)
#define ARTBOX(x, y, z, w, h, d, t) part(tmp, x, y, z, w, h, d, TILE_##t)
    if (id == BLOCK_LANTERN) {
        BOX(4, 1, 4, 8, 10, 8);
        ARTBOX(6, 11, 6, 4, 4, 4, STEEL);
        return tmp;
    }
    switch (shape) {
    case SH_SLAB: BOX(0, upper ? 8 : 0, 0, 16, 8, 16); break;
    case SH_STAIR:
        BOX(0, upper ? 8 : 0, 0, 16, 8, 16);
        BOX(0, upper ? 0 : 8, 0, 16, 8, 8);
        break;
    case SH_WALL:
        BOX(0, 0, 5, 16, 13, 6);
        BOX(5, 0, 4, 6, 16, 8);
        break;
    case SH_PILLAR:
        BOX(2, 2, 2, 12, 12, 12);
        BOX(0, 0, 0, 16, 2, 16);
        BOX(0, 14, 0, 16, 2, 16);
        break;
    case SH_BEAM: BOX(4, 4, 0, 8, 8, 16); break;
    case SH_ARCH:
        BOX(0, 0, 4, 3, 16, 8);
        BOX(13, 0, 4, 3, 16, 8);
        BOX(3, 13, 4, 10, 3, 8);
        BOX(3, 10, 4, 2, 3, 8);
        BOX(11, 10, 4, 2, 3, 8);
        break;
    case SH_RELIEF:
        BOX(0, 0, 1, 16, 16, 15);
        ARTBOX(3, 3, 0, 10, 10, 1, RUNE);
        break;
    case SH_BUTTON: BOX(5, 6, 14, 6, 4, powered ? 1 : 2); break;
    case SH_PLATE: BOX(1, 0, 1, 14, powered ? 1 : 2, 14); break;
    case SH_FENCE:
        BOX(6, 0, 6, 4, 16, 4);
        BOX(0, 4, 7, 16, 3, 2);
        BOX(0, 11, 7, 16, 3, 2);
        break;
    case SH_GATE:
        BOX(0, 0, 6, 2, 16, 4);
        BOX(14, 0, 6, 2, 16, 4);
        if (!opened) {
            BOX(2, 4, 7, 12, 3, 2);
            BOX(2, 11, 7, 12, 3, 2);
        }
        break;
    case SH_DOOR:
        if (opened) face = (face + 1) & 3;
        BOX(0, 0, 13, 16, 16, 3);
        if (!upper)
            ARTBOX(12, 11, 12, 2, 2, 1, GILT);
        else
            ARTBOX(4, 3, 12, 8, 9, 1, GLASS);
        break;
    case SH_BRIDGE:
    case SH_HATCH:
        if (opened)
            BOX(0, 0, 13, 16, 16, 3);
        else
            BOX(0, upper ? 13 : 0, 0, 16, 3, 16);
        break;
    case SH_CHAIR:
    case SH_TABLE:
    case SH_BED:
    case SH_STALL: {
        int height = shape == SH_TABLE ? 13 : shape == SH_STALL ? 7 : 6;
        for (int x = 1; x < 16; x += 11)
            for (int z = 1; z < 16; z += 11) ARTBOX(x, 0, z, 3, height, 3, PLANKS);
        BOX(0, height, 0, 16, 3, 16);
        if (shape == SH_CHAIR) BOX(0, 9, 14, 16, 7, 2);
        if (shape == SH_BED) ARTBOX(2, 9, 12, 12, 1, 4, WOOL);
        if (shape == SH_STALL) {
            ARTBOX(1, 10, 12, 2, 5, 2, PLANKS);
            ARTBOX(13, 10, 12, 2, 5, 2, PLANKS);
            BOX(0, 15, 0, 16, 1, 16);
        }
        break;
    }
    case SH_SHELF:
        BOX(0, 0, 14, 16, 16, 2);
        for (int i = 0; i < 16; i += 7) BOX(0, i, 6, 16, 2, 8);
        break;
    case SH_WINDOW:
        BOX(0, 0, 6, 2, 16, 4);
        BOX(14, 0, 6, 2, 16, 4);
        BOX(2, 0, 6, 12, 2, 4);
        BOX(2, 14, 6, 12, 2, 4);
        BOX(7, 2, 7, 2, 12, 2);
        break;
    case SH_CANDLE:
        BOX(6, 0, 6, 4, 8, 4);
        ARTBOX(7, 8, 7, 2, 3, 2, LAVA);
        break;
    case SH_BANNER:
        ARTBOX(0, 14, 13, 16, 2, 2, PLANKS);
        BOX(2, 1, 14, 12, 13, 1);
        if (state >= ST_DATA) ARTBOX(5, 5, 13, 6, 6, 1, RUNE);
        break;
    case SH_CARPET: BOX(0, 0, 0, 16, 1, 16); break;
    case SH_PANE: BOX(0, 0, 7, 16, 16, 2); break;
    case SH_LADDER:
        BOX(2, 0, 14, 2, 16, 2);
        BOX(12, 0, 14, 2, 16, 2);
        for (int y = 1; y < 16; y += 4) BOX(4, y, 14, 8, 2, 2);
        break;
    case SH_CHAIN:
        BOX(7, 0, 7, 2, 16, 2);
        for (int i = 1; i < 16; i += 5) BOX(6, i, 6, 4, 2, 4);
        break;
    case SH_BARS:
        for (int i = 1; i < 16; i += 4) BOX(i, 0, 7, 2, 16, 2);
        BOX(0, 8, 6, 16, 1, 4);
        break;
    case SH_FRAME: BOX(1, 1, 14, 14, 14, 2); break;
    case SH_POT:
    case SH_CART:
    case SH_BOAT: {
        int a = shape == SH_POT ? 4 : 0, w = 16 - 2 * a;
        BOX(a, 0, a, w, 2, w);
        BOX(a, 2, a, w, 6, 2);
        BOX(a, 2, 14 - a, w, 6, 2);
        BOX(a, 2, a + 2, 2, 6, w - 4);
        BOX(14 - a, 2, a + 2, 2, 6, w - 4);
        if (id == BLOCK_FLOWER_POT && state >= ST_DATA) {
            ARTBOX(7, 2, 7, 2, 10, 2, LEAVES);
            ARTBOX(6, 12, 6, 4, 4, 4, WOOL_PINK);
        }
        break;
    }
    case SH_STATUE:
        BOX(2, 0, 2, 12, 2, 12);
        BOX(5, 2, 5, 6, 8, 6);
        BOX(4, 10, 4, 8, 6, 8);
        BOX(2, 6, 6, 12, 4, 4);
        break;
    case SH_SIGN:
        BOX(7, 0, 7, 2, 7, 2);
        BOX(0, 7, 7, 16, 9, 2);
        break;
    case SH_CHEST:
        BOX(1, 0, 1, 14, 13, 14);
        ARTBOX(7, 6, 0, 2, 3, 1, GILT);
        break;
    case SH_ANVIL:
        BOX(2, 0, 3, 12, 3, 10);
        BOX(5, 3, 5, 6, 7, 6);
        BOX(0, 10, 3, 16, 5, 10);
        break;
    case SH_GRIND:
    case SH_SAW:
        BOX(0, 0, 1, 16, 7, 14);
        ARTBOX(3, 7, 6, 10, 8, 4, GEAR);
        break;
    case SH_ALTAR:
        BOX(1, 0, 1, 14, 3, 14);
        BOX(4, 3, 4, 8, 7, 8);
        BOX(0, 10, 0, 16, 2, 16);
        ARTBOX(5, 12, 5, 6, 4, 6, CRYSTAL);
        break;
    case SH_BREWER:
        ARTBOX(1, 0, 1, 14, 2, 14, STONE);
        BOX(7, 2, 7, 2, 14, 2);
        BOX(2, 10, 7, 12, 2, 2);
        ARTBOX(2, 2, 6, 4, 6, 4, GLASS_CYAN);
        ARTBOX(10, 2, 6, 4, 6, 4, GLASS_PINK);
        break;
    case SH_FIRE:
        BOX(0, 0, 4, 16, 4, 4);
        BOX(0, 0, 10, 16, 4, 4);
        BOX(5, 4, 0, 4, 4, 16);
        ARTBOX(5, 8, 5, 6, 6, 6, LAVA);
        break;
    case SH_LEVER:
        BOX(3, 0, 4, 10, 3, 8);
        ARTBOX(7, 3, opened ? 4 : 9, 2, 9, 3, PLANKS);
        break;
    case SH_WIRE:
    case SH_RAIL: BOX(0, 0, 0, 16, 1, 16); break;
    case SH_LOGIC:
        BOX(0, 0, 0, 16, 2, 16);
        ARTBOX(6, 2, 1, 4, 3, 3, WOOL_RED);
        break;
    case SH_TRIP: BOX(0, 3, 7, 16, 1, 2); break;
    case SH_GEAR:
    case SH_WHEEL:
    case SH_MILL:
        BOX(6, 6, 0, 4, 4, 16);
        if (shape == SH_MILL) {
            BOX(0, 7, 6, 16, 2, 3);
            BOX(7, 0, 6, 2, 16, 3);
        } else {
            ARTBOX(1, 1, 6, 14, 14, 4, GEAR);
            BOX(0, 6, 6, 16, 4, 4);
            BOX(6, 0, 6, 4, 16, 4);
        }
        break;
    case SH_RAFT:
        for (int i = 0; i < 16; i += 4) ARTBOX(i, 0, 0, 4, 4, 16, LOG_SIDE);
        break;
    case SH_HOPPER:
        BOX(0, 10, 0, 16, 6, 16);
        BOX(3, 5, 3, 10, 5, 10);
        BOX(6, 0, 6, 4, 5, 4);
        break;
    case SH_PIPE:
        BOX(5, 5, 0, 6, 6, 16);
        BOX(4, 4, 0, 8, 8, 2);
        BOX(4, 4, 14, 8, 8, 2);
        break;
    default: return source;
    }
    for (int i = 0; i < tmp->box_count; i++) turn_box(&tmp->boxes[i], face);
    return tmp;
}
