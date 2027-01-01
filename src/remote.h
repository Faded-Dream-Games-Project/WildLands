#ifndef WILDLANDS_REMOTE_H
#define WILDLANDS_REMOTE_H

/*
 * LAN entity replication glue: the host owns creatures, item drops and
 * projectiles. remote_snapshot() turns the host's tables into a wire
 * snapshot (net.c encodes it); remote_apply() reconciles a client's tables
 * with a snapshot and remote_blend() smooths the client's copies towards
 * the snapshot targets between updates. Positions cross the wire as
 * absolute world blocks; the tables keep local (origin-relative) positions.
 */

#include "combat.h"
#include "drops.h"
#include "entity.h"
#include "net.h"

typedef struct RemoteBlend {
    /* Critters: where the snapshot says each slot is heading. */
    Vector3 at[MAX_CRITTERS];
    float yaw[MAX_CRITTERS], speed[MAX_CRITTERS];
    int kind[MAX_CRITTERS]; /* -1: the slot was empty last snapshot */
    /* Drops: identity per slot, so a reused slot teleports instead of sliding. */
    unsigned drop_item[MAX_ITEM_DROPS];
    bool drop_seen[MAX_ITEM_DROPS];
    Vector3 drop_at[MAX_ITEM_DROPS];
    /* Projectiles: positions move fast; they are blended harder. */
    bool shot_seen[MAX_PROJECTILES];
    Vector3 shot_at[MAX_PROJECTILES];
    /* Client: seconds until this drop may be requested again (round trips). */
    float pickup_wait[MAX_ITEM_DROPS];
} RemoteBlend;

void remote_blend_init(RemoteBlend *rb);

/* Host: fill the wire arrays from the tables (nearest slots first is not
 * attempted; active entries are copied in slot order up to the caps).
 * ox/oy/oz is the world origin chunks are relative to. Returns nothing; the
 * counts come back through the out parameters. */
void remote_snapshot(const Critters *cs, const ItemDrops *drops, const Projectiles *shots, int64_t ox, int64_t oy,
                     int64_t oz, NetCritter *out_c, int *n_c, NetDrop *out_d, int *n_d, NetShot *out_s, int *n_s);

/* Client: make the tables match the snapshot. Slots that vanished on the
 * host are released; slots whose kind or item changed teleport. */
void remote_apply(Critters *cs, ItemDrops *drops, Projectiles *shots, RemoteBlend *rb, const NetCritter *nc, int n_c,
                  const NetDrop *nd, int n_d, const NetShot *ns, int n_s, int64_t ox, int64_t oy, int64_t oz);

/* Client: per-frame smoothing towards the snapshot targets, timer upkeep
 * (hurt, burning, dying) and rig states from the snapshot speed. */
void remote_blend(Critters *cs, ItemDrops *drops, Projectiles *shots, RemoteBlend *rb, float dt);

/* Client: request drops within pickup range of the player (rate-limited per
 * drop while the round trip is in flight). */
void remote_request_pickups(ItemDrops *drops, Vector3 player, RemoteBlend *rb, Net *net, float dt);

#endif
