#include <limits.h>

#include "workshop.h"
#include "mods.h"
#include "skills.h"
#include "i18n.h"
#include "crafting.h"
#include "inv_ui.h"
#include "ui.h"
#include "raymath.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define amber ui_theme.amber
#define soft ui_theme.soft
#define mint ui_theme.mint
typedef struct Window {
    float x, y, scale;
    Workshop *a;
    const Assets *assets;
    ItemStack tip;
} Window;
static Rectangle rect(Window *u, int x, int y, int w, int h) {
    return (Rectangle){ roundf(u->x + x * u->scale), roundf(u->y + y * u->scale), roundf(w * u->scale),
                        roundf(h * u->scale) };
}
static bool over(Rectangle r) {
    return CheckCollisionPointRec(GetMousePosition(), r);
}
static void label(Window *u, int x, int y, int w, int size, Color color, const char *s) {
    Rectangle r = rect(u, x, y, w, 0);
    ui_text(s, r.x, r.y, ui_fit(s, roundf(size * u->scale), r.width), color);
}
static bool button(Window *u, int x, int y, int w, int h, const char *text, bool active, bool disabled) {
    Rectangle r = rect(u, x, y, w, h);
    ui_button(r, text, ui_fit(text, roundf(16 * u->scale), r.width - 12), active, disabled, over(r));
    return !disabled && over(r) && IsMouseButtonPressed(0);
}
static bool slot(Window *u, int x, int y, int width, ItemStack s, bool active) {
    Rectangle r = rect(u, x, y, width, width);
    bool focus = over(r);
    ui_slot(r, true, focus);
    if (active) DrawRectangleLinesEx(r, 2 * u->scale, amber);
    inv_ui_draw_stack(u->assets, s, r, u->scale * width / 46, WHITE);
    if (focus) u->tip = s;
    return focus && (IsMouseButtonPressed(0) || IsMouseButtonPressed(1));
}
static const char *ingredient(int id) {
    return id == ING_ANY_LOG ? "Any log" : id == ING_ANY_PLANKS ? "Any planks" : item_name(id);
}
static void details(Window *u) {
    Workshop *a = u->a;
    ItemId id = a->selected;
    if (!id) return;
    ItemDef it = item_def(id);
    Formula f = formula(id);
    Rectangle r = rect(u, 531, 65, 210, 337);
    ui_slot(r, true, false);
    label(u, 544, 80, 183, 18, amber, it.name);
    inv_ui_draw_stack(u->assets, stack_make(id, 1), rect(u, 542, 106, 65, 65), u->scale, WHITE);
    label(u, 611, 116, 116, 15, mint, item_rarity(id));
    label(u, 611, 140, 116, 14, soft,
          it.durability ? TextFormat("%d uses", it.durability) : TextFormat("Stack of %d", it.max_stack));
    /* Encyclopedia lines: how the block is harvested, where mod content is
     * from, and what the item is an ingredient of. */
    const char *mined = NULL;
    if (item_block(id)) {
        switch (block_info((int)item_block(id)).tool) {
        case TK_PICK: mined = "Mined with a pickaxe"; break;
        case TK_AXE: mined = "Chopped with an axe"; break;
        case TK_SHOVEL: mined = "Dug with a shovel"; break;
        case TK_HOE: mined = "Cut with a hoe"; break;
        case TK_SHEARS: mined = "Cut with shears"; break;
        default: mined = "Breaks by hand"; break;
        }
    }
    label(u, 544, 179, 182, 16, WHITE,
          f.count ? TextFormat("Makes %d", f.count) : mined ? mined : "Found in the world");
    const ModItem *from_item = mods_item(id);
    const ModBlock *from_block = mods_block((int)id);
    const char *origin = from_item ? from_item->origin : from_block ? from_block->origin : NULL;
    if (f.count) {
        label(u, 544, 203, 182, 15, near_station(a, f.station) ? mint : amber,
              f.station ? block_name(f.station) : "Craft by hand");
        const char *gate = recipe_gate(id);
        if (origin)
            label(u, 544, 220, 182, 13, amber, TextFormat("From the %s mod", origin));
        else if (gate && (!a->progress || !progress_has(a->progress, advancement_index(gate))))
            label(u, 544, 220, 182, 13, amber, TextFormat("Unlocks with: %s", advancement_name(gate)));
        for (int i = 0; i < 3; i++)
            if (f.amount[i]) {
                int have = 0;
                for (int j = 0; j < INVENTORY_SLOTS; j++) {
                    ItemStack s = a->inv->slots[j];
                    if (crafting_ingredient_matches(f.material[i], s.id)) have += s.count;
                }
                label(u, 544, 234 + i * 24, 182, 15, have >= f.amount[i] ? mint : soft,
                      TextFormat("%d / %d  %s", have, f.amount[i], ingredient(f.material[i])));
            }
        if (f.fuel) label(u, 544, 307, 180, 14, amber, "+ Coal, coke or fuel gas");
    } else if (origin) {
        label(u, 544, 203, 182, 13, amber, TextFormat("From the %s mod", origin));
    }
    const Recipe *used[1];
    int uses = crafting_used_in(id, used, 1);
    if (uses)
        label(u, 544, 324, 182, 13, soft,
              uses > 1 ? TextFormat("Used in: %s +%d", used[0]->name, uses - 1)
                       : TextFormat("Used in: %s", used[0]->name));
    if (button(u, 543, 348, 186, 40, a->data->creative ? "Take stack" : "Craft", true,
               !a->data->creative && !f.count))
        workshop_make(a, id);
}
static void catalog(Window *u) {
    Workshop *a = u->a;
    static const char *cats[] = { "All items", "Building",  "Decor",   "Storage", "Stations",
                                  "Runes",     "Transport", "Farming", "Gear",    "Supplies" };
    for (int i = -1; i < CAT_COUNT; i++)
        if (button(u, 19, 65 + 34 * (i + 1), 119, 31, cats[i + 1], a->category == i && !a->slot, false)) {
            a->category = i;
            a->page = 0;
            a->slot = 0;
            a->searching = false;
        }
    Rectangle bar = rect(u, 151, 65, 327, 34);
    ui_slot(bar, true, a->searching);
    if (IsMouseButtonPressed(0)) a->searching = over(bar);
    if (a->searching && workshop_edit_text(a->search, sizeof a->search)) a->page = 0;
    if (IsKeyPressed(KEY_ENTER)) a->searching = false;
    const char *prompt = a->slot ? block_name(a->slot) : "Search items...";
    label(u, 161, 74, 306, 16, *a->search ? WHITE : soft,
          a->searching ? TextFormat("%s_", a->search)
          : *a->search ? a->search
                       : prompt);
    if (button(u, 482, 65, 37, 34, "X", false, false)) {
        a->search[0] = 0;
        a->page = 0;
        a->slot = 0;
    }
    ItemId list[ITEM_COUNT + MOD_ITEMS + MOD_BLOCKS];
    int n = workshop_catalog_list(a, list, (int)(sizeof list / sizeof list[0]));
    bool selected = false;
    for (int i = 0; i < n; i++)
        if (list[i] == a->selected) selected = true;
    if (!selected) a->selected = n ? list[0] : 0;
    int end = n ? (n - 1) / 40 : 0;
    for (int i = 0; i < 40 && i + a->page * 40 < n; i++) {
        ItemId id = list[i + a->page * 40];
        if (slot(u, 151 + i % 8 * 46, 109 + i / 8 * 49, 45, stack_make(id, 1), a->selected == id)) {
            a->selected = id;
            if (IsMouseButtonPressed(1)) workshop_make(a, id);
        }
    }
    if (!n) label(u, 168, 160, 320, 17, soft, "No matching recipes or items.");
    int delta = GetMouseWheelMove();
    if (button(u, 151, 365, 48, 36, "<", false, !a->page)) delta = 1;
    if (button(u, 471, 365, 48, 36, ">", false, a->page >= end)) delta = -1;
    label(u, 223, 375, 236, 16, soft, TextFormat("%d items     Page %d / %d", n, a->page + 1, end + 1));
    a->page = Clamp(a->page - delta, 0, end);
    details(u);
}
static void projects(Window *u) {
    Workshop *a = u->a;
    label(u, 24, 70, 335, 19, amber, "Build library");
    label(u, 407, 70, 326, 19, amber, "Selection");
    for (int i = 0; i < PLAN_SLOTS; i++) {
        Blueprint *b = &a->data->plans[i];
        if (button(u, 24, 103 + 46 * i, 339, 41,
                   b->width ? TextFormat("%s    %d x %d x %d", b->name, b->width, b->height, b->depth)
                            : TextFormat("Empty slot %d", i + 1),
                   i == a->plan, false))
            a->plan = i;
    }
    label(u, 407, 107, 316, 16, soft, "Z and X set opposite corners");
    label(u, 407, 133, 315, 16, WHITE,
          a->a && a->b ? TextFormat("%lld x %lld x %lld blocks", llabs(a->last.x - a->first.x) + 1,
                                    llabs(a->last.y - a->first.y) + 1, llabs(a->last.z - a->first.z) + 1)
                       : "Choose both corners in the world.");
    label(u, 407, 160, 315, 15, amber,
          TextFormat("%s  to  %s", item_name(a->replace), item_name(held(a)->id)));
    if (button(u, 407, 196, 151, 39, "Copy", true, !a->a || !a->b)) build_request(a, COPY_PLAN, a->target);
    if (button(u, 566, 196, 166, 39, "Paste", true, !a->player->target.hit || !a->data->plans[a->plan].width))
        build_request(a, PASTE_PLAN, a->target);
    for (int i = 0; i < 4; i++) {
        const char *names[] = { "Fill", "Replace", "Undo", "Redo" };
        if (button(u, 407 + i % 2 * 165, 245 + i / 2 * 47, 160, 40, names[i], false, !a->data->creative))
            build_request(a, FILL + i, a->target);
    }
    if (button(u, 407, 346, 160, 36, "Clear selection", false, false)) a->a = a->b = false;
    if (button(u, 572, 346, 160, 36, "Rename", false, !a->data->plans[a->plan].width)) {
        a->box = -2;
        snprintf(a->text, sizeof a->text, "%s", a->data->plans[a->plan].name);
        a->panel = WRITING;
    }
}
static void move_stack(ItemStack *s, ItemStack *dest, int n) {
    if (!s->id) return;
    ItemStack part = *s;
    if (IsMouseButtonPressed(1)) part.count = 1;
    int count = part.count;
    for (int pass = 0; pass < 2 && part.id; pass++)
        for (int j = 0; j < n && part.id; j++)
            if ((dest[j].id == 0) == pass) stack_merge(dest + j, &part);
    s->count -= count - part.count;
    if (!s->count) *s = stack_empty();
}
static void equipment(Window *u) {
    Workshop *a = u->a;
    label(u, 26, 82, 380, 19, amber, "Inventory");
    label(u, 488, 82, 215, 19, amber, "Equipment");
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        ItemStack *s = a->inv->slots + i;
        if (slot(u, 25 + i % 9 * 47, 125 + i / 9 * 49, 46, *s, a->player->hotbar_index == i) && s->id) {
            Tool t = item_def(s->id).tool;
            int k = t >= TK_HELM && t <= TK_BOOTS ? t - TK_HELM : 4;
            ItemStack *g = a->data->gear + k, tmp = *g;
            *g = *s;
            *s = tmp;
        }
    }
    const char *names[] = { "Head", "Chest", "Legs", "Feet", "Off hand" };
    for (int i = 0; i < 5; i++) {
        ItemStack *s = a->data->gear + i;
        if (slot(u, 488, 113 + i * 55, 50, *s, false)) move_stack(s, a->inv->slots, INVENTORY_SLOTS);
        label(u, 550, 127 + i * 55, 175, 16, soft, names[i]);
    }
    if (a->data->creative) {
        ItemStack *s = held(a);
        if (button(u, 26, 336, 410, 27, "Discard selected hotbar stack", false,
                   !s->id || (item_def(s->id).tool == TK_BAG && s->mods)))
            *s = stack_empty();
    } else
        label(u, 26, 342, 409, 16, soft, "Click to equip or return an item.");
    label(u, 26, 372, 409, 16, amber,
          TextFormat("Fishing skill  %d    /    Crowns  %d", a->data->fishing,
                     inventory_count(a->inv, ITEM_COIN)));
}
static void storage_panel(Window *u) {
    Workshop *a = u->a;
    Store *box = a->data->stores + a->box;
    if (a->remote) {
        for (int i = 0; i < a->data->store_count; i++) {
            int k = (a->box + i) % a->data->store_count;
            Store *s = a->data->stores + k;
            if (s->type == BLOCK_CHEST || s->type == BLOCK_BARREL || s->type == BLOCK_CRATE) {
                box = s;
                a->box = k;
                break;
            }
        }
        if (button(u, 604, 67, 128, 34, "Next store", false, false))
            a->box = (a->box + 1) % a->data->store_count;
    }
    int n = store_slots(box->type);
    label(u, 23, 75, 299, 18, amber, "Your inventory");
    label(u, 391, 75, 210, 18, amber, a->other >= 0 ? "Double chest" : item_name(box->type));
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        ItemStack *s = a->inv->slots + i;
        if (slot(u, 23 + i % 9 * 38, 111 + i / 9 * 39, 37, *s, false)) {
            if (a->using_bag && item_def(s->id).tool == TK_BAG) {
                feedback(a, "Bags cannot contain other bags.");
                continue;
            }
            if (box->type == BLOCK_FILTER && box->filter && box->filter != s->id) continue;
            move_stack(s, box->slot, n);
            if (a->other >= 0) move_stack(s, a->data->stores[a->other].slot, n);
        }
    }
    for (int i = 0; i < n * (1 + (a->other >= 0)); i++) {
        ItemStack *s = i < n ? box->slot + i : a->data->stores[a->other].slot + (i - n);
        if (slot(u, 391 + i % 9 * 38, 111 + i / 9 * 39, 37, *s, box->type == BLOCK_CRAFTER && i == 9))
            move_stack(s, a->inv->slots, INVENTORY_SLOTS);
    }
    label(u, 25, 298, 334, 15, soft, "Left click moves a stack.");
    label(u, 25, 326, 334, 15, soft, "Right click moves one item.");
    if (box->type == BLOCK_CRAFTER)
        label(u, 25, 359, 517, 15, amber, "First row holds the recipe in order. Gold marks output.");
    if (box->type == BLOCK_FILTER)
        label(u, 25, 359, 500, 15, amber, TextFormat("Filter  /  %s", item_name(box->filter)));
}
static void market(Window *u) {
    Workshop *a = u->a;
    const char *job[] = { "Farmer", "Smith", "Weaver", "Travelling merchant" };
    label(u, 25, 72, 413, 19, amber, job[a->merchant]);
    label(u, 483, 74, 240, 16, WHITE, TextFormat("Purse   %d crowns", inventory_count(a->inv, ITEM_COIN)));
    for (int i = 0; i < 6; i++) {
        ItemId id = market_item(a, i);
        int cost = market_price(a, i);
        slot(u, 25, 108 + 48 * i, 44, stack_make(id, 1), false);
        label(u, 82, 120 + 48 * i, 289, 17, WHITE, item_name(id));
        if (button(u, 395, 112 + 48 * i, 162, 36, TextFormat("Buy   %d", cost), true, false))
            market_trade(a, i, true);
        if (button(u, 565, 112 + 48 * i, 161, 36, TextFormat("Sell   %d", cost / 2), false,
                   id == ITEM_BUNDLE))
            market_trade(a, i, false);
    }
    /* The errand row: accept today's offer or check the one in progress. */
    if (a->merchant < 3) {
        QuestState *qs = &a->data->quests;
        Quest *q = quest_active(qs, a->merchant);
        char line[96];
        if (q) {
            quest_task_text(q, line, sizeof line);
            label(u, 25, 415, 540, 17, mint, TextFormat("%s   (%d crowns)", line, q->reward));
            label(u, 25, 436, 540, 15, soft,
                  q->kind == QUEST_DELIVER ? "Bring it to them and talk." : "Talk to hand it over.");
        } else if (a->quest_giver == a->merchant && a->quest_offer_now.kind != QUEST_NONE) {
            quest_offer_text(&a->quest_offer_now, line, sizeof line);
            label(u, 25, 415, 500, 17, WHITE, line);
            if (button(u, 565, 409, 161, 36, "Accept", true, false)) workshop_quest_accept(a);
        }
    }
}
/* Skills: level pips grown from the saved statistics, with the perks each
 * level brings. */
static void skills_panel(Window *u) {
    Workshop *a = u->a;
    label(u, 25, 68, 710, 15, amber, "Skills grow with what you do. Perks arrive at levels 4 and 7.");
    for (int i = 0; i < SKILL_COUNT; i++) {
        const SkillDef *d = SKILL_DEFS + i;
        int level = skill_level(a->progress, i), y = 96 + i * 48;
        label(u, 25, y, 190, 17, WHITE, d->name);
        for (int k = 0; k < SKILL_LEVELS; k++)
            DrawRectangleRec(rect(u, 220 + k * 15, y + 3, 12, 12),
                             k < level ? mint : (Color){ 58, 62, 78, 255 });
        char line[128];
        if (skill_next(a->progress, i))
            snprintf(line, sizeof line, "%llu %s, %llu to level %d", (unsigned long long)skill_xp(a->progress, i),
                     d->what, (unsigned long long)skill_next(a->progress, i), level + 1);
        else
            snprintf(line, sizeof line, "%llu %s, the top", (unsigned long long)skill_xp(a->progress, i), d->what);
        label(u, 400, y, 335, 15, soft, line);
        label(u, 25, y + 19, 360, 14, skill_perk(a->progress, i, 0) ? mint : soft, d->perk);
        if (d->perk_high)
            label(u, 400, y + 19, 335, 14, skill_perk(a->progress, i, 1) ? mint : soft, d->perk_high);
    }
}
static void quest_panel(Window *u) {
    Workshop *a = u->a;
    QuestState *qs = &a->data->quests;
    label(u, 25, 72, 500, 19, amber, "The village guard");
    Quest *q = quest_active(qs, a->quest_giver);
    char line[96];
    if (q && a->quest_giver < QUEST_GIVERS) {
        quest_task_text(q, line, sizeof line);
        label(u, 25, 110, 700, 17, WHITE, line);
        label(u, 25, 134, 700, 15, soft,
              q->done >= q->need ? "Talk to the guard to collect." : "Defeat them anywhere; the guard counts.");
    } else if (a->quest_offer_now.kind != QUEST_NONE) {
        quest_offer_text(&a->quest_offer_now, line, sizeof line);
        label(u, 25, 110, 700, 17, WHITE, line);
        label(u, 25, 134, 700, 15, soft, "The guard pays on completion, in crowns.");
        if (button(u, 25, 165, 200, 40, "Accept bounty", true, false)) workshop_quest_accept(a);
    } else
        label(u, 25, 110, 700, 17, soft, "No bounty today.");
}
static void writing_panel(Window *u) {
    Workshop *a = u->a;
    label(u, 42, 110, 656, 24, amber,
          a->box == -2               ? "Name blueprint"
          : a->box >= 0              ? "Edit sign"
          : held(a)->id == ITEM_BOOK ? "Write in book"
                                     : "Rename item");
    int limit = a->box == -2 ? 32 : LABEL_LEN;
    workshop_edit_text(a->text, limit);
    ui_slot(rect(u, 42, 175, 670, 78), true, true);
    label(u, 56, 187, 631, 17, WHITE, TextFormat("%.48s", a->text));
    if (strlen(a->text) > 48) label(u, 56, 219, 631, 17, WHITE, a->text + 48);
    label(u, 44, 280, 300, 16, soft, TextFormat("%d / %d characters", (int)strlen(a->text), limit - 1));
    if (button(u, 522, 277, 188, 42, "Save text", true, false) || IsKeyPressed(KEY_ENTER)) {
        if (a->box == -2) {
            if (*a->text) snprintf(a->data->plans[a->plan].name, 32, "%.31s", a->text);
            a->panel = PROJECTS;
            return;
        }
        uint16_t *tag = a->box >= 0 ? &a->data->stores[a->box].note : &held(a)->tag;
        if (!*a->text)
            *tag = 0;
        else {
            if (!*tag || (*tag <= a->data->label_count && strcmp(a->data->labels[*tag - 1], a->text))) {
                if (a->box >= 0 && *tag && *tag <= a->data->label_count) {
                    snprintf(a->data->labels[*tag - 1], LABEL_LEN, "%s", a->text);
                    a->panel = CLOSED;
                    return;
                }
                if (a->data->label_count >= LABELS) {
                    feedback(a, "Text library full");
                    return;
                }
                *tag = ++a->data->label_count;
            }
            snprintf(a->data->labels[*tag - 1], LABEL_LEN, "%s", a->text);
        }
        a->panel = CLOSED;
    }
}
static void survey(Window *u) {
    Workshop *a = u->a;
    Coord p = player_cell(a);
    for (int i = -23; i <= 23; i++)
        for (int j = -23; j <= 23; j++) {
            int y = terrain_height(a->world, p.x + i * 2, p.z + j * 2);
            Color c = y < SEA_LEVEL ? BLUE : y > 49 ? LIGHTGRAY : y > 30 ? DARKGREEN : LIME;
            DrawRectangleRec(rect(u, 194 + (i + 23) * 7, 72 + (j + 23) * 7, 8, 8),
                             ColorBrightness(c, ((y & 7) - 4) * .045f));
        }
    DrawRectangleRec(rect(u, 354, 232, 9, 9), RED);
    label(u, 544, 87, 182, 17, amber, "North is up");
    label(u, 544, 122, 182, 16, WHITE, biome_name(world_biome_at(a->world, p.x, p.z)));
    label(u, 544, 166, 182, 16, soft, TextFormat("X  %lld", (long long)p.x));
    label(u, 544, 199, 182, 16, soft, TextFormat("Z  %lld", (long long)p.z));
}
/* The altar: the held item, its enchantments and three offers. */
static void enchant_panel(Window *u) {
    Workshop *a = u->a;
    ItemStack s = *held(a);
    char list[96];
    enchant_list(s.mods, list, sizeof list);
    inv_ui_draw_stack(u->assets, s, rect(u, 542, 106, 65, 65), u->scale, WHITE);
    label(u, 25, 72, 420, 19, amber, "Enchanting Altar");
    label(u, 544, 80, 183, 18, WHITE, item_name(s.id));
    label(u, 25, 104, 500, 16, soft, *list ? TextFormat("Carries: %s", list) : "Carries no enchantments yet");
    label(u, 25, 124, 500, 15, soft,
          a->data->creative ? "Offers are free in creative mode."
                            : TextFormat("Each costs azurite (%d in your inventory). Sneak and use the altar to strip them.",
                                         inventory_count(a->inv, ITEM_AZURITE)));
    for (int k = 0; k < 3; k++) {
        if (!a->offers[k]) continue;
        const EnchantDef *d = enchant_def(a->offers[k]);
        if (button(u, 25, 156 + k * 62, 710, 54, TextFormat("%s   -   %s", d->name, d->description), true, false))
            workshop_enchant_apply(a, k);
    }
    if (button(u, 25, 350, 230, 40, "New offers (1 azurite)", true, false)) {
        if (a->data->creative || inventory_remove(a->inv, ITEM_AZURITE, 1))
            enchant_offers(held(a)->id, held(a)->mods, &a->data->enchant_rng, a->offers);
        else
            feedback(a, "Need one azurite");
    }
    if (button(u, 265, 350, 160, 40, "Disenchant", held(a)->mods != 0, false)) workshop_disenchant(a);
}

/* The journal: every advancement with its progress, and the statistics. */
static void journal(Window *u) {
    Workshop *a = u->a;
    const Progress *p = a->progress;
    label(u, 25, 70, 420, 19, amber,
          TextFormat("Journal   %d of %d advancements", p ? progress_count(p) : 0, ADVANCEMENT_COUNT));
    for (int i = 0; i < ADVANCEMENT_COUNT; i++) {
        const AdvancementDef *d = &ADVANCEMENTS[i];
        float x = 25 + (i / 9) * 360, y = 102 + (i % 9) * 30;
        bool has = p && progress_has(p, i);
        int req = advancement_index(d->requires);
        bool reachable = p && (req < 0 || progress_has(p, req));
        Color c = has ? mint : reachable ? WHITE : soft;
        DrawRectangleRec(rect(u, x, y + 3, 18, 18), has ? mint : (Color){ 58, 62, 78, 255 });
        label(u, x + 26, y, 150, 16, c, d->name);
        label(u, x + 180, y, 175, 16, c, d->description);
        if (!has && reachable)
            label(u, x + 26, y + 15, 300, 13, soft,
                  TextFormat("%llu / %llu", (unsigned long long)progress_value(p, i), (unsigned long long)d->goal));
    }
    /* Village errands in progress (at most three lines fit below the
     * statistics; a fourth errand folds into the header). */
    QuestState *qs = &a->data->quests;
    int live = 0;
    for (int i = 0; i < QUEST_GIVERS; i++)
        if (quest_active(qs, i)) live++;
    if (live || qs->completed) {
        char line[96];
        label(u, 25, 402, 710, 15, amber,
              TextFormat("Village errands   %u completed%s", (unsigned)qs->completed,
                         live > 3 ? "   (+ one more)" : ""));
        for (int i = 0, shown = 0; i < QUEST_GIVERS && shown < 3; i++) {
            Quest *q = quest_active(qs, i);
            if (!q) continue;
            quest_task_text(q, line, sizeof line);
            label(u, 45, 417 + 13 * shown++, 690, 13, WHITE, line);
        }
    }
    if (!p) return;
    const Stats *st = &p->stats;
    label(u, 25, 384, 710, 15, soft,
          TextFormat("Mined %llu   Placed %llu   Crafted %llu   Picked up %llu   Defeated %llu   Walked %llu   Deaths %llu",
                     (unsigned long long)st->v[STAT_BLOCKS_MINED], (unsigned long long)st->v[STAT_BLOCKS_PLACED],
                     (unsigned long long)st->v[STAT_ITEMS_CRAFTED], (unsigned long long)st->v[STAT_ITEMS_PICKED_UP],
                     (unsigned long long)st->v[STAT_CREATURES_DEFEATED], (unsigned long long)st->v[STAT_DISTANCE],
                     (unsigned long long)st->v[STAT_DEATHS]));
}

void workshop_ui(Workshop *a, const Assets *assets) {
    int w = GetScreenWidth(), h = GetScreenHeight();
    float scale = fminf(1.7f, fminf(w / 782.f, h / 478.f));
    Window u = { (w - 760 * scale) * .5f, (h - 456 * scale) * .5f, scale, a, assets, { 0 } };
    DrawRectangle(0, 0, w, h, (Color){ 7, 9, 15, 172 });
    ui_panel(rect(&u, 0, 0, 760, 456));
    const char *tab[] = { T("Catalog"), T("Projects"), T("Equipment"), T("Skills") };
    const Panel tab_panel[] = { CATALOG, PROJECTS, EQUIPMENT, SKILLS };
    for (int i = 0; i < 4; i++)
        if (button(&u, 19 + 124 * i, 16, 121, 37, tab[i], a->panel == tab_panel[i], false)) {
            a->panel = tab_panel[i];
            a->slot = 0;
            a->searching = false;
        }
    label(&u, 428, 27, 178, 16, amber, a->data->creative ? "CREATIVE" : "SURVIVAL");
    if (button(&u, 619, 16, 121, 37, T("Done"), true, false)) {
        a->panel = CLOSED;
        a->searching = false;
        return;
    }
    const char *hint = T("B opens the workshop     /     F4 changes mode");
    switch (a->panel) {
    case CATALOG:
        catalog(&u);
        hint = "Right click for quick craft   /   Scroll to browse   /   F4 changes mode in the world";
        break;
    case PROJECTS:
        projects(&u);
        hint = "Ctrl + C / V   Copy and paste     /     M   Mirror     /     F7   Grid and light";
        break;
    case EQUIPMENT:
        equipment(&u);
        hint = "F8 cycles hotbar rows in the world";
        break;
    case STORAGE: storage_panel(&u); break;
    case TRADE:
        market(&u);
        hint = "Stock changes at dawn and dusk. Travelling merchant visits from 16 to 21.";
        break;
    case WRITING:
        writing_panel(&u);
        hint = "Enter saves text. Escape closes without saving.";
        break;
    case SURVEY: survey(&u); break;
    case QUEST: quest_panel(&u); break;
    case SKILLS:
        skills_panel(&u);
        hint = "Every statistic already earned counts towards its skill.";
        break;
    case ENCHANT:
        enchant_panel(&u);
        hint = "Pick an offer to enchant the held item. Done closes the altar.";
        break;
    case JOURNAL:
        journal(&u);
        hint = "Advancements follow what you do. Locked recipes name the advancement they wait for.";
        break;
    default: break;
    }
    label(&u, 24, 419, 704, 15, a->flash > 0 ? amber : soft, a->flash > 0 ? a->message : hint);
    if (u.tip.id) {
        Vector2 m = GetMousePosition();
        const char *name = u.tip.tag && u.tip.tag <= a->data->label_count ? a->data->labels[u.tip.tag - 1]
                                                                          : item_name(u.tip.id);
        int fs = ui_fit(name, roundf(16 * scale), w - 40);
        int tw = MeasureText(name, fs) + 22;
        int x = Clamp(m.x + 15, 6, w - tw - 6), y = m.y > 54 ? m.y - fs - 24 : m.y + 22;
        DrawRectangle(x, y, tw, fs + 14, (Color){ 13, 14, 19, 248 });
        DrawRectangleLines(x, y, tw, fs + 14, amber);
        ui_text(name, x + 11, y + 7, fs, WHITE);
    }
}

static void vendor(Vector3 p, int job) {
    const Color coat[] = { DARKGREEN, GRAY, MAROON, DARKPURPLE };
    Color skin = { 205, 145, 98, 255 };
    DrawCube((Vector3){ p.x, p.y + .61f, p.z }, .52f, 1.15f, .4f, coat[job]);
    DrawCube((Vector3){ p.x, p.y + 1.41f, p.z }, .49f, .5f, .49f, skin);
    DrawCube((Vector3){ p.x, p.y + 1.7f, p.z }, .63f, .12f, .62f, coat[job]);
    for (int i = -1; i <= 1; i += 2) {
        DrawCube((Vector3){ p.x + .12f * i, p.y + 1.4f, p.z }, .06f, .06f, .5f, BLACK);
        DrawCube((Vector3){ p.x + .3f * i, p.y + .95f, p.z }, .16f, .19f, .44f, skin);
    }
}
static void display_stores(Workshop *a, const Assets *assets, Camera3D cam) {
    for (int i = 0; i < a->data->store_count; i++) {
        Store *s = a->data->stores + i;
        if (!nearby(player_cell(a), s->key, 24) || sample_at(a, s->key).id != s->type) continue;
        Vector3 p = relative(a, s->key);
        p.x += .5f;
        p.y += .55f;
        p.z += .5f;
        if (s->type != BLOCK_ITEM_FRAME || !s->slot[0].id) continue;
        ItemId id = s->slot[0].id;
        bool block = item_is_block(id);
        Texture2D texture = block ? assets->atlas : assets->item_atlas;
        int tile = block ? block_face_tile(id, FACE_PZ) : item_icon(id) - 1;
        int cols = block ? ATLAS_COLS : ITEM_ATLAS_COLS, rows = block ? ATLAS_ROWS : ITEM_ATLAS_ROWS;
        float tw = texture.width / (float)cols, th = texture.height / (float)rows;
        DrawBillboardRec(cam, texture, (Rectangle){ tile % cols * tw, tile / cols * th, tw, th }, p,
                         (Vector2){ .6f, .6f }, WHITE);
    }
}
static void helper_grid(Workshop *a) {
    Coord p = player_cell(a);
    for (int x = -5; x <= 5; x++)
        for (int z = -5; z <= 5; z++) {
            Coord q = point(p, x, 0, z);
            Vector3 v = relative(a, q);
            v.y += .016f;
            int level = roundf(15 * a->daylight);
            for (int i = 1; i <= 12; i++)
                if (block_is_opaque(sample_at(a, point(q, 0, i, 0)).id)) {
                    level = 0;
                    break;
                }
            if (level < 12)
                for (int i = -4; i <= 4; i++)
                    for (int j = -4; j <= 4; j++)
                        for (int k = 0; k < 4; k++) {
                            Voxel lamp = sample_at(a, point(q, i, k, j));
                            if (block_bright(lamp.id, lamp.state))
                                level = fmaxf(level, 14 - 2 * (abs(i) + k + abs(j)));
                        }
            Color c = level < 5 ? RED : level < 10 ? ORANGE : GREEN;
            DrawLine3D(v, (Vector3){ v.x + 1, v.y, v.z }, c);
            DrawLine3D(v, (Vector3){ v.x, v.y, v.z + 1 }, c);
            DrawCube((Vector3){ v.x + .5f, v.y, v.z + .5f }, .12f, .02f, .12f, c);
        }
}
/* Remote players' positions are absolute world coordinates; draw them in the local frame. */
static Vector3 peer_local(const Workshop *a, Vector3 pos) {
    Coord o = a->world->origin;
    return (Vector3){ pos.x - (float)(o.x * 16), pos.y - (float)(o.y * 16), pos.z - (float)(o.z * 16) };
}
static void draw_peer(const Workshop *a, const NetPeer *peer) {
    float yaw = peer->yaw;
    Vector3 p = peer_local(a, workshop_peer_render_pos(a, peer, &yaw));
    Color coat = { 214, 64, 140, 255 }, skin = { 236, 196, 152, 255 };
    DrawCube((Vector3){ p.x, p.y + .61f, p.z }, .52f, 1.15f, .4f, coat);
    DrawCube((Vector3){ p.x, p.y + 1.41f, p.z }, .49f, .5f, .49f, skin);
    DrawCube((Vector3){ p.x, p.y + 1.7f, p.z }, .63f, .12f, .62f, coat);
    /* An arm reaching forward shows where the player is looking. */
    float fx = sinf(yaw), fz = -cosf(yaw);
    DrawCube((Vector3){ p.x + fx * .3f, p.y + 1.2f, p.z + fz * .3f }, .16f, .19f, .16f, skin);
}

void workshop_scene(Workshop *a, const Assets *assets, Camera3D camera) {
    a->last_camera = camera;
    if (a->grid) helper_grid(a);
    if (a->a && a->b) {
        Vector3 start = relative(a, a->first), end = relative(a, a->last);
        Vector3 center = Vector3AddValue(Vector3Scale(Vector3Add(start, end), .5f), .5f);
        DrawCubeWires(center, fabsf(start.x - end.x) + 1.02f, fabsf(start.y - end.y) + 1.02f,
                      fabsf(start.z - end.z) + 1.02f, amber);
    }
    display_stores(a, assets, camera);
    if (a->lead >= 0) DrawLine3D(camera.position, a->critters->items[a->lead].pos, BROWN);
    for (int i = 0; i < MAX_CRITTERS; i++) {
        Critter *c = &a->critters->items[i];
        if (c->active && c->barding)
            DrawCube((Vector3){ c->pos.x, c->pos.y + .64f, c->pos.z }, .88f, .28f, .88f, GOLD);
    }
    for (int i = 0; i < a->peer_count; i++) draw_peer(a, &a->peers[i]);
    if (a->firework > 0) {
        if (a->firework > 1)
            DrawCube(a->spark, .13f, .46f, .13f, ORANGE);
        else
            for (int i = 0; i < 80; i++) {
                float r = 5 * (1 - a->firework), phi = i * 2.4f, y = i / 40.f - 1, t = sqrtf(1 - y * y);
                DrawCube(Vector3Add(a->spark,
                                    (Vector3){ r * t * cosf(phi), r * y - r * r * .12f, r * t * sinf(phi) }),
                         .11f, .11f, .11f, ColorFromHSV(i * 4, .7f, 1));
            }
    }
    if (a->mist_ticks) {
        Vector3 v = relative(a, a->mist);
        for (int i = 0; i < 18; i++)
            DrawSphere(Vector3Add(v, (Vector3){ sinf(a->tick * .07f + i) * 2, i * .1f,
                                                cosf(a->tick * .05f + i) * 2 }),
                       .07f, ColorFromHSV(a->mist_kind * 27, .6f, 1));
    }
    Coord c = player_cell(a);
    for (int k = 0; k < a->world->chunk_count; k++) {
        Chunk *ch = a->world->chunks[k];
        if (ch->generating || !nearby(chunk_of(c.x, c.y, c.z), ch->key, 2)) continue;
        ChunkBlocks *b = &ch->blocks;
        bool any = b->direct != NULL;
        for (unsigned j = 0; !any && j < b->count; j++)
            any = b->palette[j] == BLOCK_MARKET ||
                  (b->palette[j] >= BLOCK_GEAR && b->palette[j] <= BLOCK_WINDMILL);
        if (!any) continue;
        for (int i = 0; i < CHUNK_VOLUME; i++) {
            BlockId id = chunk_get(b, i);
            if (id != BLOCK_MARKET && (id < BLOCK_GEAR || id > BLOCK_WINDMILL || id == BLOCK_SHAFT)) continue;
            Coord p = { ch->key.x * 16 + (i & 15), ch->key.y * 16 + (i >> 8),
                        ch->key.z * 16 + ((i >> 4) & 15) };
            uint16_t st = b->states ? b->states[i] : 0;
            Vector3 at = relative(a, p);
            if (id == BLOCK_MARKET) {
                Vector3 v = relative(a, ahead(p, st));
                v.x += .5f;
                v.z += .5f;
                vendor(v, ((st & 3) + st / ST_DATA) % 3);
                if (a->visitor) {
                    v.x += 1;
                    vendor(v, 3);
                }
            } else if (st & ST_POWER) {
                at = Vector3AddValue(at, .5f);
                for (int j = 0; j < 4; j++) {
                    float angle = GetTime() * 2 + j * PI / 2, r = id == BLOCK_WINDMILL ? 1.7f : .52f;
                    Vector3 pos = Vector3Add(at, (Vector3){ (st & 1) ? 0 : r * cosf(angle), r * sinf(angle),
                                                            (st & 1) ? r * cosf(angle) : 0 });
                    DrawCylinderEx(at, pos, .07f, .09f, 4, amber);
                }
            }
        }
    }
}
void workshop_hud(Workshop *a) {
    int w = GetScreenWidth(), h = GetScreenHeight();
    int fs = Clamp(h / 32, 13, 18);
    /* The chat line being typed (LAN). */
    if (a->chat_open) {
        int cw = Clamp(w / 2, 320, 640), cx = 24, cy = h - 150;
        DrawRectangleRec((Rectangle){ (float)cx - 4, (float)cy - 4, (float)cw, (float)fs + 10 }, (Color){ 10, 14, 26, 190 });
        ui_text(TextFormat("Chat: %s_", a->chat_text), cx, cy, fs, WHITE);
    }
    /* Name tags over remote players (LAN). */
    Vector3 forward = Vector3Subtract(a->last_camera.target, a->last_camera.position);
    for (int i = 0; i < a->peer_count; i++) {
        Vector3 p = Vector3Add(peer_local(a, workshop_peer_render_pos(a, &a->peers[i], NULL)),
                               (Vector3){ 0, 2.05f, 0 });
        if (Vector3DotProduct(Vector3Subtract(p, a->last_camera.position), forward) <= 0) continue;
        Vector2 s = GetWorldToScreen(p, a->last_camera);
        if (s.x < -60 || s.y < -40 || s.x > w + 60 || s.y > h + 40) continue;
        const char *name = a->peers[i].name[0] ? a->peers[i].name : "Player";
        int tw = MeasureText(name, fs);
        DrawRectangleRec((Rectangle){ s.x - tw / 2 - 4, s.y - fs - 3, (float)tw + 8, (float)fs + 6 },
                         (Color){ 10, 14, 26, 170 });
        ui_text(name, (int)s.x - tw / 2, (int)s.y - fs, fs, WHITE);
    }
    BlockRayHit hit = a->player->target;
    ItemStack *s = held(a);
    if (a->data->creative)
        ui_text(a->mirror == 1   ? "CREATIVE   /   Mirror X"
                : a->mirror == 2 ? "CREATIVE   /   Mirror Z"
                                 : "CREATIVE",
                18, h - 45, fs, amber);
    if (a->grid) ui_text("Light    Low / Mid / High", 18, h - 70, fs, WHITE);
    /* The boss's health while one is awake nearby. */
    const Critter *boss = a->critters ? critters_boss(a->critters, a->player->pos, 40) : NULL;
    if (boss) {
        int bw = Clamp(w / 3, 220, 420), bx = w / 2 - bw / 2, by = 28;
        DrawRectangleRec((Rectangle){ (float)bx - 2, (float)by - 2, (float)bw + 4, 18 }, (Color){ 10, 14, 26, 200 });
        DrawRectangleRec((Rectangle){ (float)bx, (float)by, (float)bw * Clamp(boss->health / critter_max_health(boss->kind), 0, 1), 14 },
                         (Color){ 190, 60, 80, 255 });
        ui_center(TextFormat("%s", critter_name(boss)), w * .5f, (float)by + 22, ui_fit(critter_name(boss), fs, w - 40), WHITE);
    }
    /* Minimap: the top block of each column around the player. */
    if (a->minimap && a->world) {
        a->map_timer -= 1 / 60.f;
        if (!a->map.id || a->map_timer <= 0) {
            a->map_timer = .4f;
            /* A relief map: brightness follows the height of the column,
             * the tint its material class (stone grey, wood brown, earth
             * tan, plants green, water blue). */
            Color cells[32 * 32];
            Vector3 p = a->player->pos;
            int tops[32 * 32], lo = INT_MAX, hi = INT_MIN;
            for (int z = 0; z < 32; z++)
                for (int x = 0; x < 32; x++) {
                    int top = world_top_solid_y(a->world, (int)floorf(p.x) + x - 16, (int)floorf(p.z) + z - 16);
                    tops[z * 32 + x] = top == INT_MIN ? -9999 : top;
                    if (top != INT_MIN) lo = top < lo ? top : lo, hi = top > hi ? top : hi;
                }
            for (int z = 0; z < 32; z++)
                for (int x = 0; x < 32; x++) {
                    int i = z * 32 + x, top = tops[i];
                    if (top == -9999) {
                        cells[i] = (Color){ 40, 70, 150, 255 };
                        continue;
                    }
                    BlockId b = world_block(a->world, (int)floorf(p.x) + x - 16, top, (int)floorf(p.z) + z - 16);
                    Color tint = b == BLOCK_WATER || b == BLOCK_ICE ? (Color){ 60, 110, 220, 255 }
                                 : b == BLOCK_LAVA                 ? (Color){ 240, 110, 30, 255 }
                                 : block_info(b).tool == TK_AXE    ? (Color){ 150, 110, 70, 255 }
                                 : block_info(b).tool == TK_SHOVEL ? (Color){ 200, 180, 130, 255 }
                                 : block_info(b).tool == TK_HOE    ? (Color){ 90, 170, 80, 255 }
                                                                   : (Color){ 150, 150, 155, 255 };
                    float light = hi > lo ? .55f + .45f * (float)(top - lo) / (float)(hi - lo) : 1;
                    cells[i] = (Color){ (unsigned char)(tint.r * light), (unsigned char)(tint.g * light),
                                        (unsigned char)(tint.b * light), 255 };
                }
            Image img = { cells, 32, 32, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
            if (!a->map.id) a->map = LoadTextureFromImage(img);
            else UpdateTexture(a->map, cells);
        }
        int size = 96, mx = w - size - 18, my = 18;
        DrawRectangleRec((Rectangle){ (float)mx - 2, (float)my - 2, (float)size + 4, (float)size + 4 }, (Color){ 10, 14, 26, 200 });
        DrawTexturePro(a->map, (Rectangle){ 0, 0, 32, 32 }, (Rectangle){ (float)mx, (float)my, (float)size, (float)size },
                       (Vector2){ 0, 0 }, 0, WHITE);
        DrawRectangle(mx + size / 2 - 2, my + size / 2 - 2, 4, 4, WHITE);
        /* The last death: a marker when it is on the map, an edge arrow
         * pointing its way when it is not. */
        if (a->survival && a->survival->has_death) {
            Coord o = a->world->origin;
            float dx = (float)(a->survival->death.x - o.x * 16) - floorf(a->player->pos.x);
            float dz = (float)(a->survival->death.z - o.z * 16) - floorf(a->player->pos.z);
            int cell = size / 32;
            float px = mx + (float)size / 2 + dx * cell, py = my + (float)size / 2 + dz * cell;
            bool edge = px < mx + 2 || px > mx + size - 2 || py < my + 2 || py > my + size - 2;
            if (edge) { /* clamp to the border along the direction */
                float cx = px - (mx + (float)size / 2), cy = py - (my + (float)size / 2);
                float span = (float)size / 2 - 5;
                if (fabsf(cx) > fabsf(cy)) {
                    px = mx + (float)size / 2 + (cx > 0 ? span : -span);
                    py = my + (float)size / 2 + cy * span / (fabsf(cx) + .001f);
                } else {
                    py = my + (float)size / 2 + (cy > 0 ? span : -span);
                    px = mx + (float)size / 2 + cx * span / (fabsf(cy) + .001f);
                }
            }
            Color grave = { 235, 220, 160, 255 };
            DrawRectangle((int)px - 3, (int)py - 3, 6, 6, edge ? grave : (Color){ 20, 16, 12, 255 });
            DrawRectangleLinesEx((Rectangle){ (float)px - 3.5f, (float)py - 3.5f, 7, 7 }, 1, grave);
        }
    }
    /* Mana, when a wand is in hand. */
    if (item_def(s->id).tool == TK_WAND && a->survival) {
        int bw = 160, bx = w / 2 - bw / 2, by = h - 100;
        DrawRectangleRec((Rectangle){ (float)bx - 2, (float)by - 2, (float)bw + 4, 14 }, (Color){ 10, 14, 26, 200 });
        DrawRectangleRec((Rectangle){ (float)bx, (float)by, (float)bw * Clamp(a->survival->mana / SV_MANA_MAX, 0, 1), 10 },
                         (Color){ 90, 160, 255, 255 });
        ui_text(TextFormat("Mana %d", (int)a->survival->mana), bx + bw + 10, by - 4, fs, WHITE);
    }
    if (a->flash > 0) ui_center(a->message, w * .5f, h * .5f + 56, ui_fit(a->message, fs, w - 40), amber);
    if (hit.hit && hit.block >= BLOCK_STONE_SLAB) {
        Coord p = absolute(a, hit.x, hit.y, hit.z);
        int k = store_at(a, p, hit.block, false);
        const char *info = block_name(hit.block);
        if (k >= 0 && a->data->stores[k].note)
            info = a->data->labels[a->data->stores[k].note - 1];
        else if (hit.block == BLOCK_MARKET && a->visitor)
            info = "Market   /   Shift + V   Travelling merchant";
        else if (block_info(hit.block).shape == SH_CROP)
            info = TextFormat("%s   %d%%", info, (hit.state / ST_DATA) * 100 / 3);
        else if (block_device(hit.block))
            info = TextFormat("%s   /   %d", info, (hit.state & ST_POWER) >> 4);
        ui_center(info, w * .5f, h * .5f + 28, ui_fit(info, fs, w - 36), WHITE);
    }
    int cx = w / 2, cy = h / 2;
    /* Hit marker: four short strokes around the crosshair after a landed blow. */
    if (a->hit_marker > 0) {
        Color ink = (Color){ 255, 255, 255, (unsigned char)(255 * fminf(1, a->hit_marker * 8)) };
        for (int i = 0; i < 4; i++) {
            int sx = i % 2 ? 1 : -1, sy = i / 2 ? 1 : -1;
            DrawLine(cx + sx * 9, cy + sy * 9, cx + sx * 15, cy + sy * 15, ink);
        }
    }
    /* Draw indicator while charging a bow or crossbow. */
    if (a->charging) {
        float full = combat_charge_time(s->id);
        float fraction = fminf(1, a->charge / full);
        int bw = 70, bx = cx - bw / 2, by = cy + 26;
        DrawRectangle(bx - 1, by - 1, bw + 2, 8, (Color){ 12, 12, 16, 180 });
        DrawRectangle(bx, by, (int)(bw * fraction), 6, fraction >= 1 ? amber : (Color){ 220, 220, 220, 255 });
        if (fraction >= 1) ui_center("Loose", cx, by + 10, fs - 2, amber);
    }
    if (a->eating > 0) {
        int bw = 160, bx = w / 2 - bw / 2, by = h - 150;
        ui_text("Eating", bx, by - fs - 4, fs, WHITE);
        DrawRectangle(bx, by, bw, 10, (Color){ 20, 20, 22, 220 });
        DrawRectangle(bx + 1, by + 1, (int)((bw - 2) * a->eating / SV_EAT_SECONDS), 8, amber);
    }
    if (s->tag && s->tag <= a->data->label_count) {
        const char *text = a->data->labels[s->tag - 1];
        ui_center(text, w * .5f, h - 112, ui_fit(text, fs, w - 30), amber);
    }
}
