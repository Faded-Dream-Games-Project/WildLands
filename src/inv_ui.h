#ifndef WILDLANDS_INV_UI_H
#define WILDLANDS_INV_UI_H

#include <stdbool.h>

#include "assets.h"
#include "inventory.h"

#define INV_UI_MAX_LEFTOVERS 10

typedef struct InventoryUI {
    bool open;
    ItemStack cursor;
    ItemStack craft[9];     /* 3x3 row-major; cells outside 2x2 locked without a table */
    float time;
    int drag;
} InventoryUI;

void inv_ui_draw_stack(const Assets *assets, ItemStack s, Rectangle r, float scale, Color tint);
void inv_ui_init(InventoryUI *ui);
void inv_ui_open(InventoryUI *ui, const Inventory *inv);

/* Returns cursor and crafting-grid items to the inventory; any overflow items
 * are written to leftovers (caller drops them into the world). Returns count. */
int inv_ui_close(InventoryUI *ui, Inventory *inv, ItemStack *leftovers, int max_leftovers);

/* Draws and handles the inventory screen. table_near unlocks the full 3x3 grid. */
void inv_ui_draw(InventoryUI *ui, Inventory *inv, const Assets *assets,
                 int screen_w, int screen_h, float ui_scale, bool table_near, float dt);

#endif
