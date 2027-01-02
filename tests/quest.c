#include "quest.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "creatures.h" /* the bounty kinds must mirror the roster */
#include "items.h"

static bool valid_item(ItemId id) {
    return id > 0 && id < ITEM_COUNT && item_def(id).name != NULL;
}

int main(void) {
    /* Offers are derived, not rolled: the same day shows the same errand. */
    Coord spot = { 1, 2, 3 };
    Quest a = quest_offer(41, 7, 0, "Bryn", spot);
    Quest b = quest_offer(41, 7, 0, "Bryn", spot);
    assert(a.kind == b.kind && a.item == b.item && a.need == b.need && a.reward == b.reward &&
           a.to.x == b.to.x && !strcmp(a.to_name, b.to_name));
    /* Every giver produces a well-formed quest on many seeds and days. */
    for (uint32_t seed = 1; seed < 200; seed += 37)
        for (int giver = 0; giver < QUEST_GIVERS; giver++)
            for (uint32_t day = 0; day < 60; day++) {
                Quest q = quest_offer(seed, day, giver, giver < 3 ? "Bryn" : NULL, spot);
                assert(q.kind >= QUEST_GATHER && q.kind <= QUEST_HUNT && q.giver == giver);
                if (giver == 3) { /* the guard: a bounty on one of the Hollow's kinds */
                    assert(q.kind == QUEST_HUNT);
                    assert(q.item == CRE_CAVE_CRAWLER || q.item == CRE_BONE_ARCHER ||
                           q.item == CRE_HOLLOW_STALKER);
                    assert(q.need >= 2 && q.need <= 4 && q.reward == q.need * 8);
                } else {
                    assert(q.kind == QUEST_GATHER || q.kind == QUEST_DELIVER);
                    assert(valid_item((ItemId)q.item) && q.need >= 3 && q.need <= 8 && q.reward >= 4);
                    if (q.kind == QUEST_DELIVER)
                        assert(!strcmp(q.to_name, "Bryn") && q.to.x == 1 && q.to.y == 2 && q.to.z == 3);
                    else
                        assert(!q.to_name[0]);
                }
            }
    /* Deliveries need a colleague to run to, and come up about once in four. */
    int deliveries = 0;
    for (uint32_t day = 0; day < 200; day++) {
        assert(quest_offer(41, day, 0, NULL, spot).kind != QUEST_DELIVER);
        if (quest_offer(41, day, 0, "Bryn", spot).kind == QUEST_DELIVER) deliveries++;
    }
    assert(deliveries > 20 && deliveries < 120);
    /* Bad givers offer nothing. */
    assert(quest_offer(41, 7, -1, NULL, spot).kind == QUEST_NONE &&
           quest_offer(41, 7, QUEST_GIVERS, NULL, spot).kind == QUEST_NONE);

    /* Accepting and hunting: wrong kills do not count, the right ones fill
     * the bounty exactly, and it never overfills. */
    QuestState qs;
    quest_state_init(&qs);
    assert(!quest_active(&qs, 3) && !quest_active(NULL, 0) && !quest_active(&qs, -1) && !quest_active(&qs, 99));
    Quest bounty = quest_offer(41, 7, 3, NULL, spot);
    qs.q[3] = bounty;
    assert(quest_active(&qs, 3) == qs.q + 3 && !quest_active(&qs, 0));
    assert(!quest_hunt(&qs, CRE_SHEEP) && !quest_hunt(&qs, CRE_GOAT));
    for (int i = 0; i < bounty.need - 1; i++) assert(!quest_hunt(&qs, bounty.item));
    assert(qs.q[3].done == bounty.need - 1);
    assert(quest_hunt(&qs, bounty.item) && qs.q[3].done == bounty.need);
    assert(!quest_hunt(&qs, bounty.item) && qs.q[3].done == bounty.need);
    assert(!quest_hunt(NULL, 0));

    /* The texts name their goods and their pay. */
    char line[96];
    quest_offer_text(&bounty, line, sizeof line);
    assert(strstr(line, "crowns") && strstr(line, "Bounty"));
    quest_task_text(&bounty, line, sizeof line);
    assert(strstr(line, "defeated"));
    Quest gather = { .kind = QUEST_GATHER, .giver = 0, .need = 4, .item = ITEM_GRAIN, .reward = 16 };
    quest_task_text(&gather, line, sizeof line);
    assert(strstr(line, item_name(ITEM_GRAIN)));
    Quest deliver = { .kind = QUEST_DELIVER, .giver = 0, .need = 2, .item = BLOCK_WOOL, .reward = 12,
                      .to = { 10, 20, 30 } };
    strcpy(deliver.to_name, "Corin");
    quest_offer_text(&deliver, line, sizeof line);
    assert(strstr(line, "Corin") && strstr(line, item_name(BLOCK_WOOL)));
    assert(quest_offer_text(NULL, line, sizeof line) == line && !line[0]);

    /* Empty quests are empty; the state starts clean. */
    QuestState fresh;
    quest_state_init(&fresh);
    for (int i = 0; i < QUEST_GIVERS; i++) assert(fresh.q[i].kind == QUEST_NONE && !quest_active(&fresh, i));
    assert(fresh.completed == 0);
    puts("Quest tests passed");
    return 0;
}
