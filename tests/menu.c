#include <stdlib.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "mods.h"
#include "sky.h"
#include "raymath.h"

#include <sys/stat.h>

static Menu menu;
static SaveInfo worlds[] = { { .file = "Z.wlw", .name = "Z", .seed = 3 },
                             { .file = "A.wlw", .name = "A", .seed = 5 } };

/* Raylib 6.2 automation event types from rcore.c. These affect only this
 * test's hidden window, without sending desktop input. */
enum { UP = 1, DOWN = 2, RELEASE = 5, CLICK = 6, MOVE = 7 };

static void input(unsigned kind, int a, int b) {
    PlayAutomationEvent((AutomationEvent){ .type = kind, .params = { a, b } });
}

static MenuEvent frame(bool pause) {
    BeginDrawing();
    ClearBackground(BLACK);
    MenuEvent event = pause ? menu_draw_pause(&menu, 0.016f, "Demo", true, NULL, false)
                            : menu_draw_screen(&menu, 0.016f, worlds, 2);
    EndDrawing();
    return event;
}

static MenuEvent click(int x, int y, bool pause) {
    input(MOVE, x, y);
    input(CLICK, 0, 0);
    MenuEvent event = frame(pause);
    input(RELEASE, 0, 0);
    frame(pause);
    return event;
}

static MenuEvent key(int code) {
    input(DOWN, code, 0);
    MenuEvent event = frame(false);
    input(UP, code, 0);
    frame(false);
    return event;
}

// A camera tracking a body should see it in the center even after a
// translation. Turning the camera around must move it off the screen.
static Color sample_sky(Sky *sky, Vector3 position, Vector3 dir) {
    Camera3D cam = { position, Vector3Add(position, dir), { 0, 1, 0 }, 70, CAMERA_PERSPECTIVE };
    RenderTexture2D target = LoadRenderTexture(201, 121);
    BeginTextureMode(target);
    ClearBackground(BLACK);
    sky_draw(sky, cam, 201, 121);
    EndTextureMode();
    Image image = LoadImageFromTexture(target.texture);
    Color pixel = GetImageColor(image, 100, 60);
    UnloadImage(image);
    UnloadRenderTexture(target);
    return pixel;
}
static void test_sky(const char *assets) {
    sky_renderer_init(assets);
    Sky sky;
    sky_init(&sky, 600);
    for (int i = 0; i < 2; i++) {
        sky.time01 = i ? .72f : .17f;
        Vector3 dir = sky_sun_direction(sky.time01);
        if (i) dir = Vector3Negate(dir);
        Color body = sample_sky(&sky, (Vector3){ 0 }, dir);
        Color moved = sample_sky(&sky, (Vector3){ 7, 31, -12 }, dir);
        Color away = sample_sky(&sky, (Vector3){ 0 }, (Vector3){ -dir.x, dir.y, -dir.z });
        assert(body.r > 170 && body.g > 175 && moved.r > 170 && moved.g > 175);
        assert(body.r > away.r + 35);
    }
    sky_renderer_close();
}

int main(int argc, char **argv) {
    assert(argc == 2);
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(800, 500, "Menu tests");
    assert(IsWindowReady());
    SetExitKey(KEY_NULL);
    test_sky(argv[1]);
    menu_init(&menu, argv[1]);
    assert(menu.title.id);
    settings_defaults(&menu.settings_view);
    keybinds_defaults(&menu.binds_view);
    frame(false);

    assert(click(400, 301, false).type == MENU_EVENT_OPEN_SETTINGS); /* row 3 since Join LAN Game */
    menu_open_settings(&menu, NULL, NULL, false);
    click(142, 341, false);
    assert(menu.settings_view.render_distance == 2 && !menu.settings_view.particles &&
           !menu.settings_view.clouds);
    click(656, 341, false);
    assert(menu.settings_view.render_distance == 10 && menu.settings_view.particles &&
           menu.settings_view.clouds);
    click(400, 90, false);
    assert(menu.settings_tab == 1);
    click(211, 255, false);
    assert(menu_capturing_key(&menu));
    key(KEY_ESCAPE);
    assert(!menu_capturing_key(&menu) && menu.screen == MENU_SCREEN_SETTINGS);
    click(211, 255, false);
    key(KEY_S);
    assert(menu.binds_view.keys[BIND_MOVE_FORWARD] == KEY_W && menu.error_timer > 0);
    click(211, 255, false);
    assert(key(KEY_Z).type == MENU_EVENT_SETTINGS_CHANGED);
    assert(menu.binds_view.keys[BIND_MOVE_FORWARD] == KEY_Z);
    click(618, 90, false);
    assert(menu.settings_tab == 2);
    click(216, 342, false);
    assert(!menu.settings_view.guided_tips);
    click(560, 344, false); /* Tap-to-Sprint */
    assert(menu.settings_view.sprint_toggle);
    click(240, 391, false); /* Tap-to-Fly */
    assert(!menu.settings_view.fly_toggle);
    assert(click(530, 442, false).type == MENU_EVENT_SETTINGS_SAVED);
    assert(settings_save(&menu.settings_view, "settings.cfg"));
    assert(keybinds_save(&menu.binds_view, "settings.cfg"));
    Settings settings;
    Keybinds bindings;
    assert(settings_load(&settings, "settings.cfg") && !settings.guided_tips);
    assert(keybinds_load(&bindings, "settings.cfg") && bindings.keys[BIND_MOVE_FORWARD] == KEY_Z);

    assert(click(400, 166, false).type == MENU_EVENT_SHOW_WORLDS);
    key(KEY_R);
    key(KEY_UP);
    assert(key(KEY_C).seed == 5);
    click(130, 432, false);
    assert(menu.rename_index == 1);
    key(KEY_N);
    key(KEY_BACKSPACE);
    assert(menu.screen == MENU_SCREEN_WORLDS && menu.rename_index == 1);
    key(KEY_ESCAPE);
    assert(menu.rename_index == -1);
    assert(click(630, 385, false).type == MENU_EVENT_EXPORT);
    key(KEY_DELETE);
    assert(menu.delete_confirm == 1);
    key(KEY_ESCAPE);
    assert(menu.delete_confirm == -1 && menu.screen == MENU_SCREEN_WORLDS);
    /* Join LAN Game: the screen opens, a typed address connects, Back returns. */
    menu.screen = MENU_SCREEN_MAIN;
    assert(click(400, 256, false).type == MENU_EVENT_NONE);
    assert(menu.screen == MENU_SCREEN_JOIN && menu.join_count == 0);
    snprintf(menu.join_manual, sizeof menu.join_manual, "127.0.0.1:7777");
    MenuEvent join = click(606, 370, false); /* Connect, moved up by the name field */
    assert(join.type == MENU_EVENT_JOIN_GAME && !strcmp(join.name, "127.0.0.1:7777"));
    assert(menu.screen == MENU_SCREEN_JOIN); /* stays until the game handles it */
    net_discover_stop(); /* the screen's background scan ends here */
    menu.screen = MENU_SCREEN_MAIN; /* Back from the join screen */
    /* Mods screen: row 4 of the main menu, the list, toggling and back. */
    {
        static Mods mods;
        mkdir("mods", 0755);
        mkdir("mods/example", 0755);
        FILE *f = fopen("mods/example/manifest.txt", "wb");
        assert(f);
        fputs("id = example\nname = Example Mod\nversion = 1.0\ngame_version = 0.4\n", f);
        fclose(f);
        assert(mods_scan(&mods, ".", "0.4", "") == 1);
        assert(click(400, 346, false).type == MENU_EVENT_OPEN_MODS);
        menu_open_mods(&menu, NULL);
        assert(menu.screen == MENU_SCREEN_MODS && menu.mods_selected == 0);
        assert(click(400, 128, false).type == MENU_EVENT_MODS_CHANGED); /* a click toggles */
        assert(mods_disabled(menu.settings_view.disabled_mods, "example"));
        /* What the game does on that event: rescan with the new list. */
        assert(mods_scan(&mods, ".", "0.4", menu.settings_view.disabled_mods) == 0);
        assert(!strcmp(mods.items[0].problem, "disabled"));
        assert(click(400, 128, false).type == MENU_EVENT_MODS_CHANGED); /* and back on */
        assert(!mods_disabled(menu.settings_view.disabled_mods, "example"));
        assert(click(212, 409, false).type == MENU_EVENT_MODS_CHANGED); /* the Disable button */
        assert(mods_disabled(menu.settings_view.disabled_mods, "example"));
        assert(click(412, 409, false).type == MENU_EVENT_OPEN_MODS_FOLDER);
        key(KEY_ESCAPE);
        assert(menu.screen == MENU_SCREEN_MAIN);
        assert(system("rm -rf mods") == 0);
    }
    assert(click(500, 286, true).type == MENU_EVENT_SAVE);
    assert(click(514, 330, true).type == MENU_EVENT_OPEN_SAVES_FOLDER);
    assert(click(285, 330, true).type == MENU_EVENT_OPEN_RULES);
    assert(click(500, 375, true).type == MENU_EVENT_SAVE_QUIT_TITLE); /* right half since LAN */
    assert(click(400, 420, true).type == MENU_EVENT_QUIT_DESKTOP);
    /* The LAN entry opens and closes; a joined client cannot open its own world. */
    assert(click(285, 375, true).type == MENU_EVENT_OPEN_LAN);
    /* World rules: every row cycles or toggles; hardcore difficulty is locked. */
    WorldRules rules = { DIFF_NORMAL, HUNGER_SURVIVAL, false, true };
    menu_rules_edit(&rules, 0);
    assert(rules.difficulty == DIFF_HARD);
    menu_rules_edit(&rules, 0);
    rules.difficulty = DIFF_HARDCORE;
    menu_rules_edit(&rules, 0);
    assert(rules.difficulty == DIFF_HARDCORE);
    menu_rules_edit(&rules, 1);
    assert(rules.hunger == HUNGER_BRUTAL);
    /* Day length cycles Default and the fixed lengths, and stays in range. */
    for (int i = 0; i < 8; i++) menu_rules_edit(&rules, 4);
    assert(rules.day_length_min == 0); /* a full cycle returns to Default */
    menu_rules_edit(&rules, 4);
    assert(rules.day_length_min == 2);
    menu_rules_edit(&rules, 4);
    menu_rules_edit(&rules, 4);
    assert(rules.day_length_min == 10);
    menu_rules_edit(&rules, 2);
    assert(rules.keep_inventory);
    menu_rules_edit(&rules, 3);
    assert(!rules.mob_griefing);
    menu_open_new_world(&menu);
    click(230, 318, false);
    click(397, 330, false);
    MenuEvent created = click(270, 374, false);
    assert(created.type == MENU_EVENT_CREATE_WORLD && created.seasons && created.difficulty == DIFF_HARD);
    menu_shutdown(&menu);
    CloseWindow();
    puts("Menu, settings and sky rendering tests passed");
    return 0;
}
