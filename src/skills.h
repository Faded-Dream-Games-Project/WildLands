#ifndef WILDLANDS_SKILLS_H
#define WILDLANDS_SKILLS_H

#include <stdbool.h>
#include <stdint.h>

#include "progress.h"

/*
 * Skills grow from what the player already does: every skill counts one or
 * two of the saved statistics as experience (divided by its scale), so no
 * extra state is stored and every older save starts with its skills already
 * earned. Levels run 1..10 on a square-root curve — level 2 at 25 xp,
 * 4 at 225, 7 at 900, 10 at 2025 — and perks switch on at levels 4 and 7.
 */

typedef enum SkillId {
    SKILL_MINING = 0,
    SKILL_BUILDING,
    SKILL_COMBAT,
    SKILL_FARMING,
    SKILL_EXPLORATION,
    SKILL_TRADING,
    SKILL_MAGIC,
    SKILL_COUNT
} SkillId;

#define SKILL_LEVELS 10
#define SKILL_PERK_LEVEL 4
#define SKILL_PERK_HIGH_LEVEL 7

typedef struct SkillDef {
    const char *name;
    const char *what; /* how it grows, for the panel */
    int stat, stat2;  /* the statistics it counts (stat2 < 0: none) */
    int scale;        /* experience points per unit of the statistic */
    const char *perk;      /* the level-4 perk */
    const char *perk_high; /* the level-7 perk, when there is one */
} SkillDef;

extern const SkillDef SKILL_DEFS[SKILL_COUNT];

/* Total experience and the level it earns (1..SKILL_LEVELS). */
uint64_t skill_xp(const Progress *p, SkillId s);
int skill_level(const Progress *p, SkillId s);
/* Experience still needed for the next level, 0 at the cap. */
uint64_t skill_next(const Progress *p, SkillId s);
/* Whether the level-4 (tier 0) or level-7 (tier 1) perk is active. */
bool skill_perk(const Progress *p, SkillId s, int tier);

#endif
