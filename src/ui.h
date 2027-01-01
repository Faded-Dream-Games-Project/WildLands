#ifndef WILDLANDS_UI_H
#define WILDLANDS_UI_H

#include "raylib.h"

#define WILDLANDS_VERSION "0.4.0"

/* Colours of the interface; `ui_apply_theme` adapts them for high contrast
 * and colour-blind palettes (settings). */
typedef struct UiTheme {
    Color amber, soft, mint, text, dim, panel;
} UiTheme;
extern UiTheme ui_theme;
void ui_apply_theme(bool high_contrast, int colour_blind);

Texture2D ui_load_title(const char *root);
void ui_panel(Rectangle r);
void ui_slot(Rectangle r, bool active, bool focus);
void ui_button(Rectangle r, const char *label, int size, bool primary, bool disabled, bool focus);
void ui_text(const char *text, int x, int y, int size, Color color);
void ui_center(const char *text, float cx, float y, int size, Color color);
int ui_fit(const char *text, int size, int width);

#endif
