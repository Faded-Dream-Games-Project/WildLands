/* Player input: hold and tap-to-toggle sprint, and flight as toggle or hold.
 * Key presses arrive as raylib automation events in a hidden window, so no
 * desktop input is touched. */
#include "player.h"
#include "settings.h"
#include "world.h"

#include <assert.h>
#include <stdio.h>

#include "raymath.h"

/* Raylib 6.2 automation event types from rcore.c. */
enum { EVT_KEY_UP = 1, EVT_KEY_DOWN = 2 };

static void input(unsigned kind, int a, int b) {
    PlayAutomationEvent((AutomationEvent){ .type = kind, .params = { a, b } });
}

static Player p;
static World w;
static Settings s;
static Keybinds kb;

static void step(void) {
    BeginDrawing();
    ClearBackground(BLACK);
    player_update_settings(&p, &w, 0.016f, true, &s, &kb);
    EndDrawing();
}

static void tap(int key) {
    input(EVT_KEY_DOWN, key, 0);
    step();
    input(EVT_KEY_UP, key, 0);
    step();
}

int main(void) {
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(400, 300, "Input tests");
    assert(IsWindowReady());
    SetExitKey(KEY_NULL);
    settings_defaults(&s);
    keybinds_defaults(&kb);
    world_init(&w, 7, (Texture2D){ 0 }, NULL);
    player_init(&p, 0, 80, 0);
    p.can_sprint = true;

    /* Hold mode (the default): sprinting follows the key. */
    input(EVT_KEY_DOWN, kb.keys[BIND_MOVE_FORWARD], 0);
    input(EVT_KEY_DOWN, kb.keys[BIND_SPRINT], 0);
    step();
    assert(p.sprinting);
    input(EVT_KEY_UP, kb.keys[BIND_SPRINT], 0);
    step();
    assert(!p.sprinting);

    /* Tap-to-sprint: a tap latches sprinting on until the next tap. */
    s.sprint_toggle = true;
    tap(kb.keys[BIND_SPRINT]);
    assert(p.sprinting);
    input(EVT_KEY_UP, kb.keys[BIND_MOVE_FORWARD], 0);
    step();
    assert(!p.sprinting); /* standing still: not sprinting */
    input(EVT_KEY_DOWN, kb.keys[BIND_MOVE_FORWARD], 0);
    step();
    assert(p.sprinting); /* the latch survived standing still */
    tap(kb.keys[BIND_SPRINT]);
    assert(!p.sprinting);
    input(EVT_KEY_UP, kb.keys[BIND_MOVE_FORWARD], 0);
    step();

    /* Flight is a tap toggle by default. */
    assert(!p.flying);
    tap(kb.keys[BIND_TOGGLE_FLY]);
    assert(p.flying);
    tap(kb.keys[BIND_TOGGLE_FLY]);
    assert(!p.flying);

    /* Hold-to-fly: airborne only while the key is down. */
    s.fly_toggle = false;
    input(EVT_KEY_DOWN, kb.keys[BIND_TOGGLE_FLY], 0);
    step();
    assert(p.flying);
    input(EVT_KEY_UP, kb.keys[BIND_TOGGLE_FLY], 0);
    step();
    assert(!p.flying);

    CloseWindow();
    puts("Player input tests passed");
    return 0;
}
