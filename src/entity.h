#ifndef WILDLANDS_ENTITY_H
#define WILDLANDS_ENTITY_H

#include <stdbool.h>
#include <stdint.h>

#include "raylib.h"
#include "assets.h"
#include "combat.h"
#include "creatures.h"
#include "npc_record.h"
#include "drops.h"
#include "ecs.h"
#include "pathfind.h"
#include "rig.h"
#include "world.h"

/* Animation states of a creature rig (see CRITTER_STATES in entity.c). */
typedef enum CritterRigState {
    CRIG_IDLE = 0,
    CRIG_WALK,
    CRIG_RUN,
    CRIG_ATTACK, /* one shot, back to idle */
    CRIG_HIT,    /* one shot, back to idle */
    CRIG_DIE     /* one shot, holds the last frame */
} CritterRigState;

#define MAX_CRITTERS 96
#define TARGET_CRITTERS 18   /* wild creatures kept near the player */
/* Population limits near the player by temper. */
#define CAP_PASSIVE 30
#define CAP_NEUTRAL 8
#define CAP_HOSTILE 14
#define CAP_NPCS 16            /* villagers and guards near the player */
#define CREATURE_NPC_FIRST CRE_VILLAGER /* villagers and guards: the NPC kinds */
#define CREATURE_NPC_LAST CRE_GUARD
#define RAID_CHANCE .5f        /* chance of a raid on a village near the player, per night */

/* Effects a weapon can leave on a creature (see combat.h). */
typedef enum CritterAilment { AIL_NONE = 0, AIL_FIRE, AIL_FROST, AIL_VENOM, AIL_VOLT, AIL_COUNT } CritterAilment;

typedef struct Critter {
    Entity entity;        /* entity store slot holding the transform and body */
    Vector3 pos;          /* feet position, copied from the entity transform every tick */
    Vector3 knock;        /* knockback velocity, decays with friction */
    float yaw;
    float target_yaw;
    float timer;
    float speed;
    float phase;
    bool barding;
    float health;         /* hit points, 20 for wildlife, 30 for Hollow stalkers */
    float hurt;           /* seconds of red flash left */
    float stun;           /* seconds before the creature acts again */
    float burn;           /* seconds of burning (damage over time) */
    float poison;         /* seconds of venom (damage over time) */
    float chill;          /* seconds of slowed movement */
    int kind;             /* 0 = white, 1 = pink, 2 = Aether moth, 3 = Hollow stalker */
    bool active;
    RigPlayer player;     /* rig animation (kinds 0 and 1) */
    int next_state;       /* CritterRigState requested by an event, or -1 */
    float dying;          /* seconds of the death animation left; 0 while alive */
    bool tamed;           /* follows the player, never despawns, is saved */
    bool sitting;         /* tamed: stays put until told otherwise */
    bool baby;            /* grows up over CREATURE_GROWTH_SECONDS */
    float growth;         /* 0..1 while a baby */
    float love;           /* seconds of love mode left (breeding) */
    float breed_cd;       /* seconds before breeding is possible again */
    float product;        /* seconds until the next product (eggs) */
    float anger;          /* seconds of anger at the player (neutral retaliation) */
    float flee;           /* seconds of fleeing from the player */
    float fire_flee;      /* seconds of panic away from fire (not saved) */
    float regen;          /* accumulator for tamed health regeneration */
    float hunger;         /* 0..100; passive creatures graze when it is high */
    float grazing;        /* seconds left of a meal of grass */
    float think;          /* seconds until the next (slower) decision */
    float shoot;          /* seconds until the next arrow (archers) */
    float hurt_flash;     /* seconds of the red flash */
    AiPoint path[AI_PATH_MAX]; /* waypoints of the current route */
    int path_count, path_index;
    float path_timer;     /* seconds before the route is recomputed */
    float blocked;        /* seconds spent pushing against an obstacle */
    /* NPCs (villagers and guards): profession and places, in world block
     * coordinates so they survive origin shifts. */
    int profession;
    Coord home, work;
    Vector3 goal;         /* where the mind is heading right now */
    bool raid;            /* a raider: goes for the villagers and leaves at dawn */
    bool loot;            /* defeated with Looting: a chance at extra drops */
    bool boss;            /* a boss: phases, summons, a slam and volleys */
    bool elite;           /* an elite wild hostile: tougher, always drops loot */
    Coord arena;          /* boss: the centre of its arena (world blocks) */
} Critter;


typedef struct Critters {
    Critter items[MAX_CRITTERS]; /* minds and health, one per entity slot */
    Ecs *ecs;
    Mesh body_mesh;
    Mesh head_mesh;
    Material mat_white;
    Material mat_pink;
    Rig rigs[CREATURE_KINDS]; /* skinned model per kind (loaded when the def names one) */
    bool rigged;              /* at least one rig loaded */
    ItemDrops *drops;         /* receives creature drops and products */
    Projectiles *projectiles; /* archers shoot into this */
    bool night;               /* current time of day for spawning rules */
    float spawn_timer;
    uint32_t rng;
    float village_timer;  /* seconds until villages near the player are checked again */
    float raid_timer;     /* seconds until the next raid roll */
    bool raid_rolled;     /* tonight's raid has been decided */
    int raids;            /* number of raids that started (the game reports new ones) */
    int bosses_woken;     /* number of bosses that woke (the game reports new ones) */
} Critters;

/* Applies a hit to a creature: armour unless critical, knockback away from
 * `from`, stun and an ailment. Returns true when the creature dies. */
bool critter_hurt(Critter *c, float damage, bool critical, float knockback, float stun, int ailment,
                  Vector3 from);
/* The same hit with the attacker named: neutral kinds only turn on the
 * player (`player` true), never on creatures that fight them. */
bool critter_hurt_ex(Critter *c, float damage, bool critical, float knockback, float stun, int ailment, Vector3 from,
                     bool player);
/* Creature hit points by kind. */
float critter_max_health(int kind);
/* Contact damage of a creature per hit (elites hit harder). */
float critter_damage(const Critter *c);
const char *critter_name(const Critter *c);
/* Feeds an item to a creature: tames, starts love mode or speeds up a baby.
 * Returns true when the item was consumed; `msg` gets a short description. */
bool critter_feed(Critters *cs, Critter *c, ItemId item, char *msg, size_t msg_size);
/* Tamed creatures sit or stand on command. Returns false for untamed ones. */
bool critter_toggle_sit(Critter *c);
/* Nearest hostile or angry creature within `radius` blocks of pos (contact damage). */
const Critter *critters_threat(const Critters *cs, Vector3 pos, float radius);
/* Creatures to save: tamed ones and tame wildlife near the player. */
int critters_collect(const Critters *cs, Vector3 player, int64_t origin_x, int64_t origin_y, int64_t origin_z,
                     CreatureRecord *out, int max);
/* Restores saved creatures around the player. Returns how many were placed. */
int critters_restore(Critters *cs, const World *w, const CreatureRecord *in, int count, int64_t origin_x,
                     int64_t origin_y, int64_t origin_z);
/* World queries for the entity physics, in the world's local frame. */
EcsWorldOps critters_world_ops(const World *w);
void critters_init(Critters *cs, const Assets *assets, Ecs *ecs);
/* True when no light source (torch, lantern, lava, ...) is within six
 * blocks of the cell: the rule hostile spawns follow. */
bool critters_spot_dark(const World *w, int x, int y, int z);
void critters_shutdown(Critters *cs);
/* Destroys every creature and clears the table (world travel, respawn). */
void critters_clear(Critters *cs);
void critters_spawn_initial(Critters *cs, const World *w, Vector3 center);
/* Places the villagers and guards of the villages near the player that lack
 * them (huts with a market stall get a villager of the stall's trade, a
 * village gets a guard). Returns how many were placed. */
int critters_villages(Critters *cs, const World *w, Vector3 player);
/* Gives an NPC its profession and its home and work places (world blocks). */
void critter_assign(Critter *c, int profession, Coord home, Coord work);
/* Guards near a hurt villager turn on the player. */
void critters_npc_hurt(Critters *cs, const Critter *victim);
/* Names an NPC ("Aldo the farmer"); other creatures by their kind. */
const char *npc_name(const Critter *c, char *buf, size_t size);
/* Nearest creature of a kind in [first_kind, last_kind) within radius. */
Critter *critters_nearest(Critters *cs, Vector3 pos, float radius, int first_kind, int last_kind);
/* Wakes the boss of a warden arena near the player (Hollow realm, arena
 * generated, nobody awake there). Returns the boss, or NULL. */
Critter *critters_bosses(Critters *cs, const World *w, Vector3 player);
/* Places a boss at a position (spawners, tests). */
Critter *critters_spawn_boss(Critters *cs, Vector3 pos, Coord arena, int kind);
/* Nearest awake boss within radius of pos, or NULL. */
const Critter *critters_boss(const Critters *cs, Vector3 pos, float radius);
/* Sends a few Hollow creatures against the village nearest to `center`
 * (night raids). Returns how many raiders were placed. */
int critters_raid(Critters *cs, const World *w, Vector3 center);
/* NPCs to save: villagers and guards near the player. */
int npcs_collect(const Critters *cs, Vector3 player, int64_t origin_x, int64_t origin_y, int64_t origin_z,
                 NpcRecord *out, int max);
/* Restores saved NPCs around the player. Returns how many were placed. */
int npcs_restore(Critters *cs, const World *w, const NpcRecord *in, int count, int64_t origin_x, int64_t origin_y,
                 int64_t origin_z);
/* Places a creature of a kind at an exact position (spawners, tests).
 * Returns the creature, or NULL when the table or the store is full. */
Critter *critters_place(Critters *cs, int kind, Vector3 pos);
/* Moves a creature at once (riding, leading, teleports). */
void critter_move(Critters *cs, Critter *c, Vector3 pos);
int critters_count(const Critters *cs);
/* Mind system: runs inside the entity tick. Context is a CritterContext. */
/* World actions the minds may request: opening a door or breaking a barrier
 * at a local cell. The game applies them to the world. */
typedef void (*AiCellAction)(void *ctx, int x, int y, int z);

typedef struct CritterContext {
    Critters *cs;
    const World *w;
    Vector3 player;
    bool night;        /* night time for spawning rules */
    bool storm;        /* rain or snow: passive kinds seek shelter */
    int budget;        /* routes that may still be computed this tick */
    Vector3 player_head; /* where hostile arrows aim */
    AiCellAction use;  /* opens a door */
    void *use_ctx;
    AiCellAction smash; /* breaks a wooden barrier */
    void *smash_ctx;
    /* A boss slam: hurts the player when within radius blocks of (x,y,z). */
    void (*smite)(void *ctx, float x, float y, float z, float radius, float damage);
    void *smite_ctx;
    float clock;        /* local time in hours, 0..24 */
} CritterContext;
void critters_tick(void *ctx, float dt);
/* Advances the animations by dt and draws every creature at its interpolated
 * position: rigged kinds near the camera, distance cards far away, box
 * placeholders for the others. */
void critters_render(Critters *cs, Camera3D camera, float dt);

#endif
