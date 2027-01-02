#include "skills.h"

const SkillDef SKILL_DEFS[SKILL_COUNT] = {
    { "Mining", "blocks mined", STAT_BLOCKS_MINED, -1, 1,
      "Prospector: mine 15% faster", "Vein Sense: one find in five doubles" },
    { "Building", "blocks placed", STAT_BLOCKS_PLACED, -1, 1,
      "Scaffolder: one placement in ten is free", NULL },
    { "Combat", "Hollow foes defeated", STAT_HOSTILES_DEFEATED, -1, 1,
      "Brawler: +1 melee damage", "Slayer: +2 melee damage" },
    { "Farming", "crops and fish", STAT_CROPS_HARVESTED, STAT_FISH_CAUGHT, 1,
      "Green Thumb: crops grow a third faster", NULL },
    { "Exploration", "distance walked", STAT_DISTANCE, -1, 10,
      "Strider: move 15% faster", NULL },
    { "Trading", "market trades", STAT_TRADES, -1, 1,
      "Haggler: market prices 10% lower", NULL },
    { "Magic", "wands cast", STAT_WANDS_CAST, -1, 1,
      "Attuned: wands cost 20% less mana", "Overcharge: wand bolts hit 25% harder" },
};

uint64_t skill_xp(const Progress *p, SkillId s) {
    if (!p || s < 0 || s >= SKILL_COUNT) return 0;
    uint64_t xp = p->stats.v[SKILL_DEFS[s].stat];
    if (SKILL_DEFS[s].stat2 >= 0) xp += p->stats.v[SKILL_DEFS[s].stat2];
    return xp / (uint64_t)SKILL_DEFS[s].scale;
}

int skill_level(const Progress *p, SkillId s) {
    uint64_t xp = skill_xp(p, s);
    int level = 1;
    while (level < SKILL_LEVELS && xp >= 25ull * (uint64_t)level * (uint64_t)level) level++;
    return level;
}

uint64_t skill_next(const Progress *p, SkillId s) {
    int level = skill_level(p, s);
    if (level >= SKILL_LEVELS) return 0;
    uint64_t need = 25ull * (uint64_t)level * (uint64_t)level, xp = skill_xp(p, s);
    return need > xp ? need - xp : 1;
}

bool skill_perk(const Progress *p, SkillId s, int tier) {
    return skill_level(p, s) >= (tier ? SKILL_PERK_HIGH_LEVEL : SKILL_PERK_LEVEL);
}
