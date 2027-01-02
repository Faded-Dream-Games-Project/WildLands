#include "hud.h"

#include <stdio.h>
#include <math.h>
#include "ui.h"
#include <string.h>

#include "blocks.h"
#include "items.h"
#include "world.h"
#include "simulation.h"
#include <inttypes.h>

#include "inv_ui.h"

static void hud_line(const char *text, int x, int y, int fs, int width, Color color) {
    fs = ui_fit(text, fs, width);
    DrawRectangle(x - 5, y - 2, MeasureText(text, fs) + 10, fs + 5, (Color){ 12, 12, 16, 150 });
    ui_text(text, x, y, fs, color);
}

static const char *guided_tip(const Player *p, const Keybinds *keys, float time) {
    if (time >= 45 || fmodf(time, 9) >= 7) return NULL;
    switch ((int)(time / 9)) {
    case 0:
        return TextFormat(
            "Move with %s %s %s %s. Press %s to jump.", keybinds_name(keys->keys[BIND_MOVE_FORWARD]),
            keybinds_name(keys->keys[BIND_MOVE_LEFT]), keybinds_name(keys->keys[BIND_MOVE_BACK]),
            keybinds_name(keys->keys[BIND_MOVE_RIGHT]), keybinds_name(keys->keys[BIND_JUMP]));
    case 1: return "Aim at a tree and hold left click. Walk over drops to collect them.";
    case 2: return "Choose a block with the wheel. Right click a face to build on it.";
    case 3: return "Press I. Put one plank in each of the four slots to craft a table.";
    default:
        if (p->in_water)
            return TextFormat("Hold %s to swim back to the surface.", keybinds_name(keys->keys[BIND_JUMP]));
        return "Before dark, build a shelter and place a torch to light the entrance.";
    }
}

void hud_draw(const Player *p, const Inventory *inv, const Assets *assets, const Keybinds *keys,
              float tip_time, int fps, const char *toast, const Settings *settings, const Sky *sky,
              const Weather *wx, const World *world, const Survival *sv, const Critters *critters) {
    int w = GetScreenWidth(), h = GetScreenHeight();
    float scale = settings->ui_scale / 100.0f;
    int fs = (int)fminf(17 * scale, h / 31.0f);
    int line = fs + 6, left = 18, y = 16;
    Color gold = { 255, 216, 119, 255 };
    if (sv) {
        hud_effects_draw(sv, assets, scale);
        hud_damage_draw(sv, scale);
    }
    if (p->target.block == BLOCK_PORTAL)
        hud_line("G   Travel through rift", w / 2 - 100, h / 2 + 40, fs, 240, gold);
    if (world->seasons) {
        const char *seasons[] = { "Spring", "Summer", "Autumn", "Winter" };
        hud_line(seasons[world->season], w - 120, 86, fs, 110, WHITE);
    }
    int minutes = ((int)(sky->time01 * 1440) + 360) % 1440;
    const char *clock = TextFormat("%02d:%02d  %s", minutes / 60, minutes % 60,
                                   sky->realm ? realm_name(sky->realm) : weather_name(wx));
    hud_line(clock, w - MeasureText(clock, fs) - 18, y, fs, w / 3, WHITE);
    if (p->flying) hud_line("FLYING", w - MeasureText("FLYING", fs) - 18, y + line, fs, w / 3, gold);

    if (settings->show_help) {
        const char *help[] = {
            TextFormat("%s %s %s %s  Move    %s  Sprint    %s  Jump / Swim",
                       keybinds_name(keys->keys[BIND_MOVE_FORWARD]),
                       keybinds_name(keys->keys[BIND_MOVE_LEFT]), keybinds_name(keys->keys[BIND_MOVE_BACK]),
                       keybinds_name(keys->keys[BIND_MOVE_RIGHT]), keybinds_name(keys->keys[BIND_SPRINT]),
                       keybinds_name(keys->keys[BIND_JUMP])),
            TextFormat("%s  Fly    %s  Descend    I  Inventory    1-9  Select",
                       keybinds_name(keys->keys[BIND_TOGGLE_FLY]),
                       keybinds_name(keys->keys[BIND_CROUCH_FLY_DOWN])),
            "Left click  Break    Right click  Place    F2  Photo",
            "B  Workshop    V  Use    R  Rotate    F4  Creative",
            "Z / X  Corners    M  Mirror    F7  Grid    F8  Hotbar",
            world->classic ? "Classic terrain" : "G  Use rift    F6  Toggle seasons",
            TextFormat("%s  Hide help    %s  Debug    %s  Pause", keybinds_name(keys->keys[BIND_TOGGLE_HELP]),
                       keybinds_name(keys->keys[BIND_TOGGLE_DEBUG]), keybinds_name(keys->keys[BIND_PAUSE]))
        };
        for (int i = 0; i < 7; i++, y += line)
            hud_line(help[i], left, y, fs, w * 3 / 5, i == 6 ? gold : WHITE);
        y += 6;
    }
    if (settings->show_debug) {
        Coord o = world->origin;
        int64_t x = o.x * 16 + (int)floorf(p->pos.x), wy = o.y * 16 + (int)floorf(p->pos.y),
                z = o.z * 16 + (int)floorf(p->pos.z);
        Coord c = chunk_of(x, wy, z);
        char debug[10][128];
        snprintf(debug[0], sizeof debug[0], "WildLands  " WILDLANDS_VERSION "   %d FPS", fps);
        snprintf(debug[1], sizeof debug[1], "XYZ  %.2f / %.2f / %.2f", o.x * 16.0 + p->pos.x,
                 o.y * 16.0 + p->pos.y, o.z * 16.0 + p->pos.z);
        snprintf(debug[2], sizeof debug[2], "Block  %" PRId64 "  %" PRId64 "  %" PRId64, x, wy, z);
        snprintf(debug[3], sizeof debug[3], "Chunk  %" PRId64 "  %" PRId64 "  %" PRId64 "   /   %d loaded",
                 c.x, c.y, c.z, world->chunk_count);
        BiomeId biome = biome_at_height(world, x, wy, z);
        snprintf(debug[4], sizeof debug[4], "%s   /   Seed %u", biome_name(biome), world->seed);
        snprintf(debug[5], sizeof debug[5], "%u saved edits   /   %d session edits",
                 save_region_edits(world->regions), world->edit_count);
        snprintf(debug[6], sizeof debug[6], "Chunk cache  %zu / %zu MiB", world->resident_bytes >> 20,
                 world->byte_limit >> 20);
        snprintf(debug[7], sizeof debug[7], "Yaw %.0f   Pitch %.0f", p->yaw * RAD2DEG, p->pitch * RAD2DEG);
        int lines = 8;
        if (critters) {
            /* A census of the living, the four most numerous kinds first. */
            int counts[CREATURE_KINDS] = { 0 }, total = 0;
            for (int i = 0; i < MAX_CRITTERS; i++)
                if (critters->items[i].active && critters->items[i].dying <= 0) {
                    counts[critters->items[i].kind]++;
                    total++;
                }
            char list[80] = "";
            for (int pick = 0; pick < 4; pick++) {
                int best = -1;
                for (int k = 0; k < CREATURE_KINDS; k++)
                    if (counts[k] > 0 && (best < 0 || counts[k] > counts[best])) best = k;
                if (best < 0) break;
                snprintf(list + strlen(list), sizeof list - strlen(list), "%s%s %d", *list ? "   " : "",
                         creature_def(best)->name, counts[best]);
                counts[best] = 0;
            }
            snprintf(debug[lines++], sizeof debug[8], "Creatures  %d   %s", total, list);
        }
        if (world->simulation && world->simulation->count) {
            const Settlement *s = &world->simulation->sites[0];
            snprintf(debug[lines++], sizeof debug[8],
                     "Village  %u grain   /   Crops %u%%   /   Faction %u goods %" PRIu64, s->grain,
                     s->crop_percent, s->faction + 1, world->simulation->faction_goods[s->faction]);
        }
        for (int i = 0; i < lines; i++, y += line)
            hud_line(debug[i], left, y, fs, w / 2 - 50, i ? WHITE : gold);
    }

    int cx = w / 2, cy = h / 2;
    DrawRectangle(cx - 11, cy - 2, 22, 4, (Color){ 0, 0, 0, 130 });
    DrawRectangle(cx - 2, cy - 11, 4, 22, (Color){ 0, 0, 0, 130 });
    DrawRectangle(cx - 10, cy - 1, 20, 2, WHITE);
    DrawRectangle(cx - 1, cy - 10, 2, 20, WHITE);

    int slot = (int)(48 * scale), width = slot * HOTBAR_SLOTS;
    int x0 = cx - width / 2, y0 = h - slot - 13;
    int selected = p->hotbar_index;
    if (selected < 0 || selected >= HOTBAR_SLOTS) selected = 0;
    DrawRectangle(x0 - 4, y0 - 4, width + 8, slot + 8, BLACK);
    DrawRectangle(x0 - 2, y0 - 2, width + 4, slot + 4, (Color){ 149, 148, 142, 255 });
    for (int i = 0; i < HOTBAR_SLOTS; i++) {
        int x = x0 + i * slot;
        ui_slot((Rectangle){ x, y0, slot, slot }, true, false);
        inv_ui_draw_stack(assets, inv->slots[i], (Rectangle){ x, y0, slot, slot }, scale, WHITE);
    }
    Rectangle frame = { x0 + slot * selected - 3, y0 - 4, slot + 6, slot + 8 };
    DrawRectangleLinesEx(frame, 5, BLACK);
    DrawRectangleLinesEx(frame, 3, gold);
    ItemStack stack = inv->slots[selected];
    if (sv) hud_survival_draw(sv, assets, scale, x0, y0, width);
    /* The item name sits above the survival rows so it never covers them. */
    int rows = (int)roundf(fmaxf(10, 18 * scale)) + 10;
    if (!stack_is_empty(&stack)) ui_center(item_name(stack.id), cx, y0 - rows - fs - 12, fs + 2, WHITE);

    const char *tip = settings->guided_tips ? guided_tip(p, keys, tip_time) : NULL;
    const char *msg = toast ? toast : tip;
    if (msg) {
        int size = ui_fit(msg, fs, w - 56);
        int tw = MeasureText(msg, size);
        int ty = y0 - rows - 2 * fs - 46;
        DrawRectangle(cx - tw / 2 - 12, ty - 7, tw + 24, size + 14, (Color){ 20, 20, 22, 230 });
        DrawRectangle(cx - tw / 2 - 12, ty - 7, 3, size + 14, gold);
        ui_center(msg, cx, ty, size, WHITE);
    }
}
