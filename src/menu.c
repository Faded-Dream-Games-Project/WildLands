#include "menu.h"
#include "i18n.h"
#include "mods.h"
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const Color dim = { 214, 212, 201, 255 };
static const Color gold = { 255, 216, 119, 255 };
static const Color green = { 173, 239, 130, 255 };

static MenuEvent no_event(void) {
    MenuEvent e;
    memset(&e, 0, sizeof(e));
    e.type = MENU_EVENT_NONE;
    return e;
}

static MenuEvent make_event(MenuEventType type) {
    MenuEvent e = no_event();
    e.type = type;
    return e;
}

static int clamp_int(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void format_playtime(uint64_t seconds, char *out, size_t out_size) {
    uint64_t mins = seconds / 60;
    if (mins < 1)
        snprintf(out, out_size, "%us played", (unsigned)seconds);
    else if (mins < 60)
        snprintf(out, out_size, "%llum played", (unsigned long long)mins);
    else
        snprintf(out, out_size, "%lluh %02llum played", (unsigned long long)(mins / 60),
                 (unsigned long long)(mins % 60));
}

static void format_date(uint64_t unix_time, char *out, size_t out_size) {
    if (unix_time == 0) {
        snprintf(out, out_size, "never");
        return;
    }
    time_t t = (time_t)unix_time;
    struct tm *tm = localtime(&t);
    if (!tm || strftime(out, out_size, "%Y-%m-%d %H:%M", tm) == 0) {
        snprintf(out, out_size, "unknown");
    }
}

void menu_open_new_world(Menu *m) {
    m->screen = MENU_SCREEN_NEW_WORLD;
    m->new_name[0] = '\0';
    m->new_seasons = false;
    m->new_difficulty = DIFF_NORMAL;
    m->new_seed[0] = '\0';
    m->new_focus = 0;
    m->error_timer = 0.0f;
    m->error[0] = '\0';
}

void menu_open_settings(Menu *m, const Settings *current, const Keybinds *binds, bool from_pause) {
    m->screen = MENU_SCREEN_SETTINGS;
    if (current)
        m->settings_view = *current;
    else
        settings_defaults(&m->settings_view);
    if (binds)
        m->binds_view = *binds;
    else
        keybinds_defaults(&m->binds_view);
    m->settings_tab = 0;
    m->settings_row = 0;
    m->settings_captured = -1;
    m->settings_from_pause = from_pause;
    m->dragging = -1;
    m->reset_confirm = false;
    m->error_timer = 0.0f;
    m->error[0] = '\0';
}

bool menu_capturing_key(const Menu *m) {
    return m->screen == MENU_SCREEN_SETTINGS && m->settings_captured >= 0;
}

void menu_open_mods(Menu *m, const Settings *current) {
    m->screen = MENU_SCREEN_MODS;
    if (current)
        m->settings_view = *current;
    else
        settings_defaults(&m->settings_view);
    m->mods_selected = 0;
}

void menu_set_error(Menu *m, const char *msg) {
    if (!m || !msg) return;
    snprintf(m->error, sizeof(m->error), "%s", msg);
    m->error_timer = 4.5f;
}

void menu_init(Menu *m, const char *assets_root) {
    memset(m, 0, sizeof(*m));
    m->title = ui_load_title(assets_root);
    settings_defaults(&m->settings_view);
    keybinds_defaults(&m->binds_view);
    m->settings_captured = m->rename_index = m->delete_confirm = m->last_click_index = -1;
}

static void clear_thumbs(Menu *m) {
    for (int i = 0; i < m->thumb_count; i++)
        if (m->thumb_tex[i].id) UnloadTexture(m->thumb_tex[i]);
    m->thumb_count = 0;
}

void menu_shutdown(Menu *m) {
    clear_thumbs(m);
    if (m->title.id) UnloadTexture(m->title);
}

void menu_worlds_changed(Menu *m, int count) {
    clear_thumbs(m);
    m->world_selected = clamp_int(m->world_selected, 0, count ? count - 1 : 0);
    m->rename_index = m->delete_confirm = m->last_click_index = -1;
}

/* Work in logical units. Use the same transform for drawing and hit testing. */
static struct {
    int w, h;
    Vector2 mouse;
    bool click, moved;
} view;

static void begin_menu(Menu *m, float dt, bool shade) {
    float w = GetScreenWidth(), h = GetScreenHeight();
    float fit = fminf(w / 860, h / 600);
    float scale = fminf(fit, fmaxf(1, h / 800) * m->settings_view.ui_scale / 100);
    if (scale <= 0) {
        scale = 1;
        w = 860;
        h = 600;
    }
    view.w = (int)roundf(w / scale);
    view.h = (int)roundf(h / scale);
    view.mouse = (Vector2){ GetMouseX() / scale, GetMouseY() / scale };
    view.click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    Vector2 delta = GetMouseDelta();
    view.moved = view.click || (m->has_drawn && (delta.x || delta.y));
    m->has_drawn = true;
    m->time = fmodf(m->time + dt, 1);
    m->error_timer -= dt;
    if (shade)
        DrawRectangle(0, 0, w, h, (Color){ 10, 12, 17, 158 });
    else
        DrawRectangleGradientV(0, 0, w, h, BLANK, (Color){ 10, 10, 14, 100 });
    BeginMode2D((Camera2D){ .zoom = scale });
}

static void end_menu(Menu *m) {
    if (m->error_timer > 0 && view.w > 40) {
        char short_msg[128];
        snprintf(short_msg, sizeof short_msg, "%.126s", m->error);
        int fs = ui_fit(short_msg, 16, view.w - 40);
        while (MeasureText(short_msg, fs) > view.w - 40) short_msg[strlen(short_msg) - 1] = 0;
        DrawRectangle(0, 0, view.w, 25, (Color){ 25, 12, 12, 230 });
        ui_center(short_msg, view.w / 2, 4, fs, (Color){ 255, 165, 146, 255 });
    }
    EndMode2D();
}

static bool over(Rectangle r) {
    return CheckCollisionPointRec(view.mouse, r);
}

static bool enter(void) {
    return IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
}

static bool button(Rectangle r, const char *label, bool primary, bool enabled) {
    ui_button(r, label, 20, primary, !enabled, over(r));
    return enabled && over(r) && view.click;
}

static Rectangle panel(int width, int height, const char *heading) {
    Rectangle r = { (view.w - width) / 2, (view.h - height) / 2, width, height };
    ui_panel(r);
    ui_center(heading, view.w / 2, r.y + 22, 30, WHITE);
    return r;
}

static int navigate(int current, int count) {
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W) || IsKeyPressed(KEY_LEFT))
        return (current + count - 1) % count;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S) || IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_TAB))
        return (current + 1) % count;
    return current;
}

static MenuEvent draw_main(Menu *m) {
    int cx = view.w / 2;
    int step = clamp_int(view.h / 11, 52, 72);
    int top = (view.h - 7 * step) / 2 + view.h / 9;
    int width = step * 7;
    int logo_w = clamp_int(view.h + 20, 550, view.w * 4 / 5);
    int logo_h = m->title.width ? logo_w * m->title.height / m->title.width : 0;
    if (m->title.id) {
        Rectangle src = { 0, 0, m->title.width, m->title.height };
        Rectangle dst = { cx - logo_w / 2, (top - logo_h) / 2, logo_w, logo_h };
        DrawTexturePro(m->title, src, dst, (Vector2){ 0 }, 0, WHITE);
    } else
        ui_center("WildLands", cx, top / 2 - 45, 90, WHITE);

    const char *labels[] = { T("Play"),         T("Create New World"), T("Join LAN Game"), T("Settings"),
                             T("Mods"),         T("What's New"),    T("Credits"),       T("Quit Game") };
    int selected = navigate(m->main_selected, 8);
    Rectangle rows[8];
    for (int i = 0; i < 8; i++) {
        rows[i] = (Rectangle){ cx - width / 2, top + (i > 5 ? i - 1 : i) * step, width, step - 10 };
        if (i == 5 || i == 6) rows[i].width = (width - 10) / 2;
        if (i == 6) rows[i].x += rows[i].width + 10;
        if (view.moved && over(rows[i])) selected = i;
    }
    m->main_selected = selected;
    for (int i = 0; i < 8; i++)
        ui_button(rows[i], labels[i], step >= 60 ? 25 : 20, i == 0, false, i == selected);
    ui_text("WildLands  " WILDLANDS_VERSION, 18, view.h - 34, 18, dim);
    const char *credit = "Faded Dream Games Project";
    ui_text(credit, view.w - 18 - MeasureText(credit, 18), view.h - 34, 18, dim);

    if (enter() || (view.click && over(rows[selected]))) {
        switch (selected) {
        case 0: m->screen = MENU_SCREEN_WORLDS; return make_event(MENU_EVENT_SHOW_WORLDS);
        case 1:
            m->back_to_worlds = false;
            menu_open_new_world(m);
            return make_event(MENU_EVENT_SHOW_NEW_WORLD);
        case 2: m->screen = MENU_SCREEN_JOIN; break;
        case 3: return make_event(MENU_EVENT_OPEN_SETTINGS);
        case 4: return make_event(MENU_EVENT_OPEN_MODS);
        case 5: m->screen = MENU_SCREEN_NEWS; break;
        case 6: m->screen = MENU_SCREEN_CREDITS; break;
        case 7: return make_event(MENU_EVENT_QUIT);
        }
    }
    return no_event();
}

static MenuEvent draw_info(Menu *m) {
    bool news = m->screen == MENU_SCREEN_NEWS;
    Rectangle r = panel(740, 466, news ? "What's New" : "Credits");
    int cx = view.w / 2, y = r.y + 80;
    const char *notes[][2] = {
        { "Realms  /  " WILDLANDS_VERSION, "Aim at the purple rift near spawn and press G to travel." },
        { "Changing skies", "Watch for storms and eclipses. Press F6 to toggle seasons." },
        { "World generation", "Create a new world to explore the new biomes and caves." }
    };
    const char *credits[][2] = { { "WildLands", "A voxel sandbox by Faded Dream Games Project" },
                                 { "Tools and libraries", "Built in C99 with raylib, zlib and MiniZip" },
                                 { "License", "WildLands is released under the MIT License." } };
    for (int i = 0; i < 3; i++) {
        ui_center(news ? notes[i][0] : credits[i][0], cx, y + i * 80, 20, gold);
        ui_center(news ? notes[i][1] : credits[i][1], cx, y + i * 80 + 28, 18, dim);
    }
    if (button((Rectangle){ cx - 320, y + 255, 315, 42 }, "Project on GitHub", false, true))
        OpenURL("https://github.com/Faded-Dream-Games-Project/WildLands");
    if (button((Rectangle){ cx + 5, y + 255, 315, 42 }, news ? "Report an Issue" : "raylib", false, true))
        OpenURL(news ? "https://github.com/Faded-Dream-Games-Project/WildLands/issues"
                     : "https://www.raylib.com/");
    if (button((Rectangle){ cx - 160, y + 315, 320, 44 }, T("Back"), true, true) || IsKeyPressed(KEY_ESCAPE) ||
        enter())
        m->screen = MENU_SCREEN_MAIN;
    return no_event();
}

/* Single-line fields scroll from the left as the cursor reaches the edge. */
static void field(Rectangle r, char *buf, size_t cap, const char *hint, bool focus, bool digits,
                  float blink) {
    if (focus) {
        if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) {
            size_t len = strlen(buf);
            if (len) buf[len - 1] = 0;
        }
        bool paste = (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL) ||
                      IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER)) &&
                     IsKeyPressed(KEY_V);
        const char *clip = paste ? GetClipboardText() : NULL;
        size_t len = strlen(buf);
        for (int c; len + 1 < cap;) {
            c = clip ? (unsigned char)*clip++ : GetCharPressed();
            if (c <= 0) break;
            if (c >= 32 && c <= 126 && (!digits || (c >= '0' && c <= '9'))) buf[len++] = (char)c;
        }
        buf[len] = 0;
    }
    ui_slot(r, true, false);
    if (focus) DrawRectangleLinesEx(r, 2, gold);
    const char *text = *buf ? buf : hint;
    while (*text && MeasureText(text, 20) > r.width - 28) text++;
    int x = r.x + 12, y = r.y + r.height / 2 - 10;
    ui_text(text, x, y, 20, *buf ? WHITE : (Color){ 163, 163, 165, 255 });
    if (focus && blink < 0.55f) DrawRectangle(x + (*buf ? MeasureText(text, 20) + 2 : -4), y, 2, 20, WHITE);
}

static MenuEvent draw_new_world(Menu *m) {
    Rectangle p = panel(660, 410, "Create New World");
    int x = p.x + 40, y = p.y;
    if (IsKeyPressed(KEY_TAB)) m->new_focus ^= 1;
    for (int i = 0; i < 2; i++) {
        Rectangle r = { x, y + 108 + 96 * i, 580, 48 };
        if (over(r) && view.click) m->new_focus = i;
        ui_text(i ? "Seed" : "World Name", x, r.y - 28, 20, gold);
        field(r, i ? m->new_seed : m->new_name, i ? sizeof m->new_seed : sizeof m->new_name,
              i ? "Random seed" : "New World", m->new_focus == i, i, m->time);
    }
    if (button((Rectangle){ x, y + 267, 170, 42 }, m->new_seasons ? "Seasons ON" : "Seasons OFF",
               m->new_seasons, true))
        m->new_seasons = !m->new_seasons;
    if (button((Rectangle){ x + 180, y + 267, 215, 42 }, difficulty_name(m->new_difficulty), false, true))
        m->new_difficulty = (m->new_difficulty + 1) % DIFF_COUNT;
    ui_text("Each season lasts four days.", x + 410, y + 262, 15, dim);
    ui_text("Difficulty and rules can be changed in game.", x + 410, y + 281, 15, dim);
    if (m->new_difficulty == DIFF_HARDCORE) ui_text("Hardcore: one life only.", x + 410, y + 300, 15, gold);
    if (button((Rectangle){ x, y + 328, 284, 50 }, "Create World", true, true) || enter()) {
        unsigned long long seed = strtoull(m->new_seed, NULL, 10);
        if (seed > UINT32_MAX)
            menu_set_error(m, "Enter a seed between 0 and 4294967295.");
        else {
            MenuEvent ev = make_event(MENU_EVENT_CREATE_WORLD);
            save_clean_name(m->new_name, ev.name, sizeof(ev.name));
            ev.seed = (uint32_t)seed;
            ev.seasons = m->new_seasons;
            ev.difficulty = m->new_difficulty;
            return ev;
        }
    }
    if (button((Rectangle){ x + 296, y + 328, 284, 50 }, "Cancel", false, true) || IsKeyPressed(KEY_ESCAPE)) {
        m->screen = m->back_to_worlds ? MENU_SCREEN_WORLDS : MENU_SCREEN_MAIN;
        m->error_timer = 0;
    }
    return no_event();
}

static void thumbnail(Menu *m, int pos, const char *file, Rectangle r) {
    if (pos >= 16) return;
    if (pos >= m->thumb_count || strcmp(m->thumb_files[pos], file)) {
        if (pos < m->thumb_count && m->thumb_tex[pos].id) UnloadTexture(m->thumb_tex[pos]);
        char path[1450];
        snprintf(path, sizeof path, "%s/%.*s.png", m->thumbs_dir, (int)strlen(file) - 4, file);
        m->thumb_tex[pos] = FileExists(path) ? LoadTexture(path) : (Texture2D){ 0 };
        snprintf(m->thumb_files[pos], SAVE_FILE_MAX, "%s", file);
        if (pos >= m->thumb_count) m->thumb_count = pos + 1;
    }
    Texture2D tex = m->thumb_tex[pos];
    if (tex.id)
        DrawTexturePro(tex, (Rectangle){ 0, 0, tex.width, tex.height }, r, (Vector2){ 0 }, 0, WHITE);
    else {
        DrawRectangleRec(r, (Color){ 97, 160, 197, 255 });
        for (int i = 0; i < 7; i++) {
            int ht = 12 + abs(3 - i) * 6;
            DrawRectangle(r.x + i * 16, r.y + 63 - ht, 16, ht, (Color){ 98, 73, 53, 255 });
            DrawRectangle(r.x + i * 16, r.y + 63 - ht, 16, 6, (Color){ 120, 176, 68, 255 });
        }
    }
    DrawRectangleLinesEx(r, 2, BLACK);
}

static MenuEvent draw_import(Menu *m) {
    Rectangle p = panel(740, 330, "Import World");
    int x = p.x + 30, y = p.y;
    ui_text("Drop a ZIP here or paste its path with Ctrl+V.", x, y + 80, 20, WHITE);
    field((Rectangle){ x, y + 118, 680, 48 }, m->import_path, sizeof m->import_path, "Path to ZIP", true,
          false, m->time);
    ui_text("Your world will be added as a new save.", x, y + 188, 18, dim);
    if ((button((Rectangle){ x, y + 250, 334, 46 }, "Import", true, *m->import_path) || enter()) &&
        *m->import_path)
        return make_event(MENU_EVENT_IMPORT);
    if (button((Rectangle){ x + 346, y + 250, 334, 46 }, "Cancel", false, true) || IsKeyPressed(KEY_ESCAPE))
        m->screen = MENU_SCREEN_WORLDS;
    return no_event();
}

/* Join a LAN game: a live discovery list plus a manual address. */
static MenuEvent join_event(Menu *m, const NetGame *g) {
    net_discover_stop(); /* leaving the screen; the game takes over */
    MenuEvent ev = make_event(MENU_EVENT_JOIN_GAME);
    snprintf(ev.name, sizeof ev.name, "%.32s:%d", g->ip, g->port);
    /* The name other players see; printable characters, default "Player". */
    size_t n = 0;
    for (const char *p = m->join_name; *p && n + 1 < sizeof ev.player; p++)
        if ((unsigned char)*p >= ' ') ev.player[n++] = *p;
    ev.player[n] = 0;
    if (!n) snprintf(ev.player, sizeof ev.player, "Player");
    return ev;
}

static MenuEvent draw_join(Menu *m) {
    Rectangle p = panel(740, 534, "Join a LAN Game");
    int x = p.x + 30, y = p.y;
    m->join_count = net_discover_list(m->join_games, NET_JOIN_MAX);
    ui_text("Games on your network:", x, y + 74, 20, WHITE);
    if (!m->join_count)
        ui_text("Looking for games... (they appear within a few seconds)", x, y + 106, 17, dim);
    int sel = m->join_selected;
    if (IsKeyPressed(KEY_TAB)) m->join_manual_focus = !m->join_manual_focus;
    if (m->join_manual_focus) sel = -1;
    for (int i = 0; i < m->join_count && i < 6; i++) {
        Rectangle r = { x, y + 96 + i * 44, 680, 40 };
        if (!m->join_manual_focus) {
            if (view.moved && over(r)) sel = i;
            if (view.click && over(r)) {
                if (m->join_selected == i) return join_event(m, &m->join_games[i]); /* double click */
                sel = i;
            }
        }
        ui_slot(r, false, sel == i);
        char line[128];
        snprintf(line, sizeof line, "%s  -  %s:%d  (%d playing)", m->join_games[i].name, m->join_games[i].ip,
                 m->join_games[i].port, m->join_games[i].players);
        ui_text(line, r.x + 12, r.y + 11, 18, sel == i ? gold : WHITE);
    }
    m->join_selected = sel < 0 ? m->join_selected : sel;
    /* Manual entry for hosts the broadcast cannot reach. */
    ui_text("Or type an address (for example 192.168.1.20:7777):", x, y + 364, 17, dim);
    field((Rectangle){ x, y + 390, 480, 42 }, m->join_manual, sizeof m->join_manual, "IP:Port",
          m->join_manual_focus, false, m->time);
    if (button((Rectangle){ x + 494, y + 390, 186, 42 }, "Connect", true, *m->join_manual) &&
        *m->join_manual) {
        NetGame g = { 0 };
        char *colon = strchr(m->join_manual, ':');
        snprintf(g.ip, sizeof g.ip, "%.*s", colon ? (int)(colon - m->join_manual) : (int)strlen(m->join_manual),
                 m->join_manual);
        g.port = colon ? atoi(colon + 1) : 7777;
        if (g.ip[0] && g.port > 0 && g.port < 65536) return join_event(m, &g);
    }
    /* The name other players will see. */
    field((Rectangle){ x, y + 444, 480, 42 }, m->join_name, sizeof m->join_name, "Your name (Player)",
          !m->join_manual_focus, false, m->time);
    if (enter() && !m->join_manual_focus && m->join_count > 0 && m->join_selected >= 0 &&
        m->join_selected < m->join_count)
        return join_event(m, &m->join_games[m->join_selected]);
    if (button((Rectangle){ x + 300, y + 500, 340, 44 }, T("Back"), false, true) || IsKeyPressed(KEY_ESCAPE)) {
        net_discover_stop();
        m->screen = MENU_SCREEN_MAIN;
    }
    return no_event();
}

/* The mod list. Reads the game's registry via mods_active(); toggles update
 * the working copy of the disabled list and ask main to rescan. */
static MenuEvent draw_mods(Menu *m) {
    Rectangle p = panel(740, 512, T("Mods"));
    int x = p.x + 30, w = p.width - 60, y = p.y;
    static const Color warn = { 255, 165, 146, 255 };
    const Mods *mods = mods_active();
    int count = mods ? mods->count : 0;
    ui_text(T("Mods are folders in the mods directory next to the game."), x, y + 64, 17, dim);
    if (!count) {
        ui_center(T("No mods found"), view.w / 2, y + 170, 26, gold);
        ui_center(T("Drop a mod folder into the mods directory and it will appear here."), view.w / 2,
                  y + 214, 18, dim);
        ui_center(T("The examples folder of the WildLands download has one to try."), view.w / 2, y + 240,
                  17, dim);
    }
    int visible = 7;
    int max_scroll = count > visible ? count - visible : 0;
    if (count) {
        float wheel = GetMouseWheelMove();
        if (wheel) m->mods_scroll = clamp_int(m->mods_scroll + (wheel > 0 ? -1 : 1), 0, max_scroll);
    }
    m->mods_scroll = clamp_int(m->mods_scroll, 0, max_scroll);
    int sel = clamp_int(m->mods_selected, 0, count ? count - 1 : 0);
    if (count) sel = navigate(sel, count);
    bool toggle = false;
    for (int i = 0; i < visible && m->mods_scroll + i < count; i++) {
        int index = m->mods_scroll + i;
        const Mod *mod = &mods->items[index];
        Rectangle r = { x, y + 88 + i * 46, w, 42 };
        if (view.moved && over(r)) sel = index;
        if (view.click && over(r)) {
            toggle = true; /* a click on a row toggles that mod */
            sel = index;
        }
        bool on = mods_enabled(mod);
        ui_slot(r, false, sel == index);
        char left[96];
        snprintf(left, sizeof left, "%s  %s", mod->name[0] ? mod->name : mod->id, mod->version);
        ui_text(left, r.x + 12, r.y + 11, 18, sel == index ? gold : WHITE);
        const char *state =
            on ? T("Enabled") : !strcmp(mod->problem, "disabled") ? T("Disabled") : mod->problem;
        int size = ui_fit(state, 17, 210);
        ui_text(state, r.x + r.width - 12 - MeasureText(state, size), r.y + 12, size, on ? green : warn);
    }
    m->mods_selected = sel;
    const Mod *chosen = count ? &mods->items[sel] : NULL;
    bool off = chosen && mods_disabled(m->settings_view.disabled_mods, chosen->id);
    if (count) {
        if (button((Rectangle){ x, y + 424, 230, 44 }, off ? T("Enable") : T("Disable"), true, true) ||
            enter())
            toggle = true;
        if (button((Rectangle){ x + 240, y + 424, 230, 44 }, T("Open Mods Folder"), false, true))
            return make_event(MENU_EVENT_OPEN_MODS_FOLDER);
        if (button((Rectangle){ x + 470, y + 424, w - 470, 44 }, T("Back"), false, true) ||
            IsKeyPressed(KEY_ESCAPE)) {
            m->screen = MENU_SCREEN_MAIN;
            return no_event();
        }
        if (toggle && chosen) {
            mods_toggle(m->settings_view.disabled_mods, sizeof m->settings_view.disabled_mods, chosen->id);
            return make_event(MENU_EVENT_MODS_CHANGED);
        }
    } else if (button((Rectangle){ x + w / 2 - 160, y + 420, 320, 44 }, T("Back"), true, true) ||
               IsKeyPressed(KEY_ESCAPE)) {
        m->screen = MENU_SCREEN_MAIN;
    }
    ui_center(T("Data packs apply immediately. Replaced textures and sounds need a restart."),
              view.w / 2, y + 482, 16, dim);
    return no_event();
}

static MenuEvent draw_worlds(Menu *m, const SaveInfo *saves, int count) {
    Rectangle p = panel(clamp_int(view.w - 80, 800, 1020), clamp_int(view.h - 68, 526, 790), "Saved Worlds");
    int x = p.x + 26, w = p.width - 52, y = p.y + 75;
    int bar = p.y + p.height - 120;
    bool editing = m->rename_index >= 0;
    bool confirming = m->delete_confirm >= 0;
    bool normal = !editing && !confirming;
    if (button((Rectangle){ x, p.y + 18, 172, 40 }, m->sort_mode ? "Sort by Name" : "Sort by Recent", false,
               normal) ||
        (normal && IsKeyPressed(KEY_R))) {
        m->sort_mode ^= 1;
        m->last_click_index = -1;
    }
    if (button((Rectangle){ x + w - 172, p.y + 18, 172, 40 }, "Open Exports", false, normal))
        return make_event(MENU_EVENT_OPEN_EXPORTS);

    /* world_selected is always a save index. Navigate using its sorted position. */
    int order[SAVE_LIST_MAX], pos = 0;
    for (int i = 0; i < count; i++) {
        int j = i;
        while (m->sort_mode && j > 0 && strcmp(saves[order[j - 1]].name, saves[i].name) > 0) {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = i;
    }
    for (int i = 0; i < count; i++)
        if (order[i] == m->world_selected) pos = i;
    int visible = (bar - y - 10) / 86;
    if (count && normal) {
        pos = navigate(pos, count);
        float wheel = GetMouseWheelMove();
        if (wheel) {
            m->world_scroll =
                clamp_int(m->world_scroll + (wheel > 0 ? -1 : 1), 0, count > visible ? count - visible : 0);
            pos = clamp_int(pos, m->world_scroll, m->world_scroll + visible - 1);
        }
        m->world_selected = order[pos];
    }
    m->world_scroll = clamp_int(m->world_scroll, pos - visible + 1, pos);
    m->world_scroll = clamp_int(m->world_scroll, 0, count > visible ? count - visible : 0);
    if (!count) {
        ui_center("No saved worlds yet", view.w / 2, (bar + y) / 2 - 36, 26, gold);
        ui_center("Create a new world or import a ZIP to start exploring.", view.w / 2, (bar + y) / 2 + 8, 18,
                  dim);
    } else if (count > visible) {
        int track = visible * 86 - 6;
        DrawRectangle(x + w + 7, y, 5, track, BLACK);
        DrawRectangle(x + w + 7, y + track * m->world_scroll / count, 5, track * visible / count, gold);
    }

    bool play = false;
    for (int i = 0; i < visible && i + m->world_scroll < count; i++) {
        int index = order[i + m->world_scroll];
        const SaveInfo *s = &saves[index];
        Rectangle r = { x, y + i * 86, w, 80 };
        if (normal && over(r) && view.click) {
            play = m->last_click_index == index && GetTime() - m->last_click_time < 0.4;
            m->last_click_index = m->world_selected = index;
            m->last_click_time = GetTime();
        }
        bool active = index == m->world_selected;
        ui_slot(r, true, over(r) && normal);
        if (active) DrawRectangleLinesEx(r, 3, gold);
        thumbnail(m, i, s->file, (Rectangle){ x + 9, r.y + 8, 112, 63 });
        if (index == m->rename_index)
            field((Rectangle){ x + 134, r.y + 6, w - 148, 38 }, m->rename_buf, sizeof m->rename_buf,
                  "New World", true, false, m->time);
        else {
            ui_text(s->name, x + 134, r.y + 12, ui_fit(s->name, 22, w - 270), WHITE);
            if (index == 0) ui_text("Continue", x + w - 110, r.y + 14, 18, green);
        }
        char played[40], date[40], detail[192];
        format_playtime(s->play_seconds, played, sizeof played);
        format_date(s->last_played, date, sizeof date);
        snprintf(detail, sizeof detail, "Seed %u   |   %u edits   |   %s   |   %s", s->seed, s->edit_count,
                 played, date);
        ui_text(detail, x + 134, r.y + 48, ui_fit(detail, 17, w - 150), dim);
    }
    MenuEvent ev = no_event();
    if (count) {
        const SaveInfo *s = &saves[m->world_selected];
        snprintf(ev.file, sizeof ev.file, "%s", s->file);
        ev.seed = s->seed;
    }
    if (!normal) {
        ui_center(editing ? "Enter the new name above" : "Permanently delete the selected world?", view.w / 2,
                  bar + 8, 20, confirming ? (Color){ 255, 149, 130, 255 } : gold);
        if (button((Rectangle){ x, bar + 52, w / 2 - 5, 44 }, editing ? "Save Name" : "Confirm Delete",
                   editing, true) ||
            enter() || (confirming && IsKeyPressed(KEY_DELETE))) {
            if (editing) save_clean_name(m->rename_buf, ev.name, sizeof ev.name);
            ev.type = editing ? MENU_EVENT_RENAME_WORLD : MENU_EVENT_DELETE_WORLD;
            m->rename_index = m->delete_confirm = -1;
        }
        if (button((Rectangle){ x + w / 2 + 5, bar + 52, w / 2 - 5, 44 }, "Cancel", false, true) ||
            IsKeyPressed(KEY_ESCAPE))
            m->rename_index = m->delete_confirm = -1;
        return ev;
    }
    const char *labels[] = { T("Play Selected"), T("New World"), T("Import ZIP"), T("Export ZIP"),
                             T("Rename"),        T("Copy Seed"), T("Delete"),     T("Back") };
    int action = -1;
    for (int i = 0; i < 8; i++) {
        bool enabled = count || i == 1 || i == 2 || i == 7;
        Rectangle r = { x + (i % 4) * (w + 8) / 4, bar + 52 * (i / 4), (w + 8) / 4 - 8, 44 };
        if (button(r, labels[i], i == (count ? 0 : 1), enabled)) action = i;
    }
    if (play || (count && enter())) action = 0;
    if (IsKeyPressed(KEY_N)) action = 1;
    if (count && IsKeyPressed(KEY_C)) action = 5;
    if (count && IsKeyPressed(KEY_DELETE)) action = 6;
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACKSPACE)) action = 7;
    if (action >= 0) m->last_click_index = -1;
    switch (action) {
    case 0: ev.type = MENU_EVENT_LOAD_WORLD; break;
    case 1:
        m->back_to_worlds = true;
        menu_open_new_world(m);
        ev.type = MENU_EVENT_SHOW_NEW_WORLD;
        break;
    case 2:
        m->import_path[0] = 0;
        m->screen = MENU_SCREEN_IMPORT;
        break;
    case 3: ev.type = MENU_EVENT_EXPORT; break;
    case 4:
        m->rename_index = m->world_selected;
        snprintf(m->rename_buf, sizeof m->rename_buf, "%s", saves[m->world_selected].name);
        break;
    case 5: ev.type = MENU_EVENT_COPY_SEED; break;
    case 6: m->delete_confirm = m->world_selected; break;
    case 7:
        m->screen = MENU_SCREEN_MAIN;
        ev.type = MENU_EVENT_SHOW_MAIN;
        break;
    }
    return ev;
}

typedef struct Option {
    const char *label;
    bool *toggle;
    int *number;
    float *slider;
    float lo, hi, step;
    const char *suffix;
} Option;

static bool option_widget(Menu *m, int index, Rectangle r, Option o, bool focus) {
    bool hover = over(r);
    int delta = focus ? IsKeyPressed(KEY_RIGHT) - IsKeyPressed(KEY_LEFT) : 0;
    bool change = false;
    char label[100];
    if (o.toggle) {
        change = (hover && view.click) || delta || (focus && IsKeyPressed(KEY_SPACE));
        if (change) *o.toggle = !*o.toggle;
        snprintf(label, sizeof label, "%s: %s", o.label, *o.toggle ? "ON" : "OFF");
        ui_button(r, label, 18, *o.toggle, false, focus || hover);
    } else if (o.slider) {
        float old = *o.slider;
        if (hover && view.click) m->dragging = index;
        float value = old + delta * o.step;
        if (m->dragging == index) value = o.lo + (view.mouse.x - r.x - 9) / (r.width - 18) * (o.hi - o.lo);
        if (delta || m->dragging == index)
            *o.slider = fminf(o.hi, fmaxf(o.lo, roundf(value / o.step) * o.step));
        change = old != *o.slider;
        ui_slot(r, true, false);
        float t = (*o.slider - o.lo) / (o.hi - o.lo);
        DrawRectangle(r.x + 2, r.y + 2, (r.width - 4) * t, r.height - 4, (Color){ 54, 100, 47, 255 });
        DrawRectangle(r.x + (r.width - 16) * t, r.y + r.height - 7, 16, 5, gold);
        if (hover || focus) DrawRectangleLinesEx(r, 2, gold);
        snprintf(label, sizeof label, o.step == 1 ? "%s: %.0f" : "%s: %.2f", o.label, *o.slider);
        ui_center(label, r.x + r.width / 2, r.y + r.height / 2 - 9, 18, WHITE);
    } else {
        int old = *o.number;
        int d = r.height;
        ui_slot(r, true, false);
        if (button((Rectangle){ r.x, r.y, d, d }, "-", false, old > o.lo)) delta = -1;
        if (button((Rectangle){ r.x + r.width - d, r.y, d, d }, "+", false, old < o.hi)) delta = 1;
        if (delta) *o.number = clamp_int(old + delta * (int)o.step, o.lo, o.hi);
        change = old != *o.number;
        if (focus) DrawRectangleLinesEx(r, 2, gold);
        if (!*o.number && o.number == &m->settings_view.fps_limit)
            snprintf(label, sizeof label, "FPS: Unlimited");
        else if (!*o.number && o.number == &m->settings_view.autosave_seconds)
            snprintf(label, sizeof label, "Autosave: OFF");
        else
            snprintf(label, sizeof label, "%s: %d%s", o.label, *o.number, o.suffix);
        ui_center(label, r.x + r.width / 2, r.y + r.height / 2 - 9, ui_fit(label, 18, r.width - 2 * d - 8),
                  WHITE);
    }
    return change;
}

static MenuEvent settings_body(Menu *m) {
    Settings *s = &m->settings_view;
    Rectangle p = panel(820, 548, "Settings");
    int x = p.x + 30, y = p.y;
    bool capturing = m->settings_captured >= 0;
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) m->dragging = -1;
    const char *tabs[] = { "Video", "Controls", "Gameplay" };
    if (!capturing && IsKeyPressed(KEY_TAB)) {
        m->reset_confirm = false;
        m->settings_tab = (m->settings_tab + 1) % 3;
        m->settings_row = 0;
        m->dragging = -1;
    }
    for (int i = 0; i < 3; i++) {
        if (button((Rectangle){ x + i * 256, y + 62, 248, 40 }, tabs[i], i == m->settings_tab, !capturing)) {
            m->settings_tab = i;
            m->settings_row = 0;
            m->reset_confirm = false;
        }
    }

    Option video[] = { { "Render Distance", NULL, &s->render_distance, NULL, SETTINGS_RENDER_MIN,
                         SETTINGS_RENDER_MAX, 1, " chunks" },
                       { "Field of View", NULL, NULL, &s->fov, SETTINGS_FOV_MIN, SETTINGS_FOV_MAX, 1 },
                       { "VSync", &s->vsync },
                       { "FPS", NULL, &s->fps_limit, NULL, 0, 480, 15, "" },
                       { "UI Scale", NULL, &s->ui_scale, NULL, 75, 150, 5, "%" },
                       { "Clouds", &s->clouds } };
    Option controls[] = { { "Mouse Sensitivity", NULL, NULL, &s->mouse_sensitivity, 0.2f, 3, 0.01f },
                          { "Invert Mouse Y", &s->invert_y },
                          { "Smooth Camera", &s->smooth_camera },
                          { "Gamepad", &s->gamepad_enabled },
                          /* Accessibility (item 12) */
                          { "High Contrast", &s->high_contrast },
                          { "Reduced Motion", &s->reduce_motion },
                          { "Sound Subtitles", &s->subtitles },
                          { "Colour-blind Palette (0-2)", NULL, &s->colour_blind, NULL, 0, 2, 1, "" },
                          { "Language (file number)", NULL, &s->language, NULL, 0, 63, 1, "" },
                          { "Stick Dead Zone", NULL, NULL, &s->gamepad_deadzone, 0.05f, 0.40f, 0.01f } };
    Option gameplay[] = { { "Master Volume", NULL, &s->volume_master, NULL, 0, 100, 5, "%" },
                          { "Music Volume", NULL, &s->volume_music, NULL, 0, 100, 5, "%" },
                          { "Weather Particles", &s->particles },
                          { "View Bobbing", &s->view_bobbing },
                          { "Day Length", NULL, &s->day_length_min, NULL, 2, 60, 1, " min" },
                          { "Autosave", NULL, &s->autosave_seconds, NULL, 0, 600, 15, " sec" },
                          { "Debug Overlay", &s->show_debug },
                          { "Show Help", &s->show_help },
                          { "Guided Tips", &s->guided_tips },
                          { T("Tap-to-Sprint"), &s->sprint_toggle },
                          { T("Tap-to-Fly"), &s->fly_toggle } };
    bool keys = m->settings_tab == 1;
    Option *options = keys ? controls : m->settings_tab == 0 ? video : gameplay;
    int count = (keys                   ? sizeof controls
                 : m->settings_tab == 0 ? sizeof video
                                        : sizeof gameplay) /
                sizeof(Option);
    int total = count + (keys ? BIND_COUNT : 0);
    if (!capturing) {
        if (IsKeyPressed(KEY_UP)) m->settings_row = (m->settings_row + total - 1) % total;
        if (IsKeyPressed(KEY_DOWN)) m->settings_row = (m->settings_row + 1) % total;
    }
    bool changed = false;
    for (int i = 0; i < count; i++) {
        Rectangle r = { x + i % 2 * 384, y + (keys ? 116 : 136) + i / 2 * (keys ? 40 : 57), 376,
                        keys ? 34 : 46 };
        if (!capturing && view.click && over(r)) m->settings_row = i;
        if (capturing)
            ui_button(r, options[i].label, 17, false, true, false);
        else
            changed |= option_widget(m, i, r, options[i], m->settings_row == i);
    }
    if (keys) {
        ui_center(IsGamepadAvailable(0) ? "Gamepad connected" : "No gamepad connected", x + 572, y + 205, 16,
                  dim);
        ui_center(capturing ? "Press a key or Esc to cancel" : "Select a binding to change it", view.w / 2,
                  y + 239, 17, gold);
        for (int i = 0; i < BIND_COUNT; i++) {
            Rectangle r = { x + i % 2 * 384, y + 265 + i / 2 * 34, 376, 30 };
            bool focus = m->settings_row == count + i;
            char label[80];
            snprintf(label, sizeof label, "%s   /   %s", keybinds_action_label(i),
                     m->settings_captured == i ? "..." : keybinds_name(m->binds_view.keys[i]));
            ui_button(r, label, 16, m->settings_captured == i, false, focus || (!capturing && over(r)));
            if (!capturing && ((view.click && over(r)) || (focus && IsKeyPressed(KEY_SPACE)))) {
                m->settings_captured = i;
                m->settings_row = count + i;
            }
        }
        if (capturing) {
            int k = GetKeyPressed();
            if (k == KEY_ESCAPE || view.click)
                m->settings_captured = -1;
            else if (k > 0 && k < 512) {
                int conflict = keybinds_find_conflict(&m->binds_view, k, m->settings_captured);
                if (conflict >= 0)
                    menu_set_error(m, TextFormat("Already assigned to %s", keybinds_action_label(conflict)));
                else if (k == KEY_F2 || k == KEY_F6 || k == KEY_G || k == KEY_I ||
                         (k >= KEY_ONE && k <= KEY_NINE))
                    menu_set_error(m, "Reserved for screenshots, inventory or the hotbar.");
                else {
                    m->binds_view.keys[m->settings_captured] = k;
                    changed = true;
                }
                m->settings_captured = -1;
            }
        }
    } else if (m->settings_tab == 0) {
        static const char *names[] = { "Potato", "Low", "Balanced", "High", "Ultra" };
        static const int radius[] = { 2, 3, 5, 7, 10 };
        ui_center("Performance preset", view.w / 2, y + 320, 19, gold);
        for (int i = 0; i < 5; i++) {
            bool active =
                s->render_distance == radius[i] && s->clouds == (i >= 2) && s->particles == (i >= 1);
            if (button((Rectangle){ x + i * 154, y + 352, 144, 42 }, names[i], active, true)) {
                s->render_distance = radius[i];
                s->clouds = i >= 2;
                s->particles = i >= 1;
                changed = true;
            }
        }
        ui_center("Presets adjust draw distance, clouds and particles.", view.w / 2, y + 412, 17, dim);
        ui_center(TextFormat("%d x %d pixels", GetRenderWidth(), GetRenderHeight()), view.w / 2, y + 439, 16,
                  dim);
    }
    bool reset = button((Rectangle){ x, y + 482, 376, 42 },
                        m->reset_confirm ? "Confirm Reset" : "Reset to Defaults", false, !capturing);
    if (reset && m->reset_confirm) {
        settings_defaults(s);
        keybinds_defaults(&m->binds_view);
        changed = true;
    }
    if (view.click) m->reset_confirm = reset && !m->reset_confirm;
    if (button((Rectangle){ x + 384, y + 482, 376, 42 }, "Done", true, !capturing) ||
        (!capturing && (enter() || IsKeyPressed(KEY_ESCAPE)))) {
        m->screen = MENU_SCREEN_MAIN;
        return make_event(MENU_EVENT_SETTINGS_SAVED);
    }
    return make_event(changed ? MENU_EVENT_SETTINGS_CHANGED : MENU_EVENT_NONE);
}

MenuEvent menu_draw_settings(Menu *m, float dt) {
    begin_menu(m, dt, true);
    MenuEvent event = settings_body(m);
    end_menu(m);
    return event;
}

MenuEvent menu_draw_screen(Menu *m, float dt, const SaveInfo *saves, int count) {
    begin_menu(m, dt, m->screen != MENU_SCREEN_MAIN);
    if (IsFileDropped()) {
        FilePathList paths = LoadDroppedFiles();
        if (paths.count == 1 && strlen(paths.paths[0]) < sizeof m->import_path &&
            (m->screen == MENU_SCREEN_IMPORT ||
             (m->screen == MENU_SCREEN_WORLDS && m->rename_index < 0 && m->delete_confirm < 0))) {
            snprintf(m->import_path, sizeof m->import_path, "%s", paths.paths[0]);
            m->screen = MENU_SCREEN_IMPORT;
        }
        UnloadDroppedFiles(paths);
    }
    MenuEvent ev;
    switch (m->screen) {
    case MENU_SCREEN_MAIN: ev = draw_main(m); break;
    case MENU_SCREEN_WORLDS: ev = draw_worlds(m, saves, count); break;
    case MENU_SCREEN_IMPORT: ev = draw_import(m); break;
    case MENU_SCREEN_JOIN:
        net_discover_start();
        ev = draw_join(m);
        break;
    case MENU_SCREEN_NEW_WORLD: ev = draw_new_world(m); break;
    case MENU_SCREEN_SETTINGS: ev = settings_body(m); break;
    case MENU_SCREEN_MODS: ev = draw_mods(m); break;
    default: ev = draw_info(m); break;
    }
    end_menu(m);
    return ev;
}

MenuEvent menu_draw_pause_stats(Menu *m, float dt, const char *world_name, bool can_save, const char *status,
                                const PauseStats *stats, bool lan_open) {
    begin_menu(m, dt, true);
    int cx = view.w / 2, y = (view.h - 522) / 2;
    ui_center("Game Paused", cx, y, 40, WHITE);
    const char *name = world_name ? world_name : "Temporary world";
    ui_center(name, cx, y + 52, ui_fit(name, 20, 550), gold);
    if (stats) {
        ui_panel((Rectangle){ cx - 266, y + 92, 532, 110 });
        char time[40];
        format_playtime(stats->play_seconds, time, sizeof time);
        ui_text(time, cx - 236, y + 111, 17, WHITE);
        ui_text(TextFormat("%llu blocks changed", (unsigned long long)stats->edit_count), cx - 236, y + 139,
                17, WHITE);
        ui_text(TextFormat("%llu blocks traveled", (unsigned long long)stats->distance), cx - 236, y + 167,
                17, WHITE);
        ui_text(TextFormat("%s / %s", stats->biome, stats->weather), cx + 12, y + 111, 17, green);
        ui_text(TextFormat("%d chunks", stats->chunk_count), cx + 12, y + 139, 17, dim);
        ui_text(TextFormat("%d autosaves", stats->autosaves), cx + 12, y + 167, 17, dim);
    }
    const char *labels[] = { T("Resume"),
                             T("Settings"),
                             T("Save World"),
                             "World Rules",
                             "Open Saves Folder",
                             lan_open ? T("Close LAN") : T("Open to LAN"),
                             can_save ? "Save & Quit to Title" : "Return to Title",
                             "Quit to Desktop" };
    MenuEventType events[] = { MENU_EVENT_RESUME,
                               MENU_EVENT_OPEN_SETTINGS,
                               MENU_EVENT_SAVE,
                               MENU_EVENT_OPEN_RULES,
                               MENU_EVENT_OPEN_SAVES_FOLDER,
                               MENU_EVENT_OPEN_LAN,
                               MENU_EVENT_SAVE_QUIT_TITLE,
                               MENU_EVENT_QUIT_DESKTOP };
    int sel = navigate(m->pause_selected, 8);
    if (!can_save && sel == 2) sel = m->pause_selected == 1 ? 3 : 1;
    int clicked = -1;
    for (int i = 0; i < 8; i++) {
        /* Row 0: resume. Rows 1-3: two half-width buttons each. Row 4: full width. */
        int row = i == 0 ? 0 : i <= 6 ? 1 + (i - 1) / 2 : 4;
        Rectangle r = { cx - 270, y + 226 + row * 54, 540, 46 };
        if (i >= 1 && i <= 6) r.width = 265;
        if (i == 2 || i == 4 || i == 6) r.x += 275;
        bool disabled = i == 2 && !can_save;
        if (view.moved && over(r) && !disabled) {
            sel = i;
            if (view.click) clicked = i;
        }
        ui_button(r, labels[i], 20, i == 0, disabled, sel == i);
    }
    m->pause_selected = sel;
    if (enter()) clicked = sel;
    if (status) ui_center(status, cx, y + 504, ui_fit(status, 18, view.w - 32), green);
    end_menu(m);
    return clicked < 0 ? no_event() : make_event(events[clicked]);
}

MenuEvent menu_draw_pause(Menu *m, float dt, const char *name, bool save, const char *status,
                         bool lan_open) {
    return menu_draw_pause_stats(m, dt, name, save, status, NULL, lan_open);
}

MenuEvent menu_draw_death(Menu *m, float dt, const Survival *sv, bool persistent) {
    bool hardcore = sv->rules.difficulty == DIFF_HARDCORE;
    begin_menu(m, dt, false);
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), (Color){ 80, 10, 10, 150 });
    int cx = view.w / 2, y = view.h / 2 - 150;
    ui_center(hardcore ? "Game Over" : "You Died", cx, y, 52, (Color){ 255, 90, 80, 255 });
    ui_center(death_message(sv), cx, y + 70, 24, WHITE);
    ui_center(TextFormat("Death %u   /   %s   /   X %lld  Y %lld  Z %lld", sv->deaths,
                         difficulty_name(sv->rules.difficulty), (long long)sv->death.x, (long long)sv->death.y,
                         (long long)sv->death.z),
              cx, y + 104, 17, dim);
    if (hardcore) ui_center("Hardcore worlds end with the first death.", cx, y + 128, 17, gold);
    /* Respawn choices come first (none in hardcore), then the title screen
     * and, for saved worlds, deletion. */
    typedef struct {
        const char *label;
        MenuEventType type;
    } DeathOption;
    DeathOption options[4];
    int total = 0;
    if (!hardcore) {
        if (sv->has_spawn) options[total++] = (DeathOption){ "Respawn at Bed", MENU_EVENT_RESPAWN };
        options[total++] = (DeathOption){ "Respawn at World Spawn", MENU_EVENT_RESPAWN_WORLD };
    }
    options[total++] = (DeathOption){ "Title Screen", MENU_EVENT_SAVE_QUIT_TITLE };
    if (persistent) options[total++] = (DeathOption){ "Delete World", MENU_EVENT_DELETE_WORLD };
    int sel = navigate(m->death_selected, total);
    int clicked = -1;
    for (int i = 0; i < total; i++) {
        Rectangle r = { cx - 190, y + 170 + i * 58, 380, 48 };
        bool danger = options[i].type == MENU_EVENT_DELETE_WORLD;
        if (view.moved && over(r)) {
            sel = i;
            if (view.click) clicked = i;
        }
        ui_button(r, danger && m->death_confirm ? "Click again to delete" : options[i].label, 20, i == 0 && !hardcore,
                  false, sel == i);
        if (danger)
            DrawRectangleLinesEx(r, 2, sel == i ? (Color){ 255, 120, 110, 255 } : (Color){ 120, 40, 36, 255 });
    }
    m->death_selected = sel;
    if (enter()) clicked = sel;
    MenuEvent ev = no_event();
    if (clicked >= 0) {
        if (options[clicked].type == MENU_EVENT_DELETE_WORLD && !m->death_confirm)
            m->death_confirm = true;
        else {
            ev = make_event(options[clicked].type);
            m->death_confirm = false;
        }
    }
    end_menu(m);
    return ev;
}

void menu_rules_edit(WorldRules *rules, int row) {
    if (!rules || row < 0 || row > 4) return;
    static const uint16_t DAY_LENGTHS[] = { 0, 2, 5, 10, 15, 20, 30, 60 };
    switch (row) {
    case 0:
        /* Hardcore is permanent; leaving it would resurrect a dead world. */
        if (rules->difficulty != DIFF_HARDCORE) rules->difficulty = (rules->difficulty + 1) % DIFF_COUNT;
        break;
    case 1: rules->hunger = (rules->hunger + 1) % HUNGER_COUNT; break;
    case 2: rules->keep_inventory = !rules->keep_inventory; break;
    case 3: rules->mob_griefing = !rules->mob_griefing; break;
    default: { /* Day length: Default follows the global setting, then fixed lengths. */
        int at = 0;
        for (size_t i = 0; i < sizeof DAY_LENGTHS / sizeof *DAY_LENGTHS; i++)
            if (rules->day_length_min == DAY_LENGTHS[i]) at = (int)i;
        rules->day_length_min = DAY_LENGTHS[(at + 1) % (sizeof DAY_LENGTHS / sizeof *DAY_LENGTHS)];
        break;
    }
    }
}

MenuEvent menu_draw_rules(Menu *m, float dt, WorldRules *rules) {
    begin_menu(m, dt, true);
    Rectangle p = panel(560, 400, "World Rules");
    int x = p.x + 36, y = p.y;
    bool hardcore = rules->difficulty == DIFF_HARDCORE;
    char rows[5][64];
    snprintf(rows[0], sizeof rows[0], "Difficulty: %s", difficulty_name(rules->difficulty));
    snprintf(rows[1], sizeof rows[1], "Hunger: %s", hunger_mode_name(rules->hunger));
    snprintf(rows[2], sizeof rows[2], "Keep Inventory: %s", rules->keep_inventory ? "ON" : "OFF");
    snprintf(rows[3], sizeof rows[3], "Mob Griefing: %s", rules->mob_griefing ? "ON" : "OFF");
    snprintf(rows[4], sizeof rows[4], "Day Length: %s",
             rules->day_length_min ? TextFormat("%u min", (unsigned)rules->day_length_min) : "Default");
    int sel = navigate(m->rules_selected, 6);
    int clicked = -1;
    for (int i = 0; i < 5; i++) {
        Rectangle r = { x, y + 66 + i * 52, 488, 44 };
        if (view.moved && over(r)) {
            sel = i;
            if (view.click) clicked = i;
        }
        ui_button(r, rows[i], 20, false, i == 0 && hardcore, sel == i);
    }
    Rectangle back = { x + 124, y + 318, 240, 44 };
    if (view.moved && over(back)) {
        sel = 5;
        if (view.click) clicked = 5;
    }
    ui_button(back, "Done", 20, true, false, sel == 5);
    m->rules_selected = sel;
    if (enter()) clicked = sel;
    if (clicked >= 0 && clicked < 5) menu_rules_edit(rules, clicked);
    ui_text("A hardcore world stays hardcore. Day Length Default follows the Settings value.",
            x, y + 330, 15, hardcore ? gold : dim);
    end_menu(m);
    return clicked == 4 || IsKeyPressed(KEY_ESCAPE) ? make_event(MENU_EVENT_RULES_DONE) : no_event();
}
