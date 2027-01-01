#ifndef WILDLANDS_DROPS_H
#define WILDLANDS_DROPS_H

#include <stdbool.h>
#include <stdint.h>

#include "assets.h"
#include "ecs.h"
#include "inventory.h"
#include "progress.h"
#include "items.h"
#include "raylib.h"
#include "world.h"

#define MAX_ITEM_DROPS 128

typedef struct ItemDropEntity {
    Entity entity; /* entity store slot holding the transform and body */
    Vector3 pos;   /* copied from the entity transform every tick */
    Vector3 vel;
    ItemId id;
    uint16_t count, wear, mods, tag;
    float age;
    float phase;
    bool active;
} ItemDropEntity;

typedef struct ItemDrops {
    ItemDropEntity items[MAX_ITEM_DROPS]; /* stacks, one per entity slot */
    uint32_t rng;
    Ecs *ecs;
} ItemDrops;

/* Clears every drop. `ecs` may be NULL to keep the current entity store. */
void drops_init(ItemDrops *d, Ecs *ecs);
bool drops_stack(ItemDrops *d, Vector3 pos, ItemStack stack);
void drops_spawn(ItemDrops *d, Vector3 pos, ItemId id, int count);
/* Removes one drop and its entity. */
void drops_remove(ItemDrops *d, ItemDropEntity *e);
/* Number of drops currently on the ground. */
int drops_count(const ItemDrops *d);

/* Entity system: ages, magnetises and picks up drops. Runs inside the entity
 * tick after the physics pass. */
typedef struct DropsContext {
    ItemDrops *drops;
    Inventory *inv;     /* NULL: items only fall */
    Vector3 player_pos;
    Progress *progress; /* optional: pickup statistics */
    struct Audio *audio; /* optional: pickup sound */
} DropsContext;
void drops_tick(void *ctx, float dt);

void drops_render(const ItemDrops *d, const Assets *assets, Camera3D camera);

#endif
