#ifndef WILDLANDS_NPC_RECORD_H
#define WILDLANDS_NPC_RECORD_H

#include <stdint.h>

/* What is saved about a villager or guard (save v9): where it is, its
 * profession and its home and work places, all in world block coordinates.
 * Kept free of world and entity headers so save.h can use it. */
typedef struct NpcRecord {
    int kind;       /* CRE_VILLAGER or CRE_GUARD */
    int profession; /* villager: 0 farmer, 1 smith, 2 weaver; guards: 0 */
    double x, y, z;
    float health;
    int64_t home_x, home_y, home_z;
    int64_t work_x, work_y, work_z;
} NpcRecord;
#define NPC_RECORD_MAX 16
#define NPC_PROFESSIONS 3
/* CreatureKind values of the NPC kinds (save.c cannot include creatures.h;
 * tests/creatures.c checks that they match). */
#define NPC_KIND_VILLAGER 13
#define NPC_KIND_GUARD 14

#endif
