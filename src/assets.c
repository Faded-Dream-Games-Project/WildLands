#define _XOPEN_SOURCE 700

#include "assets.h"
#include "mods.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
    #define NOGDI /* raylib's Rectangle/LoadImage clash with the GDI names */
    #define NOUSER
    typedef struct tagMSG *LPMSG; /* NOUSER drops it, the OLE headers still want it */
    #include <windows.h>
#elif defined(__APPLE__)
    #include <mach-o/dyld.h>
#else
    #include <unistd.h>
#endif

static void set_err(char *err, size_t err_size, const char *fmt, ...) {
    if (!err || err_size == 0) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, err_size, fmt, ap);
    va_end(ap);
}

static bool resolve_exe_dir(char *out, size_t size, const char *argv0) {
    char buf[1024];
    bool have_path = false;

#if defined(_WIN32)
    DWORD n = GetModuleFileNameA(NULL, buf, (DWORD)sizeof(buf));
    if (n > 0 && n < sizeof(buf)) {
        buf[n] = '\0';
        have_path = true;
    }
#elif defined(__APPLE__)
    uint32_t sz = (uint32_t)sizeof(buf);
    if (_NSGetExecutablePath(buf, &sz) == 0) have_path = true;
#else
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        have_path = true;
    } else if (argv0 && argv0[0]) {
        if (realpath(argv0, buf) != NULL) have_path = true;
    }
#endif

    if (!have_path) {
        if (!argv0 || !argv0[0]) return false;
        if (snprintf(buf, sizeof(buf), "%s", argv0) >= (int)sizeof(buf)) return false;
    }

    char *slash = strrchr(buf, '/');
#if defined(_WIN32)
    char *bslash = strrchr(buf, '\\');
    if (bslash && (!slash || bslash > slash)) slash = bslash;
#endif
    if (slash) {
        if (slash == buf) slash[1] = '\0';
        else *slash = '\0';
    } else {
        snprintf(buf, sizeof(buf), ".");
    }

    if (snprintf(out, size, "%s", buf) >= (int)size) return false;
    return true;
}

static bool load_entity_texture(const char *root, const char *file, Texture2D *out,
                                char *err, size_t err_size) {
    char path[1400];
    snprintf(path, sizeof(path), "%s", mods_asset_under(root, "textures/entities/%s", file));
    if (!FileExists(path)) {
        set_err(err, err_size, "Missing asset: %s", path);
        return false;
    }
    *out = LoadTexture(path);
    if (out->id == 0) {
        set_err(err, err_size, "Failed to load texture: %s", path);
        return false;
    }
    SetTextureFilter(*out, TEXTURE_FILTER_POINT);
    return true;
}

bool assets_load(Assets *a, const char *argv0, char *err, size_t err_size) {
    memset(a, 0, sizeof(*a));

    if (!resolve_exe_dir(a->exe_dir, sizeof(a->exe_dir), argv0)) {
        snprintf(a->exe_dir, sizeof(a->exe_dir), ".");
    }

    /* Optional override for development: WILDLANDS_ASSETS=/path/to/assets */
    const char *override_dir = getenv("WILDLANDS_ASSETS");
    if (override_dir && override_dir[0]) {
        snprintf(a->root, sizeof(a->root), "%s", override_dir);
    } else {
        snprintf(a->root, sizeof(a->root), "%s/assets", a->exe_dir);
    }

    if (!DirectoryExists(a->root)) {
        set_err(err, err_size,
                "Assets folder not found at '%s'. Keep the 'assets' folder next to the executable "
                "(or set WILDLANDS_ASSETS to point to it).",
                a->root);
        return false;
    }

    /* Start with built-in models, then apply optional external data files.
     * A missing models folder or malformed file keeps the defaults so the
     * game stays playable with older or partial asset folders. */
    block_models_init(&a->block_models);
    {
        char models_dir[1400];
        snprintf(models_dir, sizeof(models_dir), "%s/models/blocks", a->root);
        if (DirectoryExists(models_dir)) {
            char model_err[1024];
            int custom = block_models_load_dir(&a->block_models, models_dir,
                                               model_err, sizeof(model_err));
            if (model_err[0] != '\0')
                TraceLog(LOG_WARNING, "Block model definitions: %s", model_err);
            TraceLog(LOG_INFO, "Block models: %d custom block definition(s) loaded", custom);
        }
    }

    /* Build the block atlas at runtime from individual PNG files. */
    Image atlas = GenImageColor(ATLAS_COLS * TILE_PX, ATLAS_ROWS * TILE_PX, BLANK);
    ImageFormat(&atlas, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);

    for (int tile = 0; tile < TILE_COUNT; tile++) {
        char path[1400];
        snprintf(path, sizeof(path), "%s", mods_asset_under(a->root, "textures/blocks/%s.png", tile_name(tile)));
        if (!FileExists(path)) {
            set_err(err, err_size, "Missing block texture: %s", path);
            UnloadImage(atlas);
            return false;
        }
        Image img = LoadImage(path);
        if (img.data == NULL) {
            set_err(err, err_size, "Failed to load block texture: %s", path);
            UnloadImage(atlas);
            return false;
        }
        if (img.width != TILE_PX || img.height != TILE_PX) {
            ImageResizeNN(&img, TILE_PX, TILE_PX);
        }
        ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);

        int col = tile % ATLAS_COLS;
        int row = tile / ATLAS_COLS;
        for (int y = 0; y < TILE_PX; y++) {
            unsigned char *dst = (unsigned char *)atlas.data +
                (((size_t)(row * TILE_PX + y) * (size_t)atlas.width) + (size_t)(col * TILE_PX)) * 4;
            const unsigned char *src = (const unsigned char *)img.data +
                (size_t)y * (size_t)TILE_PX * 4;
            memcpy(dst, src, (size_t)TILE_PX * 4);
        }
        UnloadImage(img);
    }

    a->atlas = LoadTextureFromImage(atlas);
    UnloadImage(atlas);
    if (a->atlas.id == 0) {
        set_err(err, err_size, "Failed to upload the block texture atlas.");
        return false;
    }
    SetTextureFilter(a->atlas, TEXTURE_FILTER_POINT);

    /* Build the item icon atlas from textures/items/<icon>.png. */
    Image item_atlas = GenImageColor(ITEM_ATLAS_COLS * TILE_PX, ITEM_ATLAS_ROWS * TILE_PX, BLANK);
    ImageFormat(&item_atlas, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    for (int icon = 1; icon < ITEM_ICON_COUNT; icon++) {
        char path[1400];
        snprintf(path, sizeof(path), "%s", mods_asset_under(a->root, "textures/items/%s.png", item_icon_name(icon)));
        if (!FileExists(path)) {
            set_err(err, err_size, "Missing item icon: %s", path);
            UnloadImage(item_atlas);
            assets_unload(a);
            return false;
        }
        Image img = LoadImage(path);
        if (img.data == NULL) {
            set_err(err, err_size, "Failed to load item icon: %s", path);
            UnloadImage(item_atlas);
            assets_unload(a);
            return false;
        }
        if (img.width != TILE_PX || img.height != TILE_PX) {
            ImageResizeNN(&img, TILE_PX, TILE_PX);
        }
        ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        int col = (icon - 1) % ITEM_ATLAS_COLS;
        int row = (icon - 1) / ITEM_ATLAS_COLS;
        for (int y = 0; y < TILE_PX; y++) {
            unsigned char *dst = (unsigned char *)item_atlas.data +
                (((size_t)(row * TILE_PX + y) * (size_t)item_atlas.width) + (size_t)(col * TILE_PX)) * 4;
            const unsigned char *src = (const unsigned char *)img.data +
                (size_t)y * (size_t)TILE_PX * 4;
            memcpy(dst, src, (size_t)TILE_PX * 4);
        }
        UnloadImage(img);
    }
    a->item_atlas = LoadTextureFromImage(item_atlas);
    UnloadImage(item_atlas);
    if (a->item_atlas.id == 0) {
        set_err(err, err_size, "Failed to upload the item icon atlas.");
        assets_unload(a);
        return false;
    }
    SetTextureFilter(a->item_atlas, TEXTURE_FILTER_POINT);

    if (!load_entity_texture(a->root, "critter_white.png", &a->critter_white, err, err_size)) {
        assets_unload(a);
        return false;
    }
    if (!load_entity_texture(a->root, "critter_pink.png", &a->critter_pink, err, err_size)) {
        assets_unload(a);
        return false;
    }

    /* HUD icon sheet (hearts, hunger, status effects). */
    char hud_path[1400];
    snprintf(hud_path, sizeof(hud_path), "%s", mods_asset_under(a->root, "textures/ui/hud.png"));
    if (!FileExists(hud_path)) {
        set_err(err, err_size, "Missing asset: %s", hud_path);
        assets_unload(a);
        return false;
    }
    Image hud = LoadImage(hud_path);
    if (!hud.data) {
        set_err(err, err_size, "Failed to load texture: %s", hud_path);
        assets_unload(a);
        return false;
    }
    a->hud = LoadTextureFromImage(hud);
    UnloadImage(hud);
    if (a->hud.id == 0) {
        set_err(err, err_size, "Failed to upload the HUD icon sheet.");
        assets_unload(a);
        return false;
    }
    SetTextureFilter(a->hud, TEXTURE_FILTER_POINT);

    /* Optional window icon, also loaded at runtime from assets/. */
    char icon_path[1400];
    snprintf(icon_path, sizeof(icon_path), "%s", mods_asset_under(a->root, "textures/ui/icon.png"));
    if (FileExists(icon_path)) {
        Image icon = LoadImage(icon_path);
        if (icon.data != NULL) {
            ImageFormat(&icon, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
            SetWindowIcon(icon);
            UnloadImage(icon);
        }
    }

    a->loaded = true;
    return true;
}

void assets_unload(Assets *a) {
    if (!a) return;
    if (a->atlas.id != 0) UnloadTexture(a->atlas);
    if (a->item_atlas.id != 0) UnloadTexture(a->item_atlas);
    if (a->critter_white.id != 0) UnloadTexture(a->critter_white);
    if (a->critter_pink.id != 0) UnloadTexture(a->critter_pink);
    if (a->hud.id != 0) UnloadTexture(a->hud);
    memset(a, 0, sizeof(*a));
}
