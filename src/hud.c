#include "hud.h"

#include <stdio.h>
#include <string.h>

#include "blocks.h"
#include "items.h"
#include "world.h"

static void draw_text_shadow(const char *text, int x, int y, int size, Color color) {
    DrawText(text, x + 2, y + 2, size, (Color){ 0, 0, 0, 150 });
    DrawText(text, x, y, size, color);
}

static void draw_stack_icon(const Assets *assets, ItemStack stack, Rectangle dst, float scale) {
    if (stack_is_empty(&stack) || !assets) return;
    if (item_is_block(stack.id)) {
        int tile = block_face_tile((int)item_block(stack.id), FACE_PZ);
        float tw = (float)assets->atlas.width / ATLAS_COLS;
        float th = (float)assets->atlas.height / ATLAS_ROWS;
        Rectangle src = {
            (float)(tile % ATLAS_COLS) * tw,
            (float)(tile / ATLAS_COLS) * th,
            tw, th
        };
        DrawTexturePro(assets->atlas, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    } else {
        int icon = item_icon(stack.id);
        if (icon <= 0) return;
        int cell = icon - 1;
        float tw = (float)assets->item_atlas.width / ITEM_ATLAS_COLS;
        float th = (float)assets->item_atlas.height / ITEM_ATLAS_ROWS;
        Rectangle src = {
            (float)(cell % ITEM_ATLAS_COLS) * tw,
            (float)(cell / ITEM_ATLAS_COLS) * th,
            tw, th
        };
        DrawTexturePro(assets->item_atlas, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }
    if (stack.count > 1) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%u", (unsigned)stack.count);
        int fs = (int)(13.0f * scale);
        if (fs < 10) fs = 10;
        int tw = MeasureText(buf, fs);
        int tx = (int)(dst.x + dst.width - (float)tw + 7.0f * scale - 5.0f * scale);
        int ty = (int)(dst.y + dst.height - (float)fs + 7.0f * scale - 4.0f * scale);
        DrawText(buf, tx + 1, ty + 1, fs, (Color){ 0, 0, 0, 190 });
        DrawText(buf, tx, ty, fs, (Color){ 250, 250, 250, 255 });
    }
}

void hud_draw(const Player *p, const Inventory *inv, const Assets *assets, bool gameplay_active, int fps,
              const char *toast, const Settings *settings, const Sky *sky,
              const Weather *wx, const World *world) {
    int w = GetScreenWidth();
    int h = GetScreenHeight();

    if (!settings) return;

    /* UI scale grows the hotbar and key text but keeps readability. */
    float scale = (float)settings->ui_scale / 100.0f;
    int base = 15;

    draw_text_shadow("WildLands", 18, 12, 26, (Color){ 255, 255, 255, 245 });
    if (gameplay_active && settings->show_help) {
        draw_text_shadow("WASD move  |  Space jump/swim  |  Shift sprint  |  F fly (Space/Ctrl)",
                         18, 68, base, (Color){ 240, 244, 248, 225 });
        draw_text_shadow("LMB break  |  RMB place  |  I inventory  |  1-9 / wheel select  |  Esc pause",
                         18, 88, base, (Color){ 240, 244, 248, 225 });
        draw_text_shadow("F1 hides this help  |  F3 debug overlay",
                         18, 108, 13, (Color){ 200, 210, 224, 210 });
    }
    if (p->flying) {
        draw_text_shadow("FLYING", 18, settings->show_help ? 128 : 68, 15,
                        (Color){ 140, 220, 255, 235 });
    }

    /* FPS always visible, top right. */
    char fps_buf[32];
    snprintf(fps_buf, sizeof(fps_buf), "FPS %d", fps);
    int fw = MeasureText(fps_buf, 15);
    draw_text_shadow(fps_buf, w - fw - 18, 14, 15, (Color){ 235, 240, 245, 205 });

    /* Clock from the sky: time of day like HH:MM. */
    if (sky) {
        int day_minutes = (int)(sky->time01 * 24.0f * 60.0f);
        int hh = day_minutes / 60;
        int mm = day_minutes % 60;
        char clock_buf[48];
        snprintf(clock_buf, sizeof(clock_buf), "%02d:%02d  %s", hh, mm, weather_name(wx));
        int cw = MeasureText(clock_buf, 15);
        draw_text_shadow(clock_buf, w - cw - 18, 34, 15, (Color){ 226, 234, 246, 210 });
    }

    /* Debug overlay (F3). */
    if (gameplay_active && settings->show_debug && world) {
        int bx = (int)p->pos.x;
        int by = (int)p->pos.y;
        int bz = (int)p->pos.z;
        BiomeId biome = world_biome_at(world, bx, bz);
        char dbg[8][96];
        int n = 0;
        snprintf(dbg[n], sizeof(dbg[n]), "XYZ %.1f / %.1f / %.1f", p->pos.x, p->pos.y, p->pos.z); n++;
        snprintf(dbg[n], sizeof(dbg[n]), "Block %d %d %d  (chunk %d %d)", bx, by, bz,
                 bx / CHUNK_SIZE, bz / CHUNK_SIZE); n++;
        snprintf(dbg[n], sizeof(dbg[n]), "Biome: %s", biome_name(biome)); n++;
        snprintf(dbg[n], sizeof(dbg[n]), "Seed: %u", world->seed); n++;
        snprintf(dbg[n], sizeof(dbg[n]), "Chunks loaded: %d", world->chunk_count); n++;
        snprintf(dbg[n], sizeof(dbg[n]), "Chunks editing: %d block edits stored", world->edit_count); n++;
        snprintf(dbg[n], sizeof(dbg[n]), "Facing: yaw %.0f%c  pitch %.0f%c",
                 p->yaw * 57.2957795f, 0xB0, p->pitch * 57.2957795f, 0xB0); n++;
        snprintf(dbg[n], sizeof(dbg[n]), "Time of day: %02d:%02d  Weather: %s",
                 (int)(sky ? sky->time01 * 24.0f : 0.0f),
                 ((int)(sky ? sky->time01 * 24.0f * 60.0f : 0.0f)) % 60,
                 weather_name(wx)); n++;

        int panel_w = 320;
        int panel_h = 18 + n * 22 + 10;
        Rectangle panel = { 14.0f, 150.0f, (float)panel_w, (float)panel_h };
        DrawRectangleRounded(panel, 0.06f, 6, (Color){ 8, 10, 18, 205 });
        DrawRectangleRoundedLinesEx(panel, 0.06f, 6, 1.0f, (Color){ 255, 255, 255, 45 });
        for (int i = 0; i < n; i++) {
            draw_text_shadow(dbg[i], (int)panel.x + 12, (int)panel.y + 10 + i * 22, 15,
                             (Color){ 226, 236, 250, 240 });
        }
    }

    if (gameplay_active) {
        int cx = w / 2;
        int cy = h / 2;
        DrawRectangle(cx - 12, cy - 2, 24, 4, (Color){ 0, 0, 0, 110 });
        DrawRectangle(cx - 2, cy - 12, 4, 24, (Color){ 0, 0, 0, 110 });
        DrawRectangle(cx - 10, cy - 1, 20, 2, (Color){ 255, 255, 255, 225 });
        DrawRectangle(cx - 1, cy - 10, 2, 20, (Color){ 255, 255, 255, 225 });
    }

    /* Hotbar (UI scale aware). */
    const float slot = 46.0f * scale;
    const float gap = 4.0f * scale;
    float total = HOTBAR_SLOTS * slot + (HOTBAR_SLOTS - 1) * gap;
    float x0 = ((float)w - total) * 0.5f;
    float y0 = (float)h - slot - 18.0f;

    int selected_slot = p->hotbar_index;
    if (selected_slot < 0 || selected_slot >= INVENTORY_HOTBAR_SLOTS) selected_slot = 0;

    for (int i = 0; i < HOTBAR_SLOTS; i++) {
        Rectangle r = { x0 + (float)i * (slot + gap), y0, slot, slot };
        bool selected = (i == selected_slot);
        DrawRectangleRec(r, selected ? (Color){ 54, 58, 68, 205 } : (Color){ 18, 20, 26, 155 });
        DrawRectangleLinesEx(r, selected ? 2.5f : 1.0f,
                             selected ? (Color){ 250, 250, 250, 245 } : (Color){ 0, 0, 0, 140 });

        if (inv) {
            Rectangle dst = { r.x + 7.0f * scale, r.y + 7.0f * scale,
                              slot - 14.0f * scale, slot - 14.0f * scale };
            draw_stack_icon(assets, inv->slots[i], dst, scale);
        }
    }

    ItemStack selected_stack = inv ? inv->slots[selected_slot] : stack_empty();
    const char *name = stack_is_empty(&selected_stack) ? "Empty" : item_name(selected_stack.id);
    int nw = MeasureText(name, 20);
    draw_text_shadow(name, (w - nw) / 2, (int)y0 - 28, 20, (Color){ 250, 250, 250, 240 });

    if (toast && toast[0]) {
        int tw = MeasureText(toast, 16);
        float tx = ((float)w - (float)tw) * 0.5f;
        float ty = y0 - 84.0f;
        Rectangle pill = { tx - 16.0f, ty - 8.0f, (float)tw + 32.0f, 34.0f };
        DrawRectangleRounded(pill, 0.5f, 8, (Color){ 10, 14, 24, 200 });
        DrawRectangleRoundedLinesEx(pill, 0.5f, 8, 1.0f, (Color){ 137, 221, 122, 190 });
        DrawText(toast, (int)tx, (int)ty, 16, (Color){ 220, 245, 215, 245 });
    }
}
