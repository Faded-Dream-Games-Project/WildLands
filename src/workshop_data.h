#ifndef WILDLANDS_WORKSHOP_DATA_H
#define WILDLANDS_WORKSHOP_DATA_H
#include "coords.h"
#include "inventory.h"
#include "quest.h"

// Value types so a background save receives its own complete snapshot.
enum {
    STORE_LIMIT = 160,
    STORE_SLOTS = 27,
    PLAN_SLOTS = 6,
    PLAN_VOLUME = 2048,
    LABELS = 128,
    LABEL_LEN = 96,
    EQUIP_SLOTS = 5
};
typedef struct Store {
    Coord key;
    BlockId type;
    uint16_t note, filter;
    ItemStack slot[STORE_SLOTS];
} Store;
typedef struct Voxel {
    BlockId id;
    uint16_t state;
} Voxel;
typedef struct Blueprint {
    uint16_t width, height, depth;
    char name[32];
    Voxel cell[PLAN_VOLUME];
} Blueprint;
typedef struct WorkshopData {
    ItemStack gear[EQUIP_SLOTS];
    uint16_t creative, fishing, store_count, label_count, known_waystone;
    Coord waystone;
    int reputation; /* standing with the villages, -100..100 (traded up, hurt down; saved in v9) */
    uint32_t enchant_rng; /* altar offer rolls */
    Store stores[STORE_LIMIT];
    char labels[LABELS][LABEL_LEN];
    Blueprint plans[PLAN_SLOTS];
    QuestState quests; /* village errands and bounties (saved in v13) */
} WorkshopData;
#endif
