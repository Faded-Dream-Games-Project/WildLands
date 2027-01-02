#ifndef WILDLANDS_CREATURE_RECORD_H
#define WILDLANDS_CREATURE_RECORD_H

#include <stdbool.h>

/* What is saved about a creature (world coordinates). Kept free of world and
 * entity headers so save.h can use it without include cycles. */
typedef struct CreatureRecord {
    int kind;
    double x, y, z;
    float health;
    bool tamed, sitting, barding, baby;
    float growth;
} CreatureRecord;
#define CREATURE_RECORD_MAX 64
#define CREATURE_RECORD_KINDS 20 /* must equal CREATURE_KINDS (checked by tests/creatures.c) */

#endif
