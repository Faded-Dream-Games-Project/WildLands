#include "menu.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "raylib.h"

/* Local forward declarations: shared by the worlds list (rename field) and the
 * new world screen. */
static void draw_text_field(Rectangle r, const char *text, const char *placeholder,
                            bool focused, float blink_time);
static bool append_char(char *buf, size_t cap, char c);

/* ------------------------------------------------------------------------- */
/* Palette                                                                    */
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

/* Lazily loads thumbnails for the save rows (max 16). */
static void thumbs_ensure_loaded(Menu *m, const SaveInfo *saves, int save_count) {
    if (m->thumbs_dir[0] == '\0' || save_count <= 0) return;
    int want = save_count < 16 ? save_count : 16;
    bool same = (m->thumb_count == want);
    for (int i = 0; same && i < want; i++) {
        if (strcmp(m->thumb_files[i], saves[i].file) != 0) same = false;
    }
    if (same) return;

    for (int i = 0; i < m->thumb_count; i++) {
        if (m->thumb_tex[i].id != 0) UnloadTexture(m->thumb_tex[i]);
    }
    m->thumb_count = 0;
    for (int i = 0; i < want; i++) {
        /* Thumbnails are named after the save minus the .wlw extension. */
        char base[SAVE_FILE_MAX];
        snprintf(base, sizeof(base), "%s", saves[i].file);
        char *dot = strrchr(base, '.');
        if (dot && strcmp(dot, ".wlw") == 0) *dot = '\0';
        char path[1500];
        snprintf(path, sizeof(path), "%s/%s.png", m->thumbs_dir, base);
        Texture2D tex = { 0 };
        if (FileExists(path)) {
            tex = LoadTexture(path);
        }
        m->thumb_tex[m->thumb_count] = tex;
        snprintf(m->thumb_files[m->thumb_count], SAVE_FILE_MAX, "%s", saves[i].file);
        m->thumb_count++;
    }
}

/* Draws the cached thumbnail for save row index i, or a placeholder frame. */
static void draw_world_thumbnail(Menu *m, int i, Rectangle r) {
    if (i < 0 || i >= m->thumb_count || m->thumb_tex[i].id == 0) {
        DrawRectangleRounded(r, 0.12f, 6, (Color){ 22, 28, 44, 220 });
        DrawRectangleRoundedLinesEx(r, 0.12f, 6, 1.0f, (Color){ 255, 255, 255, 35 });
        const char *t = "no image";
        DrawText(t, (int)(r.x + (r.width - (float)MeasureText(t, 12)) * 0.5f),
                 (int)(r.y + r.height * 0.5f) - 6, 12, COL_DIM);
        return;
    }
    Texture2D tex = m->thumb_tex[i];
    Rectangle src = { 0.0f, 0.0f, (float)tex.width, (float)tex.height };
    Rectangle dst = r;
    float scale = fminf(dst.width / src.width, dst.height / src.height);
    dst.width = src.width * scale;
    dst.height = src.height * scale;
    dst.x = r.x + (r.width - dst.width) * 0.5f;
    dst.y = r.y + (r.height - dst.height) * 0.5f;
    DrawTexturePro(tex, src, dst, (Vector2){ 0, 0 }, 0.0f, WHITE);
    DrawRectangleRoundedLinesEx(r, 0.12f, 6, 1.0f, (Color){ 255, 255, 255, 35 });
}

void menu_open_new_world(Menu *m) {
    m->screen = MENU_SCREEN_NEW_WORLD;
    m->new_name[0] = '\0';
    m->new_seed[0] = '\0';
    m->new_focus = 0;
    m->error_timer = 0.0f;
    m->error[0] = '\0';
}

void menu_open_settings(Menu *m, const Settings *current, const Keybinds *binds, bool from_pause) {
    m->screen = MENU_SCREEN_SETTINGS;
    if (current) m->settings_view = *current; else settings_defaults(&m->settings_view);
    if (binds) m->binds_view = *binds; else keybinds_defaults(&m->binds_view);
    m->settings_tab = 0;
    m->settings_row = 0;
    m->settings_captured = -1;
    m->settings_from_pause = from_pause;
    m->save_flash = 0.0f;
    m->error_timer = 0.0f;
    m->error[0] = '\0';
}

bool menu_capturing_key(const Menu *m) {
    return m->screen == MENU_SCREEN_SETTINGS && m->settings_captured >= 0;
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

    const char *labels[4] = { "Play", "Create New World", "Settings", "Quit" };
    float bw = 350.0f, bh = 58.0f, gap = 14.0f;
    float bx = (float)pad_x;
    float by = (float)underline_y + 96.0f;
    float total_h = 4.0f * bh + 3.0f * gap;
    if (by + total_h > (float)h - 72.0f) by = (float)h - 72.0f - total_h;
    if (by < (float)underline_y + 78.0f) by = (float)underline_y + 78.0f;

    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) {
        m->main_selected = (m->main_selected + 3) % 4;
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) {
        m->main_selected = (m->main_selected + 1) % 4;
    }

    int clicked = -1;
    for (int i = 0; i < 4; i++) {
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
    if (clicked == 2) {
        menu_open_settings(m, &m->settings_view, &m->binds_view, false);
        return make_event(MENU_EVENT_OPEN_SETTINGS);
    }
    if (clicked == 3) return make_event(MENU_EVENT_QUIT);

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

    thumbs_ensure_loaded(m, saves, save_count);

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

    /* Sort mode pill: recent / name / created. */
    static const char *sort_names[3] = { "Sort: Recent", "Sort: Name", "Sort: Created" };
    int sort_next[3] = { 1, 2, 0 };
    int sort_w = 130;
    Rectangle sort_rect = { px + (float)pw - (float)pad - (float)sort_w, py + 18.0f, (float)sort_w, 38.0f };
    bool hover_sort = point_in(sort_rect);
    if ((hover_sort && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsKeyPressed(KEY_R)) {
        m->sort_mode = sort_next[m->sort_mode];
    }
    DrawRectangleRounded(sort_rect, 0.3f, 8, hover_sort ? (Color){ 26, 34, 52, 230 } : (Color){ 17, 23, 38, 210 });
    DrawRectangleRoundedLinesEx(sort_rect, 0.3f, 8, 1.0f, (Color){ 255, 255, 255, 45 });
    DrawText(sort_names[m->sort_mode], (int)sort_rect.x + 12, (int)sort_rect.y + 11, 16, COL_DIM);

    /* Sort a local copy of the save list (indices map through order[]). */
    static int order_stack[64];
    int *order = order_stack;
    int order_max = save_count < 64 ? save_count : 64;
    if (save_count > 64) {
        /* Fallback: skip sorting beyond the first 64 entries (list is capped
         * at SAVE_LIST_MAX = 64 by the caller anyway). */
    }
    for (int i = 0; i < order_max; i++) order[i] = i;
    for (int i = 1; i < order_max; i++) {
        int cur = order[i];
        int j = i - 1;
        while (j >= 0) {
            const SaveInfo *a = &saves[order[j]];
            const SaveInfo *b = &saves[cur];
            bool swap;
            if (m->sort_mode == 1) swap = strcmp(a->name, b->name) > 0;
            else swap = a->last_played < b->last_played;
            if (!swap) break;
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = cur;
    }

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

    /* The most recently played save (first in the default sort) gets a hint. */
    int continue_index = -1;
    uint64_t newest = 0;
    for (int i = 0; i < save_count; i++) {
        if (saves[i].last_played > newest) {
            newest = saves[i].last_played;
            continue_index = i;
        }
    }

    double now = GetTime();
    for (int vis = 0; vis < visible; vis++) {
        if (m->world_scroll + vis >= save_count) break;
        int i = order[m->world_scroll + vis];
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
        /* Thumbnail card on the left edge of the row. */
        Rectangle thumb_r = { r.x + 8.0f, r.y + 7.0f, 84.0f, r.height - 14.0f };
        draw_world_thumbnail(m, i, thumb_r);

        if (m->rename_index == i) {
            /* Inline rename field replaces the name line. */
            Rectangle rf = { r.x + 106.0f, r.y + 4.0f, 300.0f, 40.0f };
            draw_text_field(rf, m->rename_buf, "Rename...", true, m->time);
            int cp;
            while ((cp = GetCharPressed()) > 0) {
                if (cp >= 32 && cp <= 126) append_char(m->rename_buf, sizeof(m->rename_buf), (char)cp);
            }
            if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) {
                size_t len = strlen(m->rename_buf);
                if (len > 0) m->rename_buf[len - 1] = '\0';
            }
            if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
                MenuEvent ev = make_event(MENU_EVENT_RENAME_WORLD);
                snprintf(ev.file, sizeof(ev.file), "%s", s->file);
                save_clean_name(m->rename_buf, ev.name, sizeof(ev.name));
                m->rename_index = -1;
                return ev;
            }
            if (IsKeyPressed(KEY_ESCAPE)) m->rename_index = -1;
        } else {
            DrawText(s->name, (int)r.x + 106, (int)r.y + 10, 23, COL_TEXT);
        }

        char played[40], date[40], detail[192];
        format_playtime(s->play_seconds, played, sizeof(played));
        format_date(s->last_played, date, sizeof(date));
        snprintf(detail, sizeof(detail), "Seed %u  |  %u %s  |  %s  |  %s",
                 s->seed, s->edit_count, s->edit_count == 1 ? "edit" : "edits", played, date);
        DrawText(detail, (int)r.x + 106, (int)r.y + 41, 15, (Color){ 190, 203, 218, 235 });

        if (i == continue_index) {
            const char *cont = "Continue";
            int cw = MeasureText(cont, 14);
            Rectangle tag = { r.x + r.width - (float)cw - 34.0f, r.y + 10.0f, (float)cw + 18.0f, 24.0f };
            DrawRectangleRounded(tag, 0.5f, 6, (Color){ 40, 72, 50, 235 });
            DrawRectangleRoundedLinesEx(tag, 0.5f, 6, 1.0f, (Color){ 137, 221, 122, 200 });
            DrawText(cont, (int)tag.x + 9, (int)tag.y + 5, 14, (Color){ 164, 240, 148, 255 });
        }

        if (hover && mouse_click && m->rename_index < 0) {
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
    Rectangle b_ren = { b_new.x + b_new.width + gap, (float)buttons_y, 130.0f, (float)buttons_h };
    Rectangle b_seed = { b_ren.x + b_ren.width + gap, (float)buttons_y, 120.0f, (float)buttons_h };
    Rectangle b_del = { b_seed.x + b_seed.width + gap, (float)buttons_y, 168.0f, (float)buttons_h };
    Rectangle b_back = { px + (float)pw - (float)pad - 92.0f, (float)buttons_y, 92.0f, (float)buttons_h };

    /* Narrow windows: shrink buttons so Back never overlaps Delete. */
    if (b_back.x < b_del.x + b_del.width + 6.0f) {
        float squeeze = (b_del.x + b_del.width + 6.0f) - b_back.x;
        b_play.width -= squeeze * 0.16f;
        b_new.x = b_play.x + b_play.width + gap;
        b_new.width -= squeeze * 0.16f;
        b_ren.x = b_new.x + b_new.width + gap;
        b_ren.width -= squeeze * 0.16f;
        b_seed.x = b_ren.x + b_ren.width + gap;
        b_seed.width -= squeeze * 0.16f;
        b_del.x = b_seed.x + b_seed.width + gap;
        b_del.width -= squeeze * 0.14f;
    }

    bool hover_play = point_in(b_play) && save_count > 0;
    bool hover_new = point_in(b_new);
    bool hover_ren = point_in(b_ren) && save_count > 0;
    bool hover_seed = point_in(b_seed) && save_count > 0;
    bool hover_del = point_in(b_del) && save_count > 0;
    bool hover_back = point_in(b_back);

    bool renaming = m->rename_index >= 0;
    bool confirming = save_count > 0 && m->delete_confirm == m->world_selected;
    draw_button(b_play, "Play Selected", 19, true, save_count == 0, hover_play);
    draw_button(b_new, "New World", 19, false, false, hover_new);
    draw_button(b_ren, "Rename", 19, false, renaming || save_count == 0, hover_ren);
    draw_button(b_seed, "Copy Seed", 19, false, save_count == 0, hover_seed);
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
            if (hover_ren && mouse_click && !renaming) {
                m->rename_index = m->world_selected;
                snprintf(m->rename_buf, sizeof(m->rename_buf), "%s", saves[m->world_selected].name);
                m->rename_focus = 1;
                m->delete_confirm = -1;
            }
            if (hover_seed && mouse_click) {
                MenuEvent ev = make_event(MENU_EVENT_COPY_SEED);
                ev.seed = saves[m->world_selected].seed;
                snprintf(ev.file, sizeof(ev.file), "%s", saves[m->world_selected].file);
                return ev;
            }
            if (IsKeyPressed(KEY_C) && !renaming) {
                MenuEvent ev = make_event(MENU_EVENT_COPY_SEED);
                ev.seed = saves[m->world_selected].seed;
                snprintf(ev.file, sizeof(ev.file), "%s", saves[m->world_selected].file);
                return ev;
            }
            if (enter_pressed() && !renaming) {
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
/* Settings screen widgets                                                    */
/* ------------------------------------------------------------------------- */

static float norm_slider_value(float v, float lo, float hi) {
    if (hi <= lo) return 0.0f;
    return (v - lo) / (hi - lo);
}

/* Horizontal slider row. Clicking/dragging adjusts the value. Returns true on change. */
static bool draw_slider(Rectangle track, float *value, float lo, float hi, const char *format) {
    Vector2 mouse = GetMousePosition();
    bool held = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    bool changed = false;
    if (held && CheckCollisionPointRec(mouse, track)) {
        float t = (mouse.x - track.x) / track.width;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        float nv = lo + t * (hi - lo);
        if (fabsf(nv - *value) > 1e-4f) {
            *value = nv;
            changed = true;
        }
    }
    float t = norm_slider_value(*value, lo, hi);
    DrawRectangleRounded(track, 0.5f, 8, (Color){ 15, 21, 36, 240 });
    Rectangle fill = { track.x, track.y, track.width * t, track.height };
    if (fill.width > track.height) {
        DrawRectangleRounded(fill, 0.5f, 8, (Color){ 60, 130, 70, 255 });
    }
    DrawRectangleRoundedLinesEx(track, 0.5f, 8, 1.0f, (Color){ 255, 255, 255, 60 });
    float knob_x = track.x + track.width * t;
    Rectangle knob = { knob_x - track.height * 0.5f, track.y - 3.0f, track.height + 6.0f, track.height + 6.0f };
    DrawRectangleRounded(knob, 0.5f, 8, (Color){ 137, 221, 122, 255 });
    (void)format;
    return changed;
}

static void draw_value_pill(float x, float y, const char *text) {
    int tw = MeasureText(text, 17);
    Rectangle pill = { x, y, (float)tw + 26.0f, 34.0f };
    DrawRectangleRounded(pill, 0.45f, 8, (Color){ 15, 21, 36, 235 });
    DrawRectangleRoundedLinesEx(pill, 0.45f, 8, 1.0f, (Color){ 255, 255, 255, 55 });
    DrawText(text, (int)pill.x + 13, (int)pill.y + 8, 17, COL_TEXT);
}

/* On/off toggle pill. Returns true when flipped. */
static bool draw_toggle(Rectangle r, bool *value) {
    Vector2 mouse = GetMousePosition();
    bool clicked = CheckCollisionPointRec(mouse, r) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (clicked) *value = !*value;
    bool on = *value;
    DrawRectangleRounded(r, 0.5f, 8, on ? (Color){ 46, 96, 54, 255 } : (Color){ 15, 21, 36, 240 });
    DrawRectangleRoundedLinesEx(r, 0.5f, 8, 1.0f, (Color){ 255, 255, 255, 60 });
    float knob_w = r.height * 0.8f;
    float knob_x = on ? r.x + r.width - knob_w - 3.0f : r.x + 3.0f;
    Rectangle knob = { knob_x, r.y + r.height * 0.1f, knob_w, r.height * 0.8f };
    DrawRectangleRounded(knob, 0.5f, 8, on ? (Color){ 164, 240, 148, 255 } : (Color){ 96, 108, 126, 255 });
    DrawText(on ? "ON" : "OFF", (int)(r.x + r.width * 0.5f - MeasureText(on ? "ON" : "OFF", 14) * 0.5f),
             (int)(r.y + r.height * 0.5f) - 7, 14, on ? COL_ACCENT_TEXT : (Color){ 170, 182, 198, 255 });
    return clicked;
}

/* Integer stepper (- value +). Returns -1/0/+1 step applied. */
static int draw_stepper(Rectangle r, int *value, int lo, int hi) {
    Vector2 mouse = GetMousePosition();
    Rectangle minus = { r.x, r.y, r.height, r.height };
    Rectangle plus = { r.x + r.width - r.height, r.y, r.height, r.height };
    int step = 0;
    if (CheckCollisionPointRec(mouse, minus) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) step = -1;
    else if (CheckCollisionPointRec(mouse, plus) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) step = 1;
    if (step != 0) *value = clamp_int(*value + step, lo, hi);
    DrawRectangleRounded(r, 0.3f, 6, (Color){ 15, 21, 36, 235 });
    DrawRectangleRoundedLinesEx(r, 0.3f, 6, 1.0f, (Color){ 255, 255, 255, 55 });
    DrawText("-", (int)(minus.x + minus.width * 0.5f) - 5, (int)(r.y + r.height * 0.5f) - 11, 18, COL_TEXT);
    DrawText("+", (int)(plus.x + plus.width * 0.5f) - 6, (int)(r.y + r.height * 0.5f) - 11, 18, COL_TEXT);
    return step;
}

/* Row layout for the settings tabs. */
typedef struct SettingsRow {
    const char *label;
    const char *hint;
    int kind;              /* 0 slider, 1 toggle, 2 stepper, 3 bind, 4 blank, 5 header */
    float *fval;           /* slider */
    float flo, fhi;
    int step_fmt;          /* 0 = float 1dp, 1 = int, 2 = percent */
    bool *bval;            /* toggle */
    int *ival;             /* stepper */
    int ilo, ihi;
    int bind_action;       /* rebinding row */
} SettingsRow;

static int settings_row_count(int tab) {
    switch (tab) {
    case 0: return 6;   /* video */
    case 1: return 3;   /* controls options (not the bind list) */
    default: return 9;  /* gameplay */
    }
}

/* ------------------------------------------------------------------------- */
/* Settings screen                                                            */
/* ------------------------------------------------------------------------- */

MenuEvent menu_draw_settings(Menu *m, float dt) {
    int w = GetScreenWidth();
    int h = GetScreenHeight();

    m->time += dt;
    if (m->error_timer > 0.0f) m->error_timer -= dt;
    if (m->save_flash > 0.0f) m->save_flash -= dt;

    int pw = w - 100;
    if (pw > 900) pw = 900;
    if (pw < 560) pw = w - 40;
    int ph = h - 70;
    if (ph < 400) ph = h - 20;
    if (ph > 720) ph = 720;
    if (pw > w - 20) pw = w - 20;
    float px = (float)(w - pw) / 2.0f;
    float py = (float)(h - ph) / 2.0f;
    Rectangle panel = { px, py, (float)pw, (float)ph };
    DrawRectangleRounded(panel, 0.04f, 10, (Color){ 11, 15, 26, 242 });
    DrawRectangleRoundedLinesEx(panel, 0.04f, 10, 1.5f, COL_PANEL_LINE);

    int pad = 34;
    shadow_text("Settings", (int)px + pad, (int)py + 18, 38, COL_TEXT);
    DrawText("Changes apply immediately and are saved when you leave this screen.",
             (int)px + pad, (int)py + 62, 15, COL_DIM);

    /* Tab strip */
    const char *tabs[3] = { "Video", "Controls", "Gameplay" };
    float tab_w = (float)pw - (float)pad * 2.0f;
    float tab_h = 44.0f;
    Rectangle tab_bar = { px + (float)pad, py + 88.0f, tab_w, tab_h };
    int tab_cells = 3;
    for (int t = 0; t < tab_cells; t++) {
        Rectangle cell = { tab_bar.x + (float)t * (tab_w / (float)tab_cells), tab_bar.y,
                          tab_w / (float)tab_cells - 4.0f, tab_h };
        bool active = t == m->settings_tab;
        bool hover = point_in(cell);
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && m->settings_captured < 0) {
            m->settings_tab = t;
            m->settings_row = 0;
        }
        Color bg = active ? (Color){ 40, 72, 50, 245 } : (hover ? (Color){ 26, 34, 52, 225 } : (Color){ 17, 23, 38, 215 });
        Color border = active ? (Color){ 137, 221, 122, 225 } : (Color){ 255, 255, 255, 40 };
        DrawRectangleRounded(cell, 0.25f, 8, bg);
        DrawRectangleRoundedLinesEx(cell, 0.25f, 8, active ? 2.0f : 1.0f, border);
        const char *tl = tabs[t];
        DrawText(tl, (int)(cell.x + (cell.width - (float)MeasureText(tl, 19)) * 0.5f),
                 (int)(cell.y + (cell.height - 19.0f) * 0.5f) - 1, 19, active ? COL_TEXT : COL_DIM);
    }

    Settings *s = &m->settings_view;

    /* --- Build the rows for the active tab --- */
    SettingsRow rows[14];
    memset(rows, 0, sizeof(rows));
    int nrows = 0;

    if (m->settings_tab == 0) {
        rows[nrows].label = "Render Distance";
        rows[nrows].hint = "chunks loaded around you";
        rows[nrows].kind = 2; rows[nrows].ival = &s->render_distance;
        rows[nrows].ilo = SETTINGS_RENDER_MIN; rows[nrows].ihi = SETTINGS_RENDER_MAX; nrows++;
        rows[nrows].label = "Field of View";
        rows[nrows].hint = "degrees";
        rows[nrows].kind = 0; rows[nrows].fval = &s->fov;
        rows[nrows].flo = SETTINGS_FOV_MIN; rows[nrows].fhi = SETTINGS_FOV_MAX; rows[nrows].step_fmt = 1; nrows++;
        rows[nrows].label = "VSync";
        rows[nrows].hint = "synchronize frames with the monitor";
        rows[nrows].kind = 1; rows[nrows].bval = &s->vsync; nrows++;
        rows[nrows].label = "Frame Rate Limit";
        rows[nrows].hint = "applies when VSync is off (0 = unlimited)";
        rows[nrows].kind = 2; rows[nrows].ival = &s->fps_limit;
        rows[nrows].ilo = 0; rows[nrows].ihi = 480; nrows++;
        rows[nrows].label = "UI Scale";
        rows[nrows].hint = "HUD and menu text size";
        rows[nrows].kind = 2; rows[nrows].ival = &s->ui_scale;
        rows[nrows].ilo = 75; rows[nrows].ihi = 150; nrows++;
        rows[nrows].label = "Clouds";
        rows[nrows].hint = "drifting cloud layer in the sky";
        rows[nrows].kind = 1; rows[nrows].bval = &s->clouds; nrows++;
    } else if (m->settings_tab == 1) {
        rows[nrows].label = "Mouse Sensitivity";
        rows[nrows].hint = "look speed multiplier";
        rows[nrows].kind = 0; rows[nrows].fval = &s->mouse_sensitivity;
        rows[nrows].flo = SETTINGS_SENS_MIN; rows[nrows].fhi = SETTINGS_SENS_MAX; nrows++;
        rows[nrows].label = "Invert Mouse Y";
        rows[nrows].hint = "flip vertical look direction";
        rows[nrows].kind = 1; rows[nrows].bval = &s->invert_y; nrows++;
        rows[nrows].label = "Smooth Camera";
        rows[nrows].hint = "subtle view interpolation";
        rows[nrows].kind = 1; rows[nrows].bval = &s->smooth_camera; nrows++;
        rows[nrows].label = "Gamepad Enabled";
        rows[nrows].hint = IsGamepadAvailable(0) ? "gamepad detected" : "no gamepad detected";
        rows[nrows].kind = 1; rows[nrows].bval = &s->gamepad_enabled; nrows++;
        rows[nrows].label = "Gamepad Dead Zone";
        rows[nrows].hint = "ignore small stick drift";
        rows[nrows].kind = 0; rows[nrows].fval = &s->gamepad_deadzone;
        rows[nrows].flo = 0.05f; rows[nrows].fhi = 0.40f; nrows++;
    } else {
        rows[nrows].label = "Master Volume";
        rows[nrows].hint = "all sounds (audio system lands later)";
        rows[nrows].kind = 2; rows[nrows].ival = &s->volume_master;
        rows[nrows].ilo = SETTINGS_VOLUME_MIN; rows[nrows].ihi = SETTINGS_VOLUME_MAX; nrows++;
        rows[nrows].label = "Music Volume";
        rows[nrows].hint = "soundtrack (audio system lands later)";
        rows[nrows].kind = 2; rows[nrows].ival = &s->volume_music;
        rows[nrows].ilo = SETTINGS_VOLUME_MIN; rows[nrows].ihi = SETTINGS_VOLUME_MAX; nrows++;
        rows[nrows].label = "Weather Particles";
        rows[nrows].hint = "rain, snow and ambient motes";
        rows[nrows].kind = 1; rows[nrows].bval = &s->particles; nrows++;
        rows[nrows].label = "View Bobbing";
        rows[nrows].hint = "camera sway while walking";
        rows[nrows].kind = 1; rows[nrows].bval = &s->view_bobbing; nrows++;
        rows[nrows].label = "Day Length";
        rows[nrows].hint = "minutes per full day/night cycle";
        rows[nrows].kind = 2; rows[nrows].ival = &s->day_length_min;
        rows[nrows].ilo = SETTINGS_DAY_MIN; rows[nrows].ihi = SETTINGS_DAY_MAX; nrows++;
        rows[nrows].label = "Autosave Interval";
        rows[nrows].hint = "seconds, 0 disables autosave";
        rows[nrows].kind = 2; rows[nrows].ival = &s->autosave_seconds;
        rows[nrows].ilo = 0; rows[nrows].ihi = 600; nrows++;
        rows[nrows].label = "Debug Overlay";
        rows[nrows].hint = "coordinates, biome and FPS info (F3)";
        rows[nrows].kind = 1; rows[nrows].bval = &s->show_debug; nrows++;
        rows[nrows].label = "Show Help";
        rows[nrows].hint = "controls hint in the HUD (F1)";
        rows[nrows].kind = 1; rows[nrows].bval = &s->show_help; nrows++;
        rows[nrows].label = "Reset All Settings";
        rows[nrows].hint = "restore the defaults";
        rows[nrows].kind = 5; nrows++;
    }
    (void)settings_row_count;

    /* --- Rows area --- */
    float list_x = px + (float)pad;
    float list_y = tab_bar.y + tab_h + 14.0f;
    float list_w = (float)pw - (float)pad * 2.0f;

    /* Key bindings occupy the bottom half of the Controls tab. */
    float bind_area_h = (m->settings_tab == 1) ? 240.0f : 0.0f;
    float row_h = 52.0f;
    float list_h = (float)ph - (list_y - py) - 78.0f - bind_area_h;
    if (list_h < row_h) list_h = row_h;

    m->settings_row = clamp_int(m->settings_row, 0, nrows > 0 ? nrows - 1 : 0);

    bool mouse_click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    bool changed = false;
    bool reset_requested = false;

    for (int i = 0; i < nrows && i * row_h < list_h; i++) {
        SettingsRow *row = &rows[i];
        Rectangle r = { list_x, list_y + (float)i * row_h, list_w, row_h - 6.0f };
        bool selected = (i == m->settings_row);
        bool hover = point_in(r);
        if (hover && mouse_click && m->settings_captured < 0) m->settings_row = i;

        Color bg = selected ? (Color){ 30, 40, 60, 215 } : (hover ? (Color){ 22, 30, 46, 205 } : (Color){ 17, 23, 38, 195 });
        DrawRectangleRounded(r, 0.12f, 6, bg);
        if (selected) {
            DrawRectangleRoundedLinesEx(r, 0.12f, 6, 1.0f, (Color){ 137, 221, 122, 130 });
        }

        DrawText(row->label, (int)r.x + 16, (int)r.y + 8, 19, COL_TEXT);
        if (row->hint) DrawText(row->hint, (int)r.x + 16, (int)r.y + 30, 13, (Color){ 150, 164, 182, 235 });

        float widget_w = 320.0f;
        if (widget_w > list_w - 260.0f) widget_w = list_w - 260.0f;
        if (widget_w < 120.0f) widget_w = 120.0f;

        if (row->kind == 0) {
            Rectangle track = { r.x + r.width - widget_w - 18.0f, r.y + (r.height - 12.0f) * 0.5f, widget_w, 12.0f };
            char val[32];
            if (row->step_fmt == 1) snprintf(val, sizeof(val), "%.0f", *row->fval);
            else snprintf(val, sizeof(val), "%.2f", *row->fval);
            if (draw_slider(track, row->fval, row->flo, row->fhi, val)) changed = true;
            draw_value_pill(track.x - 70.0f, r.y + (r.height - 34.0f) * 0.5f, val);
        } else if (row->kind == 1) {
            Rectangle tg = { r.x + r.width - 92.0f, r.y + (r.height - 30.0f) * 0.5f, 74.0f, 30.0f };
            if (draw_toggle(tg, row->bval)) changed = true;
        } else if (row->kind == 2) {
            Rectangle st = { r.x + r.width - widget_w - 18.0f, r.y + (r.height - 36.0f) * 0.5f, widget_w, 36.0f };
            if (draw_stepper(st, row->ival, row->ilo, row->ihi) != 0) changed = true;
            char val[32];
            if (*row->ival == 0 && row->ilo == 0 && strcmp(row->label, "Frame Rate Limit") == 0) {
                snprintf(val, sizeof(val), "unlimited");
            } else if (strcmp(row->label, "Autosave Interval") == 0 && *row->ival == 0) {
                snprintf(val, sizeof(val), "off");
            } else if (strcmp(row->label, "UI Scale") == 0 || strcmp(row->label, "Master Volume") == 0 ||
                       strcmp(row->label, "Music Volume") == 0) {
                snprintf(val, sizeof(val), "%d%%", *row->ival);
            } else if (strcmp(row->label, "Render Distance") == 0) {
                snprintf(val, sizeof(val), "%d chunks", *row->ival);
            } else if (strcmp(row->label, "Day Length") == 0) {
                snprintf(val, sizeof(val), "%d min", *row->ival);
            } else {
                snprintf(val, sizeof(val), "%d", *row->ival);
            }
            DrawText(val, (int)(st.x - MeasureText(val, 16) - 10.0f), (int)(r.y + r.height * 0.5f) - 8, 16, COL_TEXT);
        } else if (row->kind == 5) {
            /* Reset row: acts like a wide button. */
            Rectangle rb = { r.x + r.width - 210.0f, r.y + (r.height - 38.0f) * 0.5f, 192.0f, 38.0f };
            bool rhover = point_in(rb);
            draw_button(rb, "Reset", 18, false, false, rhover);
            if (rhover && mouse_click) reset_requested = true;
        }
    }

    /* Keyboard navigation across rows (Tab/arrows) */
    if (m->settings_captured < 0) {
        if (IsKeyPressed(KEY_DOWN)) m->settings_row = clamp_int(m->settings_row + 1, 0, nrows - 1);
        if (IsKeyPressed(KEY_UP)) m->settings_row = clamp_int(m->settings_row - 1, 0, nrows - 1);
        if (IsKeyPressed(KEY_TAB)) {
            m->settings_tab = (m->settings_tab + 1) % 3;
            m->settings_row = 0;
        }
    }

    /* --- Key bindings (Controls tab) --- */
    if (m->settings_tab == 1) {
        float bx = list_x;
        float by = list_y + 3.0f * row_h + 12.0f;
        float bw = list_w;
        DrawText("Key Bindings", (int)bx + 2, (int)by + 2, 20, COL_TEXT);
        DrawText("Click a key to rebind, Esc cancels, clicking a bound key clears it.",
                 (int)bx + 2, (int)by + 26, 13, COL_DIM);
        float kx = bx;
        float ky = by + 48.0f;
        int per_col = 6;
        float col_w = bw / 2.0f;
        for (int a = 0; a < BIND_COUNT; a++) {
            int col = a / per_col;
            int rowi = a % per_col;
            Rectangle r = { kx + (float)col * col_w, ky + (float)rowi * 31.0f, col_w - 8.0f, 27.0f };
            bool bound_selected = (m->settings_captured == a);
            bool hover = point_in(r) && m->settings_captured < 0;
            Color bg = bound_selected ? (Color){ 150, 36, 44, 235 } : (hover ? (Color){ 26, 34, 52, 225 } : (Color){ 17, 23, 38, 205 });
            DrawRectangleRounded(r, 0.18f, 6, bg);
            DrawRectangleRoundedLinesEx(r, 0.18f, 6, 1.0f, bound_selected ? (Color){ 255, 150, 150, 220 } : (Color){ 255, 255, 255, 35 });
            DrawText(keybinds_action_label(a), (int)r.x + 10, (int)r.y + 6, 14, COL_TEXT);
            const char *kname = bound_selected ? "press a key..." : keybinds_name(m->binds_view.keys[a]);
            int knw = MeasureText(kname, 14);
            DrawText(kname, (int)(r.x + r.width - 12.0f - (float)knw), (int)r.y + 6, 14,
                     bound_selected ? (Color){ 255, 220, 220, 255 } : (Color){ 164, 240, 148, 255 });
            if (hover && mouse_click) m->settings_captured = a;
        }

        /* Capture logic: any key press binds; Esc cancels; mouse click on the row again clears. */
        if (m->settings_captured >= 0) {
            int pressed = -1;
            for (int k = 1; k < 512 && pressed < 0; k++) {
                if (IsKeyPressed((KeyboardKey)k)) pressed = k;
            }
            if (pressed == KEY_ESCAPE) {
                m->settings_captured = -1;
            } else if (pressed > 0) {
                int conflict = keybinds_find_conflict(&m->binds_view, pressed, m->settings_captured);
                if (conflict >= 0) {
                    char msg[128];
                    snprintf(msg, sizeof(msg), "That key is already used by %s",
                             keybinds_action_label(conflict));
                    menu_set_error(m, msg);
                    m->settings_captured = -1;
                } else {
                    m->binds_view.keys[m->settings_captured] = pressed;
                    m->settings_captured = -1;
                    changed = true;
                }
            }
        }
    }

    /* --- Bottom bar: Done + status --- */
    float bar_y = py + (float)ph - 62.0f;
    Rectangle b_done = { px + (float)pw - (float)pad - 132.0f, bar_y, 132.0f, 46.0f };
    Rectangle b_back = { b_done.x - 142.0f, bar_y, 132.0f, 46.0f };
    bool hover_done = point_in(b_done);
    bool hover_back = point_in(b_back);
    draw_button(b_done, "Done", 20, true, false, hover_done);
    draw_button(b_back, "Back", 20, false, false, hover_back);

    if (m->save_flash > 0.0f) {
        const char *msg = "Settings saved";
        int mw = MeasureText(msg, 15);
        centered_text(msg, list_x + mw * 0.5f + 6.0f, bar_y + 14.0f, 15, (Color){ 140, 235, 160, 255 });
    }

    bool leave = (hover_done && mouse_click) || enter_pressed();
    bool leave_back = (hover_back && mouse_click) ||
                      (IsKeyPressed(KEY_ESCAPE) && m->settings_captured < 0);

    if (reset_requested) {
        settings_defaults(s);
        keybinds_defaults(&m->binds_view);
        changed = true;
    }

    if (leave || leave_back) {
        m->settings_captured = -1;
        MenuEvent ev = make_event(MENU_EVENT_SETTINGS_SAVED);
        if (m->settings_from_pause) {
            /* Stays in the pause overlay; main switches back. */
            m->screen = MENU_SCREEN_MAIN;
            m->save_flash = 0.0f;
            return ev;
        }
        m->screen = MENU_SCREEN_MAIN;
        return ev;
    }

    if (changed) {
        MenuEvent ev = make_event(MENU_EVENT_SETTINGS_CHANGED);
        return ev;
    }

    draw_error_toast(m, w, h);
    return no_event();
}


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
    } else if (m->screen == MENU_SCREEN_SETTINGS) {
        backdrop_shade(true);
        ev = menu_draw_settings(m, dt);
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

/* PauseStats is declared in menu.h. */

MenuEvent menu_draw_pause_stats(Menu *m, float dt, const char *world_name, bool can_save,
                                const char *status, const PauseStats *stats) {
    int w = GetScreenWidth();
    int h = GetScreenHeight();

    m->time += dt;
    if (m->error_timer > 0.0f) m->error_timer -= dt;

    DrawRectangle(0, 0, w, h, (Color){ 5, 8, 14, 175 });

    int pw = 470;
    if (pw > w - 40) pw = w - 40;
    int ph = 610;
    if (ph > h - 40) ph = h - 40;
    float px = (float)(w - pw) / 2.0f;
    float py = (float)(h - ph) / 2.0f;
    Rectangle panel = { px, py, (float)pw, (float)ph };
    DrawRectangleRounded(panel, 0.05f, 10, (Color){ 11, 15, 26, 240 });
    DrawRectangleRoundedLinesEx(panel, 0.05f, 10, 1.5f, COL_PANEL_LINE);

    centered_text("Game Paused", px + (float)pw * 0.5f, py + 18.0f, 40, COL_TEXT);
    char sub[96];
    if (world_name && world_name[0]) snprintf(sub, sizeof(sub), "World: %s", world_name);
    else snprintf(sub, sizeof(sub), "Temporary test world (not saved)");
    centered_text(sub, px + (float)pw * 0.5f, py + 66.0f, 18, COL_DIM);

    /* Statistics card. */
    if (stats) {
        Rectangle card = { px + 28.0f, py + 96.0f, (float)pw - 56.0f, 128.0f };
        DrawRectangleRounded(card, 0.08f, 8, (Color){ 17, 23, 38, 210 });
        DrawRectangleRoundedLinesEx(card, 0.08f, 8, 1.0f, (Color){ 255, 255, 255, 40 });

        char played[48], edits[48], dist[48], chunk[48];
        format_playtime(stats->play_seconds, played, sizeof(played));
        snprintf(edits, sizeof(edits), "%llu blocks changed",
                 (unsigned long long)stats->edit_count);
        snprintf(dist, sizeof(dist), "%.0f blocks traveled", (double)stats->distance);
        snprintf(chunk, sizeof(chunk), "%d chunks loaded", stats->chunk_count);

        DrawText("Statistics", (int)card.x + 14, (int)card.y + 10, 16, COL_ACCENT);
        DrawText(played,  (int)card.x + 14, (int)card.y + 34, 15, COL_TEXT);
        DrawText(edits,    (int)card.x + 14, (int)card.y + 56, 15, COL_TEXT);
        DrawText(dist,     (int)card.x + 14, (int)card.y + 78, 15, COL_TEXT);
        DrawText(chunk,    (int)card.x + 14, (int)card.y + 100, 15, COL_TEXT);

        char right[96];
        snprintf(right, sizeof(right), "%s\n%s", stats->biome ? stats->biome : "",
                 stats->weather ? stats->weather : "");
        if (stats->biome) DrawText(stats->biome, (int)(card.x + card.width - 170.0f), (int)card.y + 34, 15, COL_DIM);
        if (stats->weather) DrawText(stats->weather, (int)(card.x + card.width - 170.0f), (int)card.y + 56, 15, COL_DIM);
        char saves_buf[64];
        snprintf(saves_buf, sizeof(saves_buf), "%d autosaves", stats->autosaves);
        DrawText(saves_buf, (int)(card.x + card.width - 170.0f), (int)card.y + 78, 15, COL_DIM);
        (void)right;
    }

    const char *labels[6] = { "Resume", "Settings", "Save World", "Save & Quit to Title",
                              "Quit to Desktop", "Open Saves Folder" };
    MenuEventType actions[6] = {
        MENU_EVENT_RESUME, MENU_EVENT_OPEN_SETTINGS, MENU_EVENT_SAVE,
        MENU_EVENT_SAVE_QUIT_TITLE, MENU_EVENT_QUIT_DESKTOP, MENU_EVENT_OPEN_SAVES_FOLDER
    };
    const int button_count = 6;
    const int disabled_index = 2;   /* Save World when temporary */

    int dir = 0;
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) dir = -1;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) dir = 1;
    if (dir != 0) {
        for (int n = 0; n < button_count; n++) {
            m->pause_selected = (m->pause_selected + dir + button_count) % button_count;
            if (can_save || m->pause_selected != disabled_index) break;
        }
    }
    if (!can_save && m->pause_selected == disabled_index) m->pause_selected = 3;

    float bw = (float)pw - 80.0f;
    float bh = 46.0f;
    float gap = 9.0f;
    float bx = px + 40.0f;
    float by = py + (stats ? 238.0f : 122.0f);

    int clicked = -1;
    for (int i = 0; i < button_count; i++) {
        Rectangle r = { bx, by + (float)i * (bh + gap), bw, bh };
        bool disabled = (i == disabled_index && !can_save);
        bool hover = point_in(r) && !disabled;
        if (hover) m->pause_selected = i;
        draw_button(r, labels[i], 20, i == 0, disabled, i == m->pause_selected);
        if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) clicked = i;
    }
    if (enter_pressed()) clicked = m->pause_selected;

    if (status && status[0]) {
        centered_text(status, px + (float)pw * 0.5f, py + (float)ph - 30.0f, 16, (Color){ 140, 235, 160, 255 });
    } else {
        centered_text("Esc to resume  |  F2 screenshot", px + (float)pw * 0.5f, py + (float)ph - 30.0f, 15, COL_DIM);
    }

    draw_error_toast(m, w, h);

    if (clicked >= 0 && !(clicked == disabled_index && !can_save)) return make_event(actions[clicked]);
    return no_event();
}

/* Old signature kept for compatibility (no statistics). */
MenuEvent menu_draw_pause(Menu *m, float dt, const char *world_name, bool can_save, const char *status) {
    return menu_draw_pause_stats(m, dt, world_name, can_save, status, NULL);
}
