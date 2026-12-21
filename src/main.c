#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "raylib.h"
#include "rlgl.h"

#include "assets.h"
#include "entity.h"
#include "hud.h"
#include "player.h"
#include "world.h"

static const Color SKY_TOP = { 70, 134, 222, 255 };
static const Color SKY_HORIZON = { 170, 210, 242, 255 };

static void print_usage(const char *prog) {
    printf("WildLands (prototype)\n");
    printf("Usage: %s [options]\n", prog);
    printf("  --seed N            world seed (default: current time)\n");
    printf("  --frames N          run N frames then exit (testing)\n");
    printf("  --screenshot PATH   save a screenshot while running (testing)\n");
    printf("  --pos X,Y,Z         override the initial player position (testing)\n");
    printf("  --look YAW,PITCH    override the initial view in degrees (testing)\n");
    printf("  --fly               start in flying mode (testing)\n");
    printf("  --spin DEG_PER_SEC  continuously rotate the view (testing)\n");
    printf("  --help              show this help\n");
    printf("\n");
    printf("Assets are loaded at runtime from the 'assets' folder next to the\n");
    printf("executable (for example build/bin/assets). You can override the folder\n");
    printf("with the WILDLANDS_ASSETS environment variable.\n");
}

static void show_assets_error(const char *err) {
    while (!WindowShouldClose()) {
        BeginDrawing();
        ClearBackground((Color){ 22, 24, 32, 255 });
        DrawText("WildLands could not load its assets", 40, 40, 28, (Color){ 255, 130, 130, 255 });
        int y = 96;
        int len = (int)strlen(err);
        char line[128];
        int pos = 0;
        while (pos < len && y < GetScreenHeight() - 80) {
            int chunk = len - pos;
            if (chunk > 108) chunk = 108;
            /* try to break on a space for nicer wrapping */
            if (pos + chunk < len) {
                int cut = chunk;
                while (cut > 20 && err[pos + cut] != ' ') cut--;
                if (err[pos + cut] == ' ') chunk = cut;
            }
            if (chunk >= (int)sizeof(line)) chunk = (int)sizeof(line) - 1;
            memcpy(line, err + pos, (size_t)chunk);
            line[chunk] = '\0';
            DrawText(line, 40, y, 18, RAYWHITE);
            y += 26;
            pos += chunk;
            while (pos < len && err[pos] == ' ') pos++;
        }
        DrawText("Press Esc or close the window.", 40, GetScreenHeight() - 56, 18, (Color){ 180, 190, 205, 255 });
        EndDrawing();
        if (IsKeyPressed(KEY_ESCAPE)) break;
    }
    CloseWindow();
}

int main(int argc, char **argv) {
    uint32_t seed = (uint32_t)time(NULL);
    int max_frames = 0;
    const char *shot_path = NULL;
    bool pos_override = false;
    float pos_x = 0.0f, pos_y = 0.0f, pos_z = 0.0f;
    bool look_override = false;
    float look_yaw = 0.0f, look_pitch = 0.0f;
    bool fly_start = false;
    float spin_dps = 0.0f;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            seed = (uint32_t)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            max_frames = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            shot_path = argv[++i];
        } else if (strcmp(argv[i], "--pos") == 0 && i + 1 < argc) {
            if (sscanf(argv[++i], "%f,%f,%f", &pos_x, &pos_y, &pos_z) == 3) pos_override = true;
        } else if (strcmp(argv[i], "--look") == 0 && i + 1 < argc) {
            if (sscanf(argv[++i], "%f,%f", &look_yaw, &look_pitch) == 2) look_override = true;
        } else if (strcmp(argv[i], "--fly") == 0) {
            fly_start = true;
        } else if (strcmp(argv[i], "--spin") == 0 && i + 1 < argc) {
            spin_dps = (float)atof(argv[++i]);
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        }
    }
    if (seed == 0) seed = 0x51ed270bu;

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(1280, 720, "WildLands");
    if (!IsWindowReady()) {
        fprintf(stderr, "WildLands: failed to create a window\n");
        return 1;
    }
    SetWindowMinSize(800, 500);
    SetExitKey(KEY_NULL);
    SetTargetFPS(120);

    Assets assets;
    char err[1024];
    if (!assets_load(&assets, argv[0], err, sizeof(err))) {
        fprintf(stderr, "WildLands: %s\n", err);
        show_assets_error(err);
        return 1;
    }

    World world;
    world_init(&world, seed, assets.atlas);

    float spawn_x = 0.0f, spawn_y = 40.0f, spawn_z = 0.0f;
    world_prepare_spawn(&world, &spawn_x, &spawn_y, &spawn_z);

    Player player;
    player_init(&player, spawn_x, spawn_y, spawn_z);
    if (pos_override) {
        player.pos.x = pos_x;
        player.pos.y = pos_y;
        player.pos.z = pos_z;
    }
    if (look_override) {
        player.yaw = look_yaw * DEG2RAD;
        player.pitch = look_pitch * DEG2RAD;
    }
    if (fly_start) player.flying = true;

    if (getenv("WILDLANDS_DEBUG")) {
        fprintf(stderr, "WildLands: seed=%u assets=%s spawn=(%.1f, %.1f, %.1f) chunks=%d\n",
                seed, assets.root, spawn_x, spawn_y, spawn_z, world.chunk_count);
    }

    Critters critters;
    critters_init(&critters, &assets);
    critters.rng = seed * 2654435761u ^ 0x9e3779b9u;
    if (critters.rng == 0) critters.rng = 1;
    critters_spawn_initial(&critters, &world, player.pos);

    DisableCursor();

    bool paused = false;
    int frame = 0;
    int shot_frame = -1;
    if (shot_path) {
        shot_frame = max_frames > 0 ? (max_frames > 30 ? max_frames - 20 : max_frames / 2) : 90;
    }

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        if (dt > 0.1f) dt = 0.1f;

        if (IsKeyPressed(KEY_ESCAPE)) {
            paused = !paused;
            if (paused) EnableCursor();
            else DisableCursor();
        }

        player_update(&player, &world, dt, !paused);

        if (paused && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            paused = false;
            DisableCursor();
        }

        if (!paused && spin_dps != 0.0f) player.yaw += spin_dps * DEG2RAD * dt;

        world_update(&world, player.pos.x, player.pos.z);
        critters_update(&critters, &world, player.pos, dt);

        Camera3D camera = player_camera(&player);
        int w = GetScreenWidth();
        int h = GetScreenHeight();

        BeginDrawing();
        /* ClearBackground also clears the depth buffer; the 2D sky gradient below only
         * touches color, so without this the 3D world is depth-tested against stale data. */
        ClearBackground(SKY_HORIZON);
        DrawRectangleGradientV(0, 0, w, h, SKY_TOP, SKY_HORIZON);

        BeginMode3D(camera);
        world_render_opaque(&world);
        critters_render(&critters);
        world_render_water(&world);
        player_render_target(&player);
        EndMode3D();

        hud_draw(&player, &assets, paused, GetFPS());

        if (shot_path && frame == shot_frame) {
            rlDrawRenderBatchActive();
            TakeScreenshot(shot_path);
        }
        EndDrawing();

        frame++;
        if (max_frames > 0 && frame >= max_frames) break;
    }

    EnableCursor();
    critters_shutdown(&critters);
    world_shutdown(&world);
    assets_unload(&assets);
    CloseWindow();
    return 0;
}
