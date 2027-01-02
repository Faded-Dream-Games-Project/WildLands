#include "quest.h"

#include <stdio.h>
#include <string.h>

#include "items.h"

/* The kinds the guard posts bounties on, in bounty order. These mirror the
 * CreatureKind values (tests/quest.c checks they stay in step). */
static const uint8_t BOUNTY_KINDS[3] = { 11, 12, 3 }; /* cave crawler, bone archer, hollow stalker */
static const char *const BOUNTY_NAMES[3] = { "cave crawlers", "bone archers", "Hollow stalkers" };

static int bounty_index(uint16_t kind) {
    for (int i = 0; i < 3; i++)
        if (BOUNTY_KINDS[i] == kind) return i;
    return 0;
}

/* What each trade asks for and roughly what a piece is worth to them. */
static const struct {
    uint16_t item;
    uint8_t price;
} GOODS[3][5] = {
    { { ITEM_GRAIN, 2 }, { ITEM_APPLE, 2 }, { ITEM_CARROT, 2 }, { BLOCK_WOOL, 3 }, { ITEM_BREAD, 4 } },
    { { ITEM_COAL, 2 }, { ITEM_COPPER_INGOT, 3 }, { ITEM_IRON_INGOT, 5 }, { ITEM_TIN_INGOT, 3 }, { BLOCK_STONE, 1 } },
    { { ITEM_PLANT_FIBER, 2 }, { ITEM_DYE_WHITE, 2 }, { ITEM_DYE_RED, 2 }, { ITEM_HERB, 2 }, { ITEM_BOOK, 4 } },
};

/* A small mixing hash: stable across platforms, no state carried over. */
static uint32_t qhash(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 0x9E3779B1u ^ b * 0x85EBCA77u ^ c * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2545F491u;
    h ^= h >> 13;
    return h;
}

void quest_state_init(QuestState *qs) {
    memset(qs, 0, sizeof *qs);
}

Quest quest_offer(uint32_t seed, uint32_t day, int giver, const char *to_name, Coord to) {
    Quest q = { 0 };
    if (giver < 0 || giver >= QUEST_GIVERS) return q;
    uint32_t roll = qhash(seed, day, (uint32_t)giver);
    q.giver = (uint8_t)giver;
    if (giver == 3) { /* the guard: a bounty on one of the Hollow's kinds */
        int pick = roll % 3;
        q.kind = QUEST_HUNT;
        q.item = BOUNTY_KINDS[pick];
        q.need = (uint8_t)(2 + (roll >> 8) % 3); /* two to four hunts */
        q.reward = (uint16_t)(q.need * 8);
        return q;
    }
    int pick = (int)(roll % 5);
    q.item = GOODS[giver][pick].item;
    q.need = (uint8_t)(3 + (roll >> 8) % 6); /* three to eight pieces */
    q.reward = (uint16_t)(q.need * GOODS[giver][pick].price * 2);
    if (q.reward < 4) q.reward = 4;
    if (to_name && *to_name && (roll >> 16) % 4 == 0) { /* run it over to a colleague */
        q.kind = QUEST_DELIVER;
        q.to = to;
        snprintf(q.to_name, sizeof q.to_name, "%.15s", to_name);
    } else
        q.kind = QUEST_GATHER;
    return q;
}

Quest *quest_active(QuestState *qs, int giver) {
    if (!qs || giver < 0 || giver >= QUEST_GIVERS || qs->q[giver].kind == QUEST_NONE) return NULL;
    return qs->q + giver;
}

bool quest_hunt(QuestState *qs, int kind) {
    if (!qs) return false;
    bool filled = false;
    for (int i = 0; i < QUEST_GIVERS; i++) {
        Quest *q = qs->q + i;
        if (q->kind != QUEST_HUNT || q->item != (uint16_t)kind || q->done >= q->need) continue;
        q->done++;
        filled = q->done >= q->need;
    }
    return filled;
}

const char *quest_offer_text(const Quest *q, char *buf, size_t size) {
    if (!q || q->kind == QUEST_NONE) return buf[0] = 0, buf;
    if (q->kind == QUEST_HUNT)
        snprintf(buf, size, "Bounty: %d %s, %d crowns", q->need, BOUNTY_NAMES[bounty_index(q->item)], q->reward);
    else if (q->kind == QUEST_DELIVER)
        snprintf(buf, size, "Run %d %s over to %s, %d crowns", q->need, item_name((ItemId)q->item), q->to_name,
                 q->reward);
    else
        snprintf(buf, size, "Errand: %d %s, %d crowns", q->need, item_name((ItemId)q->item), q->reward);
    return buf;
}

const char *quest_task_text(const Quest *q, char *buf, size_t size) {
    if (!q || q->kind == QUEST_NONE) return buf[0] = 0, buf;
    if (q->kind == QUEST_HUNT)
        snprintf(buf, size, "Bounty: %d of %d %s defeated", q->done, q->need, BOUNTY_NAMES[bounty_index(q->item)]);
    else if (q->kind == QUEST_DELIVER)
        snprintf(buf, size, "Deliver %d %s to %s", q->need, item_name((ItemId)q->item), q->to_name);
    else
        snprintf(buf, size, "Bring %d %s", q->need, item_name((ItemId)q->item));
    return buf;
}
