#include "skills.h"

#include <assert.h>
#include <stdio.h>

int main(void) {
    /* A fresh world: every skill sits at level 1 with no perks. */
    Progress p;
    progress_default(&p);
    for (int s = 0; s < SKILL_COUNT; s++) {
        assert(skill_level(&p, (SkillId)s) == 1 && !skill_perk(&p, (SkillId)s, 0) && !skill_perk(&p, (SkillId)s, 1));
        assert(skill_xp(&p, (SkillId)s) == 0 && skill_next(&p, (SkillId)s) == 25);
    }
    assert(skill_level(NULL, SKILL_MINING) == 1 && skill_xp(NULL, SKILL_MINING) == 0);
    assert(skill_level(&p, (SkillId)-1) == 1 && skill_level(&p, (SkillId)99) == 1);
    assert(!skill_perk(NULL, SKILL_MAGIC, 0) && !skill_perk(&p, (SkillId)-1, 1));

    /* The curve: level 2 at 25 xp, 4 at 225, 7 at 900 and the cap at 2025. */
    p.stats.v[STAT_BLOCKS_MINED] = 24;
    assert(skill_level(&p, SKILL_MINING) == 1 && skill_next(&p, SKILL_MINING) == 1);
    p.stats.v[STAT_BLOCKS_MINED] = 25;
    assert(skill_level(&p, SKILL_MINING) == 2 && skill_next(&p, SKILL_MINING) == 75);
    p.stats.v[STAT_BLOCKS_MINED] = 225;
    assert(skill_level(&p, SKILL_MINING) == 4 && skill_perk(&p, SKILL_MINING, 0) && !skill_perk(&p, SKILL_MINING, 1));
    p.stats.v[STAT_BLOCKS_MINED] = 899;
    assert(skill_level(&p, SKILL_MINING) == 6);
    p.stats.v[STAT_BLOCKS_MINED] = 900;
    assert(skill_level(&p, SKILL_MINING) == 7 && skill_perk(&p, SKILL_MINING, 1));
    p.stats.v[STAT_BLOCKS_MINED] = 2025;
    assert(skill_level(&p, SKILL_MINING) == SKILL_LEVELS && skill_next(&p, SKILL_MINING) == 0);
    p.stats.v[STAT_BLOCKS_MINED] = 100000;
    assert(skill_level(&p, SKILL_MINING) == SKILL_LEVELS && skill_next(&p, SKILL_MINING) == 0);

    /* Farming counts two statistics; Exploration scales distance by ten. */
    progress_default(&p);
    p.stats.v[STAT_CROPS_HARVESTED] = 100;
    p.stats.v[STAT_FISH_CAUGHT] = 125;
    assert(skill_xp(&p, SKILL_FARMING) == 225 && skill_level(&p, SKILL_FARMING) == 4);
    p.stats.v[STAT_DISTANCE] = 2249;
    assert(skill_level(&p, SKILL_EXPLORATION) == 3);
    p.stats.v[STAT_DISTANCE] = 2250;
    assert(skill_level(&p, SKILL_EXPLORATION) == 4 && skill_perk(&p, SKILL_EXPLORATION, 0));
    p.stats.v[STAT_WANDS_CAST] = 225;
    assert(skill_level(&p, SKILL_MAGIC) == 4); /* Attuned */

    /* Every skill is well-formed and names its statistics. */
    for (int s = 0; s < SKILL_COUNT; s++) {
        const SkillDef *d = SKILL_DEFS + s;
        assert(d->name && d->name[0] && d->what && d->what[0]);
        assert(d->stat >= 0 && d->stat < STAT_COUNT && d->scale >= 1);
        assert(d->stat2 < 0 || d->stat2 < STAT_COUNT);
        assert(d->perk && d->perk[0]); /* the level-4 perk always exists */
    }
    puts("Skill tests passed");
    return 0;
}
