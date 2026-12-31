#ifndef WILDLANDS_DROPS_H
#define WILDLANDS_DROPS_H

#include <stdbool.h>
#include <stdint.h>

#include "assets.h"
#include "inventory.h"
#include "items.h"
#include "raylib.h"
#include "world.h"

#define MAX_ITEM_DROPS 128

typedef struct ItemDropEntity {
    Vector3 pos;
    Vector3 vel;
    ItemId id;
    uint16_t count, wear, mods, tag;
    float age;
    float phase;
    bool active;
} ItemDropEntity;

typedef struct ItemDrops {
    ItemDropEntity items[MAX_ITEM_DROPS];
    uint32_t rng;
} ItemDrops;

void drops_init(ItemDrops *d);
bool drops_stack(ItemDrops *d, Vector3 pos, ItemStack stack);
void drops_spawn(ItemDrops *d, Vector3 pos, ItemId id, int count);
void drops_update(ItemDrops *d, const World *w, Inventory *inv, Vector3 player_pos, float dt);
void drops_render(const ItemDrops *d, const Assets *assets, Camera3D camera);

#endif
