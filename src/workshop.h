#ifndef WILDLANDS_WORKSHOP_H
#define WILDLANDS_WORKSHOP_H
#include <math.h>
#include "player.h"
#include "combat.h"
#include "entity.h"
#include "survival.h"
#include "drops.h"
#include "sky.h"
#include "mesher.h"
#include "progress.h"
#include "enchant.h"
#include "audio.h"
#include "net.h"
#include "quest.h"

typedef enum Panel { CLOSED, CATALOG, PROJECTS, EQUIPMENT, STORAGE, TRADE, WRITING, SURVEY, JOURNAL, ENCHANT,
                       QUEST, SKILLS } Panel;
typedef enum BuildOp { COPY_PLAN, PASTE_PLAN, FILL, REPLACE, UNDO, REDO } BuildOp;
typedef struct Change {
    Coord at;
    Voxel old, next;
} Change;
typedef struct History {
    Change entries[PLAN_VOLUME * 2];
    int count;
    bool reversed;
} History;
typedef struct Formula {
    ItemId output, material[3];
    int count, amount[3];
    BlockId station;
    bool fuel;
} Formula;
typedef struct Workshop {
    World *world;
    Player *player;
    Inventory *inv;
    WorkshopData *data;
    Survival *survival;
    Critters *critters;
    ItemDrops *drops;
    Projectiles *projectiles;
    struct ViewModel *view;                 /* first-person hand (optional): swings and placements */
    CombatTarget targets[MAX_CRITTERS * 2 + 1]; /* arrow targets of the current tick (creatures, then the player) */
    ProjectileHit hits[8];
    ProjectileContext shots;                /* context of the projectile system */
    Panel panel;
    Coord first, last, target, vehicle, event, mirror_origin;
    bool a, b, grid, searching, riding, using_bag, remote;
    int plan, mirror, replace, face, page, category, selected, slot, box, other, trade, merchant, ride_pet,
        lead;
    int tick, demand[4][8], note, eat_item;
    int offers[3];       /* enchantment bits offered by the altar for offer_item */
    ItemId offer_item;
    Net *net;            /* LAN session (optional) */
    NetPeer peers[NET_MAX_CLIENTS + 1]; /* other players, world coordinates */
    NetPeer peers_prev[NET_MAX_CLIENTS + 1]; /* where they were last update, for blending */
    float peer_lerp;                       /* 0..1 blend from prev to peers */
    int peer_count;
    bool chat_open;                /* a chat line is being typed */
    char chat_text[NET_TEXT_MAX];
    char last_chat[NET_TEXT_MAX];  /* the submitted line, handled by the game */
    bool chat_submitted;
    Camera3D last_camera; /* for nametags drawn after the 3D pass */
    Audio *audio;        /* sounds (optional: tests run without one) */
    float step_timer;    /* seconds until the next footstep */
    bool was_in_water;
    bool applying_remote; /* a LAN edit is being applied: do not echo it */
    bool minimap;        /* N toggles the corner map */
    float map_timer;     /* seconds until the map refreshes */
    Texture2D map;       /* 32x32 block colours around the player */
    Progress *progress; /* statistics and advancements (optional) */
    float adv_timer;    /* seconds before the next advancement is announced */
    float last_health;  /* health seen last tick (damage statistics) */
    bool was_dead;
    int raid_seen;      /* raids reported so far (critters.raids when last checked) */
    int boss_seen;      /* bosses reported so far (critters.bosses_woken) */
    int mist_kind, mist_ticks, record, beat;
    Coord mist;
    float daylight, clock, damage_time, music, volume;
    uint32_t day;            /* whole days elapsed: errands roll anew each one */
    bool visitor;
    char search[48], text[LABEL_LEN], message[160];
    float timer, flash, cooldown, firework, eating;
    bool slept;         /* set when a bed was used at night; the game advances the clock */
    uint8_t quest_giver; /* who we are talking errands with: 0-2 trades, 3 the guard, 255 none */
    Quest quest_offer_now; /* the errand on the table while a panel shows it */
    bool charging;      /* drawing a bow or crossbow */
    float charge;       /* seconds held */
    float hit_marker;   /* seconds the hit marker stays on the crosshair */
    float dodge_cd;     /* seconds before the next dodge */
    int weather_kind;   /* current WeatherKind, refreshed by the game */
    Vector3 spark;
    History history;
} Workshop;
static inline Coord point(Coord o, int x, int y, int z) {
    return (Coord){ o.x + x, o.y + y, o.z + z };
}
static inline Coord absolute(const Workshop *a, int x, int y, int z) {
    Coord o = a->world->origin;
    return (Coord){ o.x * 16 + x, o.y * 16 + y, o.z * 16 + z };
}
static inline Vector3 relative(const Workshop *a, Coord p) {
    Coord o = a->world->origin;
    return (Vector3){ p.x - o.x * 16, p.y - o.y * 16, p.z - o.z * 16 };
}
static inline Voxel sample_at(const Workshop *a, Coord p) {
    Voxel v = { 0 };
    v.id = world_get(a->world, p.x, p.y, p.z, &v.state);
    return v;
}
static inline bool resident(const Workshop *a, Coord p) {
    Chunk *c = world_chunk(a->world, chunk_of(p.x, p.y, p.z));
    return c && !c->generating;
}
static inline bool write_at(Workshop *a, Coord p, Voxel v) {
    return world_edit(a->world, (BlockEdit){ p.x, p.y, p.z, v.id, v.state });
}
static inline ItemStack *held(Workshop *a) {
    return &a->inv->slots[a->player->hotbar_index];
}
static inline Coord ahead(Coord p, int dir) {
    const int dx[] = { 0, 1, 0, -1 }, dz[] = { -1, 0, 1, 0 };
    return point(p, dx[dir & 3], 0, dz[dir & 3]);
}
void workshop_init(Workshop *a, World *w, Player *p, Inventory *inv, WorkshopData *data, Survival *survival,
                   Critters *critters, ItemDrops *drops, Projectiles *projectiles);
/* Arrow handling around the entity tick: prepare the creature targets before
 * it (the tick runs the projectile system with &a->shots) and apply the hits
 * to the creatures after it. */
void workshop_prepare_projectiles(Workshop *a);
void workshop_apply_projectiles(Workshop *a);
/* Connects a LAN session so block edits travel and other players draw. */
/* Text entry shared by the search box, signs and chat (adds typed characters,
 * Backspace removes one). Returns true when the text changed. */
bool workshop_edit_text(char *str, int max);
void workshop_set_net(Workshop *a, Net *net);
/* Records a peer's new position (from POS or PEERS) keeping the previous one
 * for interpolation, and adds unknown peers. */
void workshop_peer_moved(Workshop *a, int id, Vector3 pos, float yaw, float pitch, const char *name);
void workshop_peer_gone(Workshop *a, int id);
/* The blended render position/yaw of a remote player. */
Vector3 workshop_peer_render_pos(const Workshop *a, const NetPeer *peer, float *yaw);
/* Host: apply a client's melee strike to the host-owned creature table.
 * Returns true when the creature died. */
bool workshop_remote_strike(Workshop *a, int slot, float damage, bool critical, float knockback, float stun,
                            unsigned ailment);
/* Death: copy as many non-empty stacks as fit from the equipment (most
 * valuable first) and the inventory into a gravestone's store, clearing the
 * slots that were taken. Returns how many stacks were buried; whatever
 * remains in inv/gear is the caller's to drop. */
int workshop_bury(Store *grave, Inventory *inv, ItemStack gear[EQUIP_SLOTS]);
/* A bucket on an adult cow: the held bucket becomes milk when the cow is
 * ready (its product timer). Shears on an adult sheep: wool for the
 * inventory (overflow drops) and the fleece regrows. Both return false with
 * a feedback message when the animal is not ready. */
bool workshop_milk(Workshop *a, Critter *c);
bool workshop_shear(Workshop *a, Critter *c);
/* Client: send our combat math for a creature the host owns (the local copy
 * is only flashed, never wounded). Returns true when the command was sent. */
bool workshop_strike_as_client(Workshop *a, Critter *c, float damage, bool critical, float knockback, float stun,
                               int mods);
/* True while this workshop plays as a network client (the host owns entities). */
bool workshop_is_client(const Workshop *a);
/* Connects the audio system for sound effects. */
void workshop_set_audio(Workshop *a, Audio *audio);
/* Connects the progression (statistics and advancements) of the world. */
void workshop_set_progress(Workshop *a, Progress *progress);
/* Connects the first-person hand so swings and placements animate it. */
void workshop_set_viewmodel(Workshop *a, struct ViewModel *view);
/* Fires a charged shot from the held ranged weapon; returns false without an arrow. */
bool workshop_release_shot(Workshop *a);
/* Casts the held wand: a bolt of its element that costs mana. */
bool workshop_cast(Workshop *a);
/* Enchanting at the altar: opens the offer panel for the held item. */
void workshop_enchant_open(Workshop *a);
/* Applies offer k (0..2) to the held item, paying azurite. */
bool workshop_enchant_apply(Workshop *a, int k);
/* Clears every enchantment from the held item. */
bool workshop_disenchant(Workshop *a);
/* The player defeated a creature (hunter statistics). */
/* The catalog's encyclopedia list (see workshop.c). */
int workshop_catalog_list(Workshop *a, ItemId *list, int max);
void workshop_defeated(Workshop *a, const Critter *c);
/* The player struck a villager or guard: standing with the villages drops
 * and nearby guards turn on the player. */
void workshop_npc_struck(Workshop *a, Critter *c);
/* Village errands: accept the errand shown in the trade or guard panel,
 * and hand a finished one in by talking to its giver again. Returns true
 * when a quest was completed (the reward line is the feedback). */
bool workshop_quest_accept(Workshop *a);
bool workshop_quest_turn_in(Workshop *a, const Critter *npc);
/* Talks to the NPC under the crosshair (villagers trade, guards answer).
 * Returns false when no NPC is aimed at. */
bool workshop_talk(Workshop *a);
/* Shield bash on the left click while blocking. */
bool workshop_shield_bash(Workshop *a);
bool feedback(Workshop *a, const char *msg);
int store_at(Workshop *a, Coord p, BlockId b, bool create);
int store_slots(BlockId b);
bool store_empty(Workshop *a, Coord p, BlockId b);
bool build_request(Workshop *a, BuildOp op, Coord location);
bool build_single(Workshop *a, Coord p, Voxel next, bool breaking);
static inline Coord player_cell(Workshop *a) {
    Vector3 v = a->player->pos;
    return absolute(a, floorf(v.x), floorf(v.y), floorf(v.z));
}
static inline int direction(Workshop *a) {
    return ((int)roundf(a->player->yaw / (PI * .5f)) + a->face) & 3;
}
static inline bool nearby(Coord p, Coord q, int r) {
    return llabs(p.x - q.x) <= r && llabs(p.y - q.y) <= r && llabs(p.z - q.z) <= r;
}
void machine_tick(Workshop *a, float sunlight);
void machine_use(Workshop *a, Coord p);
int signal_at(Workshop *a, Coord p);
Formula formula(ItemId id);
bool workshop_make(Workshop *a, ItemId id);
bool near_station(Workshop *a, BlockId b);
int market_price(Workshop *a, int i);
ItemId market_item(Workshop *a, int i);
void market_trade(Workshop *a, int i, bool buy);
void workshop_tick(Workshop *a, const Sky *sky, float dt, bool input);
void workshop_ui(Workshop *a, const Assets *assets);
void workshop_scene(Workshop *a, const Assets *assets, Camera3D camera);
void workshop_hud(Workshop *a);
/* Armour: damage reduction (0..1), thermal insulation (0..0.6) and wear. */
float workshop_protection(Workshop *a);
float workshop_insulation(Workshop *a);
void workshop_wear_gear(Workshop *a, float dt);
/* Advances eating while the use input is held; true on the tick the food is eaten. */
bool workshop_eating_step(Workshop *a, bool holding, float dt);
/* Sleep in the targeted bed at night or bind it as the spawn point. */
bool workshop_bed(Workshop *a, Coord p);
void workshop_shutdown(void);
#endif
