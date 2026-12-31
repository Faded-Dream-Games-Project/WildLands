#include "ui.h"
#include "inv_ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "crafting.h"
#include "raylib.h"
#include "rlgl.h"

enum {
    REF_NONE = 0,
    REF_INV,
    REF_CRAFT,
    REF_OUT
};

typedef struct SlotRef {
    int kind;
    int index;
    Rectangle r;
    bool active;
} SlotRef;

// Project the top, front and right of each model box. Draw distant boxes
// first so that seat backs, stair risers and other details stay visible.
static void draw_block_icon(const Assets *assets, BlockId id, const BlockModel *model, Rectangle dst,
                            Color tint) {
    static const int faces[] = { FACE_PY, FACE_PZ, FACE_PX };
    static const int corners[][4] = { { 2, 6, 7, 3 }, { 6, 4, 5, 7 }, { 7, 5, 1, 3 } };
    static const float light[] = { 1, .87f, .65f };
    const BlockModelBox cube = { .to = { 1, 1, 1 }, .tile = { -1, -1, -1, -1, -1, -1 } };
    int count = model->kind == BLOCK_MODEL_BOXES ? model->box_count : 1;
    const BlockModelBox *boxes = model->kind == BLOCK_MODEL_BOXES ? model->boxes : &cube;
    int order[BLOCK_MODEL_MAX_BOXES];
    float depth[BLOCK_MODEL_MAX_BOXES];
    for (int i = 0; i < count; i++) {
        depth[i] = 0;
        for (int k = 0; k < 3; k++) depth[i] += boxes[i].from[k] + boxes[i].to[k];
        int j = i;
        while (j && depth[order[j - 1]] > depth[i]) {
            order[j] = order[j - 1];
            j--;
        }
        order[j] = i;
    }
    rlSetTexture(assets->atlas.id);
    rlBegin(RL_QUADS);
    for (int k = 0; k < count; k++) {
        const BlockModelBox *box = boxes + order[k];
        for (int i = 0; i < 3; i++) {
            int face = faces[i], tile = box->tile[face];
            if (tile < 0) tile = model->tile[face];
            if (tile < 0) tile = block_face_tile(id, face);
            rlColor4ub(tint.r * light[i], tint.g * light[i], tint.b * light[i], tint.a);
            for (int j = 0; j < 4; j++) {
                int c = corners[i][j];
                float x = c & 1 ? box->to[0] : box->from[0], y = c & 2 ? box->to[1] : box->from[1],
                      z = c & 4 ? box->to[2] : box->from[2];
                float u = (tile % ATLAS_COLS + (j >= 2 ? .99f : .01f)) / ATLAS_COLS;
                float v = (tile / ATLAS_COLS + (j == 1 || j == 2 ? .99f : .01f)) / ATLAS_ROWS;
                rlTexCoord2f(u, v);
                rlVertex2f(dst.x + (.5f + .5f * (x - z)) * dst.width,
                           dst.y + (.52f * (1 - y) + .24f * (x + z)) * dst.height);
            }
        }
    }
    rlEnd();
    rlSetTexture(0);
}

void inv_ui_draw_stack(const Assets *assets, ItemStack s, Rectangle r, float scale, Color tint) {
    if (stack_is_empty(&s) || !assets) return;
    ItemDef it = item_def(s.id);
    static const unsigned dye[] = {
#define COLOR(n, label, rgb) 0x##rgb,
#include "colors.def"
#undef COLOR
    };
    static const unsigned metal[] = { 0,        0xb58054, 0x93989b, 0xed9152, 0xd1d7de, 0x869bc2,
                                      0xffdc5d, 0xafabff, 0xd561ff, 0x45e6d8, 0xff8364 };
    if (it.tool == TK_DYE || it.tier || it.tool == TK_POTION) {
        unsigned rgb = it.tool == TK_DYE ? dye[(s.id - ITEM_DYE_WHITE) / 2]
                       : it.tier
                           ? metal[it.tier]
                           : (unsigned)ColorToInt(ColorFromHSV((s.id - ITEM_HEAL) / 3 * 27, .65f, 1)) >> 8;
        tint = GetColor((rgb << 8) | tint.a);
    }
    float inset = 6.0f * scale;
    Rectangle dst = { r.x + inset, r.y + inset, r.width - inset * 2.0f, r.height - inset * 2.0f };
    BlockModel tmp;
    const BlockModel *model = block_resolve(&assets->block_models, item_block(s.id), 0, &tmp);
    if (item_is_block(s.id) && model && model->kind != BLOCK_MODEL_CROSS) {
        draw_block_icon(assets, s.id, model, dst, tint);
    } else if (item_is_block(s.id)) {
        int tile = block_face_tile((int)item_block(s.id), FACE_PZ);
        float tw = (float)assets->atlas.width / ATLAS_COLS;
        float th = (float)assets->atlas.height / ATLAS_ROWS;
        Rectangle src = {
            (float)(tile % ATLAS_COLS) * tw,
            (float)(tile / ATLAS_COLS) * th,
            tw, th
        };
        DrawTexturePro(assets->atlas, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
    } else {
        int icon = item_icon(s.id);
        if (icon <= 0) return;
        int cell = icon - 1;
        float tw = (float)assets->item_atlas.width / ITEM_ATLAS_COLS;
        float th = (float)assets->item_atlas.height / ITEM_ATLAS_ROWS;
        Rectangle src = {
            (float)(cell % ITEM_ATLAS_COLS) * tw,
            (float)(cell / ITEM_ATLAS_COLS) * th,
            tw, th
        };
        DrawTexturePro(assets->item_atlas, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
    }
    if (it.durability && s.wear) {
        float left = 1 - s.wear / (float)it.durability;
        DrawRectangle(r.x + 5, r.y + r.height - 6, r.width - 10, 3, BLACK);
        if (left > 0)
            DrawRectangle(r.x + 5, r.y + r.height - 6, left * (r.width - 10), 3, left < .25f ? RED : GREEN);
    }
    if (s.count > 1) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%u", (unsigned)s.count);
        int fs = (int)(13.0f * scale);
        if (fs < 10) fs = 10;
        int tw = MeasureText(buf, fs);
        int tx = (int)(r.x + r.width - (float)tw - 4.0f * scale);
        int ty = (int)(r.y + r.height - (float)fs - 3.0f * scale);
        DrawText(buf, tx + 1, ty + 1, fs, (Color){ 0, 0, 0, 190 });
        DrawText(buf, tx, ty, fs, (Color){ 250, 250, 250, 255 });
    }
}

static void draw_slot_box(Rectangle r, bool hovered, bool active) {
    ui_slot(r, active, hovered && active);
}

static void click_stack(ItemStack *s, ItemStack *cursor, bool right, bool shift,
                        Inventory *inv, int inv_index, bool is_craft) {
    if (shift && !right && stack_is_empty(cursor)) {
        if (stack_is_empty(s)) return;
        if (is_craft) {
            int left = inventory_add_stack(inv, *s);
            if (left <= 0) *s = stack_empty();
            else s->count = (uint16_t)left;
        } else if (inv_index < INVENTORY_HOTBAR_SLOTS) {
            inventory_move_to_range(inv, inv_index, INVENTORY_HOTBAR_SLOTS, INVENTORY_SLOTS);
        } else {
            inventory_move_to_range(inv, inv_index, 0, INVENTORY_HOTBAR_SLOTS);
        }
        return;
    }
    if (!right) {
        if (stack_is_empty(cursor)) {
            *cursor = *s;
            *s = stack_empty();
        } else if (stack_is_empty(s)) {
            *s = *cursor;
            *cursor = stack_empty();
        } else if (stack_matches(s, cursor)) {
            stack_merge(s, cursor);
        } else {
            ItemStack tmp = *s;
            *s = *cursor;
            *cursor = tmp;
        }
    } else {
        if (stack_is_empty(cursor)) {
            if (stack_is_empty(s)) return;
            int half = ((int)s->count + 1) / 2;
            *cursor = *s;
            cursor->count = (uint16_t)half;
            s->count = (uint16_t)(s->count - half);
            if (s->count == 0) *s = stack_empty();
        } else if (stack_is_empty(s)) {
            *s = *cursor;
            s->count = 1;
            cursor->count--;
            if (cursor->count == 0) *cursor = stack_empty();
        } else if (stack_matches(s, cursor)) {
            int max = item_max_stack(s->id);
            if (max > 0 && s->count < max) {
                s->count++;
                cursor->count--;
                if (cursor->count == 0) *cursor = stack_empty();
            }
        }
    }
}

static void click_output(InventoryUI *ui, Inventory *inv, bool right, bool shift) {
    if (shift && !right) {
        for (int guard = 0; guard < 128; guard++) {
            const Recipe *res = crafting_result(ui->craft, 3, 3);
            if (!res) break;
            if (!inventory_has_space(inv, res->output, res->count)) break;
            inventory_add(inv, res->output, res->count);
            crafting_consume(ui->craft, 3, 3);
        }
        return;
    }
    const Recipe *res = crafting_result(ui->craft, 3, 3);
    if (!res) return;
    ItemStack *cursor = &ui->cursor;
    if (stack_is_empty(cursor)) {
        *cursor = stack_make(res->output, res->count);
        crafting_consume(ui->craft, 3, 3);
    } else if (cursor->id == res->output) {
        int max = item_max_stack(cursor->id);
        if (max > 0 && (int)cursor->count + (int)res->count <= max) {
            cursor->count = (uint16_t)(cursor->count + res->count);
            crafting_consume(ui->craft, 3, 3);
        }
    }
}

void inv_ui_init(InventoryUI *ui) {
    if (!ui) return;
    memset(ui, 0, sizeof(*ui));
}

void inv_ui_open(InventoryUI *ui, const Inventory *inv) {
    (void)inv;
    if (!ui) return;
    ui->open = true;
    ui->cursor = stack_empty();
    for (int i = 0; i < 9; i++) ui->craft[i] = stack_empty();
}

int inv_ui_close(InventoryUI *ui, Inventory *inv, ItemStack *leftovers, int max_leftovers) {
    if (!ui) return 0;
    int dropped = 0;
    ItemStack one = stack_empty();
    if (!stack_is_empty(&ui->cursor)) {
        ItemStack tmp = ui->cursor;
        ui->cursor = stack_empty();
        int left = inventory_add_stack(inv, tmp);
        if (left > 0 && leftovers && dropped < max_leftovers) {
            one = tmp;
            one.count = left;
            leftovers[dropped++] = one;
        }
    }
    for (int i = 0; i < 9; i++) {
        if (stack_is_empty(&ui->craft[i])) continue;
        int left = inventory_add_stack(inv, ui->craft[i]);
        if (left > 0 && leftovers && dropped < max_leftovers) {
            leftovers[dropped] = ui->craft[i];
            leftovers[dropped++].count = left;
        }
        ui->craft[i] = stack_empty();
    }
    ui->open = false;
    return dropped;
}

void inv_ui_draw(InventoryUI *ui, Inventory *inv, const Assets *assets,
                 int screen_w, int screen_h, float ui_scale, bool table_near, float dt) {
    if (!ui || !inv) return;
    ui->time += dt;
    float scale = ui_scale / 100.0f;
    /* Keep the whole panel on screen on small windows / high UI scales. */
    float fit_w = ((float)screen_w - 24.0f) / 452.0f;
    float fit_h = ((float)screen_h - 24.0f) / 432.0f;
    if (fit_w > 0.0f && scale > fit_w) scale = fit_w;
    if (fit_h > 0.0f && scale > fit_h) scale = fit_h;
    if (scale < 0.6f) scale = 0.6f;

    const float S = 44.0f * scale;
    const float gap = 3.0f * scale;
    const float pad = 16.0f * scale;
    const float header_h = 34.0f * scale;
    const float craft_h = 3.0f * S + 2.0f * gap;
    const float hint_h = 22.0f * scale;
    const float section_gap = 12.0f * scale;
    const float main_h = 3.0f * S + 2.0f * gap;
    const float grid_w = 9.0f * S + 8.0f * gap;
    const float panel_w = grid_w + pad * 2.0f;
    const float panel_h = pad + header_h + craft_h + hint_h + section_gap + main_h + section_gap + S + pad;

    float px = ((float)screen_w - panel_w) * 0.5f;
    float py = ((float)screen_h - panel_h) * 0.5f;
    Rectangle panel = { px, py, panel_w, panel_h };

    /* Dark overlay behind the panel. */
    DrawRectangle(0, 0, screen_w, screen_h, (Color){ 5, 8, 14, 175 });
    ui_panel(panel);

    float grid_x = px + pad;
    float craft_y = py + pad + header_h;
    float craft_grid_w = 3.0f * S + 2.0f * gap;
    float arrow_w = 34.0f * scale;
    float craft_block_w = craft_grid_w + arrow_w + S;
    float craft_x0 = px + (panel_w - craft_block_w) * 0.5f;
    float out_x = craft_x0 + craft_grid_w + arrow_w;
    float main_y = craft_y + craft_h + hint_h + section_gap;
    float hotbar_y = main_y + main_h + section_gap;

    SlotRef refs[64];
    int ref_count = 0;
    Vector2 mouse = GetMousePosition();

    /* Collect slot rectangles. */
    for (int y = 0; y < 3; y++) {
        for (int x = 0; x < 3; x++) {
            Rectangle r = { craft_x0 + (float)x * (S + gap), craft_y + (float)y * (S + gap), S, S };
            bool active = table_near || (x < 2 && y < 2);
            refs[ref_count++] = (SlotRef){ REF_CRAFT, y * 3 + x, r, active };
        }
    }
    {
        Rectangle r = { out_x, craft_y + (S + gap), S, S };
        refs[ref_count++] = (SlotRef){ REF_OUT, 0, r, true };
    }
    for (int i = 0; i < 27; i++) {
        int x = i % 9, y = i / 9;
        Rectangle r = { grid_x + (float)x * (S + gap), main_y + (float)y * (S + gap), S, S };
        refs[ref_count++] = (SlotRef){ REF_INV, INVENTORY_HOTBAR_SLOTS + i, r, true };
    }
    for (int i = 0; i < 9; i++) {
        Rectangle r = { grid_x + (float)i * (S + gap), hotbar_y, S, S };
        refs[ref_count++] = (SlotRef){ REF_INV, i, r, true };
    }

    /* Input: hover and mouse clicks. */
    int hover = -1;
    for (int i = 0; i < ref_count; i++) {
        if (CheckCollisionPointRec(mouse, refs[i].r)) hover = i;
    }
    if (hover >= 0) {
        SlotRef *ref = &refs[hover];
        bool right = IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
        bool left = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        if (left && ref->active && stack_is_empty(&ui->cursor) && !IsKeyDown(KEY_LEFT_SHIFT))
            ui->drag = hover + 1;
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && ui->drag && ui->drag != hover + 1 &&
            !stack_is_empty(&ui->cursor) && ref->kind != REF_OUT)
            left = true;
        if (ref->active && (left || right)) {
            bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
            if (ref->kind == REF_OUT) {
                click_output(ui, inv, right, shift);
            } else if (ref->kind == REF_INV) {
                click_stack(&inv->slots[ref->index], &ui->cursor, right, shift, inv, ref->index, false);
            } else if (ref->kind == REF_CRAFT) {
                /* Do not allow dropping into locked cells. */
                click_stack(&ui->craft[ref->index], &ui->cursor, right, shift, inv, -1, true);
            }
        }
    }

    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) ui->drag = 0;
    /* Header. */
    ui_text("Inventory", (int)(px + pad * 1.6f), (int)(py + pad * 0.65f), (int)(22.0f * scale),
            (Color){ 245, 248, 252, 245 });

    ui_text(table_near ? "Crafting  3x3" : "Crafting  2x2", (int)(px + panel_w - 153 * scale),
            (int)(py + pad * 0.9f), (int)(17 * scale), (Color){ 255, 216, 119, 255 });

    /* Crafting grid and output. */
    for (int i = 0; i < ref_count; i++) {
        SlotRef *ref = &refs[i];
        bool hovered = (i == hover);
        bool locked = !ref->active;
        draw_slot_box(ref->r, hovered, ref->active);
        if (locked) {
            DrawRectangleRec(ref->r, (Color){ 4, 5, 8, 130 });
        }
        if (ref->kind == REF_INV) {
            inv_ui_draw_stack(assets, inv->slots[ref->index], ref->r, scale, WHITE);
        } else if (ref->kind == REF_CRAFT) {
            inv_ui_draw_stack(assets, ui->craft[ref->index], ref->r, scale,
                              locked ? (Color){ 120, 120, 120, 120 } : WHITE);
        }
    }

    /* Crafting arrow and result icon. */
    float arrow_y = craft_y + (S + gap) + S * 0.5f;
    float ax0 = craft_x0 + craft_grid_w + 6.0f * scale;
    float ax1 = out_x - 6.0f * scale;
    DrawRectangle((int)ax0, (int)arrow_y - (int)(2.0f * scale),
                  (int)(ax1 - ax0 - 7.0f * scale), (int)(4.0f * scale),
                  (Color){ 190, 200, 214, 220 });
    float ah = 8.0f * scale;
    Vector2 a = { ax1, arrow_y };
    Vector2 b = { ax1 - 9.0f * scale, arrow_y - ah };
    Vector2 c = { ax1 - 9.0f * scale, arrow_y + ah };
    DrawTriangle(a, b, c, (Color){ 190, 200, 214, 220 });
    DrawTriangle(a, c, b, (Color){ 190, 200, 214, 220 });

    const Recipe *result = crafting_result(ui->craft, 3, 3);
    if (result) {
        ItemStack out = stack_make(result->output, result->count);
        for (int i = 0; i < ref_count; i++) {
            if (refs[i].kind == REF_OUT) inv_ui_draw_stack(assets, out, refs[i].r, scale, WHITE);
        }
    }

    const char *hint = table_near
        ? "Crafting Table nearby: 3x3 crafting unlocked"
        : "Place a Crafting Table nearby to unlock the full 3x3 grid";
    int hint_size = (int)(14.0f * scale);
    if (hint_size < 10) hint_size = 10;
    hint_size = ui_fit(hint, hint_size, grid_w);
    int hw = MeasureText(hint, hint_size);
    DrawText(hint, (int)(px + (panel_w - (float)hw) * 0.5f),
             (int)(craft_y + craft_h + 4.0f * scale), hint_size,
             table_near ? (Color){ 160, 230, 150, 230 } : (Color){ 190, 198, 210, 200 });

    /* Held stack follows the mouse. */
    if (!stack_is_empty(&ui->cursor)) {
        float cs = S * 0.9f;
        Rectangle cr = { mouse.x - cs * 0.5f, mouse.y - cs * 0.5f, cs, cs };
        inv_ui_draw_stack(assets, ui->cursor, cr, scale, (Color){ 255, 255, 255, 235 });
    }

    /* Tooltip for the hovered slot. */
    if (hover >= 0) {
        ItemStack tip = stack_empty();
        SlotRef *ref = &refs[hover];
        if (ref->kind == REF_OUT) {
            if (result) tip = stack_make(result->output, result->count);
        } else if (ref->kind == REF_CRAFT) {
            tip = ui->craft[ref->index];
        } else if (ref->kind == REF_INV) {
            tip = inv->slots[ref->index];
        }
        if (!stack_is_empty(&tip)) {
            ItemDef item = item_def(tip.id);
            const char *name = item.durability
                                   ? TextFormat("%s  /  %s  /  %d of %d  /  %d enchants", item.name,
                                                item_rarity(tip.id), item.durability - tip.wear,
                                                item.durability, !!(tip.mods & 1) + !!(tip.mods & 2))
                                   : item.name;
            int fs = (int)(14.0f * scale);
            if (fs < 10) fs = 10;
            int tw = MeasureText(name, fs);
            float tx = mouse.x + 14.0f * scale;
            float ty = mouse.y - 22.0f * scale;
            if (tx + (float)tw + 14.0f > (float)screen_w) tx = mouse.x - (float)tw - 18.0f * scale;
            if (ty < 6.0f) ty = 6.0f;
            Rectangle tr = { tx - 6.0f, ty - 4.0f, (float)tw + 12.0f, (float)fs + 10.0f };
            DrawRectangleRec(tr, (Color){ 18, 17, 21, 250 });
            DrawRectangleLinesEx(tr, 2, (Color){ 255, 216, 119, 255 });
            DrawText(name, (int)tx, (int)ty, fs, (Color){ 240, 244, 250, 255 });
        }
    }
}
