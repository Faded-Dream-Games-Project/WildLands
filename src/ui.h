#ifndef WILDLANDS_UI_H
#define WILDLANDS_UI_H

#include "raylib.h"

#define WILDLANDS_VERSION "0.4.0"

Texture2D ui_load_title(const char *root);
void ui_panel(Rectangle r);
void ui_slot(Rectangle r, bool active, bool focus);
void ui_button(Rectangle r, const char *label, int size, bool primary, bool disabled, bool focus);
void ui_text(const char *text, int x, int y, int size, Color color);
void ui_center(const char *text, float cx, float y, int size, Color color);
int ui_fit(const char *text, int size, int width);

#endif
