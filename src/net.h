#ifndef WILDLANDS_NET_H
#define WILDLANDS_NET_H

#include <stdbool.h>
#include <stdint.h>

#include "raylib.h" /* Vector3 only */

/*
 * LAN multiplayer over TCP: a host accepts clients (thread per client),
 * everyone exchanges small binary messages, and the game loop drains
 * events from a thread-safe queue. The host is the authority for block
 * edits: it applies and rebroadcasts them. POSIX sockets; no library.
 */

#define NET_PROTOCOL 1u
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
    NET_BYE
} NetKind;

typedef struct NetPeer {
    int id; /* 0 = host, 1.. = clients */
    char name[NET_NAME_MAX];
    Vector3 pos;
    float yaw, pitch;
    double seen; /* host clock of the last position received */
} NetPeer;

typedef struct NetEvent {
    NetKind kind;
    int from;      /* sender id */
    uint32_t seed; /* WELCOME */
    int64_t origin_x, origin_y, origin_z;
    float time01;
    int your_id;
    int x, y, z; /* EDIT */
    unsigned id, state;
    Vector3 pos; /* POS */
    float yaw, pitch;
    char text[NET_TEXT_MAX]; /* CHAT, REFUSED */
    NetPeer peers[NET_MAX_CLIENTS + 1];
    int peer_count; /* PEERS */
} NetEvent;

typedef struct Net Net;

/* Starts a host on ip:port (port 0 picks a free one). NULL on failure. */
Net *net_host(const char *ip, int port);
/* Connects to a host and sends HELLO; the WELCOME or REFUSED arrives as an
 * event. NULL when the connection fails at once. */
Net *net_join(const char *ip, int port, const char *name);
/* Host: answers a HELLO (event with kind NET_HELLO and `from`) with the
 * world's seed, origin chunk and time of day; the client's id is `from`. */
bool net_welcome(Net *n, int client_id, uint32_t seed, int64_t origin_x, int64_t origin_y, int64_t origin_z,
                 float time01);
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
#endif
