#include "ui.h"
#include "mods.h"

#include <stdio.h>
#include <string.h>

UiTheme ui_theme = { { 255, 214, 127, 255 }, { 198, 204, 205, 255 }, { 163, 230, 136, 255 },
                      { 255, 255, 255, 255 }, { 150, 155, 160, 255 }, { 19, 20, 23, 255 } };

void ui_apply_theme(bool high_contrast, int colour_blind) {
    ui_theme = (UiTheme){ { 255, 214, 127, 255 }, { 198, 204, 205, 255 }, { 163, 230, 136, 255 },
                          { 255, 255, 255, 255 }, { 150, 155, 160, 255 }, { 19, 20, 23, 255 } };
    if (colour_blind == 1) ui_theme.mint = (Color){ 120, 190, 255, 255 };  /* blue instead of green */
    if (colour_blind == 2) ui_theme.mint = (Color){ 255, 236, 150, 255 }; /* yellow instead of green */
    if (high_contrast) {
        ui_theme.soft = (Color){ 236, 239, 241, 255 };
        ui_theme.dim = (Color){ 205, 210, 215, 255 };
        ui_theme.panel = (Color){ 6, 7, 10, 255 };
    }
}


/* The wordmark is a pixel stencil in the resource pack. Shade and extrude
 * it once at load time so the title screen only needs one texture draw. */
Texture2D ui_load_title(const char *root) {
    char path[1300];
    snprintf(path, sizeof(path), "%s", mods_asset_under(root, "ui/title.txt"));
    char *stencil = LoadFileText(path);
    if (!stencil) return (Texture2D){ 0 };
    char grid[32][97] = { 0 };
    int w = 0, h = 0;
    for (char *line = strtok(stencil, "\r\n"); line && h < 32; line = strtok(NULL, "\r\n")) {
        snprintf(grid[h], sizeof(grid[h]), "%.96s", line);
        if ((int)strlen(grid[h]) > w) w = (int)strlen(grid[h]);
        h++;
    }
    UnloadFileText(stencil);
    if (!w) return (Texture2D){ 0 };
    Image logo = GenImageColor(w * 3 + 6, h * 3 + 12, BLANK);
    if (!logo.data) return (Texture2D){ 0 };
    for (int pass = 0; pass < 3; pass++) {
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                char cell = grid[j][i];
                if (!cell || cell == '.') continue;
                int x = 3 + i * 3, y = 3 + j * 3;
                bool letter = cell == '#';
                if (!pass) {
                    if (cell != '*') ImageDrawRectangle(&logo, x - 1, y - 1, 5, letter ? 11 : 5, ui_theme.panel);
                } else if (pass == 1) {
                    if (!letter) continue;
                    ImageDrawRectangle(&logo, x, y + 1, 3, 7, (Color){ 89, 52, 33, 255 });
                    ImageDrawRectangle(&logo, x, y + 1, 3, 5, (Color){ 144, 84, 40, 255 });
                } else if (letter) {
                    int level = h - j;
                    Color stone = level > 5 ? (Color){ 255, 242, 193, 255 } : (Color){ 255, 204, 110, 255 };
                    if (level <= 2) stone = (Color){ 245, 169, 75, 255 };
                    ImageDrawRectangle(&logo, x, y, 3, 3, stone);
                    if (i == 0 || grid[j][i - 1] != '#')
                        ImageDrawRectangle(&logo, x, y, 1, 3, (Color){ 255, 250, 214, 255 });
                    if (grid[j][i + 1] != '#')
                        ImageDrawRectangle(&logo, x + 2, y, 1, 3, (Color){ 202, 133, 61, 255 });
                    if (j == 0 || grid[j - 1][i] != '#') {
                        ImageDrawRectangle(&logo, x, y, 3, 1, WHITE);
                        if (level >= 9) {
                            ImageDrawRectangle(&logo, x, y - 1, 3, 2, (Color){ 119, 189, 49, 255 });
                            ImageDrawRectangle(&logo, x, y - 1, 3, 1, (Color){ 207, 244, 94, 255 });
                            ImageDrawRectangle(&logo, x, y + 1, 3, 1, (Color){ 67, 114, 39, 255 });
                        }
                    }
                    if ((i * 13 + j * 7) % 11 == 0)
                        ImageDrawPixel(&logo, x + 1, y + 2, (Color){ 221, 146, 69, 255 });
                } else {
                    Color c = cell == 'p' ? (Color){ 21, 75, 56, 255 } : (Color){ 56, 136, 68, 255 };
                    if (cell == '|') c = (Color){ 121, 76, 45, 255 };
                    if (cell == 'v') c = (Color){ 129, 193, 52, 255 };
                    if (cell == '*') c = (Color){ 255, 251, 179, 255 };
                    ImageDrawRectangle(&logo, x, y, 3, 3, c);
                }
            }
    }
    Texture2D texture = LoadTextureFromImage(logo);
    UnloadImage(logo);
    return texture;
}

void ui_text(const char *text, int x, int y, int size, Color color) {
    int d = size >= 20 ? 2 : 1;
    DrawText(text, x + d, y + d, size, (Color){ 12, 11, 15, 200 });
    DrawText(text, x, y, size, color);
}

void ui_center(const char *text, float cx, float y, int size, Color color) {
    ui_text(text, (int)cx - MeasureText(text, size) / 2, (int)y, size, color);
}

int ui_fit(const char *text, int size, int width) {
    while (size > 10 && MeasureText(text, size) > width) size--;
    return size;
}

static void bevel(Rectangle r, int d, Color light, Color dark) {
    int x = r.x, y = r.y, w = r.width, h = r.height;
    DrawRectangle(x, y, w, d, light);
    DrawRectangle(x, y + d, d, h - 2 * d, light);
    DrawRectangle(x, y + h - d, w, d, dark);
    DrawRectangle(x + w - d, y + d, d, h - 2 * d, dark);
}

void ui_panel(Rectangle r) {
    DrawRectangle(r.x - 3, r.y - 3, r.width + 6, r.height + 10, ui_theme.panel);
    DrawRectangleRec(r, (Color){ 44, 45, 49, 255 });
    bevel(r, 4, (Color){ 131, 132, 129, 255 }, (Color){ 68, 68, 74, 255 });
    for (int i = 0; i < 4; i++) {
        int x = r.x + (i % 2 ? r.width - 15 : 9), y = r.y + (i / 2 ? r.height - 15 : 9);
        DrawRectangle(x, y, 6, 7, ui_theme.panel);
        DrawRectangle(x, y, 6, 4, (Color){ 174, 156, 117, 255 });
    }
}

void ui_slot(Rectangle r, bool active, bool focus) {
    DrawRectangleRec(r, focus    ? (Color){ 110, 110, 99, 255 }
                        : active ? (Color){ 27, 27, 30, 215 }
                                 : (Color){ 18, 18, 22, 220 });
    bevel(r, 2, (Color){ 11, 12, 16, 255 }, (Color){ 118, 118, 116, 255 });
    if (focus) DrawRectangleLinesEx(r, 2, WHITE);
}

void ui_button(Rectangle r, const char *label, int size, bool primary, bool disabled, bool focus) {
    int x = r.x, y = r.y, w = r.width, h = r.height;
    int d = h >= 38 ? 4 : 2;
    focus &= !disabled;
    Color face = primary ? (Color){ 62, 133, 48, 255 } : (Color){ 100, 101, 108, 255 };
    if (focus) face = primary ? (Color){ 76, 157, 49, 255 } : (Color){ 111, 126, 150, 255 };
    if (disabled) face = (Color){ 53, 54, 59, 255 };
    if (focus) DrawRectangle(x - 2, y - 2, w + 4, h + 4, (Color){ 255, 249, 206, 255 });
    DrawRectangle(x, y, w, h, ui_theme.panel);
    Rectangle inner = { x + 2, y + 2, w - 4, h - 4 };
    DrawRectangleRec(inner, face);
    /* Sparse, deterministic stone flecks, stable across frames and resizes. */
    for (int i = 0; w > 18 && h > 15 && i < w * h / 380; i++) {
        unsigned n = (unsigned)i * 2654435761u;
        int fx = x + 6 + (int)((n >> 9) % (w - 18));
        int fy = y + 6 + (int)((n >> 17) % (h - 15));
        DrawRectangle(fx, fy, i % 3 ? 5 : 9, 3,
                      i % 2 ? (Color){ 255, 255, 255, 13 } : (Color){ 0, 0, 0, 22 });
    }
    bevel(inner, d, (Color){ 255, 255, 239, disabled ? 32 : 102 }, (Color){ 0, 0, 0, 102 });
    DrawRectangle(x + d + 2, y + h - 2 * d - 2, w - 2 * d - 4, d, (Color){ 0, 0, 0, 42 });
    size = ui_fit(label, size, w - 14);
    ui_center(label, x + w / 2, y + (h - size) / 2 - 1, size,
              disabled ? (Color){ 158, 158, 158, 255 }
              : focus  ? (Color){ 255, 248, 184, 255 }
                       : WHITE);
}
