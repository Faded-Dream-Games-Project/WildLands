#include <stdio.h>
#include "render.h"
#include "visibility.h"
#include "horizon.h"
#include "rlgl.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// The array and the scene copy use units outside raylib's material slots.
// Keep the original atlas for the HUD, drops and the fallback sampling path.
enum { ARRAY_TARGET = 0x8c1a, ARRAY_UNIT = 10, COPY_UNIT = 11 };
static struct {
    char root[1024];
    unsigned tiles;
    void (*bind)(unsigned, unsigned);
    void (*copy)(unsigned, int, int, int, int, int, int, int);
    RenderTexture2D target;
    Texture2D copyTexture;
    Shader post;
    bool active, wet;
} gpu;

static void load_array(Texture2D atlas) {
    void (*generate)(int, unsigned *) = rlGetProcAddress("glGenTextures");
    void (*upload)(unsigned, int, int, int, int, int, int, unsigned, unsigned, const void *) =
        rlGetProcAddress("glTexImage3D");
    void (*param)(unsigned, unsigned, int) = rlGetProcAddress("glTexParameteri");
    gpu.bind = rlGetProcAddress("glBindTexture");
    gpu.copy = rlGetProcAddress("glCopyTexSubImage2D");
    if (!generate || !upload || !param || !gpu.bind || atlas.width != TILE_PX * ATLAS_COLS ||
        atlas.height != TILE_PX * ATLAS_ROWS)
        return;
    Image image = LoadImageFromTexture(atlas);
    if (!image.data) return;
    ImageFormat(&image, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    Color *pixels = malloc((size_t)image.width * image.height * sizeof(Color));
    if (pixels) {
        for (int tile = 0; tile < ATLAS_ROWS * ATLAS_COLS; tile++)
            for (int y = 0; y < TILE_PX; y++) {
                int src = (tile / ATLAS_COLS * TILE_PX + y) * image.width + tile % ATLAS_COLS * TILE_PX;
                memcpy(pixels + (tile * TILE_PX + y) * TILE_PX, (Color *)image.data + src,
                       TILE_PX * sizeof(Color));
            }
        generate(1, &gpu.tiles);
        gpu.bind(ARRAY_TARGET, gpu.tiles);
        upload(ARRAY_TARGET, 0, 0x8058, TILE_PX, TILE_PX, ATLAS_COLS * ATLAS_ROWS, 0, 0x1908, 0x1401, pixels);
        param(ARRAY_TARGET, 0x2801, 0x2600);
        param(ARRAY_TARGET, 0x2800, 0x2600);
        gpu.bind(ARRAY_TARGET, 0);
        free(pixels);
    }
    UnloadImage(image);
}

void render_init(const char *root, Texture2D atlas) {
    snprintf(gpu.root, sizeof gpu.root, "%s", root);
    gpu.post = LoadShader(NULL, TextFormat("%s/shaders/post.fs", root));
    load_array(atlas);
}

static void release_buffers(void) {
    if (gpu.target.id) UnloadRenderTexture(gpu.target);
    if (gpu.copyTexture.id) UnloadTexture(gpu.copyTexture);
    gpu.target = (RenderTexture2D){ 0 };
    gpu.copyTexture = (Texture2D){ 0 };
}
void render_close(void) {
    release_buffers();
    if (gpu.tiles) rlUnloadTexture(gpu.tiles);
    if (gpu.post.id) UnloadShader(gpu.post);
    memset(&gpu, 0, sizeof gpu);
}
static void integer(Shader s, const char *name, int v) {
    SetShaderValue(s, GetShaderLocation(s, name), &v, SHADER_UNIFORM_INT);
}
Material render_material(Texture2D atlas, int pass) {
    Material m = LoadMaterialDefault();
    Shader s =
        LoadShader(TextFormat("%s/shaders/voxel.vs", gpu.root), TextFormat("%s/shaders/voxel.fs", gpu.root));
    m.maps[MATERIAL_MAP_DIFFUSE].texture = atlas;
    if (s.id == rlGetShaderIdDefault() || !s.locs) return m;
    m.shader = s;
    s.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocation(s, "matModel");
    integer(s, "passId", pass);
    integer(s, "arrayReady", gpu.tiles != 0);
    integer(s, "tiles", ARRAY_UNIT);
    integer(s, "scene", COPY_UNIT);
    integer(s, "lavaTile", TILE_LAVA);
    return m;
}

void render_begin(int width, int height) {
    gpu.active = false;
    if (width < 1 || height < 1) return;
    if (width != gpu.target.texture.width || height != gpu.target.texture.height) {
        release_buffers();
        gpu.target = LoadRenderTexture(width, height);
        if (gpu.copy) {
            Image blank = GenImageColor(width, height, BLACK);
            gpu.copyTexture = LoadTextureFromImage(blank);
            UnloadImage(blank);
            SetTextureFilter(gpu.copyTexture, TEXTURE_FILTER_BILINEAR);
        }
    }
    gpu.active = IsRenderTextureValid(gpu.target);
    if (gpu.active) BeginTextureMode(gpu.target);
}

void render_prepare(World *w, const Sky *sky, const Weather *wx, Camera3D cam, int width, int height) {
    visibility_update(w, cam, (float)width / fmaxf(1, height));
    Vector3 pos = cam.position;
    gpu.wet = block_has_water(world_block(w, floorf(pos.x), floorf(pos.y), floorf(pos.z)));
    if (gpu.tiles) {
        rlActiveTextureSlot(ARRAY_UNIT);
        gpu.bind(ARRAY_TARGET, gpu.tiles);
        rlActiveTextureSlot(0);
    }
    Vector2 origin = { (w->origin.x % 256) * 16, (w->origin.z % 256) * 16 };
    Vector2 resolution = gpu.active && gpu.copyTexture.id ? (Vector2){ width, height } : (Vector2){ 0 };
    Vector4 air = { sky->seconds, w->night_vision ? 1 : sky_daylight(sky), wx->wind, sky->cloudiness };
    if (sky->realm == HOLLOW) air.y = .14f;
    if (sky->realm == BEYOND) air.y = .46f;
    Vector4 effects = { sky->flash, wx->mist, gpu.wet, sky->clouds_on };
    Color fog = sky_fog_color(sky);
    Vector3 tint = { fog.r / 255.f, fog.g / 255.f, fog.b / 255.f };
    Vector3 ambient = { .075f, .075f, .075f };
    if (sky->realm == HOLLOW) {
        ambient = (Vector3){ .45f, .28f, .33f };
        tint = (Vector3){ .25f, .04f, .02f };
        effects.y = .016f;
    }
    if (w->horizon && w->horizon->uploaded) {
        unsigned char day = (unsigned char)(50 + 205 * air.y * (1 - .5f * sky->cloudiness));
        w->horizon->material.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ day, day, day, 255 };
    }
    Material *passes[] = { &w->opaque_material, &w->cutout_material, &w->emissive_material,
                           &w->transparent_material, &w->water_material };
    for (int i = 0; i < 5; i++) {
        Shader s = passes[i]->shader;
        if (s.id == rlGetShaderIdDefault()) continue;
#define SET(name, value, type) SetShaderValue(s, GetShaderLocation(s, name), &value, SHADER_UNIFORM_##type)
        SET("origin", origin, VEC2);
        SET("viewport", resolution, VEC2);
        SET("eye", pos, VEC3);
        SET("air", air, VEC4);
        SET("effects", effects, VEC4);
        SET("fogColor", tint, VEC3);
        SET("ambient", ambient, VEC3);
#undef SET
    }
}

void render_capture(void) {
    if (!gpu.active || !gpu.copyTexture.id) return;
    rlDrawRenderBatchActive();
    rlActiveTextureSlot(COPY_UNIT);
    rlEnableTexture(gpu.copyTexture.id);
    gpu.copy(0x0de1, 0, 0, 0, 0, 0, gpu.target.texture.width, gpu.target.texture.height);
    rlActiveTextureSlot(0);
}
void render_end(const Sky *sky, float hurt) {
    if (!gpu.active) return;
    EndTextureMode();
    gpu.active = false;
    Texture2D tex = gpu.target.texture;
    Vector4 frame = { sky->seconds, gpu.wet, fminf(1, hurt * 4), sky_daylight(sky) };
    SetShaderValue(gpu.post, GetShaderLocation(gpu.post, "frame"), &frame, SHADER_UNIFORM_VEC4);
    BeginShaderMode(gpu.post);
    DrawTextureRec(tex, (Rectangle){ 0, 0, tex.width, -tex.height }, (Vector2){ 0 }, WHITE);
    EndShaderMode();
}
