#include "workshop.h"

#include "skills.h"
#include "mods.h"
#include "raymath.h"
#include "viewmodel.h"
#include "weather.h"
/* Asks the first-person hand for an animation (no-op without a hand). */
static void hand_anim(Workshop *a, int state) {
    if (a->view) viewmodel_request(a->view, state);
}

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static Sound voice;
static bool audio_tried;
static void tone(int note, float gain) {
    if (!gain) return;
    if (!audio_tried) {
        InitAudioDevice();
        audio_tried = true;
    }
    if (!IsAudioDeviceReady()) return;
    if (voice.frameCount) UnloadSound(voice);
    short samples[6600];
    float hz = 220 * powf(2, (note - 1) / 12.f);
    for (int i = 0; i < 6600; i++) {
        float t = i / 22050.f, phase = t * 2 * PI * hz;
        samples[i] = gain * 8000 * expf(-14 * t) * (sinf(phase) + .25f * sinf(2 * phase));
    }
    voice = LoadSoundFromWave((Wave){ 6600, 22050, 16, 1, samples });
    PlaySound(voice);
}
void workshop_shutdown(void) {
    if (audio_tried && IsAudioDeviceReady()) {
        if (voice.frameCount) UnloadSound(voice);
        CloseAudioDevice();
    }
}
static void wear(Workshop *a, ItemStack *s) {
    int life = item_def(s->id).durability;
    if (!life || a->data->creative || ((s->mods & 1) && GetRandomValue(0, 1))) return;
    if (++s->wear >= life) {
        *s = stack_empty();
        feedback(a, "Equipment broke");
    }
}
static float gear_protection(Workshop *a, float *insulation) {
    /* Metal tiers conduct heat (negative insulation), wood and crystal insulate. */
    static const float insulate[11] = { 0, .12f, .08f, .04f, 0, 0, -.06f, .08f, .1f, .12f, .15f };
    float reduction = 0, warm = 0;
    for (int i = 0; i < 5; i++) {
        ItemStack *s = a->data->gear + i;
        ItemDef info = item_def(s->id);
        if (!s->id || (i == 4 && info.tool != TK_SHIELD)) continue;
        reduction += i == 4 ? .18f : .025f + info.tier * .012f;
        if (s->mods & (ENCH_POWER | ENCH_PROTECTION)) reduction += s->mods & ENCH_PROTECTION ? .04f : .02f;
        if (i == 3 && a->survival) a->survival->feather = s->mods & ENCH_FEATHER ? .5f : 0; /* boots */
        if (i < 4 && info.tier <= 10) warm += insulate[info.tier];
    }
    if (insulation) *insulation = fmaxf(0, warm);
    return fminf(.8f, reduction);
}
float workshop_protection(Workshop *a) {
    return a->data->creative ? 0 : gear_protection(a, NULL);
}
float workshop_insulation(Workshop *a) {
    float insulation = 0;
    if (a->survival) survival_level(a->survival, FX_RESISTANCE);
    gear_protection(a, &insulation);
    return insulation;
}
void workshop_wear_gear(Workshop *a, float dt) {
    if (!a->data->creative && (a->damage_time += dt) > 1) {
        a->damage_time = 0;
        for (int i = 0; i < 5; i++) {
            ItemStack *s = a->data->gear + i;
            if (s->id && !(i == 4 && item_def(s->id).tool != TK_SHIELD)) wear(a, s);
        }
    }
}
static void consume(Workshop *a) {
    if (!a->data->creative) inventory_take(a->inv, a->player->hotbar_index, 1);
}
static void give(Workshop *a, ItemId id, int n) {
    int extra = inventory_add(a->inv, id, n);
    if (extra) drops_spawn(a->drops, a->player->pos, id, extra);
    feedback(a, item_name(id));
}
static void apply_effect(Workshop *a, int kind) {
    survival_apply_effect(a->survival, kind, 30, 0);
}
static void splash(Workshop *a, Coord pos, int kind) {
    if (nearby(pos, player_cell(a), 3)) apply_effect(a, kind);
    Vector3 center = relative(a, pos);
    for (int i = 0; i < MAX_CRITTERS; i++) {
        Critter *c = &a->critters->items[i];
        if (!c->active || Vector3DistanceSqr(center, c->pos) > 12) continue;
        if (kind == 9) c->health -= 1;
        if (kind == 0 || kind == 8 || kind == 12) c->health = critter_max_health(c->kind);
        if (kind == 11 || kind == 1) c->speed = kind == 1 ? 3 : .1f;
        if (c->health <= 0) c->active = false;
    }
}
/* Nearest creature under the crosshair within range. Head hits set *head. */
static int pet_at(Workshop *a, float range, bool *head) {
    Camera3D cam = player_camera(a->player);
    Ray r = { cam.position, Vector3Normalize(Vector3Subtract(cam.target, cam.position)) };
    int best = -1;
    if (a->player->target.hit) range = fminf(range, a->player->target.distance);
    if (head) *head = false;
    for (int i = 0; i < MAX_CRITTERS; i++) {
        Critter *c = a->critters->items + i;
        if (!c->active) continue;
        Vector3 body = c->pos, skull = c->pos;
        body.y += .45f;
        skull.y += 1.05f;
        RayCollision hit = GetRayCollisionSphere(r, body, .65f);
        RayCollision face = GetRayCollisionSphere(r, skull, .35f);
        if (face.hit && face.distance < range) {
            best = i;
            range = face.distance;
            if (head) *head = true;
        }
        if (hit.hit && hit.distance < range) {
            best = i;
            range = hit.distance;
            if (head) *head = false;
        }
    }
    return best;
}

/* The nearest villager of another trade within `radius` blocks: the target
 * for a delivery errand. Returns false when the village has no second soul. */
static bool delivery_target(Workshop *a, const Critter *from, char *name, size_t name_size, Coord *home) {
    if (!a->critters) return false;
    const Critter *best = NULL;
    float best_d = 64 * 64;
    for (int i = 0; i < MAX_CRITTERS; i++) {
        const Critter *o = a->critters->items + i;
        if (!o->active || o->kind != CRE_VILLAGER || o == from || o->profession % NPC_PROFESSIONS == from->profession % NPC_PROFESSIONS)
            continue;
        float d = Vector3DistanceSqr(o->pos, from->pos);
        if (d < best_d) best_d = d, best = o;
    }
    if (!best) return false;
    /* npc_name gives "Aldo the farmer"; the errand names the villager. */
    npc_name(best, name, (int)name_size);
    char *space = strchr(name, ' ');
    if (space) *space = 0;
    *home = best->home;
    return name[0] != 0;
}

/* The errand this NPC would offer right now (deterministic for the day). */
static Quest derive_offer(Workshop *a, const Critter *npc) {
    int giver = npc->kind == CRE_GUARD ? 3 : npc->profession % NPC_PROFESSIONS;
    if (giver < 3) {
        char to_name[48];
        Coord to;
        if (delivery_target(a, npc, to_name, sizeof to_name, &to))
            return quest_offer(a->world ? a->world->seed : 0, a->day, giver, to_name, to);
    }
    return quest_offer(a->world ? a->world->seed : 0, a->day, giver, NULL, (Coord){ 0 });
}

/* Accepts the errand currently on the table (shown in the trade or guard
 * panel). Talking again after accepting shows its progress instead. */
bool workshop_quest_accept(Workshop *a) {
    if (a->quest_giver >= QUEST_GIVERS || a->quest_offer_now.kind == QUEST_NONE) return false;
    if (quest_active(&a->data->quests, a->quest_giver)) return false;
    a->data->quests.q[a->quest_giver] = a->quest_offer_now;
    char what[96];
    quest_offer_text(&a->quest_offer_now, what, sizeof what);
    return feedback(a, TextFormat("Errand accepted: %s", what)), true;
}

/* Hands a finished errand to the NPC under the crosshair: gather quests turn
 * in at the trade that asked, deliveries at the villager they were run to,
 * bounties at the guard. Returns false when there is nothing to collect. */
bool workshop_quest_turn_in(Workshop *a, const Critter *npc) {
    if (!npc) return false;
    for (int i = 0; i < QUEST_GIVERS; i++) {
        Quest *q = quest_active(&a->data->quests, i);
        if (!q) continue;
        if (q->kind == QUEST_HUNT) {
            if (npc->kind != CRE_GUARD || q->done < q->need) continue;
        } else {
            if (npc->kind != CRE_VILLAGER) continue;
            if (q->kind == QUEST_GATHER && npc->profession % NPC_PROFESSIONS != q->giver) continue;
            if (q->kind == QUEST_DELIVER &&
                (npc->home.x != q->to.x || npc->home.y != q->to.y || npc->home.z != q->to.z))
                continue;
            Inventory trial = *a->inv;
            if (inventory_remove(&trial, q->item, q->need) != q->need) continue; /* not ready yet */
            *a->inv = trial;
        }
        int crowns = q->reward;
        uint8_t kind = q->kind;
        uint16_t item = q->item;
        *q = (Quest){ 0 };
        a->data->quests.completed++;
        if (inventory_add(a->inv, ITEM_COIN, crowns) && a->drops)
            drops_spawn(a->drops, a->player->pos, ITEM_COIN, crowns); /* a full purse spills */
        if (a->data->reputation < 100) a->data->reputation = fminf(100, a->data->reputation + 2);
        return feedback(a, kind == QUEST_HUNT ? TextFormat("Bounty paid: %d crowns", crowns)
                                              : TextFormat("Just what was needed: %d crowns for the %s", crowns,
                                                           item_name((ItemId)item))), true;
    }
    return false;
}

/* Talking to the villager or guard under the crosshair: villagers greet
 * the player and open their trade (unless the village distrusts them),
 * guards answer. Returns false when no NPC is aimed at. */
bool workshop_talk(Workshop *a) {
    if (!a->critters) return false;
    int npc = pet_at(a, 5, NULL);
    if (npc < 0 || a->critters->items[npc].kind < CREATURE_NPC_FIRST || a->critters->items[npc].kind > CREATURE_NPC_LAST)
        return false;
    Critter *c = a->critters->items + npc;
    if (c->kind == CRE_GUARD) {
        /* The guard posts bounties: collect a finished one, or show the
         * board (the offer or the hunt's progress) in the quest panel. */
        a->quest_giver = 3;
        a->quest_offer_now = derive_offer(a, c);
        if (a->data->reputation >= 0 && workshop_quest_turn_in(a, c)) return true;
        Quest *active = quest_active(&a->data->quests, 3);
        char what[96];
        if (active)
            quest_task_text(active, what, sizeof what);
        else
            quest_offer_text(&a->quest_offer_now, what, sizeof what);
        a->panel = QUEST;
        return feedback(a, a->data->reputation < 0 ? "The guard watches you closely." : what), true;
    }
    char name[48];
    npc_name(c, name, sizeof name);
    if (c->flee > 0) return feedback(a, TextFormat("%s backs away.", name)), true;
    if (a->data->reputation < 0) return feedback(a, TextFormat("%s: We remember what you did.", name)), true;
    /* A finished errand turns in on talk; otherwise the errand rides along
     * with the trade panel, ready to accept. */
    a->quest_giver = c->profession % NPC_PROFESSIONS;
    a->quest_offer_now = derive_offer(a, c);
    if (workshop_quest_turn_in(a, c)) return true;
    static const char *wares[] = { "Fresh from the fields.", "Iron, coal and steel.", "Wool, cloth and books." };
    /* Half the time a villager uses a line from a data pack, when one has any. */
    const Mods *mods = mods_active();
    int job = c->profession % NPC_PROFESSIONS;
    if (mods && mods->dialogue_count[job] && GetRandomValue(0, 1) == 0) {
        const char *line = mods->dialogue[job][GetRandomValue(0, mods->dialogue_count[job] - 1)];
        a->merchant = c->profession % 4;
        a->trade = 0;
        a->panel = TRADE;
        return feedback(a, TextFormat("%s: %s", name, line)), true;
    }
    const char *greeting = a->clock < 6   ? "Up late? The stall is open."
                           : a->clock < 12 ? "Morning! Have a look."
                           : a->clock < 18 ? "Good day. Have a look."
                                           : "Evening to you. Have a look.";
    a->merchant = c->profession % 4;
    a->trade = 0;
    a->panel = TRADE;
    return feedback(a, TextFormat("%s: %s %s", name, greeting, wares[c->profession % NPC_PROFESSIONS])), true;
}

/* A blow on a villager or guard costs the player's standing with the
 * villages and turns nearby guards on them. */
/* Wands shoot a bolt of their element: ember bolts burn, frost bolts chill
 * and storm bolts stun. They cost mana instead of arrows. */
bool workshop_cast(Workshop *a) {
    ItemStack *s = held(a);
    ArrowType kind = s->id == ITEM_WAND_FROST ? ARROW_FROST : s->id == ITEM_WAND_STORM ? ARROW_VOLT : ARROW_FIRE;
    if (item_def(s->id).tool != TK_WAND) return false;
    if (a->cooldown > 0) return true;
    float cost = skill_perk(a->progress, SKILL_MAGIC, 0) ? SV_MANA_COST * .8f : SV_MANA_COST;
    int damage = skill_perk(a->progress, SKILL_MAGIC, 1) ? 5 : 4;
    if (!a->data->creative && a->survival && a->survival->mana < cost) return feedback(a, "Not enough mana");
    Player *pl = a->player;
    Camera3D cam = player_camera(pl);
    Vector3 dir = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    Vector3 from = Vector3Add(cam.position, Vector3Scale(dir, .6f));
    if (workshop_is_client(a)) {
        if (!net_send_fire(a->net, from, dir, kind, 26, damage)) return false;
    } else if (!a->projectiles ||
               !projectiles_fire(a->projectiles, from.x, from.y, from.z, dir.x, dir.y, dir.z, 26, damage, kind))
        return false;
    if (!a->data->creative && a->survival) a->survival->mana -= cost;
    if (a->progress) progress_add(a->progress, STAT_WANDS_CAST, 1);
    a->cooldown = .8f;
    hand_anim(a, VHS_SWING);
    wear(a, s);
    return true;
}

/* Enchanting: the altar offers three enchantments that fit the held item;
 * each costs azurite, more when the item already carries some. */
void workshop_enchant_open(Workshop *a) {
    ItemStack *s = held(a);
    if (!enchant_targets(s->id)) {
        feedback(a, "Hold a tool, weapon or armour piece to enchant it.");
        return;
    }
    int count = 0;
    for (int i = 0; i < ENCH_COUNT; i++)
        if (s->mods & ENCHANTS[i].bit) count++;
    if (count >= ENCH_MAX_PER_ITEM) {
        feedback(a, "This item carries as many enchantments as it can.");
        return;
    }
    a->offer_item = s->id;
    enchant_offers(s->id, s->mods, &a->data->enchant_rng, a->offers);
    if (!a->offers[0]) {
        feedback(a, "Nothing fits this item.");
        return;
    }
    a->panel = ENCHANT;
}

bool workshop_enchant_apply(Workshop *a, int k) {
    ItemStack *s = held(a);
    if (k < 0 || k > 2 || s->id != a->offer_item || !a->offers[k] || !enchant_fits(s->id, s->mods, a->offers[k])) return false;
    int cost = enchant_cost(s->mods);
    if (!a->data->creative && !inventory_remove(a->inv, ITEM_AZURITE, cost)) {
        /* essence orbs, shaken loose from defeated creatures, pay just as well */
        if (!inventory_remove(a->inv, ITEM_ESSENCE, cost)) return feedback(a, TextFormat("Need %d azurite", cost));
        feedback(a, "The altar drinks the essence");
    }
    s->mods |= (uint16_t)a->offers[k];
    feedback(a, TextFormat("Enchanted with %s", enchant_name(a->offers[k])));
    if (a->audio) audio_play(a->audio, SFX_ENCHANT, .8f);
    a->offers[0] = a->offers[1] = a->offers[2] = 0;
    a->panel = CLOSED;
    return true;
}

bool workshop_disenchant(Workshop *a) {
    ItemStack *s = held(a);
    if (!s->mods) {
        feedback(a, "This item carries no enchantments.");
        return false;
    }
    char list[96];
    enchant_list(s->mods, list, sizeof list);
    s->mods = 0;
    feedback(a, TextFormat("Removed: %s", list));
    return true;
}

/* Case-insensitive substring search, as the catalog's search box behaves. */
static bool catalog_match(const char *s, const char *term) {
    if (!*term) return true;
    for (; *s; s++) {
        int i = 0;
        while (term[i] && tolower((unsigned char)s[i]) == tolower((unsigned char)term[i])) i++;
        if (!term[i]) return true;
    }
    return false;
}

/* The catalog's encyclopedia list: every built-in item, then the mods' items
 * and blocks, filtered by category, search text and station. */
int workshop_catalog_list(Workshop *a, ItemId *list, int max) {
    int n = 0;
    const Mods *mods = mods_active();
    int mod_items = mods ? mods->item_count : 0;
    int mod_blocks = mods ? mods->block_count : 0;
    for (int k = 1; k < ITEM_COUNT + mod_items + mod_blocks && n < max; k++) {
        ItemId id = k < ITEM_COUNT            ? (ItemId)k
                    : k < ITEM_COUNT + mod_items ? (ItemId)(ITEM_COUNT + (k - ITEM_COUNT))
                                                   : (ItemId)(MOD_BLOCK_FIRST + (k - ITEM_COUNT - mod_items));
        if (a->category >= 0 && (int)item_def(id).shelf != a->category) continue;
        if (!catalog_match(item_name(id), a->search)) continue;
        if (a->slot && formula(id).station != a->slot) continue;
        list[n++] = id;
    }
    return n;
}

/* The player defeated a creature: it counts for the hunter advancements. */
void workshop_defeated(Workshop *a, const Critter *c) {
    if (a->data) quest_hunt(&a->data->quests, c->kind); /* bounties tick along */
    /* Defeated creatures shake loose an essence orb now and then; the altar
     * takes them in place of azurite. */
    if (a->drops && GetRandomValue(0, 3) == 0) drops_spawn(a->drops, c->pos, ITEM_ESSENCE, 1);
    /* A mod's event rules may gift something for the kill. */
    ItemId gift;
    int gifts;
    char say[80];
    if (mods_event("defeat", critter_name(c), &gift, &gifts, say, sizeof say)) {
        if (inventory_add(a->inv, gift, gifts) && a->drops) drops_spawn(a->drops, c->pos, gift, gifts);
        if (*say) feedback(a, say);
    }
    if (!a->progress) return;
    progress_add(a->progress, STAT_CREATURES_DEFEATED, 1);
    if (creature_def(c->kind)->temper == TEMPER_HOSTILE) progress_add(a->progress, STAT_HOSTILES_DEFEATED, 1);
    if (c->boss) progress_add(a->progress, STAT_BOSSES_DEFEATED, 1);
}

void workshop_npc_struck(Workshop *a, Critter *c) {
    if (c->kind < CREATURE_NPC_FIRST || c->kind > CREATURE_NPC_LAST) return;
    critters_npc_hurt(a->critters, c);
    if (c->kind == CRE_VILLAGER) {
        a->data->reputation = fmaxf(-100, a->data->reputation - 8);
        feedback(a, "The village will remember that");
    }
}

bool workshop_strike_as_client(Workshop *a, Critter *c, float damage, bool critical, float knockback, float stun,
                               int mods) {
    if (!workshop_is_client(a) || !a->critters) return false;
    /* The host owns the creature: send our combat math, keep the feel. */
    int slot = (int)(c - a->critters->items);
    if (!net_send_strike(a->net, slot, damage, critical, knockback, stun, mods & ENCH_FIRE ? AIL_FIRE : AIL_NONE))
        return false;
    if (mods & ENCH_LOOTING) c->loot = 1; /* the host's copy arrives with the snapshot */
    survival_spend_stamina(a->survival, stun > 0 ? .2f : 0);
    survival_exhaust(a->survival, .1f);
    a->hit_marker = .18f;
    if (a->audio) audio_play(a->audio, critical && damage ? SFX_CRIT : SFX_HIT, .8f);
    feedback(a, critical && damage ? "Critical hit" : damage > 0 ? "Hit" : "Blocked");
    return true;
}

static void strike(Workshop *a, Critter *c, Attack atk, Vector3 from) {
    int mods = held(a)->mods;
    if (workshop_is_client(a)) {
        workshop_strike_as_client(a, c, atk.damage, atk.critical, atk.knockback, atk.stun, mods);
        return;
    }
    if (creature_def(c->kind)->temper != TEMPER_HOSTILE && (mods & ENCH_BANE) && !(mods & ENCH_POWER))
        atk.damage /= 1.3f; /* Bane only bites on Hollow creatures */
    if (mods & ENCH_LOOTING) c->loot = 1;
    bool died = critter_hurt(c, atk.damage, atk.critical, atk.knockback, atk.stun, mods & ENCH_FIRE ? AIL_FIRE : AIL_NONE, from);
    if (a->audio)
        audio_play_at(a->audio, died ? SFX_DEFEAT : atk.critical ? SFX_CRIT : SFX_HIT, .8f, c->pos, a->player->pos,
                      cosf(a->player->yaw));
    if (atk.damage > 0 || atk.bash) workshop_npc_struck(a, c);
    if (died) workshop_defeated(a, c);
    survival_spend_stamina(a->survival, atk.stamina);
    survival_exhaust(a->survival, .1f);
    a->hit_marker = .18f;
    feedback(a, died                            ? "Defeated"
                   : atk.bash                   ? "Shield bash"
                   : atk.critical && atk.damage ? "Critical hit"
                                               : atk.damage > 0 ? "Hit" : "Blocked");
}

static bool attack(Workshop *a, ItemStack *s) {
    if (!combat_is_weapon(s->id)) return false;
    bool head = false;
    float reach = combat_melee(s->id, 0, a->survival, false, false).reach;
    int i = pet_at(a, reach, &head);
    if (i < 0) return false;
    Player *pl = a->player;
    Attack atk = combat_melee(s->id, s->mods, a->survival, head, !pl->on_ground && pl->vel.y < 0 && !pl->in_water);
    if (skill_perk(a->progress, SKILL_COMBAT, 1))
        atk.damage += 2; /* Slayer */
    else if (skill_perk(a->progress, SKILL_COMBAT, 0))
        atk.damage += 1; /* Brawler */
    strike(a, a->critters->items + i, atk, pl->pos);
    pl->break_cd = atk.cooldown;
    wear(a, s);
    hand_anim(a, VHS_SWING);
    if (a->audio) audio_play(a->audio, SFX_BOW, .7f);
    return true;
}

bool workshop_shield_bash(Workshop *a) {
    Player *pl = a->player;
    if (pl->break_cd > 0) return false;
    Attack atk = combat_shield_bash(a->survival);
    bool head = false;
    int i = pet_at(a, atk.reach, &head);
    pl->break_cd = atk.cooldown;
    a->hit_marker = .18f;
    hand_anim(a, VHS_SWING);
    if (i < 0) {
        survival_spend_stamina(a->survival, 5);
        return false;
    }
    strike(a, a->critters->items + i, atk, pl->pos);
    return true;
}

/* First arrow stack in the inventory, searching the hotbar first. */
static int arrow_slot(Workshop *a) {
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        int slot = (a->player->hotbar_index + i) % INVENTORY_SLOTS;
        if (combat_is_arrow(a->inv->slots[slot].id)) return slot;
    }
    return -1;
}

bool workshop_release_shot(Workshop *a) {
    a->charging = false;
    Player *pl = a->player;
    ItemStack *s = held(a);
    if (!combat_is_ranged(s->id)) return false;
    float charge = combat_charge(s->id, a->charge);
    int slot = a->data->creative ? -2 : arrow_slot(a);
    if (slot == -1) return feedback(a, "Need arrows"), false;
    if (charge <= 0) return feedback(a, "Draw further"), false;
    ArrowType kind = slot == -2 ? ARROW_NORMAL : combat_arrow_type(a->inv->slots[slot].id);
    Attack atk = combat_shot(s->id, s->mods, kind, charge, a->survival);
    Camera3D cam = player_camera(pl);
    Vector3 dir = Vector3Normalize(Vector3Subtract(cam.target, cam.position));
    Vector3 eye = Vector3Add(cam.position, Vector3Scale(dir, .4f));
    if (workshop_is_client(a)) {
        if (!net_send_fire(a->net, eye, (Vector3){ dir.x, dir.y + .04f, dir.z }, kind,
                           (14 + 22 * charge) * combat_arrow_speed(kind), atk.damage))
            return false;
    } else if (!a->projectiles ||
               !projectiles_fire(a->projectiles, eye.x, eye.y, eye.z, dir.x, dir.y + .04f, dir.z,
                                 (14 + 22 * charge) * combat_arrow_speed(kind), atk.damage, kind))
        return false;
    if (slot >= 0 && !inventory_take(a->inv, slot, 1)) return false;
    survival_spend_stamina(a->survival, atk.stamina);
    survival_exhaust(a->survival, .1f);
    pl->break_cd = atk.cooldown;
    pl->place_cd = atk.cooldown;
    wear(a, s);
    hand_anim(a, VHS_SWING);
    return true;
}

/* Text entry shared by the search box, signs and chat: adds typed characters,
 * Backspace removes one. Returns true when the text changed. */
bool workshop_edit_text(char *str, int max) {
    bool changed = false;
    int n = strlen(str);
    for (int key = GetCharPressed(); key; key = GetCharPressed()) {
        if (n < max - 1 && key >= 32 && key < 127) {
            str[n++] = key;
            changed = true;
        }
    }
    if (n && (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE))) {
        n--;
        changed = true;
    }
    str[n] = 0;
    return changed;
}
void workshop_set_net(Workshop *a, Net *net) {
    a->net = net;
    a->peer_count = 0;
    a->peer_lerp = 1;
}

bool workshop_is_client(const Workshop *a) {
    return a->net && !net_is_host(a->net);
}

void workshop_peer_moved(Workshop *a, int id, Vector3 pos, float yaw, float pitch, const char *name) {
    int slot = -1;
    for (int i = 0; i < a->peer_count && slot < 0; i++) slot = a->peers[i].id == id ? i : -1;
    if (slot < 0 && a->peer_count < NET_MAX_CLIENTS) slot = a->peer_count++;
    if (slot < 0) return;
    if (a->peers[slot].id == id && a->peers[slot].name[0]) {
        a->peers_prev[slot] = a->peers[slot]; /* blend from the last known pose */
    } else {
        a->peers_prev[slot] = (NetPeer){ .id = id, .pos = pos, .yaw = yaw, .pitch = pitch };
        snprintf(a->peers[slot].name, sizeof a->peers[slot].name, "%s", name && name[0] ? name : "Player");
        a->peers[slot].id = id;
    }
    a->peers[slot].pos = pos;
    a->peers[slot].yaw = yaw;
    a->peers[slot].pitch = pitch;
    a->peer_lerp = 0;
}

void workshop_peer_gone(Workshop *a, int id) {
    int keep = 0;
    for (int i = 0; i < a->peer_count; i++)
        if (a->peers[i].id != id) a->peers[keep] = a->peers[i], a->peers_prev[keep] = a->peers_prev[i], keep++;
    a->peer_count = keep;
}

Vector3 workshop_peer_render_pos(const Workshop *a, const NetPeer *peer, float *yaw) {
    const NetPeer *prev = a->peers_prev;
    int slot = -1;
    for (int i = 0; i < a->peer_count && slot < 0; i++) slot = &a->peers[i] == peer ? i : -1;
    float t = slot < 0 ? 1 : a->peer_lerp;
    const NetPeer *from = slot < 0 ? peer : &prev[slot];
    if (yaw) {
        float d = peer->yaw - from->yaw;
        while (d > PI) d -= 2.0f * PI;
        while (d < -PI) d += 2.0f * PI;
        *yaw = from->yaw + d * t;
    }
    return Vector3Lerp(from->pos, peer->pos, t);
}

/* Host: a client struck one of our creatures with its own combat math. */
bool workshop_milk(Workshop *a, Critter *c) {
    if (!a || !c || c->kind != CRE_COW || c->baby) return false;
    if (c->product > 0) {
        feedback(a, "The cow has no milk right now");
        return false;
    }
    if (held(a)->id == ITEM_BUCKET) held(a)->id = ITEM_MILK; /* the bucket fills */
    c->product = 120; /* and needs time to refill */
    hand_anim(a, VHS_SWING);
    if (a->audio) audio_play(a->audio, SFX_SPLASH, .5f);
    feedback(a, "Milked the cow");
    return true;
}

bool workshop_shear(Workshop *a, Critter *c) {
    if (!a || !c || c->kind != CRE_SHEEP || c->baby) return false;
    if (c->product > 0) {
        feedback(a, "The wool has not grown back");
        return false;
    }
    c->product = 180; /* the fleece regrows over three minutes */
    int wool = 1 + GetRandomValue(0, 2);
    if (a->data->creative) drops_spawn(a->drops, c->pos, BLOCK_WOOL, wool);
    else { /* shears keep: the wool goes straight to the inventory */
        int extra = inventory_add(a->inv, BLOCK_WOOL, wool);
        if (extra) drops_spawn(a->drops, a->player->pos, BLOCK_WOOL, extra);
    }
    hand_anim(a, VHS_SWING);
    if (a->audio) audio_block(a->audio, SFX_BREAK, .6f, BLOCK_WOOL);
    feedback(a, "Sheared the sheep");
    return true;
}

int workshop_bury(Store *grave, Inventory *inv, ItemStack gear[EQUIP_SLOTS]) {
    if (!grave || !inv || !gear) return 0;
    int buried = 0;
    for (int i = 0; i < EQUIP_SLOTS && buried < STORE_SLOTS; i++) /* gear first: it is hardest to replace */
        if (gear[i].id) grave->slot[buried++] = gear[i], gear[i] = stack_empty();
    for (int i = 0; i < INVENTORY_SLOTS && buried < STORE_SLOTS; i++)
        if (inv->slots[i].id) grave->slot[buried++] = inv->slots[i], inv->slots[i] = stack_empty();
    return buried;
}

bool workshop_remote_strike(Workshop *a, int slot, float damage, bool critical, float knockback, float stun,
                            unsigned ailment) {
    if (!a->critters || slot < 0 || slot >= MAX_CRITTERS || !a->critters->items[slot].active) return false;
    Critter *c = a->critters->items + slot;
    Vector3 from = c->pos; /* the striker's position is not sent; knock away from here */
    bool died = critter_hurt(c, damage, critical, knockback, stun, ailment, from);
    if (a->audio)
        audio_play_at(a->audio, died ? SFX_DEFEAT : critical ? SFX_CRIT : SFX_HIT, .8f, c->pos, a->player->pos,
                      cosf(a->player->yaw));
    workshop_npc_struck(a, c);
    if (died) workshop_defeated(a, c);
    return died;
}

void workshop_set_audio(Workshop *a, Audio *audio) {
    a->audio = audio;
    a->was_in_water = a->player ? a->player->in_water : false;
}

void workshop_set_progress(Workshop *a, Progress *progress) {
    a->progress = progress;
    a->last_health = a->survival ? a->survival->health : 0;
    a->was_dead = a->survival ? a->survival->died : false;
}

void workshop_set_viewmodel(Workshop *a, struct ViewModel *view) {
    a->view = view;
}

void workshop_prepare_projectiles(Workshop *a) {
    a->shots = (ProjectileContext){ a->projectiles, a->targets, 0, a->hits, 8, 0 };
    if (!a->projectiles || !a->critters) return;
    int count = 0;
    for (int i = 0; i < MAX_CRITTERS; i++) {
        Critter *c = a->critters->items + i;
        if (!c->active) continue;
        a->targets[count] = (CombatTarget){ c->pos.x, c->pos.y + .45f, c->pos.z, .6f, i };
        /* A head target carries the index offset by MAX_CRITTERS: a critical hit. */
        a->targets[count + 1] = (CombatTarget){ c->pos.x, c->pos.y + 1.05f, c->pos.z, .35f, i + MAX_CRITTERS };
        count += 2;
    }
    /* The player is a target for arrows shot by creatures. */
    if (a->player) {
        a->targets[count++] = (CombatTarget){ a->player->pos.x, a->player->pos.y + .9f, a->player->pos.z, .45f,
                                              PLAYER_TARGET };
    }
    a->shots.count = count;
}

void workshop_apply_projectiles(Workshop *a) {
    if (!a->critters) return;
    for (int k = 0; k < a->shots.hits; k++) {
        const ProjectileHit *hit = a->hits + k;
        if (hit->id == PLAYER_TARGET) {
            if (a->survival && !a->data->creative)
                survival_hit(a->survival, hit->damage, DMG_MOB, "an arrow", 1 - (1 - workshop_protection(a)) * combat_block_factor(a->survival, a->player->blocking));
            continue;
        }
        if (hit->id < 0) continue;
        Critter *c = a->critters->items + hit->id % MAX_CRITTERS;
        Vector3 from = { hit->x - .5f, hit->y, hit->z - .5f };
        Attack atk = { 0 };
        atk.damage = hit->damage;
        atk.critical = hit->id >= MAX_CRITTERS;
        atk.knockback = 4;
        atk.stun = hit->kind == ARROW_VOLT ? 1 : .1f;
        bool died = critter_hurt(c, atk.damage, atk.critical, atk.knockback, atk.stun, hit->kind, from);
        workshop_npc_struck(a, c);
        if (died) workshop_defeated(a, c);
        a->hit_marker = .18f;
        feedback(a, died ? "Defeated" : atk.critical ? "Critical hit" : "Hit");
    }
}

static void harvest(Workshop *a, Coord p, Voxel v) {
    if (v.state / ST_DATA < 3) {
        feedback(a, "Still growing");
        return;
    }
    v.state %= ST_DATA;
    if (write_at(a, p, v)) {
        if (a->progress) progress_add(a->progress, STAT_CROPS_HARVESTED, 3);
        if (v.id == BLOCK_BEEHIVE)
            give(a, ITEM_HONEY, 2);
        else if (v.id == BLOCK_ORCHARD)
            give(a, ITEM_APPLE, 3);
        else
            give(a, ITEM_GRAIN + v.id - BLOCK_GRAIN, 3);
    }
}
static void writing(Workshop *a, int store) {
    a->box = store;
    int tag = store >= 0 ? a->data->stores[store].note : held(a)->tag;
    snprintf(a->text, sizeof a->text, "%s",
             tag && tag <= a->data->label_count ? a->data->labels[tag - 1] : "");
    a->panel = WRITING;
}
static void storage(Workshop *a, Coord p, BlockId b) {
    int k = store_at(a, p, b, true);
    if (k < 0) return;
    a->other = -1;
    a->remote = b == BLOCK_TERMINAL;
    a->using_bag = b >= BLOCK_COUNT;
    if (b == BLOCK_CHEST)
        for (int i = 0; i < 4; i++) {
            Coord q = ahead(p, i);
            if (sample_at(a, q).id == b) {
                a->other = store_at(a, q, b, true);
                break;
            }
        }
    if (b == BLOCK_FILTER && held(a)->id != b) a->data->stores[k].filter = held(a)->id;
    a->box = k;
    a->panel = STORAGE;
}
static void tune(Workshop *a, BlockId b, bool shift) {
    ItemStack *s = held(a);
    if (!item_def(s->id).durability) {
        feedback(a, "Select a tool or armour first.");
        return;
    }
    if (b == BLOCK_ALTAR) {
        if (shift)
            workshop_disenchant(a); /* sneaking use: strip the enchantments */
        else
            workshop_enchant_open(a);
    } else {
        int price = 1 + s->wear / 80;
        if (!s->wear) {
            feedback(a, "Already at full durability");
            return;
        }
        if (!a->data->creative && !inventory_has(a->inv, ITEM_COIN, price)) {
            feedback(a, TextFormat("Repair costs %d crowns", price));
            return;
        }
        if (!a->data->creative) inventory_remove(a->inv, ITEM_COIN, price);
        s->wear = 0;
        feedback(a, "Repaired");
    }
}
static bool interact(Workshop *a, Coord p, Voxel v, bool shift) {
    BlockId b = v.id;
    ItemStack *s = held(a);
    Shape shape = block_info(b).shape;
    if (block_vehicle(b) && (!block_container(b) || !shift)) {
        a->riding = true;
        a->vehicle = p;
        if (!(v.state & ST_OPEN)) machine_use(a, p);
        feedback(a, "V to dismount  /  Shift + V opens cargo");
        return true;
    }
    if (block_container(b)) {
        storage(a, p, b);
        return true;
    }
    if (block_door(b) || shape == SH_BUTTON || b == BLOCK_LEVER || b == BLOCK_NOTE || b == BLOCK_ELEVATOR ||
        b == BLOCK_TARGET) {
        machine_use(a, p);
        return true;
    }
    if (b == BLOCK_BEEHIVE || shape == SH_CROP) {
        harvest(a, p, v);
        return true;
    }
    if (b == BLOCK_STRUCTURE) {
        a->panel = PROJECTS;
        return true;
    }
    if (b == BLOCK_SIGN) {
        int k = store_at(a, p, b, true);
        if (k >= 0) writing(a, k);
        return true;
    }
    if (b == BLOCK_ANVIL && s->id && !shift) {
        writing(a, -1);
        return true;
    }
    if (b == BLOCK_GRINDSTONE || b == BLOCK_ALTAR || b == BLOCK_ANVIL) {
        tune(a, b, shift);
        return true;
    }
    if (b == BLOCK_JUKEBOX) {
        if (s->id == ITEM_DISC || s->id == ITEM_DISC_TWO) {
            a->record = s->id;
            a->beat = 0;
            feedback(a, item_name(s->id));
        } else {
            a->record = 0;
            feedback(a, "Hold a record to play");
        }
        return true;
    }
    if (b == BLOCK_WAYSTONE) {
        if (shift || !a->data->known_waystone) {
            a->data->waystone = p;
            a->data->known_waystone = 1;
            feedback(a, "Waystone bound");
        } else {
            Coord to = point(a->data->waystone, 0, 1, 0);
            if (!world_coordinate(to.y))
                feedback(a, "Waystone is outside the world");
            else {
                World *w = a->world;
                Coord original = w->origin;
                w->origin = chunk_of(to.x, to.y, to.z);
                Vector3 t = relative(a, to);
                t.x += .5f;
                t.z += .5f;
                world_prepare_area(w, t);
                if (sample_at(a, a->data->waystone).id != BLOCK_WAYSTONE || sample_at(a, to).id ||
                    sample_at(a, point(to, 0, 1, 0)).id) {
                    w->origin = original;
                    world_prepare_area(w, a->player->pos);
                    feedback(a, "Waystone missing or blocked");
                    return true;
                }
                a->player->pos = t;
                a->player->vel = (Vector3){ 0 };
                a->player->target = (BlockRayHit){ 0 };
                a->lead = a->ride_pet = -1;
                a->riding = false;
                critters_clear(a->critters);
                drops_init(a->drops, NULL);
                critters_spawn_initial(a->critters, w, t);
                feedback(a, "Returned to waystone");
            }
        }
        return true;
    }
    if (b == BLOCK_MARKET) {
        a->merchant = ((v.state & 3) + v.state / ST_DATA) % 3;
        if (shift && a->visitor) a->merchant = 3;
        a->panel = TRADE;
        return true;
    }
    if (shape == SH_CHAIR) {
        survival_heal(a->survival, 5);
        feedback(a, "Rested");
        return true;
    }
    if (shape == SH_BED) return workshop_bed(a, p), true;
    if (block_info(b).shelf == CAT_STATION) {
        a->category = -1;
        a->page = 0;
        a->search[0] = 0;
        a->panel = CATALOG;
        a->slot = b;
        return true;
    }
    return false;
}
static bool liquid(Workshop *a, Coord *where) {
    Camera3D cam = player_camera(a->player);
    Vector3 dir = Vector3Subtract(cam.target, cam.position);
    for (float t = 0; t < 6; t += .1f) {
        Vector3 at = Vector3Add(cam.position, Vector3Scale(dir, t));
        Coord p = absolute(a, floorf(at.x), floorf(at.y), floorf(at.z));
        BlockId b = sample_at(a, p).id;
        if (b == BLOCK_WATER || b == BLOCK_LAVA) {
            *where = p;
            return true;
        }
        if (block_is_solid(b)) break;
    }
    return false;
}
static bool liquid(Workshop *a, Coord *where);

static bool use_item(Workshop *a, Coord p, Coord place, Voxel v, bool hit) {
    ItemStack *s = held(a);
    ItemId id = s->id;
    ItemDef it = item_def(id);
    if (!id) {
        /* An empty hand on water is a drink in worlds with thirst. */
        Coord q;
        if (a->survival->rules.hunger == HUNGER_BRUTAL && liquid(a, &q) && sample_at(a, q).id == BLOCK_WATER) {
            survival_drink(a->survival);
            feedback(a, "Drank water");
            return true;
        }
        return false;
    }
    if (it.tool == TK_BAG) {
        if (!s->mods) {
            Coord key = { a->data->store_count + 1, 0, 0 };
            int k = store_at(a, key, id, true);
            if (k < 0) return true;
            s->mods = k + 1;
        }
        if (s->mods <= a->data->store_count) storage(a, a->data->stores[s->mods - 1].key, id);
        return true;
    }
    if (id == ITEM_BOOK) {
        writing(a, -1);
        return true;
    }
    if (id == ITEM_MAP) {
        a->panel = SURVEY;
        return true;
    }
    if (id == ITEM_CLOCK) {
        feedback(a, TextFormat("Local time %02d:%02d", (int)a->clock, (int)(a->clock * 60) % 60));
        return true;
    }
    if (id == ITEM_COMPASS) {
        feedback(a, TextFormat("Heading %03d degrees", ((int)(a->player->yaw * RAD2DEG) % 360 + 360) % 360));
        return true;
    }
    if (id == ITEM_SPYGLASS) {
        a->player->zoom = !a->player->zoom;
        return true;
    }
    if (id == ITEM_PLAN) {
        if (hit)
            build_request(a, PASTE_PLAN, place);
        else
            a->panel = PROJECTS;
        return true;
    }
    if (id == ITEM_WAND) {
        a->panel = PROJECTS;
        return true;
    }
    if (it.tool == TK_FOOD) {
        if (!survival_food(id).food) return feedback(a, "That cannot be eaten"), true;
        if (a->survival->food >= SV_MAX_FOOD && a->survival->thirst >= SV_MAX_FOOD) return feedback(a, "Not hungry"), true;
        a->eating = .001f;
        a->eat_item = id;
        return true;
    }
    if (it.tool == TK_POTION) {
        int kind = (id - ITEM_HEAL) / 3, variant = (id - ITEM_HEAL) % 3;
        if (!variant)
            apply_effect(a, kind);
        else {
            Coord q = hit ? place : player_cell(a);
            splash(a, q, kind);
            a->mist = q;
            a->mist_kind = kind;
            a->mist_ticks = variant == 2 ? 80 : 5;
        }
        consume(a);
        feedback(a, item_name(id));
        return true;
    }
    if (it.tool == TK_BOW) return false; /* handled by charging in controls */
    /* Animals: feed them their breeding or taming food; an empty hand gives
     * a tamed pet its sit / follow command. A bucket milks a cow, shears
     * shear a sheep (both need the animal's product timer ready). */
    if (workshop_talk(a)) return true;
    {
        int pet = pet_at(a, 5, NULL);
        if (pet >= 0) {
            Critter *c = a->critters->items + pet;
            const CreatureDef *def = creature_def(c->kind);
            if (id == ITEM_BUCKET && c->kind == CRE_COW) {
                if (workshop_milk(a, c)) consume(a); /* the bucket became milk */
                return true;
            }
            if (id == ITEM_SHEARS && c->kind == CRE_SHEEP) {
                workshop_shear(a, c);
                return true;
            }
            if (id != ITEM_NONE && (id == def->breed_item || id == def->tame_item)) {
                char msg[64];
                bool was_tamed = c->tamed;
                bool eaten = critter_feed(a->critters, c, id, msg, sizeof msg);
                if (eaten && workshop_is_client(a))
                    net_send_feed(a->net, (int)(c - a->critters->items), id); /* the host owns the outcome */
                if (eaten && c->tamed && !was_tamed && a->progress) progress_add(a->progress, STAT_ANIMALS_TAMED, 1);
                if (eaten) consume(a);
                feedback(a, msg);
                return true;
            }
            if (id == ITEM_NONE && c->tamed) {
                critter_toggle_sit(c);
                feedback(a, c->sitting ? "Sits down" : "Follows you");
                return true;
            }
        }
    }
    if (id == ITEM_LEAD || id == ITEM_SADDLE || id == ITEM_BARDING) {
        int i = pet_at(a, 5, NULL);
        if (i < 0)
            feedback(a, "Aim at an animal");
        else if (id == ITEM_LEAD) {
            a->lead = a->lead == i ? -1 : i;
            feedback(a, a->lead < 0 ? "Released" : "Following");
        } else if (id == ITEM_SADDLE) {
            a->ride_pet = i;
            feedback(a, "Saddled  /  V to dismount");
        } else {
            a->critters->items[i].barding = true;
            consume(a);
            feedback(a, "Animal armoured");
        }
        return true;
    }
    if (id == ITEM_ROCKET) {
        a->firework = 2;
        a->spark = a->player->pos;
        consume(a);
        a->note = 22;
        return true;
    }
    if (id == ITEM_ROD || id == ITEM_BUCKET) {
        Coord q;
        if (!liquid(a, &q)) {
            feedback(a, "Aim at water or lava");
            return true;
        }
        BlockId b = sample_at(a, q).id;
        if (id == ITEM_BUCKET) {
            if (write_at(a, q, (Voxel){ 0 })) s->id = b == BLOCK_WATER ? ITEM_WATER : ITEM_LAVA;
        } else if (b == BLOCK_WATER && a->cooldown <= 0) {
            int roll = GetRandomValue(0, 99) + fminf(12, a->data->fishing / 5);
            ItemId loot = roll > 109   ? ITEM_RELIC
                          : roll > 104 ? ITEM_DISC_TWO
                          : roll > 98  ? ITEM_COIN
                          : roll > 85  ? ITEM_TUNA
                          : roll > 50  ? ITEM_CARP
                                       : ITEM_TROUT;
            give(a, loot, 1);
            if (loot == ITEM_TROUT || loot == ITEM_CARP || loot == ITEM_TUNA)
                if (a->progress) progress_add(a->progress, STAT_FISH_CAUGHT, 1);
            if (a->data->fishing < 65535) a->data->fishing++;
            wear(a, s);
            a->cooldown = 2.5f;
        } else
            feedback(a, "Wait for a bite in water");
        return true;
    }
    if (!hit) return false;
    if (id == ITEM_WATER || id == ITEM_LAVA) {
        if (build_single(a, place, (Voxel){ id == ITEM_WATER ? BLOCK_WATER : BLOCK_LAVA, 0 }, false))
            s->id = ITEM_BUCKET;
        return true;
    }
    if (id == ITEM_BRUSH && (v.id == BLOCK_SAND || v.id == BLOCK_GRAVEL || v.id == BLOCK_SILT)) {
        if (build_single(a, p, (Voxel){ 0 }, true)) {
            int r = GetRandomValue(0, 99);
            give(a, r < 3 ? ITEM_RELIC : r < 12 ? ITEM_FOSSIL : r < 14 ? ITEM_DISC : v.id, 1);
            wear(a, s);
        }
        return true;
    }
    if (it.tool == TK_AXE && block_is_log(v.id)) {
        for (int i = BLOCK_STRIPPED_OAK; i <= BLOCK_STRIPPED_ACACIA; i++)
            if (block_info(i).shape == SH_LOG && block_info(i).base == v.id) {
                v.id = i;
                write_at(a, p, v);
                wear(a, s);
                break;
            }
        return true;
    }
    if (it.tool == TK_HOE && (v.id == BLOCK_DIRT || v.id == BLOCK_GRASS)) {
        write_at(a, p, (Voxel){ BLOCK_FARMLAND, 0 });
        wear(a, s);
        return true;
    }
    if (id == ITEM_FLINT) {
        if (build_single(a, place, (Voxel){ BLOCK_CAMPFIRE, 0 }, false)) wear(a, s);
        return true;
    }
    if (id == ITEM_FERTILIZER && block_info(v.id).shape == SH_CROP) {
        v.state = v.state % ST_DATA + 3 * ST_DATA;
        write_at(a, p, v);
        consume(a);
        return true;
    }
    if (it.tool == TK_DYE && block_color(v.id) >= 0) {
        v.id = BLOCK_WOOL_WHITE + (id - ITEM_DYE_WHITE) / 2 * 9 + (v.id - BLOCK_WOOL_WHITE) % 9;
        if (write_at(a, p, v)) consume(a);
        return true;
    }
    if (v.id == BLOCK_FLOWER_POT && block_is_flower(id) && !((v.state) / ST_DATA)) {
        v.state |= ST_DATA;
        if (write_at(a, p, v)) consume(a);
        return true;
    }
    if (id == ITEM_PATTERN && block_info(v.id).shape == SH_BANNER) {
        v.state |= ST_DATA;
        write_at(a, p, v);
        consume(a);
        return true;
    }
    return false;
}
static void mine(Workshop *a, Coord p, Voxel v) {
    Player *pl = a->player;
    ItemStack *s = held(a);
    ItemDef it = item_def(s->id);
    bool suited =
        it.tool == block_info(v.id).tool || (it.tool == TK_HAMMER && block_info(v.id).tool == TK_PICK);
    pl->break_cd = a->data->creative      ? .15f
                   : block_is_flora(v.id) ? .05f
                   : suited               ? .24f / (1 + .2f * it.tier)
                                          : .42f;
    if (survival_level(a->survival, FX_HASTE)) pl->break_cd *= .6f;
    if (survival_level(a->survival, FX_STRENGTH)) pl->break_cd *= .8f;
    if (skill_perk(a->progress, SKILL_MINING, 0)) pl->break_cd *= .85f; /* Prospector */
    hand_anim(a, VHS_SWING);
    if (survival_level(a->survival, FX_WEAKNESS)) pl->break_cd *= 1.6f;
    if (survival_level(a->survival, FX_SLOWNESS)) pl->break_cd *= 1.3f;
    survival_exhaust(a->survival, .005f);
    if (!build_single(a, p, (Voxel){ 0 }, true) || a->data->creative) return;
    ItemDrop drop = block_drop(v.id);
    if (it.tool == TK_PICK && (v.id == BLOCK_IRON_ORE || v.id == BLOCK_COPPER_ORE || v.id == BLOCK_GOLD_ORE ||
                               v.id == BLOCK_TIN_ORE || v.id == BLOCK_SILVER_ORE))
        drop = (ItemDrop){ v.id, 1 };
    if (it.tool == TK_SHEARS && suited) drop = (ItemDrop){ v.id, 1 };
    if (suited && (s->mods & ENCH_SILK)) drop = (ItemDrop){ v.id, 1 };
    if (suited && (s->mods & ENCH_FORTUNE) && GetRandomValue(0, 3) == 0) drop.count *= 2;
    if (skill_perk(a->progress, SKILL_MINING, 1) && GetRandomValue(0, 4) == 0) drop.count *= 2; /* Vein Sense */
    if (suited) {
        if (s->mods & ENCH_EFFICIENCY) pl->break_cd *= .5f;
        else if (s->mods & ENCH_POWER) pl->break_cd *= .7f;
        wear(a, s);
    }
    Vector3 at = relative(a, p);
    at.x += .5f;
    at.y += .5f;
    at.z += .5f;
    if (drop.id) {
        if (workshop_is_client(a))
            net_send_drop_cmd(a->net, &(NetItem){ drop.id, drop.count, 0, 0, 0 }, at);
        else
            drops_spawn(a->drops, at, drop.id, drop.count);
    }
}
static void place_block(Workshop *a, Coord p, Coord dest, Voxel v, bool hit) {
    BlockId b = item_block(held(a)->id);
    if (!b) return;
    Shape shape = block_info(b).shape;
    BlockRayHit h = a->player->target;
    Coord water;
    if ((b == BLOCK_BOAT || b == BLOCK_RAFT) && liquid(a, &water))
        dest = point(water, 0, 1, 0);
    else if (!hit)
        return;
    else if (block_is_replaceable(v.id))
        dest = p;
    BlockId floor = sample_at(a, point(dest, 0, -1, 0)).id;
    if ((b == BLOCK_BOAT || b == BLOCK_RAFT) && !block_has_water(floor)) {
        feedback(a, "Launch on water");
        return;
    }
    if (shape == SH_CART && !block_rail(floor)) {
        feedback(a, "Place on a rail");
        return;
    }
    if (shape == SH_CROP && floor != BLOCK_FARMLAND && !(b == BLOCK_ORCHARD && floor == BLOCK_DIRT)) {
        feedback(a, "Till the soil with a hoe first.");
        return;
    }
    int state = direction(a);
    if (shape == SH_LOG) state = h.px != h.x ? 1 : h.pz != h.z ? 2 : 0;
    float y = player_camera(a->player).position.y + h.distance * sinf(a->player->pitch);
    if ((shape == SH_SLAB || shape == SH_STAIR || shape == SH_HATCH) &&
        (h.py < h.y || (h.py == h.y && y - floorf(y) > .5f)))
        state |= ST_UPPER;
    if (b < BLOCK_STONE_SLAB && shape != SH_LOG) state = 0;
    if (build_single(a, dest, (Voxel){ b, state }, false) &&
        !(skill_perk(a->progress, SKILL_BUILDING, 0) && GetRandomValue(0, 9) == 0)) /* Scaffolder keeps one */
        consume(a);
}
static void controls(Workshop *a) {
    Player *pl = a->player;
    BlockRayHit h = pl->target;
    Coord p = absolute(a, h.x, h.y, h.z), dest = absolute(a, h.px, h.py, h.pz);
    Voxel v = h.hit ? sample_at(a, p) : (Voxel){ 0 };
    a->target = dest;
    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    if (IsKeyPressed(KEY_B)) {
        a->panel = CATALOG;
        a->slot = 0;
        a->searching = false;
        return;
    }
    if (IsKeyPressed(KEY_J)) {
        a->panel = a->panel == JOURNAL ? CLOSED : JOURNAL;
        return;
    }
    if (IsKeyPressed(KEY_N)) {
        a->minimap = !a->minimap;
        return;
    }
    if (IsKeyPressed(KEY_F4)) {
        a->data->creative ^= 1;
        a->grid = false;
        a->mirror = 0;
        a->history.count = 0;
        feedback(a, a->data->creative ? "Creative mode  /  B opens the catalog" : "Survival mode");
    }
    if (IsKeyPressed(KEY_Q)) {
        ItemStack old = *held(a);
        *held(a) = a->data->gear[4];
        a->data->gear[4] = old;
    }
    if (IsKeyPressed(KEY_F8))
        for (int i = 0; i < 9; i++)
            for (int j = 0; j < 3; j++) inventory_swap(a->inv, i + j * 9, i + j * 9 + 9);
    if (IsKeyPressed(KEY_F7) && a->data->creative) a->grid = !a->grid;
    if (IsKeyPressed(KEY_M) && a->data->creative) {
        a->mirror = (a->mirror + 1) % 3;
        a->mirror_origin = player_cell(a);
        feedback(a, a->mirror == 1 ? "Mirror X" : a->mirror ? "Mirror Z" : "Mirror off");
    }
    if (IsKeyPressed(KEY_R)) {
        if (h.hit && !shift && v.id >= BLOCK_STONE_SLAB) {
            v.state = (v.state & ~3) | ((v.state + 1) & 3);
            write_at(a, p, v);
            if (block_info(v.id).shape == SH_DOOR && a->audio) audio_play(a->audio, SFX_DOOR, .7f);
            if (block_info(v.id).shape == SH_DOOR) {
                Coord q = point(p, 0, v.state & ST_UPPER ? -1 : 1, 0);
                Voxel other = sample_at(a, q);
                if (other.id == v.id) {
                    other.state = (other.state & ~3) | (v.state & 3);
                    write_at(a, q, other);
                }
            }
        } else {
            a->face = (a->face + 1) & 3;
            feedback(a, TextFormat("Placement rotation %d degrees", 90 * a->face));
        }
    }
    if (ctrl) {
        if (IsKeyPressed(KEY_Z)) build_request(a, UNDO, dest);
        if (IsKeyPressed(KEY_Y)) build_request(a, REDO, dest);
        if (IsKeyPressed(KEY_C)) build_request(a, COPY_PLAN, dest);
        if (h.hit && IsKeyPressed(KEY_V)) build_request(a, PASTE_PLAN, dest);
    } else if (h.hit) {
        bool wand = held(a)->id == ITEM_WAND && a->data->creative;
        if (IsKeyPressed(KEY_Z) || (wand && IsMouseButtonPressed(0))) {
            a->first = p;
            a->a = true;
            a->replace = v.id;
            feedback(a, "First corner set");
        }
        if (IsKeyPressed(KEY_X) || (wand && IsMouseButtonPressed(1))) {
            a->last = p;
            a->b = true;
            feedback(a, "Second corner set");
        }
        if (wand && !IsKeyPressed(KEY_V)) return;
    }
    bool use = IsKeyPressed(KEY_V) && !ctrl;
    if (use && (a->riding || a->ride_pet >= 0)) {
        if (a->riding && sample_at(a, a->vehicle).state & ST_OPEN) machine_use(a, a->vehicle);
        a->riding = false;
        a->ride_pet = -1;
        return;
    }
    if (IsMouseButtonPressed(2) && h.hit && a->data->creative) workshop_make(a, v.id);
    if (IsMouseButtonDown(0) && pl->break_cd <= 0) {
        if (pl->blocking ? workshop_shield_bash(a) : attack(a, held(a))) return;
        if (h.hit && !pl->blocking) mine(a, p, v);
    }
    /* Bows and crossbows charge while the use button is held and fire on release. */
    if (a->charging) {
        if (!IsMouseButtonDown(1) && !IsKeyDown(KEY_V)) workshop_release_shot(a);
    } else if ((IsMouseButtonPressed(1) || use) && combat_is_ranged(held(a)->id) && !shift) {
        a->charging = true;
        a->charge = 0;
        return;
    }
    if ((use || IsMouseButtonPressed(1)) && item_def(held(a)->id).tool == TK_WAND && !shift) {
        workshop_cast(a);
        return;
    }
    if (use || IsMouseButtonPressed(1)) {
        pl->place_cd = .22f;
        hand_anim(a, VHS_PLACE);
        if (use && h.hit && interact(a, p, v, shift)) return;
        if (use_item(a, p, dest, v, h.hit)) return;
        if (!shift && h.hit && interact(a, p, v, false)) return;
        place_block(a, p, dest, v, h.hit);
    } else if (IsMouseButtonDown(1) && pl->place_cd <= 0 && item_is_block(held(a)->id)) {
        if (shift || (!block_device(v.id) && !block_container(v.id) && block_info(v.id).shelf != CAT_STATION))
            place_block(a, p, dest, v, h.hit);
        pl->place_cd = .22f;
    }
}
bool workshop_eating_step(Workshop *a, bool holding, float dt) {
    if (a->eating <= 0) return false;
    if (held(a)->id != a->eat_item || !holding) {
        a->eating = 0;
        return false;
    }
    a->eating += dt;
    if (a->eating < SV_EAT_SECONDS) return false;
    a->eating = 0;
    if (!survival_eat(a->survival, a->eat_item)) return false;
    consume(a);
    feedback(a, TextFormat("Ate %s", item_name(a->eat_item)));
    if (a->audio) audio_play(a->audio, SFX_EAT, .7f);
    return true;
}

bool workshop_bed(Workshop *a, Coord p) {
    Survival *sv = a->survival;
    if (sv->rules.difficulty != DIFF_PEACEFUL && survival_has(sv, FX_NAUSEA)) return feedback(a, "Too dizzy to sleep");
    survival_set_spawn(sv, p);
    /* Beds only skip the night when it is dark or a storm is raging. */
    if (a->daylight >= .35f && a->weather_kind != WEATHER_STORM) {
        feedback(a, "Spawn point set. Sleep at night to skip to dawn");
        return true;
    }
    a->slept = true;
    if (a->progress) progress_add(a->progress, STAT_NIGHTS_SLEPT, 1);
    return true;
}
void workshop_tick(Workshop *a, const Sky *sky, float dt, bool input) {
    static Panel last_panel = CLOSED;
    a->peer_lerp = fminf(1, a->peer_lerp + dt / .12f); /* blend peers between updates */
    a->daylight = sky_daylight(sky);
    a->clock = fmodf(sky->time01 * 24 + 6, 24);
    a->day = (uint32_t)sky->day_count;
    if (a->critters && a->critters->raids != a->raid_seen) {
        a->raid_seen = a->critters->raids;
        feedback(a, "Raiders are coming to the village");
        if (a->audio) audio_play(a->audio, SFX_RAID, .9f);
    }
    if (a->critters && a->critters->bosses_woken != a->boss_seen) {
        a->boss_seen = a->critters->bosses_woken;
        const Critter *boss = critters_boss(a->critters, a->player->pos, 64);
        feedback(a, TextFormat("The %s awakens", boss ? critter_name(boss) : "guardian"));
        if (a->audio) audio_play(a->audio, SFX_ROAR, 1);
    }
    a->visitor = a->clock >= 16 && a->clock < 21;
    int cycle = (int)(sky_day_index(sky) * 2) % 10;
    if (cycle != a->trade) {
        a->trade = cycle;
        memset(a->demand, 0, sizeof a->demand);
    }
    a->flash -= dt;
    a->firework -= dt;
    a->cooldown -= dt;
    /* Sounds: footsteps while walking on the ground, a splash on entering
     * water, the panel chime when a window opens, doors creaking. */
    if (a->audio) {
        float moving = Vector2Length((Vector2){ a->player->vel.x, a->player->vel.z });
        if (a->player->on_ground && moving > 1) {
            a->step_timer -= dt * moving;
            if (a->step_timer <= 0) {
                a->step_timer = 2.2f;
                audio_block(a->audio, SFX_STEP, .35f, sample_at(a, point(player_cell(a), 0, -1, 0)).id);
            }
        } else {
            a->step_timer = fminf(a->step_timer, .6f);
        }
        if (a->player->in_water && !a->was_in_water) audio_play(a->audio, SFX_SPLASH, .8f);
        a->was_in_water = a->player->in_water;
        if (a->panel != CLOSED && a->panel != last_panel) audio_play(a->audio, SFX_OPEN, .6f);
        last_panel = a->panel;
    }
    /* Statistics: damage taken, deaths, realms set foot in; then announce
     * the next advancement whose goal has been met. */
    if (a->progress) {
        if (a->survival) {
            if (a->survival->health < a->last_health - .05f) {
                progress_add(a->progress, STAT_DAMAGE_TAKEN, (uint64_t)(a->last_health - a->survival->health + .5f));
                if (a->audio) audio_play(a->audio, SFX_HURT, .8f);
            }
            a->last_health = a->survival->health;
            if (a->survival->died && !a->was_dead) progress_add(a->progress, STAT_DEATHS, 1);
            a->was_dead = a->survival->died;
            int realm = realm_at(a->world->origin.y * 16 + (int64_t)floorf(a->player->pos.y));
            if (realm >= 0 && realm < 32) progress_add(a->progress, STAT_REALMS_VISITED, 1u << realm);
        }
        a->adv_timer -= dt;
        if (a->adv_timer <= 0) {
            int adv = progress_next(a->progress);
            if (adv >= 0) {
                a->adv_timer = 1.5f;
                feedback(a, TextFormat("Advancement made: %s", ADVANCEMENTS[adv].name));
                if (a->audio) audio_play(a->audio, SFX_ADVANCE, .8f);
            }
        }
    }
    if (a->firework > 1) a->spark.y += dt * 12;
    /* Chat: T opens a line, Enter submits it, Escape closes it. While a line
     * is open the other controls wait so typed letters do not trigger them.
     * The game (main.c) decides whether the line is a command or chat. */
    if (a->chat_open) {
        workshop_edit_text(a->chat_text, NET_TEXT_MAX);
        if (IsKeyPressed(KEY_ESCAPE)) a->chat_open = false;
        else if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
            a->chat_open = false;
            if (a->chat_text[0]) {
                snprintf(a->last_chat, sizeof a->last_chat, "%s", a->chat_text);
                a->chat_submitted = true;
            }
        }
    } else if (input && !a->panel && IsKeyPressed(KEY_T)) {
        a->chat_open = true;
        a->chat_text[0] = 0;
    } else if (input) {
        controls(a);
    }
    if (a->player->on_ground && Vector3LengthSqr(a->player->vel) > 1) a->event = player_cell(a);
    Player *pl = a->player;
    if (held(a)->id != ITEM_SPYGLASS) pl->zoom = false;
    Survival *sv = a->survival;
    if (a->hit_marker > 0) a->hit_marker -= dt;
    if (a->dodge_cd > 0) a->dodge_cd -= dt;
    if (a->charging) {
        a->charge += dt;
        pl->speed_bonus *= .5f;
        ItemStack *s = held(a);
        if (!combat_is_ranged(s->id) || a->panel)
            a->charging = false;
        else if (a->charge >= combat_charge_time(s->id) * 1.2f)
            a->charge = combat_charge_time(s->id) * 1.2f; /* hold at full draw */
    }
    /* A shield in the off hand blocks while the use button is held. */
    pl->blocking = !a->charging && IsMouseButtonDown(1) && !a->panel &&
                   item_def(a->data->gear[4].id).tool == TK_SHIELD && !combat_is_ranged(held(a)->id) &&
                   !item_is_block(held(a)->id) && item_def(held(a)->id).tool != TK_FOOD;
    if (pl->dodge_time > 0) sv->immune = fmaxf(sv->immune, pl->dodge_time);
    pl->jump_bonus = .3f * survival_level(sv, FX_LEAPING);
    pl->swim = survival_has(sv, FX_WATER_BREATHING);
    pl->speed_bonus = survival_speed_factor(sv) - 1;
    if (skill_perk(a->progress, SKILL_EXPLORATION, 0)) pl->speed_bonus += .15f; /* Strider */
    pl->can_sprint = survival_can_sprint(sv);
    if (pl->jumped) survival_exhaust(sv, pl->sprinting ? .2f : .05f);
    if (a->ride_pet >= 0) {
        Critter *c = a->critters->items + a->ride_pet;
        if (!c->active)
            a->ride_pet = -1;
        else {
            critter_move(a->critters, c, pl->pos);
            c->yaw = pl->yaw;
            pl->speed_bonus += .7f;
        }
    }
    if (a->riding && (!block_vehicle(sample_at(a, a->vehicle).id) || !nearby(player_cell(a), a->vehicle, 3)))
        a->riding = false;
    if (a->lead >= 0) {
        Critter *c = a->critters->items + a->lead;
        if (!c->active)
            a->lead = -1;
        else if (Vector3Distance(c->pos, pl->pos) > 2)
            critter_move(a->critters, c, Vector3MoveTowards(c->pos, pl->pos, dt * 5));
    }
    a->world->night_vision = survival_has(sv, FX_NIGHT_VISION);
    workshop_eating_step(a, IsMouseButtonDown(1) || IsKeyDown(KEY_V), dt);
    a->timer += dt;
    while (a->timer >= .125f) {
        a->timer -= .125f;
        machine_tick(a, a->daylight);
        if (a->mist_ticks > 0 && --a->mist_ticks % 8 == 0) splash(a, a->mist, a->mist_kind);
        if (a->record && a->tick % 2 == 0) {
            static const int song[][16] = { { 1, 8, 13, 16, 8, 13, 18, 16, 6, 13, 16, 20, 13, 11, 8, 6 },
                                            { 4, 7, 11, 14, 16, 19, 16, 11, 2, 6, 9, 14, 11, 9, 7, 2 } };
            tone(song[a->record == ITEM_DISC_TWO][a->beat++ % 16], a->volume * a->music);
            if (a->beat == 128) a->record = 0;
        }
    }
    if (a->note) {
        tone(a->note, a->volume);
        a->note = 0;
    }
}
