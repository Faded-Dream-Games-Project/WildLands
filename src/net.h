#ifndef WILDLANDS_NET_H
#define WILDLANDS_NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "raylib.h" /* Vector3 only */

/*
 * LAN multiplayer over TCP: a host accepts clients (thread per client),
 * everyone exchanges small binary messages, and the game loop drains
 * events from a thread-safe queue. The host is the authority for block
 * edits: it applies and rebroadcasts them. POSIX sockets; no library.
 */

#define NET_PROTOCOL 1u
#define NET_WELCOME_SEASONS 1u /* the host's world uses seasonal terrain */

/* Entity replication (S2): the host owns creatures, drops and projectiles and
 * streams snapshots; clients send commands and receive grants and damage. */
#define NET_MAX_STATE_CRITTERS 64
#define NET_MAX_STATE_DROPS 48
#define NET_MAX_STATE_SHOTS 24
#define NET_INV_SLOTS 36
#define NET_CRIT_TAMED 1u
#define NET_CRIT_BABY 2u
#define NET_CRIT_SITTING 4u
#define NET_CRIT_ELITE 8u
#define NET_CRIT_BARDING 16u
#define NET_CRIT_DYING 32u
#define NET_CRIT_HURT 64u
#define NET_CRIT_BURN 128u
#define NET_CRIT_POISON 256u
#define NET_MAX_CLIENTS 8
#define NET_NAME_MAX 16
#define NET_TEXT_MAX 96

typedef enum NetKind {
    NET_HELLO = 1, /* client -> host: protocol, name */
    NET_WELCOME,   /* host -> client: protocol, seed, origin, time, id */
    NET_REFUSED,   /* host -> client: reason */
    NET_POS,       /* any -> host: position and look */
    NET_EDIT,      /* client -> host -> all: a block change in world coordinates */
    NET_CHAT,      /* any -> all: text */
    NET_PEERS,     /* host -> all: everyone's position */
    NET_PING,      /* any -> any */
    NET_PONG,
    NET_BYE,
    /* Entity replication. */
    NET_STATE = 11, /* host -> clients: creature/drop/projectile snapshot */
    NET_STRIKE,     /* client -> host: melee against a creature */
    NET_ACK,        /* host -> client: the result of a strike */
    NET_FIRE,       /* client -> host: spawn a projectile */
    NET_PICKUP,     /* client -> host: request a drop */
    NET_GRANT,      /* host -> client: an item enters your inventory */
    NET_DAMAGE,     /* host -> client: a creature wounded you */
    NET_FEED,       /* client -> host: feed a creature */
    NET_INV,        /* host -> client: your inventory; client -> host: a sync */
    NET_DROP_CMD,   /* client -> host: drop an item into the world */
    NET_NOTICE,     /* host -> clients: a system message */
    NET_WORLD,      /* host -> clients: time of day and weather */
    NET_TELEPORT    /* host -> client: move your player here */
} NetKind;

typedef struct NetPeer {
    int id; /* 0 = host, 1.. = clients */
    char name[NET_NAME_MAX];
    Vector3 pos;
    float yaw, pitch;
    double seen; /* host clock of the last position received */
} NetPeer;

/* One creature in a state snapshot (positions are absolute world blocks). */
typedef struct NetCritter {
    int slot, kind;
    unsigned flags; /* NET_CRIT_* */
    int profession; /* villagers and guards */
    float health;
    Vector3 pos;
    float yaw, speed;
} NetCritter;

typedef struct NetDrop {
    int slot;
    unsigned item;
    int count, wear, mods, tag;
    Vector3 pos;
} NetDrop;

typedef struct NetShot {
    int slot, kind; /* kind: ArrowType */
    Vector3 pos;
} NetShot;

/* One inventory stack, also used for single granted items. */
typedef struct NetItem {
    unsigned id;
    int count, wear, mods, tag;
} NetItem;

typedef struct NetEvent {
    NetKind kind;
    int from;      /* sender id */
    uint32_t seed; /* WELCOME */
    int64_t origin_x, origin_y, origin_z;
    float time01;
    int your_id;
    int x, y, z; /* EDIT */
    unsigned id, state;
    Vector3 pos; /* POS, FIRE: origin */
    Vector3 dir; /* FIRE */
    float yaw, pitch;
    unsigned flags; /* WELCOME: NET_WELCOME_* bits */
    char text[NET_TEXT_MAX]; /* CHAT, REFUSED, NOTICE, DAMAGE cause */
    char version_buf[24];     /* HELLO: the sender's game version */
    NetPeer peers[NET_MAX_CLIENTS + 1];
    int peer_count; /* PEERS */
    /* Entity replication. */
    NetCritter critters[NET_MAX_STATE_CRITTERS];
    int critter_count; /* STATE */
    NetDrop drops[NET_MAX_STATE_DROPS];
    int drop_count; /* STATE */
    NetShot shots[NET_MAX_STATE_SHOTS];
    int shot_count; /* STATE */
    int slot;              /* STRIKE, ACK, PICKUP, FEED */
    float damage;          /* STRIKE, ACK, DAMAGE */
    float knockback, stun; /* STRIKE */
    unsigned ailment;      /* STRIKE: AIL_* */
    bool critical;         /* STRIKE, ACK */
    bool died;             /* ACK */
    int damage_type;       /* DAMAGE: DMG_* */
    int weather;           /* WORLD: WeatherKind */
    NetItem items[NET_INV_SLOTS];
    int item_count; /* GRANT (1), DROP_CMD (1), INV */
} NetEvent;

typedef struct Net Net;

/* Starts a host on ip:port (port 0 picks a free one). NULL on failure. */
Net *net_host(const char *ip, int port);
/* Connects to a host and sends HELLO (protocol and game version); the
 * WELCOME or REFUSED arrives as an event. NULL when the connection fails
 * at once. A version mismatch is refused with the reason "version". */
Net *net_join(const char *ip, int port, const char *name, const char *game_version);
/* Host: answers a HELLO (event with kind NET_HELLO and `from`) with the
 * world's seed, origin chunk and time of day; the client's id is `from`. */
bool net_welcome(Net *n, int client_id, uint32_t seed, int64_t origin_x, int64_t origin_y, int64_t origin_z,
                 float time01, unsigned flags);
/* Sends BYE, stops the threads and frees the network. */
void net_close(Net *n);
int net_port(const Net *n);
bool net_is_host(const Net *n);
int net_clients(Net *n); /* takes a mutable session: it locks it */
/* Our id in the session: 0 for the host, 1.. for clients once welcomed. */
int net_id(const Net *n);
/* Name a client announced (host side); "Player" when none. */
const char *net_client_name(Net *n, int id);
/* Sends; false when not connected or the buffer is full. */
bool net_send_pos(Net *n, Vector3 pos, float yaw, float pitch);
bool net_send_edit(Net *n, int x, int y, int z, unsigned id, unsigned state);
bool net_send_chat(Net *n, const char *text);
bool net_broadcast_chat(Net *n, const char *text); /* host: to every client */
/* Host only: tells every client about a block the host changed. */
bool net_broadcast_edit(Net *n, int x, int y, int z, unsigned id, unsigned state);
/* Host only: everyone's positions (host first, id 0). */
bool net_send_peers(Net *n, const NetPeer *peers, int count);
/* Drains one event into out. Returns 1 when there was one. */
int net_poll(Net *n, NetEvent *out);

/* --- entity replication --------------------------------------------------- */

/* Host: stream a snapshot of the world's entities to every client. */
bool net_send_state(Net *n, const NetCritter *critters, int critter_count, const NetDrop *drops, int drop_count,
                    const NetShot *shots, int shot_count);
/* Client: ask the host to apply a melee hit its own combat math produced. */
bool net_send_strike(Net *n, int slot, float damage, bool critical, float knockback, float stun, unsigned ailment);
/* Host: tell the striking client what happened. */
bool net_send_ack(Net *n, int client_id, int slot, float damage, bool critical, bool died);
/* Client: the host owns projectiles; ask it to spawn this one. */
bool net_send_fire(Net *n, Vector3 from, Vector3 dir, int kind, float speed, float damage);
bool net_send_pickup(Net *n, int slot);
/* Host: an item enters a client's inventory (a granted pickup). */
bool net_send_grant(Net *n, int client_id, const NetItem *item);
/* Host: a creature wounded a client (amount after the host's scaling). */
bool net_send_damage(Net *n, int client_id, float amount, int damage_type, const char *cause);
bool net_send_feed(Net *n, int slot, unsigned item);
/* Host: replace a client's inventory (the joining kit); client: sync changes. */
bool net_send_inventory(Net *n, int client_id, const NetItem *items, int count);
bool net_send_inventory_up(Net *n, const NetItem *items, int count);
/* Client: drop an item into the world at the player's feet. */
bool net_send_drop_cmd(Net *n, const NetItem *item, Vector3 at);
/* Host: a system message ("Raiders are coming..."). */
bool net_send_notice(Net *n, const char *text);
/* Host: the world's clock and weather, so /time and /weather reach everyone. */
bool net_send_world(Net *n, float time01, int weather);
/* Host: tell one client's player to move (a /tp command). */
bool net_send_teleport(Net *n, int client_id, Vector3 pos);
/* Host: a system message for one client. */
bool net_send_notice_to(Net *n, int client_id, const char *text);
/* Host: disconnect a client, telling it why. */
bool net_kick(Net *n, int client_id, const char *reason);
/* Host: ban a client's address (refused on reconnect) and disconnect it.
 * Banned addresses are also refused while connecting. */
bool net_ban_client(Net *n, int client_id);
bool net_ban_ip(Net *n, const char *ip);
/* Host: the address a client connected from. */
bool net_client_ip(Net *n, int client_id, char *out, size_t size);
/* The game version a client announced (host side); "" before HELLO. */
const char *net_client_version(Net *n, int client_id);
/* Host: refuse clients whose announced game version differs (empty = accept
 * all, which older clients without a version rely on). */
void net_expect_version(Net *n, const char *game_version);

/* --- LAN discovery (UDP broadcast on a fixed port) ------------------------ */

#define NET_DISCOVERY_PORT 31920u
#define NET_JOIN_MAX 8
#define NET_GAME_NAME_MAX 32

/* One game found on the network. */
typedef struct NetGame {
    char ip[48];
    int port; /* the host's TCP port */
    char name[NET_GAME_NAME_MAX];
    int players; /* host + clients at discovery time */
} NetGame;

/* Host side: while on, answers discovery probes with this session's port,
 * player count and world name. Stop it before closing the session. Only one
 * announcement per process. */
bool net_discovery_announce(bool start, Net *host, const char *world_name);

/* Client side: start/stop a background scan of the LAN. The scan refreshes
 * its list about twice a second (it also probes 127.0.0.1, so a host on the
 * same machine is found). Only one scan per process at a time. */
bool net_discover_start(void);
void net_discover_stop(void);
/* Copies the current scan result into out (up to max); returns the count. */
int net_discover_list(NetGame *out, int max);
#endif
