#include "hud.h"

#include <stdio.h>

#include "blocks.h"
#include "world.h"

static void draw_text_shadow(const char *text, int x, int y, int size, Color color) {
    DrawText(text, x + 2, y + 2, size, (Color){ 0, 0, 0, 150 });
    DrawText(text, x, y, size, color);
}

void hud_draw(const Player *p, const Assets *assets, bool paused, int fps) {
    int w = GetScreenWidth();
    int h = GetScreenHeight();

    draw_text_shadow("WILDLANDS", 18, 12, 26, (Color){ 255, 255, 255, 245 });
    draw_text_shadow("early prototype build", 20, 42, 14, (Color){ 222, 230, 240, 200 });
    draw_text_shadow("WASD move  |  Space jump/swim  |  Shift sprint  |  F fly (Space/Ctrl)",
                     18, 68, 15, (Color){ 240, 244, 248, 225 });
    draw_text_shadow("LMB break  |  RMB place  |  1-9 / wheel select  |  Esc pause",
                     18, 88, 15, (Color){ 240, 244, 248, 225 });
    if (p->flying) {
        draw_text_shadow("FLYING", 18, 112, 15, (Color){ 140, 220, 255, 235 });
    }

    char fps_buf[32];
    snprintf(fps_buf, sizeof(fps_buf), "FPS %d", fps);
    int fw = MeasureText(fps_buf, 15);
    draw_text_shadow(fps_buf, w - fw - 18, 14, 15, (Color){ 235, 240, 245, 205 });

    if (!paused) {
        int cx = w / 2;
        int cy = h / 2;
        DrawRectangle(cx - 12, cy - 2, 24, 4, (Color){ 0, 0, 0, 110 });
        DrawRectangle(cx - 2, cy - 12, 4, 24, (Color){ 0, 0, 0, 110 });
        DrawRectangle(cx - 10, cy - 1, 20, 2, (Color){ 255, 255, 255, 225 });
        DrawRectangle(cx - 1, cy - 10, 2, 20, (Color){ 255, 255, 255, 225 });
    }

    /* Hotbar */
    const float slot = 46.0f;
    const float gap = 4.0f;
    float total = HOTBAR_SLOTS * slot + (HOTBAR_SLOTS - 1) * gap;
    float x0 = ((float)w - total) * 0.5f;
    float y0 = (float)h - slot - 18.0f;

    float tile_w = (float)assets->atlas.width / ATLAS_COLS;
    float tile_h = (float)assets->atlas.height / ATLAS_ROWS;

    for (int i = 0; i < HOTBAR_SLOTS; i++) {
        Rectangle r = { x0 + (float)i * (slot + gap), y0, slot, slot };
        bool selected = (i == p->hotbar_index);
        DrawRectangleRec(r, selected ? (Color){ 54, 58, 68, 205 } : (Color){ 18, 20, 26, 155 });
        DrawRectangleLinesEx(r, selected ? 2.5f : 1.0f,
                             selected ? (Color){ 250, 250, 250, 245 } : (Color){ 0, 0, 0, 140 });

        int block = BLOCK_HOTBAR[i];
        int tile = block_face_tile(block, FACE_PZ);
        Rectangle src = {
            (float)(tile % ATLAS_COLS) * tile_w,
            (float)(tile / ATLAS_COLS) * tile_h,
            tile_w, tile_h
        };
        Rectangle dst = { r.x + 7.0f, r.y + 7.0f, slot - 14.0f, slot - 14.0f };
        DrawTexturePro(assets->atlas, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }

    const char *name = block_name(BLOCK_HOTBAR[p->hotbar_index]);
    int nw = MeasureText(name, 20);
    draw_text_shadow(name, (w - nw) / 2, (int)y0 - 28, 20, (Color){ 250, 250, 250, 240 });

    if (paused) {
        DrawRectangle(0, 0, w, h, (Color){ 8, 10, 16, 150 });
        const char *t1 = "PAUSED";
        int tw1 = MeasureText(t1, 48);
        draw_text_shadow(t1, (w - tw1) / 2, h / 2 - 52, 48, (Color){ 255, 255, 255, 245 });
        const char *t2 = "Click to resume";
        int tw2 = MeasureText(t2, 22);
        draw_text_shadow(t2, (w - tw2) / 2, h / 2 + 14, 22, (Color){ 225, 232, 240, 230 });
    }
}
