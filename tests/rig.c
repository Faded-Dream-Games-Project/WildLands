/* Rig (glTF model + animation) tests. Needs a display: they load the real
 * placeholder rigs from the assets folder passed as argv[1] and render. */
#include "rig.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "raymath.h"
#include "viewmodel.h"

static const RigStateDef STATES[] = {
    { "idle", true, 1, -1, .25f },   /* 0 */
    { "walk", true, 1, -1, .2f },    /* 1 */
    { "run", true, 1.5f, -1, .2f },  /* 2 */
    { "attack", false, 1, 0, .1f },  /* 3: back to idle when finished */
    { "hit", false, 1, 0, .05f },    /* 4 */
    { "die", false, 1, -1, .1f },    /* 5: stays down */
    { "missing_clip", false, 1, 0, .1f }, /* 6: not in the file */
    { NULL, false, 1, -1, 0 },
};
enum { IDLE, WALK, RUN, ATTACK, HIT, DIE, MISSING };

static void test_loading(const char *root) {
    char path[1024];
    snprintf(path, sizeof path, "%s/models/rigs/critter_white.glb", root);
    Rig rig;
    assert(rig_load(&rig, path, STATES));
    assert(rig.loaded && rig.anim_count == 6 && rig.clip_count == 6 && rig.model.skeleton.boneCount == 9);
    assert(!strcmp(rig.clips[0].name, "idle") && !strcmp(rig.clips[5].name, "die"));
    assert(fabsf(rig_clip_length(&rig, 0) - 2) < 1e-4f && fabsf(rig_clip_length(&rig, 1) - .8f) < 1e-4f);
    assert(fabsf(rig_clip_length(&rig, 3) - .6f) < 1e-4f && rig_clip_length(&rig, 99) == 0);
    assert(rig_clip_index(&rig, "walk") == 1 && rig_clip_index(&rig, "nope") == -1);
    assert(rig.state_count == 7 && rig.state_clip[IDLE] == 0 && rig.state_clip[DIE] == 5);
    /* A state whose clip is missing falls back to the first clip. */
    assert(rig.state_clip[MISSING] == 0);
    rig_unload(&rig);
    assert(!rig.loaded && rig.clip_count == 0);
    /* A missing file is reported, not fatal. */
    Rig bad;
    assert(!rig_load(&bad, "/nonexistent/rig.glb", STATES) && !bad.loaded);
}

static void test_playback(void) {
    Rig rig;
    memset(&rig, 0, sizeof rig);
    rig.clip_count = 6;
    /* Frame counts as raylib resamples them: seconds * 60 + 1. */
    const char *names[6] = { "idle", "walk", "run", "attack", "hit", "die" };
    const int frames[6] = { 121, 49, 31, 37, 25, 73 };
    for (int i = 0; i < 6; i++) {
        strcpy(rig.clips[i].name, names[i]);
        rig.clips[i].frames = frames[i];
        rig.states[i] = STATES[i];
        rig.state_clip[i] = i == RUN ? 1 : i; /* run reuses walk at a higher speed */
    }
    rig.state_count = 6;
    rig.loaded = true;

    RigPlayer p;
    rig_player_init(&p, IDLE);
    assert(p.clip == -1 && p.fade_clip == -1);
    rig_player_set(&p, &rig, IDLE);
    assert(p.clip == 0 && p.time == 0 && p.state == IDLE && p.fade_clip == -1);
    /* Looping clips wrap around. */
    rig_player_update(&p, &rig, 1.25f, 0);
    assert(fabsf(p.time - 1.25f) < 1e-5f && !p.finished);
    rig_player_update(&p, &rig, 1, 0);
    assert(fabsf(p.time - .25f) < 1e-5f && p.state == IDLE);
    /* Re-entering a looping state does not restart it. */
    rig_player_set(&p, &rig, IDLE);
    assert(fabsf(p.time - .25f) < 1e-5f);
    /* Entering another state cross-fades from the old clip at its position. */
    rig_player_set(&p, &rig, WALK);
    assert(p.state == WALK && p.clip == 1 && p.time == 0);
    assert(p.fade_clip == 0 && fabsf(p.fade_time - .25f) < 1e-5f && fabsf(p.fade_length - .2f) < 1e-5f);
    assert(p.fade_elapsed == 0);
    rig_player_update(&p, &rig, .1f, 0);
    assert(fabsf(p.time - .1f) < 1e-5f && fabsf(p.fade_time - .35f) < 1e-5f && fabsf(p.fade_elapsed - .1f) < 1e-5f);
    assert(p.fade_clip == 0);
    rig_player_update(&p, &rig, .15f, 0);
    assert(p.fade_clip == -1 && p.fade_time == .5f);
    /* Speed multiplies playback: run is walk at 1.5x. */
    rig_player_set(&p, &rig, RUN);
    rig_player_update(&p, &rig, .2f, 0);
    assert(fabsf(p.time - .3f) < 1e-5f);
    /* A one-shot holds its last frame and then returns to its next state. */
    rig_player_set(&p, &rig, ATTACK);
    rig_player_update(&p, &rig, .3f, 0);
    assert(!p.finished && p.state == ATTACK && fabsf(p.time - .3f) < 1e-5f);
    /* Overshooting the end lands on the last frame and moves on at once. */
    rig_player_update(&p, &rig, 1, 0);
    assert(p.state == IDLE && p.clip == 0 && !p.finished && p.fade_clip == 3 && fabsf(p.fade_time - .6f) < 1e-5f);
    /* Hit reactions also return to idle once they are over. */
    rig_player_set(&p, &rig, HIT);
    rig_player_update(&p, &rig, 5, 0);
    assert(p.state == IDLE && !p.finished);
    /* A state without a successor stays on its last frame; re-entering a
     * finished one-shot restarts it. */
    rig_player_set(&p, &rig, DIE);
    rig_player_update(&p, &rig, 5, 0);
    assert(p.finished && p.state == DIE && fabsf(p.time - 1.2f) < 1e-4f);
    rig_player_set(&p, &rig, DIE);
    assert(p.state == DIE && p.time == 0 && !p.finished && p.fade_clip == 5);
    /* Bad states are ignored; batching with min_step only steps when enough
     * time has accumulated and keeps the animation speed. */
    rig_player_init(&p, IDLE);
    rig_player_set(&p, &rig, IDLE);
    rig_player_set(&p, &rig, 42);
    assert(p.state == IDLE);
    rig_player_update(&p, &rig, .02f, .05f);
    assert(p.time == 0);
    rig_player_update(&p, &rig, .02f, .05f);
    assert(p.time == 0);
    rig_player_update(&p, &rig, .02f, .05f);
    assert(fabsf(p.time - .06f) < 1e-5f);
}

static void test_attachment_and_lod(const char *root) {
    char path[1024];
    snprintf(path, sizeof path, "%s/models/rigs/critter_white.glb", root);
    Rig rig;
    assert(rig_load(&rig, path, STATES));
    assert(rig_lod(&rig, 10) == RIG_NEAR && rig_lod(&rig, 30) == RIG_MID && rig_lod(&rig, 100) == RIG_MID);
    snprintf(path, sizeof path, "%s/textures/entities/critter_white_card.png", root);
    rig_set_card(&rig, path, .9f);
    assert(rig.card.id && rig_lod(&rig, 100) == RIG_FAR && rig_lod(&rig, 44) == RIG_MID);

    RigPlayer p;
    rig_player_init(&p, IDLE);
    rig_player_set(&p, &rig, IDLE);
    rig_apply(&rig, &p);
    Vector3 pos;
    Quaternion rot;
    /* Bind pose: attach_head sits on top of the head joint (0, .57, -.42)
     * plus half the head height (.21); attach_back on the body's top face. */
    assert(rig_attachment(&rig, "attach_head", &pos, &rot));
    assert(fabsf(pos.y - .78f) < 1e-3f && fabsf(pos.z + .42f) < 1e-3f);
    assert(fabsf(rot.w - 1) < 1e-4f);
    assert(rig_attachment(&rig, "attach_back", &pos, NULL) && fabsf(pos.y - .70f) < 1e-3f);
    assert(!rig_attachment(&rig, "no_such_bone", &pos, &rot));
    /* Mid-attack the head lunges down, carrying the attachment with it. */
    rig_player_set(&p, &rig, ATTACK);
    rig_player_update(&p, &rig, .15f, 0);
    rig_apply(&rig, &p);
    assert(rig_attachment(&rig, "attach_head", &pos, &rot));
    assert(pos.y < .76f && pos.z < -.6f && rot.w < .99f);
    rig_unload(&rig);
}

/* Counts pixels that differ from a dark background in a screen rectangle. */
static int drawn_pixels(Rectangle area) {
    Image img = LoadImageFromScreen();
    Color *px = (Color *)img.data;
    int n = 0;
    for (int y = (int)area.y; y < (int)(area.y + area.height) && y < img.height; y++)
        for (int x = (int)area.x; x < (int)(area.x + area.width) && x < img.width; x++) {
            Color c = px[y * img.width + x];
            if (c.r + c.g + c.b > 150) n++;
        }
    UnloadImage(img);
    return n;
}

/* Counts bright (model) pixels in a screen rectangle. */
static int lit_pixels(Rectangle area) {
    Image img = LoadImageFromScreen();
    Color *px = (Color *)img.data;
    int n = 0;
    for (int y = (int)area.y; y < (int)(area.y + area.height) && y < img.height; y++)
        for (int x = (int)area.x; x < (int)(area.x + area.width) && x < img.width; x++) {
            Color c = px[y * img.width + x];
            if (c.r > 180 && c.g > 180 && c.b > 170) n++;
        }
    UnloadImage(img);
    return n;
}

static void test_rendering(const char *root) {
    char path[1024];
    snprintf(path, sizeof path, "%s/models/rigs/critter_white.glb", root);
    Rig rig;
    assert(rig_load(&rig, path, STATES));
    snprintf(path, sizeof path, "%s/textures/entities/critter_white_card.png", root);
    rig_set_card(&rig, path, .9f);
    Camera3D camera = { { 0, 1.2f, 3 }, { 0, .4f, 0 }, { 0, 1, 0 }, 45, CAMERA_PERSPECTIVE };
    RigPlayer idle, walk;
    rig_player_init(&idle, IDLE);
    rig_player_set(&idle, &rig, IDLE);
    rig_player_init(&walk, WALK);
    rig_player_set(&walk, &rig, WALK);
    rig_player_update(&walk, &rig, .2f, 0); /* legs at their widest swing */
    RigPlayer far = idle;

    BeginDrawing();
    ClearBackground((Color){ 40, 90, 160, 255 });
    BeginMode3D(camera);
    rig_draw(&rig, &idle, camera, (Vector3){ -1.2f, 0, 0 }, 0, 1, WHITE);
    rig_draw(&rig, &walk, camera, (Vector3){ 1.2f, 0, 0 }, 0, 1, WHITE);
    /* Far enough away for the impostor card. */
    rig_draw(&rig, &far, camera, (Vector3){ 0, 0, -50 }, 0, 1, WHITE);
    EndMode3D();
    EndDrawing();
    TakeScreenshot("/tmp/render/rig_test.png");
    int left = lit_pixels((Rectangle){ 60, 40, 200, 300 });
    int right = lit_pixels((Rectangle){ 380, 40, 200, 300 });
    assert(left > 500 && right > 500);
    /* A hurt tint darkens the red channel away from white. */
    BeginDrawing();
    ClearBackground((Color){ 40, 90, 160, 255 });
    BeginMode3D(camera);
    rig_draw(&rig, &idle, camera, (Vector3){ 0, 0, 0 }, 0, 1, (Color){ 255, 60, 60, 255 });
    EndMode3D();
    EndDrawing();
    Image img = LoadImageFromScreen();
    Color *px = (Color *)img.data;
    int red = 0, white = 0;
    for (int i = 0; i < img.width * img.height; i++) {
        if (px[i].r > 180 && px[i].g > 180 && px[i].b > 170) white++;
        if (px[i].r > 180 && px[i].g < 120 && px[i].b < 120) red++;
    }
    UnloadImage(img);
    assert(red > 500 && white == 0);
    rig_unload(&rig);
}

static void test_viewmodel(const char *root) {
    ViewModel vm;
    viewmodel_init(&vm, root);
    assert(vm.loaded && vm.player.state == VHS_IDLE && vm.pending == -1);
    Camera3D camera = { { 0, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 }, 60, CAMERA_PERSPECTIVE };
    /* An empty hand: pixels light up in the lower right corner only. */
    BeginDrawing();
    ClearBackground((Color){ 20, 20, 20, 255 });
    BeginMode3D(camera);
    viewmodel_draw(&vm, camera, NULL, NULL, ITEM_NONE, false, 1 / 60.f);
    EndMode3D();
    EndDrawing();
    int hand = drawn_pixels((Rectangle){ 320, 200, 320, 160 });
    int corner_free = drawn_pixels((Rectangle){ 0, 0, 320, 160 });
    assert(hand > 2000 && corner_free == 0);
    /* Holding a block adds the block cube; a new item is equipped first. */
    Image white = GenImageColor(ATLAS_COLS * 16, ATLAS_ROWS * 16, WHITE);
    Texture2D atlas = LoadTextureFromImage(white);
    UnloadImage(white);
    BeginDrawing();
    ClearBackground((Color){ 20, 20, 20, 255 });
    BeginMode3D(camera);
    viewmodel_draw(&vm, camera, &atlas, NULL, BLOCK_PLANKS, false, 1 / 60.f);
    EndMode3D();
    EndDrawing();
    assert(vm.held == BLOCK_PLANKS && vm.player.state == VHS_EQUIP);
    TakeScreenshot("/tmp/render/viewmodel_test.png");
    assert(drawn_pixels((Rectangle){ 320, 200, 320, 160 }) > hand);
    /* Swings and eating are one-shot and looping states. */
    viewmodel_request(&vm, VHS_SWING);
    viewmodel_draw(&vm, camera, NULL, NULL, BLOCK_PLANKS, false, .05f);
    assert(vm.player.state == VHS_SWING && vm.pending == -1);
    viewmodel_draw(&vm, camera, NULL, NULL, BLOCK_PLANKS, true, 1 / 60.f);
    assert(vm.player.state == VHS_EAT);
    viewmodel_draw(&vm, camera, NULL, NULL, BLOCK_PLANKS, false, 1 / 60.f);
    assert(vm.player.state == VHS_IDLE);
    viewmodel_reset(&vm);
    assert(!vm.shown && vm.held == ITEM_NONE && vm.player.state == VHS_IDLE);
    viewmodel_unload(&vm);
    /* A missing assets folder leaves nothing to draw. */
    viewmodel_init(&vm, "/nonexistent");
    assert(!vm.loaded);
    viewmodel_unload(&vm);
    UnloadTexture(atlas);
}

int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : "assets";
    InitWindow(640, 360, "rig tests");
    test_loading(root);
    test_playback();
    test_attachment_and_lod(root);
    test_rendering(root);
    test_viewmodel(root);
    CloseWindow();
    puts("Rig tests passed");
    return 0;
}
