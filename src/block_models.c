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
