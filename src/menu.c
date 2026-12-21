#include "menu.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "raylib.h"

/* ------------------------------------------------------------------------- */
/* Palette                                                                   */
/* ------------------------------------------------------------------------- */

static const Color COL_TEXT = { 240, 244, 248, 255 };
static const Color COL_DIM = { 172, 184, 200, 255 };
static const Color COL_ACCENT = { 137, 221, 122, 255 };
static const Color COL_ACCENT_HOVER = { 164, 240, 148, 255 };
static const Color COL_ACCENT_TEXT = { 10, 26, 12, 255 };
static const Color COL_PANEL = { 11, 15, 26, 228 };
static const Color COL_PANEL_LINE = { 255, 255, 255, 48 };
static const Color COL_ERROR = { 255, 138, 138, 255 };

/* ------------------------------------------------------------------------- */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------- */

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

static bool point_in(Rectangle r) {
    return CheckCollisionPointRec(GetMousePosition(), r);
}

static bool enter_pressed(void) {
    return IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER);
}

static void shadow_text(const char *text, int x, int y, int size, Color color) {
    DrawText(text, x + 2, y + 2, size, (Color){ 0, 0, 0, 140 });
    DrawText(text, x, y, size, color);
}

static void centered_text(const char *text, float cx, float y, int size, Color color) {
    int tw = MeasureText(text, size);
    DrawText(text, (int)(cx - (float)tw * 0.5f), (int)y, size, color);
}

static void draw_button(Rectangle r, const char *label, int font_size, bool primary,
                        bool disabled, bool hover) {
    Color bg, border, text;
    if (disabled) {
        bg = (Color){ 32, 36, 48, 180 };
        border = (Color){ 255, 255, 255, 26 };
        text = (Color){ 122, 132, 148, 255 };
    } else if (primary) {
        bg = hover ? COL_ACCENT_HOVER : COL_ACCENT;
        border = hover ? (Color){ 255, 255, 255, 180 } : (Color){ 255, 255, 255, 110 };
        text = COL_ACCENT_TEXT;
    } else {
        bg = hover ? (Color){ 255, 255, 255, 40 } : (Color){ 17, 23, 38, 220 };
        border = hover ? (Color){ 255, 255, 255, 185 } : (Color){ 255, 255, 255, 68 };
        text = COL_TEXT;
    }
    float roundness = r.height > 60.0f ? 0.18f : 0.30f;
    DrawRectangleRounded(r, roundness, 8, bg);
    DrawRectangleRoundedLinesEx(r, roundness, 8, (primary && !disabled) || hover ? 2.0f : 1.5f, border);
    int tw = MeasureText(label, font_size);
    DrawText(label, (int)(r.x + (r.width - (float)tw) * 0.5f),
             (int)(r.y + (r.height - (float)font_size) * 0.5f) - 1, font_size, text);
}

static void backdrop_shade(bool strong) {
    int w = GetScreenWidth();
    int h = GetScreenHeight();
    if (strong) {
        DrawRectangle(0, 0, w, h, (Color){ 6, 10, 20, 150 });
        DrawRectangleGradientV(0, 0, w, h, (Color){ 4, 8, 16, 20 }, (Color){ 4, 8, 16, 110 });
    } else {
        DrawRectangleGradientH(0, 0, w, h, (Color){ 6, 10, 20, 205 }, (Color){ 6, 10, 20, 70 });
        DrawRectangleGradientV(0, 0, w, h, (Color){ 4, 8, 16, 10 }, (Color){ 4, 8, 16, 130 });
    }
}

static void format_playtime(uint64_t seconds, char *out, size_t out_size) {
    uint64_t mins = seconds / 60;
    if (mins < 1) snprintf(out, out_size, "%us played", (unsigned)seconds);
    else if (mins < 60) snprintf(out, out_size, "%llum played", (unsigned long long)mins);
    else snprintf(out, out_size, "%lluh %02llum played", (unsigned long long)(mins / 60),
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

static void draw_error_toast(const Menu *m, int w, int h) {
    if (m->error_timer <= 0.0f || m->error[0] == '\0') return;
    int tw = MeasureText(m->error, 16);
    if (tw > w - 80) tw = w - 80;
    float x = ((float)w - (float)tw) * 0.5f;
    float y = (float)h - 56.0f;
    Color bg = { 26, 12, 16, 232 };
    Color border = { 255, 120, 120, (unsigned char)(m->error_timer < 0.5f ? (int)(255.0f * m->error_timer / 0.5f) : 230) };
    Rectangle pill = { x - 18.0f, y - 9.0f, (float)tw + 36.0f, 36.0f };
    DrawRectangleRounded(pill, 0.5f, 8, bg);
    DrawRectangleRoundedLinesEx(pill, 0.5f, 8, 1.5f, border);
    DrawText(m->error, (int)x, (int)y, 16, COL_ERROR);
}

/* ------------------------------------------------------------------------- */
/* Public state helpers                                                      */
/* ------------------------------------------------------------------------- */

void menu_init(Menu *m) {
    memset(m, 0, sizeof(*m));
    m->screen = MENU_SCREEN_MAIN;
    m->delete_confirm = -1;
    m->last_click_index = -1;
    m->last_click_time = -10.0;
}

void menu_worlds_changed(Menu *m, int save_count) {
    int max_index = save_count > 0 ? save_count - 1 : 0;
    m->world_selected = clamp_int(m->world_selected, 0, max_index);
    m->delete_confirm = -1;
    m->last_click_index = -1;
    if (m->world_scroll > max_index) m->world_scroll = max_index;
    if (m->world_scroll < 0) m->world_scroll = 0;
}

void menu_open_new_world(Menu *m) {
    m->screen = MENU_SCREEN_NEW_WORLD;
    m->new_name[0] = '\0';
    m->new_seed[0] = '\0';
    m->new_focus = 0;
    m->error_timer = 0.0f;
    m->error[0] = '\0';
}

void menu_set_error(Menu *m, const char *msg) {
    if (!m || !msg) return;
    snprintf(m->error, sizeof(m->error), "%s", msg);
    m->error_timer = 4.5f;
}

/* ------------------------------------------------------------------------- */
/* Main menu                                                                 */
/* ------------------------------------------------------------------------- */

static MenuEvent draw_main(Menu *m) {
    int w = GetScreenWidth();
    int h = GetScreenHeight();

    int pad_x = w * 7 / 100;
    if (pad_x < 48) pad_x = 48;

    int title_size = (h >= 680) ? 92 : 70;
    int ty = (h >= 680) ? h * 16 / 100 : 64;

    const char *t1 = "Wild";
    const char *t2 = "Lands";
    int w1 = MeasureText(t1, title_size);
    int w2 = MeasureText(t2, title_size);

    DrawText(t1, pad_x + 4, ty + 4, title_size, (Color){ 0, 0, 0, 130 });
    DrawText(t2, pad_x + w1 + 4, ty + 4, title_size, (Color){ 0, 0, 0, 130 });
    DrawText(t1, pad_x, ty, title_size, (Color){ 246, 250, 246, 255 });
    DrawText(t2, pad_x + w1, ty, title_size, COL_ACCENT);

    int underline_y = ty + title_size + 8;
    DrawRectangle(pad_x + 4, underline_y, w1 + w2, 4, (Color){ 137, 221, 122, 200 });
    shadow_text("A voxel sandbox adventure in the making", pad_x + 4, underline_y + 18, 21,
                (Color){ 228, 236, 244, 235 });

    const char *labels[3] = { "Play", "Create New World", "Quit" };
    float bw = 350.0f, bh = 58.0f, gap = 14.0f;
    float bx = (float)pad_x;
    float by = (float)underline_y + 96.0f;
    float total_h = 3.0f * bh + 2.0f * gap;
    if (by + total_h > (float)h - 72.0f) by = (float)h - 72.0f - total_h;
    if (by < (float)underline_y + 78.0f) by = (float)underline_y + 78.0f;

    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) {
        m->main_selected = (m->main_selected + 2) % 3;
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) {
        m->main_selected = (m->main_selected + 1) % 3;
    }

    int clicked = -1;
    for (int i = 0; i < 3; i++) {
        Rectangle r = { bx, by + (float)i * (bh + gap), bw, bh };
        bool hover = point_in(r);
        if (hover) m->main_selected = i;
        draw_button(r, labels[i], 24, i == 0, false, i == m->main_selected);
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) clicked = i;
    }
    if (enter_pressed()) clicked = m->main_selected;

    if (clicked == 0) {
        m->screen = MENU_SCREEN_WORLDS;
        m->delete_confirm = -1;
        m->last_click_index = -1;
        return make_event(MENU_EVENT_SHOW_WORLDS);
    }
    if (clicked == 1) {
        menu_open_new_world(m);
        return make_event(MENU_EVENT_SHOW_NEW_WORLD);
    }
    if (clicked == 2) return make_event(MENU_EVENT_QUIT);

    int foot_y = h - 34;
    shadow_text("Early prototype  |  Faded Dream Games Project", pad_x, foot_y, 15,
                (Color){ 214, 224, 236, 205 });
    const char *foot_r = "Worlds are saved in ./saved_worlds next to the executable";
    int frw = MeasureText(foot_r, 15);
    shadow_text(foot_r, w - frw - pad_x, foot_y, 15, (Color){ 214, 224, 236, 205 });

    return no_event();
}

/* ------------------------------------------------------------------------- */
/* Saved worlds list                                                         */
/* ------------------------------------------------------------------------- */

static MenuEvent draw_worlds(Menu *m, const SaveInfo *saves, int save_count) {
    int w = GetScreenWidth();
    int h = GetScreenHeight();

    int pw = w - 120;
    if (pw > 1040) pw = 1040;
    if (pw < 660) pw = w - 40;
    int ph = h - 80;
    if (ph > 680) ph = 680;
    if (ph < 380) ph = h - 30;
    if (pw > w - 30) pw = w - 30;

    float px = (float)(w - pw) / 2.0f;
    float py = (float)(h - ph) / 2.0f;
    Rectangle panel = { px, py, (float)pw, (float)ph };
    DrawRectangleRounded(panel, 0.035f, 10, COL_PANEL);
    DrawRectangleRoundedLinesEx(panel, 0.035f, 10, 1.5f, COL_PANEL_LINE);

    int pad = 34;
    shadow_text("Saved Worlds", (int)px + pad, (int)py + 20, 38, COL_TEXT);
    DrawText("Pick a world to continue exploring, or create a new one.", (int)px + pad, (int)py + 64, 16, COL_DIM);

    int buttons_y = (int)(py + (float)ph) - 62;
    int buttons_h = 46;
    float list_x = px + (float)pad;
    float list_y = py + 96.0f;
    float list_w = (float)pw - (float)pad * 2.0f;
    float list_h = (float)(buttons_y - 12) - list_y;
    const float row_h = 70.0f, row_gap = 8.0f;
    float row_step = row_h + row_gap;
    int visible = (int)((list_h + row_gap) / row_step);
    if (visible < 1) visible = 1;

    int max_scroll = save_count > visible ? save_count - visible : 0;
    if (m->world_scroll > max_scroll) m->world_scroll = max_scroll;
    if (m->world_scroll < 0) m->world_scroll = 0;

    bool mouse_click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    Vector2 mouse = GetMousePosition();

    /* Keyboard navigation */
    if (save_count > 0) {
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) {
            m->world_selected = (m->world_selected + save_count - 1) % save_count;
            m->delete_confirm = -1;
        }
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) {
            m->world_selected = (m->world_selected + 1) % save_count;
            m->delete_confirm = -1;
        }
    }
    m->world_selected = clamp_int(m->world_selected, 0, save_count > 0 ? save_count - 1 : 0);

    Rectangle list_rect = { list_x, list_y, list_w, list_h };
    if (CheckCollisionPointRec(mouse, list_rect)) {
        float wheel = GetMouseWheelMove();
        if (wheel > 0.0f) m->world_scroll = clamp_int(m->world_scroll - 1, 0, max_scroll);
        else if (wheel < 0.0f) m->world_scroll = clamp_int(m->world_scroll + 1, 0, max_scroll);
    }
    /* Keep the selection inside the visible window. */
    if (save_count > 0) {
        if (m->world_selected < m->world_scroll) m->world_scroll = m->world_selected;
        if (m->world_selected >= m->world_scroll + visible) m->world_scroll = m->world_selected - visible + 1;
        m->world_scroll = clamp_int(m->world_scroll, 0, max_scroll);
    }

    if (save_count == 0) {
        centered_text("No saved worlds yet", list_x + list_w * 0.5f, list_y + list_h * 0.5f - 34.0f, 26, COL_TEXT);
        centered_text("Create a new world and it will be saved here automatically.", list_x + list_w * 0.5f,
                      list_y + list_h * 0.5f + 4.0f, 17, COL_DIM);
        m->delete_confirm = -1;
        m->last_click_index = -1;
    }

    double now = GetTime();
    for (int vis = 0; vis < visible; vis++) {
        int i = m->world_scroll + vis;
        if (i >= save_count) break;
        float ry = list_y + (float)vis * row_step;
        if (ry + row_h > list_y + list_h + 1.0f) break;
        Rectangle r = { list_x, ry, list_w, row_h };
        bool hover = CheckCollisionPointRec(mouse, r);
        bool selected = (i == m->world_selected);

        Color bg = selected ? (Color){ 40, 72, 50, 240 }
                            : (hover ? (Color){ 26, 34, 52, 225 } : (Color){ 17, 23, 38, 205 });
        Color border = selected ? (Color){ 137, 221, 122, 235 }
                                : (hover ? (Color){ 255, 255, 255, 115 } : (Color){ 255, 255, 255, 32 });
        DrawRectangleRounded(r, 0.16f, 8, bg);
        DrawRectangleRoundedLinesEx(r, 0.16f, 8, selected ? 2.0f : 1.0f, border);
        if (selected) {
            Rectangle strip = { r.x + 11.0f, r.y + 14.0f, 5.0f, r.height - 28.0f };
            DrawRectangleRounded(strip, 0.8f, 4, COL_ACCENT);
        }

        const SaveInfo *s = &saves[i];
        DrawText(s->name, (int)r.x + 30, (int)r.y + 10, 23, COL_TEXT);

        char played[40], date[40], detail[192];
        format_playtime(s->play_seconds, played, sizeof(played));
        format_date(s->last_played, date, sizeof(date));
        snprintf(detail, sizeof(detail), "Seed %u  |  %u %s  |  %s  |  %s",
                 s->seed, s->edit_count, s->edit_count == 1 ? "edit" : "edits", played, date);
        DrawText(detail, (int)r.x + 30, (int)r.y + 41, 15, (Color){ 190, 203, 218, 235 });

        if (hover && mouse_click) {
            if (m->last_click_index == i && now - m->last_click_time <= 0.40) {
                MenuEvent ev = make_event(MENU_EVENT_LOAD_WORLD);
                snprintf(ev.file, sizeof(ev.file), "%s", s->file);
                return ev;
            }
            m->world_selected = i;
            m->delete_confirm = -1;
            m->last_click_index = i;
            m->last_click_time = now;
        }
    }

    /* Bottom button row */
    float bx = px + (float)pad;
    float gap = 10.0f;
    Rectangle b_play = { bx, (float)buttons_y, 168.0f, (float)buttons_h };
    Rectangle b_new = { b_play.x + b_play.width + gap, (float)buttons_y, 154.0f, (float)buttons_h };
    Rectangle b_del = { b_new.x + b_new.width + gap, (float)buttons_y, 168.0f, (float)buttons_h };
    Rectangle b_back = { px + (float)pw - (float)pad - 92.0f, (float)buttons_y, 92.0f, (float)buttons_h };

    /* Narrow windows: shrink spacing so Back never overlaps Delete. */
    if (b_back.x < b_del.x + b_del.width + 6.0f) {
        float squeeze = (b_del.x + b_del.width + 6.0f) - b_back.x;
        b_play.width -= squeeze * 0.35f;
        b_new.x = b_play.x + b_play.width + gap;
        b_new.width -= squeeze * 0.35f;
        b_del.x = b_new.x + b_new.width + gap;
        b_del.width -= squeeze * 0.30f;
    }

    bool hover_play = point_in(b_play) && save_count > 0;
    bool hover_new = point_in(b_new);
    bool hover_del = point_in(b_del) && save_count > 0;
    bool hover_back = point_in(b_back);

    bool confirming = save_count > 0 && m->delete_confirm == m->world_selected;
    draw_button(b_play, "Play Selected", 19, true, save_count == 0, hover_play);
    draw_button(b_new, "New World", 19, false, false, hover_new);
    draw_button(b_del, confirming ? "Confirm Delete?" : "Delete", confirming ? 17 : 19, false,
                save_count == 0, hover_del);
    if (confirming) {
        /* Re-tint the delete button red to make the confirmation obvious. */
        DrawRectangleRounded(b_del, 0.10f, 8, (Color){ 150, 36, 44, 235 });
        DrawRectangleRoundedLinesEx(b_del, 0.10f, 8, 2.0f, (Color){ 255, 150, 150, 220 });
        int tw = MeasureText("Confirm Delete?", 17);
        DrawText("Confirm Delete?", (int)(b_del.x + (b_del.width - (float)tw) * 0.5f),
                 (int)(b_del.y + (b_del.height - 17.0f) * 0.5f) - 1, 17, (Color){ 255, 238, 238, 255 });
    }
    draw_button(b_back, "Back", 19, false, false, hover_back);

    if (save_count > 0) {
        bool delete_request = (hover_del && mouse_click) || IsKeyPressed(KEY_DELETE) ||
                              (confirming && enter_pressed());
        if (delete_request) {
            if (confirming) {
                MenuEvent ev = make_event(MENU_EVENT_DELETE_WORLD);
                snprintf(ev.file, sizeof(ev.file), "%s", saves[m->world_selected].file);
                m->delete_confirm = -1;
                return ev;
            }
            m->delete_confirm = m->world_selected;
            m->last_click_index = -1;
        } else {
            if (hover_play && mouse_click) {
                MenuEvent ev = make_event(MENU_EVENT_LOAD_WORLD);
                snprintf(ev.file, sizeof(ev.file), "%s", saves[m->world_selected].file);
                return ev;
            }
            if (enter_pressed()) {
                MenuEvent ev = make_event(MENU_EVENT_LOAD_WORLD);
                snprintf(ev.file, sizeof(ev.file), "%s", saves[m->world_selected].file);
                return ev;
            }
        }
    }
    if ((hover_new && mouse_click) || IsKeyPressed(KEY_N)) {
        menu_open_new_world(m);
        return make_event(MENU_EVENT_SHOW_NEW_WORLD);
    }
    if ((hover_back && mouse_click) || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACKSPACE)) {
        m->screen = MENU_SCREEN_MAIN;
        return make_event(MENU_EVENT_SHOW_MAIN);
    }

    (void)mouse;
    return no_event();
}

/* ------------------------------------------------------------------------- */
/* New world screen                                                          */
/* ------------------------------------------------------------------------- */

static void draw_text_field(Rectangle r, const char *text, const char *placeholder,
                            bool focused, float blink_time) {
    DrawRectangleRounded(r, 0.18f, 8, (Color){ 15, 21, 36, 235 });
    DrawRectangleRoundedLinesEx(r, 0.18f, 8, focused ? 2.0f : 1.5f,
                                focused ? (Color){ 137, 221, 122, 235 } : (Color){ 255, 255, 255, 62 });
    int font_size = 24;
    int ty = (int)(r.y + (r.height - (float)font_size) * 0.5f) - 1;
    if (text[0] == '\0') {
        DrawText(placeholder, (int)r.x + 16, ty, font_size, (Color){ 124, 136, 156, 190 });
    } else {
        DrawText(text, (int)r.x + 16, ty, font_size, COL_TEXT);
    }
    if (focused && blink_time < 0.55f) {
        int tw = text[0] ? MeasureText(text, font_size) : 0;
        DrawRectangle((int)r.x + 16 + tw + 3, ty + 2, 2, font_size, COL_ACCENT);
    }
}

static bool append_char(char *buf, size_t cap, char c) {
    size_t len = strlen(buf);
    if (len + 1 >= cap) return false;
    buf[len] = c;
    buf[len + 1] = '\0';
    return true;
}

static MenuEvent draw_new_world(Menu *m) {
    int w = GetScreenWidth();
    int h = GetScreenHeight();

    int pw = w - 120;
    if (pw > 720) pw = 720;
    if (pw < 500) pw = w - 40;
    int ph = 470;
    if (ph > h - 40) ph = h - 40;
    if (pw > w - 30) pw = w - 30;

    float px = (float)(w - pw) / 2.0f;
    float py = (float)(h - ph) / 2.0f;
    Rectangle panel = { px, py, (float)pw, (float)ph };
    DrawRectangleRounded(panel, 0.045f, 10, COL_PANEL);
    DrawRectangleRoundedLinesEx(panel, 0.045f, 10, 1.5f, COL_PANEL_LINE);

    int pad = 44;
    shadow_text("Create New World", (int)px + pad, (int)py + 20, 38, COL_TEXT);
    DrawText("Name your world and optionally choose a seed.", (int)px + pad, (int)py + 66, 16, COL_DIM);

    float field_x = px + (float)pad;
    float field_w = (float)pw - (float)pad * 2.0f;
    float name_label_y = py + 104.0f;
    float name_field_y = py + 130.0f;
    float seed_label_y = py + 198.0f;
    float seed_field_y = py + 224.0f;

    DrawText("World Name", (int)field_x, (int)name_label_y, 17, COL_TEXT);
    Rectangle name_rect = { field_x, name_field_y, field_w, 50.0f };
    bool hover_name = point_in(name_rect);
    draw_text_field(name_rect, m->new_name, "Enter a world name...", m->new_focus == 0, m->time);

    DrawText("Seed (optional)", (int)field_x, (int)seed_label_y, 17, COL_TEXT);
    Rectangle seed_rect = { field_x, seed_field_y, field_w, 50.0f };
    bool hover_seed = point_in(seed_rect);
    draw_text_field(seed_rect, m->new_seed, "Random seed", m->new_focus == 1, m->time);

    DrawText("Leave the seed blank (or 0) for a random world. Progress is saved automatically.",
             (int)field_x, (int)seed_field_y + 62, 15, COL_DIM);

    bool mouse_click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (mouse_click) {
        if (hover_name) m->new_focus = 0;
        else if (hover_seed) m->new_focus = 1;
    }
    if (IsKeyPressed(KEY_TAB)) {
        m->new_focus = 1 - m->new_focus;
        m->error_timer = 0.0f;
    }

    if (m->new_focus == 0) {
        int cp;
        while ((cp = GetCharPressed()) > 0) {
            if (cp >= 32 && cp <= 126) {
                append_char(m->new_name, sizeof(m->new_name), (char)cp);
                m->error_timer = 0.0f;
            }
        }
        if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) {
            size_t len = strlen(m->new_name);
            if (len > 0) m->new_name[len - 1] = '\0';
        }
    } else {
        int cp;
        while ((cp = GetCharPressed()) > 0) {
            if (cp >= '0' && cp <= '9' && strlen(m->new_seed) < 10) {
                append_char(m->new_seed, sizeof(m->new_seed), (char)cp);
                m->error_timer = 0.0f;
            }
        }
        if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) {
            size_t len = strlen(m->new_seed);
            if (len > 0) m->new_seed[len - 1] = '\0';
        }
    }

    float buttons_y = py + (float)ph - 64.0f;
    Rectangle b_create = { field_x, buttons_y, 220.0f, 46.0f };
    Rectangle b_back = { field_x + field_w - 112.0f, buttons_y, 112.0f, 46.0f };
    bool hover_create = point_in(b_create);
    bool hover_back = point_in(b_back);
    draw_button(b_create, "Create World", 21, true, false, hover_create);
    draw_button(b_back, "Back", 19, false, false, hover_back);

    bool want_create = (hover_create && mouse_click) || enter_pressed();
    bool want_back = (hover_back && mouse_click) || IsKeyPressed(KEY_ESCAPE);

    if (want_create) {
        char seed_trim[16];
        snprintf(seed_trim, sizeof(seed_trim), "%s", m->new_seed);
        char *p = seed_trim;
        while (*p == ' ') p++;
        size_t slen = strlen(p);
        while (slen > 0 && p[slen - 1] == ' ') p[--slen] = '\0';

        uint32_t seed = 0;
        bool seed_ok = true;
        if (slen > 0) {
            for (size_t i = 0; i < slen; i++) {
                if (p[i] < '0' || p[i] > '9') { seed_ok = false; break; }
            }
            if (seed_ok) {
                unsigned long long v = strtoull(p, NULL, 10);
                if (v > 0xFFFFFFFFULL) seed_ok = false;
                else seed = (uint32_t)v;
            }
        }
        if (!seed_ok) {
            menu_set_error(m, "Seed must be a whole number up to 4294967295 (0 = random)");
        } else {
            MenuEvent ev = make_event(MENU_EVENT_CREATE_WORLD);
            save_clean_name(m->new_name, ev.name, sizeof(ev.name));
            ev.seed = seed;
            return ev;
        }
    }
    if (want_back) {
        m->screen = MENU_SCREEN_MAIN;
        m->error_timer = 0.0f;
        return make_event(MENU_EVENT_SHOW_MAIN);
    }

    return no_event();
}

/* ------------------------------------------------------------------------- */
/* Screen dispatcher                                                         */
/* ------------------------------------------------------------------------- */

MenuEvent menu_draw_screen(Menu *m, float dt, const SaveInfo *saves, int save_count) {
    m->time += dt;
    if (m->error_timer > 0.0f) m->error_timer -= dt;

    int w = GetScreenWidth();
    int h = GetScreenHeight();
    MenuEvent ev = no_event();

    if (m->screen == MENU_SCREEN_MAIN) {
        backdrop_shade(false);
        ev = draw_main(m);
    } else if (m->screen == MENU_SCREEN_WORLDS) {
        backdrop_shade(true);
        ev = draw_worlds(m, saves, save_count);
    } else {
        backdrop_shade(true);
        ev = draw_new_world(m);
    }

    draw_error_toast(m, w, h);
    return ev;
}

/* ------------------------------------------------------------------------- */
/* Pause menu                                                                */
/* ------------------------------------------------------------------------- */

MenuEvent menu_draw_pause(Menu *m, float dt, const char *world_name, bool can_save, const char *status) {
    int w = GetScreenWidth();
    int h = GetScreenHeight();

    m->time += dt;
    if (m->error_timer > 0.0f) m->error_timer -= dt;

    DrawRectangle(0, 0, w, h, (Color){ 5, 8, 14, 175 });

    int pw = 470;
    if (pw > w - 40) pw = w - 40;
    int ph = 424;
    if (ph > h - 40) ph = h - 40;
    float px = (float)(w - pw) / 2.0f;
    float py = (float)(h - ph) / 2.0f;
    Rectangle panel = { px, py, (float)pw, (float)ph };
    DrawRectangleRounded(panel, 0.05f, 10, (Color){ 11, 15, 26, 240 });
    DrawRectangleRoundedLinesEx(panel, 0.05f, 10, 1.5f, COL_PANEL_LINE);

    centered_text("Game Paused", px + (float)pw * 0.5f, py + 20.0f, 40, COL_TEXT);
    char sub[96];
    if (world_name && world_name[0]) snprintf(sub, sizeof(sub), "World: %s", world_name);
    else snprintf(sub, sizeof(sub), "Temporary test world (not saved)");
    centered_text(sub, px + (float)pw * 0.5f, py + 78.0f, 18, COL_DIM);

    const char *labels[4] = { "Resume", "Save World", "Save & Quit to Title", "Quit to Desktop" };
    MenuEventType actions[4] = {
        MENU_EVENT_RESUME, MENU_EVENT_SAVE, MENU_EVENT_SAVE_QUIT_TITLE, MENU_EVENT_QUIT_DESKTOP
    };
    const int button_count = 4;

    int dir = 0;
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) dir = -1;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) dir = 1;
    if (dir != 0) {
        for (int n = 0; n < button_count; n++) {
            m->pause_selected = (m->pause_selected + dir + button_count) % button_count;
            if (can_save || m->pause_selected != 1) break;
        }
    }
    if (!can_save && m->pause_selected == 1) m->pause_selected = 2;

    float bw = (float)pw - 80.0f;
    float bh = 52.0f;
    float gap = 12.0f;
    float bx = px + 40.0f;
    float by = py + 122.0f;

    int clicked = -1;
    for (int i = 0; i < button_count; i++) {
        Rectangle r = { bx, by + (float)i * (bh + gap), bw, bh };
        bool disabled = (i == 1 && !can_save);
        bool hover = point_in(r) && !disabled;
        if (hover) m->pause_selected = i;
        draw_button(r, labels[i], 21, i == 0, disabled, i == m->pause_selected);
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) clicked = i;
    }
    if (enter_pressed()) clicked = m->pause_selected;

    if (status && status[0]) {
        centered_text(status, px + (float)pw * 0.5f, py + (float)ph - 34.0f, 16, (Color){ 140, 235, 160, 255 });
    } else {
        centered_text("Esc to resume", px + (float)pw * 0.5f, py + (float)ph - 34.0f, 15, COL_DIM);
    }

    draw_error_toast(m, w, h);

    if (clicked >= 0 && !(clicked == 1 && !can_save)) return make_event(actions[clicked]);
    return no_event();
}
