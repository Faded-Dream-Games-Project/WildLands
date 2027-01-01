#include "world.h"

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "blocks.h"
#include "noise.h"
#include "raymath.h"
#include "rlgl.h"
#include "settings.h"

#include "horizon.h"
#include "simulation.h"
#include "mesher.h"
#include "fluids.h"
#include "visibility.h"
#include "ecology.h"
#include <pthread.h>

#include "render.h"

/* Materials in this game point at textures owned by Assets. UnloadMaterial() would
 * also unload those textures, so detach them first (switching worlds reuses them). */
static void unload_material_keep_textures(Material *mat) {
    if (!mat->maps) return;
    if (mat->maps[MATERIAL_MAP_DIFFUSE].texture.id != 0) {
        mat->maps[MATERIAL_MAP_DIFFUSE].texture.id = rlGetTextureIdDefault();
    }
    UnloadMaterial(*mat);
    memset(mat, 0, sizeof(*mat));
}

static Coord offset_key(Coord c, int64_t x, int64_t y, int64_t z) {
    return (Coord){ c.x + x, c.y + y, c.z + z };
}

Chunk *world_chunk(const World *w, Coord key) {
    if (!w->capacity) return NULL;
    Chunk *c = w->buckets[coord_hash(key) & (w->capacity - 1)];
    for (; c; c = c->next_hash)
        if (coord_equal(c->key, key)) return c;
    return NULL;
}
static bool grow(World *w) {
    size_t cap = w->capacity ? 2 * w->capacity : 128;
    Chunk **buckets = calloc(cap, sizeof *buckets);
    if (!buckets) return false;
    Chunk **chunks = realloc(w->chunks, cap * sizeof *chunks);
    if (!chunks) {
        free(buckets);
        return false;
    }
    for (int i = 0; i < w->chunk_count; i++) {
        Chunk *c = chunks[i];
        size_t slot = coord_hash(c->key) & (cap - 1);
        c->next_hash = buckets[slot];
        buckets[slot] = c;
    }
    free(w->buckets);
    w->buckets = buckets;
    w->chunks = chunks;
    w->capacity = cap;
    return true;
}
void world_invalidate(World *w, Coord key) {
    Chunk *changed = world_chunk(w, key);
    if (changed) visibility_links(changed);
    for (int y = -1; y <= 1; y++)
        for (int z = -1; z <= 1; z++)
            for (int x = -1; x <= 1; x++) {
                Chunk *c = world_chunk(w, offset_key(key, x, y, z));
                if (c && !c->generating) {
                    c->revision = ++w->serial;
                    c->dirty = true;
                }
            }
}
static void remove_chunk(World *w, int index) {
    Chunk *c = w->chunks[index];
    Chunk **p = &w->buckets[coord_hash(c->key) & (w->capacity - 1)];
    while (*p != c) p = &(*p)->next_hash;
    *p = c->next_hash;
    w->chunks[index] = w->chunks[--w->chunk_count];
    w->resident_bytes -= c->bytes;
    mesh_release(c);
    chunk_blocks_free(&c->blocks);
    free(c);
}
static double distance_sq(Coord a, Coord b) {
    double x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return x * x + y * y + z * z;
}
static bool reserve(World *w, Coord center, Coord key, size_t extra) {
    if (extra > w->byte_limit) return false;
    while (w->resident_bytes > w->byte_limit - extra) {
        int victim = -1;
        double far = distance_sq(center, key);
        for (int i = 0; i < w->chunk_count; i++) {
            Chunk *c = w->chunks[i];
            double d = distance_sq(center, c->key);
            if (d > far && !c->generating) {
                victim = i;
                far = d;
            }
        }
        if (victim < 0) return false;
        remove_chunk(w, victim);
    }
    return true;
}
static Chunk *add_chunk(World *w, Coord center, Coord key) {
    /* Reserve the largest palette fallback and optional state up front.
       No allocation in a player edit can exceed this reservation. */
    size_t bytes = sizeof(Chunk) + CHUNK_VOLUME * (sizeof(BlockId) + sizeof(uint16_t)) + 4 * sizeof(Chunk *);
    if (!reserve(w, center, key, bytes)) return NULL;
    if ((size_t)w->chunk_count == w->capacity && !grow(w)) return NULL;
    Chunk *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->key = key;
    c->generating = true;
    c->revision = ++w->serial;
    c->bytes = bytes;
    size_t slot = coord_hash(key) & (w->capacity - 1);
    c->next_hash = w->buckets[slot];
    w->buckets[slot] = c;
    w->chunks[w->chunk_count++] = c;
    w->resident_bytes += bytes;
    return c;
}

/* Index edits by cube. Each link stores index+1 so zero terminates a chain. */
static bool grow_edits(World *w) {
    if (w->edit_cap > INT_MAX / 2) return false;
    int cap = w->edit_cap ? 2 * w->edit_cap : 64;
    int *heads = calloc(cap, sizeof *heads), *links = malloc(cap * sizeof *links);
    if (!heads || !links) {
        free(heads);
        free(links);
        return false;
    }
    BlockEdit *edits = realloc(w->edits, cap * sizeof *edits);
    if (!edits) {
        free(heads);
        free(links);
        return false;
    }
    for (int i = 0; i < w->edit_count; i++) {
        BlockEdit e = edits[i];
        int slot = coord_hash(chunk_of(e.x, e.y, e.z)) & (cap - 1);
        links[i] = heads[slot];
        heads[slot] = i + 1;
    }
    free(w->edit_heads);
    free(w->edit_next);
    w->edits = edits;
    w->edit_heads = heads;
    w->edit_next = links;
    w->edit_cap = cap;
    return true;
}
static int edit_head(const World *w, Coord key) {
    return w->edit_cap ? w->edit_heads[coord_hash(key) & (w->edit_cap - 1)] : 0;
}
static int edit_find(const World *w, int64_t x, int64_t y, int64_t z) {
    for (int p = edit_head(w, chunk_of(x, y, z)); p; p = w->edit_next[p - 1]) {
        BlockEdit *e = &w->edits[p - 1];
        if (e->x == x && e->y == y && e->z == z) return p - 1;
    }
    return -1;
}
bool world_edit(World *w, BlockEdit edit) {
    if (w->region_error || !world_coordinate(edit.x) || !world_coordinate(edit.y) ||
        !world_coordinate(edit.z))
        return false;
    Coord key = chunk_of(edit.x, edit.y, edit.z);
    int i = edit_find(w, edit.x, edit.y, edit.z);
    if (i < 0 && w->edit_count == w->edit_cap && !grow_edits(w)) return false;
    Chunk *c = world_chunk(w, key);
    if (c && !c->generating) {
        int index = chunk_index(edit.x, edit.y, edit.z);
        BlockId old = chunk_get(&c->blocks, index);
        uint16_t state = c->blocks.states ? c->blocks.states[index] : 0;
        if (!chunk_set_state(&c->blocks, index, edit.id, edit.state)) return false;
        if (old == edit.id && block_device(old) &&
            block_bright(old, state) == block_bright(old, edit.state)) {
            c->revision = ++w->serial;
            c->dirty = true;
        } else {
            world_invalidate(w, key);
            Coord pos = { edit.x, edit.y, edit.z };
            fluids_wake(w, pos);
            for (int d = -1; d <= 1; d += 2) {
                fluids_wake(w, offset_key(pos, d, 0, 0));
                fluids_wake(w, offset_key(pos, 0, d, 0));
                fluids_wake(w, offset_key(pos, 0, 0, d));
            }
        }
    }
    if (i < 0) {
        i = w->edit_count++;
        int slot = coord_hash(key) & (w->edit_cap - 1);
        w->edit_next[i] = w->edit_heads[slot];
        w->edit_heads[slot] = i + 1;
    }
    w->edits[i] = edit;
    return true;
}
bool world_set_edits(World *w, const BlockEdit *edits, int count) {
    for (int i = 0; i < count; i++)
        if (!world_edit(w, edits[i])) return false;
    return true;
}
const BlockEdit *world_edits(const World *w, int *count) {
    if (count) *count = w->edit_count;
    return w->edits;
}
BlockEdit *world_edit_list(World *w, int *count) {
    if (count) *count = w->edit_count;
    return w->edits;
}
static void install_blocks(World *w, Chunk *c, ChunkBlocks *blocks) {
    c->blocks = *blocks;
    *blocks = (ChunkBlocks){ 0 };
    for (int p = edit_head(w, c->key); p; p = w->edit_next[p - 1]) {
        BlockEdit e = w->edits[p - 1];
        if (coord_equal(chunk_of(e.x, e.y, e.z), c->key))
            if (!chunk_set_state(&c->blocks, chunk_index(e.x, e.y, e.z), e.id, e.state))
                w->region_error = true;
    }
    c->generating = false;
    world_invalidate(w, c->key);
}
BlockId world_get(const World *w, int64_t x, int64_t y, int64_t z, uint16_t *state) {
    Chunk *c = world_chunk(w, chunk_of(x, y, z));
    if (c && !c->generating) {
        int i = chunk_index(x, y, z);
        if (state) *state = c->blocks.states ? c->blocks.states[i] : 0;
        return chunk_get(&c->blocks, i);
    }
    int i = edit_find(w, x, y, z);
    if (state) *state = i < 0 ? 0 : w->edits[i].state;
    return i < 0 ? BLOCK_AIR : w->edits[i].id;
}
BlockId world_block(const World *w, int x, int y, int z) {
    return world_get(w, w->origin.x * 16 + x, w->origin.y * 16 + y, w->origin.z * 16 + z, NULL);
}
bool world_loaded(const World *w, int x, int y, int z) {
    Coord k = chunk_of(x, y, z);
    Chunk *c = world_chunk(w, offset_key(w->origin, k.x, k.y, k.z));
    return c && !c->generating;
}
bool world_set_block(World *w, int x, int y, int z, BlockId id) {
    return world_edit(w,
                      (BlockEdit){ w->origin.x * 16 + x, w->origin.y * 16 + y, w->origin.z * 16 + z, id, 0 });
}
int world_top_solid_y(const World *w, int x, int z) {
    int64_t wx = w->origin.x * 16 + x, wz = w->origin.z * 16 + z;
    Realm realm = w->classic ? SURFACE : realm_at(w->origin.y * 16);
    int64_t top = (realm == SURFACE ? terrain_height(w, wx, wz) : realm_ground(w->seed, wx, wz, realm)) -
                  w->origin.y * 16;
    if (top < -160 || top > 160) return INT_MIN;
    for (int y = (int)top + 12; y >= top - 12; y--) {
        if (block_is_solid(world_block(w, x, y, z))) return y;
    }
    return INT_MIN;
}
// A save must have a representable chunk origin, even at the last
// coordinate. Only clamp motion that would cross that limit.
static float rebase_axis(int64_t *origin, float *position) {
    const int64_t limit = WORLD_LIMIT / CHUNK_SIZE;
    int64_t old = *origin;
    int64_t next = old + floor_div((int64_t)floorf(*position), CHUNK_SIZE);
    *origin = next >= limit ? limit - 1 : next < -limit ? -limit : next;
    float shift = (*origin - old) * CHUNK_SIZE;
    *position = next >= limit ? CHUNK_SIZE - .01f : next < -limit ? 0 : *position - shift;
    return shift;
}
Vector3 world_rebase(World *w, Vector3 *position) {
    return (Vector3){ rebase_axis(&w->origin.x, &position->x), rebase_axis(&w->origin.y, &position->y),
                      rebase_axis(&w->origin.z, &position->z) };
}
/* Only the main thread touches the chunk map and GL. Revision numbers
   distinguish stale completions, including a key evicted and loaded again. */
enum { WORKERS = 3, IN_FLIGHT = 12 };
typedef enum JobType { GENERATE, MESH, DISTANT } JobType;
typedef struct Job {
    JobType type;
    Coord key;
    uint64_t revision;
    MeshWork *mesh;
    ChunkBlocks blocks;
    Horizon *horizon;
    uint32_t seed;
    bool legacy, region_error, classic, seasons;
    int season;
    const struct RegionIndex *regions;
    struct Job *next;
} Job;
typedef struct Stream {
    pthread_mutex_t lock;
    pthread_cond_t wake;
    pthread_t workers[WORKERS];
    Job *first, *last, *done;
    int threads, pending;
    bool stop, distant_pending;
} Stream;

static void execute_job(Job *job) {
    World terrain = { .seed = job->seed,
                      .legacy_terrain = job->legacy,
                      .classic = job->classic,
                      .seasons = job->seasons,
                      .season = job->season };
    if (job->type == MESH)
        mesh_build(job->mesh);
    else if (job->type == DISTANT)
        job->horizon = horizon_build(&terrain, job->key);
    else {
        Chunk c = { .key = job->key };
        terrain_generate(&terrain, &c);
        job->region_error = !save_apply_chunk(job->regions, c.key, &c.blocks);
        job->blocks = c.blocks;
    }
}
static void *worker(void *data) {
    Stream *s = data;
    pthread_mutex_lock(&s->lock);
    for (;;) {
        while (!s->stop && !s->first) pthread_cond_wait(&s->wake, &s->lock);
        if (s->stop) break;
        Job *job = s->first;
        s->first = job->next;
        if (!s->first) s->last = NULL;
        pthread_mutex_unlock(&s->lock);
        execute_job(job);
        pthread_mutex_lock(&s->lock);
        job->next = s->done;
        s->done = job;
        pthread_cond_broadcast(&s->wake);
    }
    pthread_mutex_unlock(&s->lock);
    return NULL;
}
static Stream *stream_start(void) {
    Stream *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    pthread_mutex_init(&s->lock, NULL);
    pthread_cond_init(&s->wake, NULL);
    while (s->threads < WORKERS && !pthread_create(&s->workers[s->threads], NULL, worker, s)) s->threads++;
    return s;
}
static void free_job(Job *job) {
    mesh_discard(job->mesh);
    chunk_blocks_free(&job->blocks);
    horizon_free(job->horizon);
    free(job);
}
static void stream_stop(Stream *s) {
    if (!s) return;
    pthread_mutex_lock(&s->lock);
    s->stop = true;
    pthread_cond_broadcast(&s->wake);
    pthread_mutex_unlock(&s->lock);
    for (int i = 0; i < s->threads; i++) pthread_join(s->workers[i], NULL);
    while (s->first) {
        Job *j = s->first;
        s->first = j->next;
        free_job(j);
    }
    while (s->done) {
        Job *j = s->done;
        s->done = j->next;
        free_job(j);
    }
    pthread_mutex_destroy(&s->lock);
    pthread_cond_destroy(&s->wake);
    free(s);
}

static bool hidden_rock(const World *w, Chunk *c) {
    if (c->blocks.indices || c->blocks.direct) return false;
    if (c->blocks.palette[0] == BLOCK_AIR) return true;
    if (!block_is_opaque(c->blocks.palette[0])) return false;
    for (int i = 0; i < 6; i++) {
        int d = (i & 1) ? 1 : -1;
        Chunk *n =
            world_chunk(w, offset_key(c->key, i / 2 == 0 ? d : 0, i / 2 == 1 ? d : 0, i / 2 == 2 ? d : 0));
        if (n && !n->generating &&
            (n->blocks.indices || n->blocks.direct || !block_is_opaque(n->blocks.palette[0])))
            return false;
    }
    return true;
}
static void schedule(World *w, Coord center, Coord key, JobType type) {
    Stream *s = w->stream;
    if (s->pending >= IN_FLIGHT) return;
    Job *job = calloc(1, sizeof *job);
    if (!job) return;
    job->type = type;
    job->key = key;
    job->seed = w->seed;
    job->legacy = w->legacy_terrain;
    job->classic = w->classic;
    job->seasons = w->seasons;
    job->season = w->season;
    job->regions = w->regions;
    if (type == DISTANT)
        s->distant_pending = true;
    else {
        Chunk *c = type == GENERATE ? add_chunk(w, center, key) : world_chunk(w, key);
        if (!c) {
            free(job);
            return;
        }
        job->revision = c->revision;
        if (type == MESH) {
            if (hidden_rock(w, c) || !IsWindowReady()) {
                mesh_release(c);
                w->resident_bytes -= c->mesh_bytes;
                c->bytes -= c->mesh_bytes;
                c->mesh_bytes = 0;
                c->dirty = false;
                free(job);
                return;
            }
            job->mesh = mesh_snapshot(w, key);
            if (!job->mesh) {
                free(job);
                return;
            }
            c->meshing = true;
            c->mesh_token = c->revision;
        }
    }
    s->pending++;
    if (!s->threads) {
        execute_job(job);
        job->next = s->done;
        s->done = job;
        return;
    }
    pthread_mutex_lock(&s->lock);
    if (s->last)
        s->last->next = job;
    else
        s->first = job;
    s->last = job;
    pthread_cond_signal(&s->wake);
    pthread_mutex_unlock(&s->lock);
}
static bool finish_one(World *w, Coord center, bool wait) {
    Stream *s = w->stream;
    if (!s->pending) return false;
    pthread_mutex_lock(&s->lock);
    while (wait && !s->done) pthread_cond_wait(&s->wake, &s->lock);
    Job *job = s->done;
    if (job) s->done = job->next;
    pthread_mutex_unlock(&s->lock);
    if (!job) return false;
    s->pending--;
    Chunk *c = world_chunk(w, job->key);
    if (job->type == DISTANT) {
        s->distant_pending = false;
        horizon_install(w, job->horizon);
        job->horizon = NULL;
    } else if (job->type == GENERATE) {
        if (c && c->revision == job->revision) {
            if (job->region_error) w->region_error = true;
            install_blocks(w, c, &job->blocks);
        }
    } else if (c && c->mesh_token == job->revision) {
        c->meshing = false;
        if (c->revision == job->revision) {
            size_t bytes = mesh_size(job->mesh);
            size_t extra = bytes > c->mesh_bytes ? bytes - c->mesh_bytes : 0;
            if (bytes != SIZE_MAX && reserve(w, center, c->key, extra)) {
                mesh_install(job->mesh, c);
                w->resident_bytes = w->resident_bytes - c->mesh_bytes + bytes;
                c->bytes = c->bytes - c->mesh_bytes + bytes;
                c->mesh_bytes = bytes;
                c->dirty = false;
            }
        }
    }
    free_job(job);
    return true;
}

static Coord player_key(const World *w, Vector3 p) {
    return offset_key(w->origin, floorf(p.x / 16), floorf(p.y / 16), floorf(p.z / 16));
}
void world_prepare_area(World *w, Vector3 position) {
    Coord center = player_key(w, position);
    if (!w->stream) return;
    while (finish_one(w, center, true)) {
    }
    for (int i = w->chunk_count - 1; i >= 0; i--) remove_chunk(w, i);
    simulation_update(w, center, 0);
    horizon_free(w->horizon);
    w->horizon = NULL;
    if (IsWindowReady() && llabs(center.y) < 200) schedule(w, center, center, DISTANT);
    /* Two barriers at entry only. Generate the halo before taking any
       snapshots so the first frame already has correctly joined faces. */
    for (int pass = 0; pass < 2; pass++) {
        for (int y = -2; y <= 2; y++)
            for (int z = -2; z <= 2; z++)
                for (int x = -2; x <= 2; x++) {
                    Coord key = offset_key(center, x, y, z);
                    if (w->stream->pending >= IN_FLIGHT) finish_one(w, center, true);
                    schedule(w, center, key, pass ? MESH : GENERATE);
                }
        while (finish_one(w, center, true)) {
        }
    }
}
typedef struct Candidate {
    Coord key;
    float score;
    JobType type;
} Candidate;
void world_update(World *w, Vector3 position, Vector3 look, Vector3 velocity, float dt) {
    double until = GetTime() + .003;
    Coord center = player_key(w, position);
    simulation_update(w, center, dt);
    if (dt > 0) fluids_update(w, position, dt);
    Stream *s = w->stream;
    if (!s) return;
    int r = world_load_radius(w);
    for (int i = w->chunk_count - 1; i >= 0; i--) {
        Coord k = w->chunks[i]->key;
        if (llabs(k.x - center.x) > r + 1 || llabs(k.y - center.y) > r + 1 || llabs(k.z - center.z) > r + 1) {
            remove_chunk(w, i);
            if (GetTime() >= until) return;
        }
    }
    for (int i = 0; i < IN_FLIGHT && GetTime() < until && finish_one(w, center, false); i++) {
    }
    if (s->pending >= IN_FLIGHT || GetTime() >= until) return;
    if (IsWindowReady() && llabs(center.y) < 200 && !s->distant_pending &&
        (!w->horizon || !coord_equal(center, w->horizon->center)))
        schedule(w, center, center, DISTANT);
    if (s->pending >= IN_FLIGHT) return;
    Candidate best[IN_FLIGHT];
    int count = 0;
    Vector3 bias = Vector3Add(Vector3Scale(Vector3Normalize(look), .75f),
                              Vector3Scale(Vector3ClampValue(velocity, 0, 24), .09f));
    for (int y = -r; y <= r; y++)
        for (int z = -r; z <= r; z++) {
            if (GetTime() >= until) return;
            for (int x = -r; x <= r; x++) {
                Coord key = offset_key(center, x, y, z);
                Chunk *c = world_chunk(w, key);
                if (c && (c->generating || c->meshing || !c->dirty)) continue;
                float d = x * x + z * z + y * y * 1.35f;
                float score = d - bias.x * x - bias.z * z - bias.y * y;
                /* Preload adjacent cubes before building light halos. Edits
                   to an existing visible mesh bypass this lookahead. */
                if (c && !c->mesh_bytes) score += 4 + 2 * sqrtf(d);
                if (d <= 3) score -= 16;
                if (count == IN_FLIGHT && score >= best[count - 1].score) continue;
                int k = count < IN_FLIGHT ? count++ : count - 1;
                while (k > 0 && score < best[k - 1].score) {
                    best[k] = best[k - 1];
                    k--;
                }
                best[k] = (Candidate){ key, score, c ? MESH : GENERATE };
            }
        }
    for (int i = 0; i < count && s->pending < IN_FLIGHT && GetTime() < until; i++)
        schedule(w, center, best[i].key, best[i].type);
}
void world_init(World *w, uint32_t seed, Texture2D atlas, const BlockModels *models) {
    memset(w, 0, sizeof(*w));
    w->seed = seed;
    w->load_radius = LOAD_RADIUS_DEFAULT;
    w->byte_limit = WORLD_CACHE_BYTES;
    w->stream = stream_start();
    if (!IsWindowReady()) return;
    rlSetClipPlanes(.05, 8192);
    if (!models) {
        static BlockModels fallback_models;
        static bool fallback_ready = false;
        if (!fallback_ready) {
            block_models_init(&fallback_models);
            fallback_ready = true;
        }
        models = &fallback_models;
    }
    w->models = models;
    w->opaque_material = render_material(atlas, 0);
    w->cutout_material = render_material(atlas, 1);
    w->emissive_material = render_material(atlas, 2);
    w->transparent_material = render_material(atlas, 3);
    w->water_material = render_material(atlas, 4);
}

void world_set_load_radius(World *w, int radius) {
    if (radius < SETTINGS_RENDER_MIN) radius = SETTINGS_RENDER_MIN;
    if (radius > SETTINGS_RENDER_MAX) radius = SETTINGS_RENDER_MAX;
    w->load_radius = radius;
    /* Next world_update() unloads chunks beyond the new radius. */
}

void world_shutdown(World *w) {
    stream_stop(w->stream);
    horizon_free(w->horizon);
    free(w->simulation);
    free(w->fluids);
    free(w->edit_heads);
    free(w->edit_next);
    for (int i = w->chunk_count - 1; i >= 0; i--) remove_chunk(w, i);
    unload_material_keep_textures(&w->opaque_material);
    unload_material_keep_textures(&w->cutout_material);
    unload_material_keep_textures(&w->emissive_material);
    unload_material_keep_textures(&w->transparent_material);
    unload_material_keep_textures(&w->water_material);
    free(w->buckets);
    free(w->visible_queue);
    free(w->chunks);
    free(w->edits);
    memset(w, 0, sizeof(*w));
}

static Matrix transform_for(const World *w, const Chunk *c) {
    return MatrixTranslate((c->key.x - w->origin.x) * 16, (c->key.y - w->origin.y) * 16,
                           (c->key.z - w->origin.z) * 16);
}
void world_render_opaque(const World *w) {
    horizon_draw(w);
    simulation_draw(w);
    for (int i = 0; i < w->chunk_count; i++) {
        const Chunk *c = w->chunks[i];
        if (c->visible && c->has_mesh) DrawMesh(c->mesh, w->opaque_material, transform_for(w, c));
    }
    /* Unlit full-bright pass for ember ore and torch crosses. */
    for (int i = 0; i < w->chunk_count; i++) {
        const Chunk *c = w->chunks[i];
        if (c->visible && c->has_emissive)
            DrawMesh(c->emissive_mesh, w->emissive_material, transform_for(w, c));
    }
    for (int i = 0; i < w->chunk_count; i++) {
        const Chunk *c = w->chunks[i];
        if (c->visible && c->has_cutout) DrawMesh(c->cutout_mesh, w->cutout_material, transform_for(w, c));
    }
}

void world_render_water(const World *w) {
    BeginBlendMode(BLEND_ALPHA);
    for (int i = 0; i < w->chunk_count; i++) {
        const Chunk *c = w->chunks[i];
        if (c->visible && c->has_water) DrawMesh(c->water_mesh, w->water_material, transform_for(w, c));
    }
    EndBlendMode();
}

void world_render_transparent(const World *w) {
    BeginBlendMode(BLEND_ALPHA);
    rlDisableDepthMask();
    for (int i = 0; i < w->chunk_count; i++) {
        const Chunk *c = w->chunks[i];
        if (c->visible && c->has_transparent)
            DrawMesh(c->transparent_mesh, w->transparent_material, transform_for(w, c));
    }
    rlEnableDepthMask();
    EndBlendMode();
}

/* ------------------------------------------------------------------------- */
/* Voxel ray casting (Amanatides & Woo)                                      */
/* ------------------------------------------------------------------------- */

// A cell can be partly empty. Intersect the actual parts to let rays
// continue through open doors, arches, railings and the space over a slab.
static bool hit_parts(const World *w, BlockRayHit *h, Ray ray, float reach) {
    const BlockModel *m;
    BlockModel tmp;
    m = block_resolve(w->models, h->block, h->state, &tmp);
    if (!m || m->kind != BLOCK_MODEL_BOXES) return true;
    bool found = false;
    for (int i = 0; i < m->box_count; i++) {
        const BlockModelBox *b = &m->boxes[i];
        BoundingBox box = { { h->x + b->from[0], h->y + b->from[1], h->z + b->from[2] },
                            { h->x + b->to[0], h->y + b->to[1], h->z + b->to[2] } };
        RayCollision r = GetRayCollisionBox(ray, box);
        if (!r.hit || r.distance < 0 || r.distance > reach) continue;
        found = true;
        h->distance = reach = r.distance;
        h->px = h->x + roundf(r.normal.x);
        h->py = h->y + roundf(r.normal.y);
        h->pz = h->z + roundf(r.normal.z);
    }
    return found;
}

bool world_raycast(const World *w, Vector3 origin, Vector3 dir, float max_dist, BlockRayHit *hit) {
    if (hit) memset(hit, 0, sizeof(*hit));
    float len = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (len < 1e-6f) return false;
    dir.x /= len;
    dir.y /= len;
    dir.z /= len;

    int x = (int)floorf(origin.x);
    int y = (int)floorf(origin.y);
    int z = (int)floorf(origin.z);

    int step_x = dir.x > 0.0f ? 1 : -1;
    int step_y = dir.y > 0.0f ? 1 : -1;
    int step_z = dir.z > 0.0f ? 1 : -1;

    float t_delta_x = dir.x != 0.0f ? fabsf(1.0f / dir.x) : INFINITY;
    float t_delta_y = dir.y != 0.0f ? fabsf(1.0f / dir.y) : INFINITY;
    float t_delta_z = dir.z != 0.0f ? fabsf(1.0f / dir.z) : INFINITY;

    float t_max_x = dir.x != 0.0f
                        ? (step_x > 0 ? ((float)(x + 1) - origin.x) : (origin.x - (float)x)) * t_delta_x
                        : INFINITY;
    float t_max_y = dir.y != 0.0f
                        ? (step_y > 0 ? ((float)(y + 1) - origin.y) : (origin.y - (float)y)) * t_delta_y
                        : INFINITY;
    float t_max_z = dir.z != 0.0f
                        ? (step_z > 0 ? ((float)(z + 1) - origin.z) : (origin.z - (float)z)) * t_delta_z
                        : INFINITY;

    int px = x, py = y, pz = z;
    float t = 0.0f;

    while (t <= max_dist) {
        BlockRayHit current = {
            .hit = true, .x = x, .y = y, .z = z, .px = px, .py = py, .pz = pz, .distance = t
        };
        current.block =
            world_get(w, w->origin.x * 16 + x, w->origin.y * 16 + y, w->origin.z * 16 + z, &current.state);
        if (block_is_targetable(current.block) && hit_parts(w, &current, (Ray){ origin, dir }, max_dist)) {
            if (hit) *hit = current;
            return true;
        }
        if (t_max_x < t_max_y && t_max_x < t_max_z) {
            px = x;
            py = y;
            pz = z;
            t = t_max_x;
            x += step_x;
            t_max_x += t_delta_x;
        } else if (t_max_y < t_max_z) {
            px = x;
            py = y;
            pz = z;
            t = t_max_y;
            y += step_y;
            t_max_y += t_delta_y;
        } else {
            px = x;
            py = y;
            pz = z;
            t = t_max_z;
            z += step_z;
            t_max_z += t_delta_z;
        }
    }
    return false;
}
