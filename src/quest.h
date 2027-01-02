#ifndef WILDLANDS_QUEST_H
#define WILDLANDS_QUEST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "coords.h"

/*
 * Village errands and the guard's bounties. Every giver has at most one
 * active quest: the three villager professions (farmer, smith, weaver) and
 * the village guard. Offers are derived from the world seed, the day and
 * the giver, so re-talking shows the same errand until it is accepted;
 * accepted quests are saved with the world (save version 13).
 */

typedef enum QuestKind { QUEST_NONE = 0, QUEST_GATHER, QUEST_DELIVER, QUEST_HUNT } QuestKind;

#define QUEST_GIVERS 4  /* farmer, smith, weaver, guard */
#define QUEST_NAME 16   /* villager names fit: "Aldo" */

typedef struct Quest {
    uint8_t kind;    /* QuestKind */
    uint8_t giver;   /* 0 farmer, 1 smith, 2 weaver, 3 the guard */
    uint8_t need;    /* how many to bring or hunt */
    uint8_t done;    /* progress: hunted so far */
    uint16_t item;   /* gather/deliver: the wanted item id; hunt: the creature kind */
    uint16_t reward; /* crowns paid on completion */
    Coord to;        /* deliver: the target villager's home */
    char to_name[QUEST_NAME]; /* deliver: the target villager's given name */
} Quest;

typedef struct QuestState {
    Quest q[QUEST_GIVERS];
    uint32_t completed; /* finished errands, all time */
} QuestState;

void quest_state_init(QuestState *qs);
/* The errand a giver offers today, derived from the seed, the day and the
 * giver. With a delivery target (a villager of another trade, given by name
 * and home), about one offer in four is a delivery instead of an errand. */
Quest quest_offer(uint32_t seed, uint32_t day, int giver, const char *to_name, Coord to);
/* The giver's accepted quest, or NULL. */
Quest *quest_active(QuestState *qs, int giver);
/* Whether a hunt on this creature kind advanced a bounty, and whether the
 * bounty is now full (the guard pays out on the next talk). */
bool quest_hunt(QuestState *qs, int kind);
/* One-line descriptions for the offer and for the task in progress. */
const char *quest_offer_text(const Quest *q, char *buf, size_t size);
const char *quest_task_text(const Quest *q, char *buf, size_t size);

#endif
