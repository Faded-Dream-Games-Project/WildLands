#include "hud.h"

#include <math.h>

#include "survival.h"
#include "ui.h"

/* Cells of assets/textures/ui/hud.png in sheet order (see tools/gen_hud.py). */
typedef enum HudIcon {
    ICON_HEART_FULL = 0,
    ICON_HEART_HALF,
    ICON_HEART_EMPTY,
    ICON_FOOD_FULL,
    ICON_FOOD_HALF,
    ICON_FOOD_EMPTY,
    ICON_BUBBLE,
    ICON_BUBBLE_EMPTY,
    ICON_STAMINA,
    ICON_THERMO_COLD,
    ICON_THERMO_HOT,
    ICON_DROPLET,
    ICON_SHIELD,
    ICON_THIRST,
    ICON_THIRST_EMPTY,
    ICON_ARMOUR,
    ICON_FX_FIRST /* status effects follow in StatusEffect order */
} HudIcon;

#define HUD_SHEET_COLS 16
#define HUD_CELL_PX 16

static void icon(const Assets *assets, int index, int x, int y, int size, Color tint) {
    Rectangle src = { (float)(index % HUD_SHEET_COLS) * HUD_CELL_PX, (float)(index / HUD_SHEET_COLS) * HUD_CELL_PX,
                      HUD_CELL_PX, HUD_CELL_PX };
    DrawTexturePro(assets->hud, src, (Rectangle){ (float)x, (float)y, (float)size, (float)size }, (Vector2){ 0 }, 0,
                   tint);
}

/* Draws `count` pips from full to empty for a 0..max value. */
static void pips(const Assets *assets, int full, int half, int empty, float value, float max, int count, int x, int y,
                 int size, bool right_to_left) {
    for (int i = 0; i < count; i++) {
        float pip = value - max * i / count;
        int index = pip >= max / count - .001f   ? full
                    : pip >= max / count / 2 - .001f ? half
                                                    : empty;
        int px = right_to_left ? x - (i + 1) * (size + 2) : x + i * (size + 2);
        icon(assets, index, px, y, size, WHITE);
    }
}

static void bar(int x, int y, int w, int h, float fraction, Color fill) {
    DrawRectangle(x - 1, y - 1, w + 2, h + 2, (Color){ 12, 12, 16, 170 });
    DrawRectangle(x, y, w, h, (Color){ 40, 40, 48, 220 });
    DrawRectangle(x, y, (int)roundf(w * fmaxf(0, fminf(1, fraction))), h, fill);
}

/* Hearts, hunger, air, stamina, thirst and body state above the hotbar. */
void hud_survival_draw(const Survival *sv, const Assets *assets, float scale, int x0, int y0, int width) {
    int size = (int)roundf(fmaxf(10, 18 * scale));
    int row_y = y0 - size - 10;
    int gap = size + 2;
    /* Hearts. Low health pulses; absorption adds a shield with its pool. */
    float pulse = sv->health <= 30 ? .75f + .25f * sinf(GetTime() * 8) : 1;
    pips(assets, ICON_HEART_FULL, ICON_HEART_HALF, ICON_HEART_EMPTY, sv->health, SV_MAX_HEALTH, 10, x0, row_y, size,
         false);
    if (pulse < 1) {
        DrawRectangle(x0, row_y, 10 * gap, size, (Color){ 255, 40, 40, (unsigned char)(40 * (1 - pulse)) });
    }
    if (sv->absorb > 0) {
        icon(assets, ICON_SHIELD, x0 + 10 * gap + 4, row_y, size, WHITE);
        ui_text(TextFormat("%d", (int)ceilf(sv->absorb)), x0 + 10 * gap + 8 + size, row_y + size / 4 - 4,
                (int)roundf(13 * scale), (Color){ 255, 220, 120, 255 });
    }
    /* Hunger drains right to left; brutal worlds add a thirst row. */
    pips(assets, ICON_FOOD_FULL, ICON_FOOD_HALF, ICON_FOOD_EMPTY, sv->food, SV_MAX_FOOD, 10, x0 + width, row_y, size,
         true);
    int upper = row_y - size - 6;
    if (sv->rules.hunger == HUNGER_BRUTAL) {
        pips(assets, ICON_THIRST, ICON_THIRST, ICON_THIRST_EMPTY, sv->thirst, SV_MAX_FOOD, 10, x0, upper, size, false);
        upper -= size + 6;
    }
    /* Air bubbles appear while breath is below full. */
    if (sv->air < SV_MAX_AIR - .5f) {
        for (int i = 0; i < 10; i++) {
            float bubble = sv->air - SV_MAX_AIR * i / 10;
            icon(assets, bubble >= 15 ? ICON_BUBBLE : ICON_BUBBLE_EMPTY, x0 + width - (i + 1) * gap, upper, size,
                 WHITE);
        }
    }
    /* Stamina bar under the hearts whenever it is not full. */
    if (sv->stamina < SV_MAX_STAMINA - .5f) {
        int bw = 10 * gap;
        int by = row_y + size + 4;
        icon(assets, ICON_STAMINA, x0, by - 2, size - 4, sv->stamina <= 5 ? RED : WHITE);
        bar(x0 + size, by + 1, bw - size, 5, sv->stamina / SV_MAX_STAMINA,
            sv->stamina <= 5 ? (Color){ 220, 80, 60, 255 } : (Color){ 230, 210, 90, 255 });
    }
    /* Body temperature and wetness only matter away from comfort. */
    int tx = x0, ty = upper - size - 2;
    if (sv->body < .3f || sv->body > .7f) {
        bool cold = sv->body < .5f;
        icon(assets, cold ? ICON_THERMO_COLD : ICON_THERMO_HOT, tx, ty, size, WHITE);
        int fs = (int)roundf(13 * scale);
        const char *state = sv->body < .15f ? "Freezing"
                            : sv->body < .3f  ? "Cold"
                            : sv->body > .85f ? "Overheating"
                                              : "Hot";
        ui_text(state, tx + size + 4, ty + size / 2 - fs / 2, fs, cold ? (Color){ 160, 210, 255, 255 }
                                                                        : (Color){ 255, 170, 110, 255 });
        tx += size + 4 + MeasureText(state, fs) + 10;
    }
    if (sv->wetness > .1f) {
        unsigned char alpha = (unsigned char)(255 * fminf(1, sv->wetness + .2f));
        icon(assets, ICON_DROPLET, tx, ty, size, (Color){ 255, 255, 255, alpha });
    }
}

/* Status effect icons with remaining seconds, top right under the clock. */
void hud_effects_draw(const Survival *sv, const Assets *assets, float scale) {
    int size = (int)roundf(fmaxf(12, 20 * scale));
    int fs = (int)roundf(fmaxf(11, 14 * scale));
    int row = 0;
    for (int effect = 1; effect < FX_COUNT; effect++) {
        if (!survival_has(sv, effect) || effect == FX_ANTIDOTE || effect == FX_HEAL) continue;
        int y = 118 + row++ * (size + 6);
        bool harmful = effect == FX_POISON || effect == FX_WEAKNESS || effect == FX_SLOWNESS ||
                       effect == FX_HUNGER || effect == FX_NAUSEA;
        Color tint = harmful ? (Color){ 255, 150, 150, 255 } : WHITE;
        icon(assets, ICON_FX_FIRST + effect, GetScreenWidth() - size - 18, y, size, tint);
        int level = survival_level(sv, effect);
        const char *text = TextFormat("%d%s %d:%02d", level, level > 1 ? "  " : "", (int)survival_effect_seconds(sv, effect) / 60,
                         (int)survival_effect_seconds(sv, effect) % 60);
        int tw = MeasureText(text, fs);
        ui_text(text, GetScreenWidth() - size - 24 - tw, y + size / 2 - fs / 2, fs, harmful ? (Color){ 255, 170, 160, 255 }
                                                                                          : (Color){ 200, 255, 200, 255 });
        if (level > 1) ui_text(TextFormat("x%d", level), GetScreenWidth() - size - 18, y + size - fs, fs, tint);
    }
}

/* Floating damage numbers rise from the crosshair and fade. */
void hud_damage_draw(const Survival *sv, float scale) {
    int cx = GetScreenWidth() / 2, cy = GetScreenHeight() / 2;
    int fs = (int)roundf(fmaxf(12, 18 * scale));
    for (int i = 0; i < SV_NUMBERS; i++) {
        const DamageNumber *n = &sv->numbers[i];
        if (n->life <= 0 || n->amount < .5f) continue;
        float progress = 1 - n->life / 1.2f;
        unsigned char alpha = (unsigned char)(255 * fminf(1, n->life * 3));
        Color color = (Color){ (damage_color(n->type) >> 16) & 255, (damage_color(n->type) >> 8) & 255,
                               damage_color(n->type) & 255, alpha };
        const char *text = TextFormat("-%d", (int)roundf(n->amount));
        int x = cx + 34 + (i % 2) * 6, y = (int)(cy + 26 - progress * 44);
        ui_text(text, x + 1, y + 1, fs, (Color){ 0, 0, 0, alpha });
        ui_text(text, x, y, fs, color);
    }
}
