#define _POSIX_C_SOURCE 200809L /* clock_gettime and friends under -std=c99 */

#include "net.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define NET_QUEUE 256
#define NET_MSG_MAX 512

typedef struct Client {
    int fd, id;
    bool used;
    pthread_t thread;
} Client;

struct Net {
    bool host;
    int listen_fd;
    int fd; /* client: the connection to the host */
    int id; /* client: our id from WELCOME, 0 for the host */
    pthread_t accept_thread, recv_thread;
    volatile bool stopping;
    Client clients[NET_MAX_CLIENTS];
    char names[NET_MAX_CLIENTS + 1][NET_NAME_MAX]; /* host: client names from HELLO */
    pthread_mutex_t lock;
    NetEvent queue[NET_QUEUE];
    int head, count;
};

static void push(Net *n, const NetEvent *e) {
    pthread_mutex_lock(&n->lock);
    if (n->count < NET_QUEUE) n->queue[(n->head + n->count++) % NET_QUEUE] = *e;
    pthread_mutex_unlock(&n->lock);
}

static void push_text(Net *n, NetKind kind, int from, const char *text) {
    NetEvent e = { 0 };
    e.kind = kind, e.from = from;
    snprintf(e.text, sizeof e.text, "%s", text);
    push(n, &e);
}

/* --- wire helpers: little-endian, length-prefixed ------------------------ */
static bool write_all(int fd, const void *data, size_t size) {
    const unsigned char *p = data;
    while (size) {
        ssize_t w = send(fd, p, size, MSG_NOSIGNAL);
        if (w <= 0) return false;
        p += w, size -= (size_t)w;
    }
    return true;
}

static bool read_all(int fd, void *data, size_t size) {
    unsigned char *p = data;
    while (size) {
        ssize_t r = recv(fd, p, size, 0);
        if (r <= 0) return false;
        p += r, size -= (size_t)r;
    }
    return true;
}

static void put_u8(unsigned char **p, unsigned v) { *(*p)++ = (unsigned char)v; }
static void put_u16(unsigned char **p, unsigned v) {
    *(*p)++ = (unsigned char)v;
    *(*p)++ = (unsigned char)(v >> 8);
}
static void put_u32(unsigned char **p, uint32_t v) {
    for (int i = 0; i < 4; i++) *(*p)++ = (unsigned char)(v >> (8 * i));
}
static void put_i32(unsigned char **p, int32_t v) { put_u32(p, (uint32_t)v); }
static void put_i64(unsigned char **p, int64_t v) {
    for (int i = 0; i < 8; i++) *(*p)++ = (unsigned char)((uint64_t)v >> (8 * i));
}
static void put_f32(unsigned char **p, float v) {
    uint32_t bits;
    memcpy(&bits, &v, 4);
    put_u32(p, bits);
}
static unsigned get_u8(const unsigned char **p) { return *(*p)++; }
static unsigned get_u16(const unsigned char **p) {
    unsigned v = *(*p)++;
    return v | (unsigned)(*(*p)++) << 8;
}
static uint32_t get_u32(const unsigned char **p) {
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) v |= (uint32_t)(*(*p)++) << (8 * i);
    return v;
}
static int32_t get_i32(const unsigned char **p) { return (int32_t)get_u32(p); }
static int64_t get_i64(const unsigned char **p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; i++) v |= (uint64_t)(*(*p)++) << (8 * i);
    return (int64_t)v;
}
static float get_f32(const unsigned char **p) {
    uint32_t bits = get_u32(p);
    float v;
    memcpy(&v, &bits, 4);
    return v;
}

static bool send_msg(int fd, NetKind kind, const unsigned char *body, int len) {
    unsigned char frame[NET_MSG_MAX + 5];
    if (len > NET_MSG_MAX) return false;
    unsigned char *p = frame;
    put_u32(&p, (uint32_t)len + 1);
    put_u8(&p, (unsigned)kind);
    if (len) memcpy(p, body, (size_t)len);
    return write_all(fd, frame, (size_t)len + 5);
}

static bool send_simple(int fd, NetKind kind) { return send_msg(fd, kind, NULL, 0); }

/* A refusal carries a length-prefixed reason. */
static bool send_refusal(int fd, const char *reason) {
    unsigned char body[NET_TEXT_MAX + 1];
    size_t len = strlen(reason);
    if (len >= NET_TEXT_MAX) len = NET_TEXT_MAX - 1;
    body[0] = (unsigned char)len;
    memcpy(body + 1, reason, len);
    return send_msg(fd, NET_REFUSED, body, (int)len + 1);
}

/* --- host side ----------------------------------------------------------- */
static void broadcast(Net *n, NetKind kind, const unsigned char *body, int len, int except) {
    pthread_mutex_lock(&n->lock);
    for (int i = 0; i < NET_MAX_CLIENTS; i++)
        if (n->clients[i].used && n->clients[i].id != except) send_msg(n->clients[i].fd, kind, body, len);
    pthread_mutex_unlock(&n->lock);
}

/* Parses a message body into an event; returns false when malformed. */
static bool decode(NetEvent *e, NetKind kind, const unsigned char *body, int len) {
    const unsigned char *p = body, *end = body + len;
    memset(e, 0, sizeof *e);
    e->kind = kind;
    switch (kind) {
    case NET_HELLO: {
        if (end - p < 5) return false;
        e->id = (int)get_u32(&p); /* protocol */
        int name = (int)get_u8(&p);
        if (name >= NET_NAME_MAX || end - p < name) return false;
        memcpy(e->text, p, (size_t)name);
        e->text[name] = 0;
        return true;
    }
    case NET_WELCOME: {
        if (end - p < 4 + 4 + 24 + 4 + 1) return false;
        e->id = (int)get_u32(&p); /* protocol */
        e->seed = get_u32(&p);
        e->origin_x = get_i64(&p), e->origin_y = get_i64(&p), e->origin_z = get_i64(&p);
        e->time01 = get_f32(&p);
        e->your_id = (int)get_u8(&p);
        e->flags = end - p >= 1 ? get_u8(&p) : 0; /* older hosts sent no flags */
        return true;
    }
    case NET_REFUSED:
    case NET_CHAT: {
        int n = (int)get_u8(&p);
        if (end - p < n || n >= NET_TEXT_MAX) return false;
        memcpy(e->text, p, (size_t)n);
        e->text[n] = 0;
        return true;
    }
    case NET_POS: {
        if (end - p < 20) return false;
        e->pos.x = get_f32(&p), e->pos.y = get_f32(&p), e->pos.z = get_f32(&p);
        e->yaw = get_f32(&p), e->pitch = get_f32(&p);
        return true;
    }
    case NET_EDIT: {
        if (end - p < 16) return false;
        e->x = get_i32(&p), e->y = get_i32(&p), e->z = get_i32(&p);
        e->id = get_u16(&p), e->state = get_u16(&p);
        return true;
    }
    case NET_PEERS: {
        int count = (int)get_u8(&p);
        if (count > NET_MAX_CLIENTS + 1) return false;
        for (int i = 0; i < count; i++) {
            NetPeer *peer = &e->peers[i];
            peer->id = (int)get_u8(&p);
            int name = (int)get_u8(&p);
            if (name >= NET_NAME_MAX || end - p < name + 20) return false;
            memcpy(peer->name, p, (size_t)name);
            peer->name[name] = 0;
            p += name;
            peer->pos.x = get_f32(&p), peer->pos.y = get_f32(&p), peer->pos.z = get_f32(&p);
            peer->yaw = get_f32(&p), peer->pitch = get_f32(&p);
        }
        e->peer_count = count;
        return true;
    }
    default:
        return len == 0;
    }
}

static void *client_thread(void *arg) {
    Net *n = ((void **)arg)[0];
    Client *c = ((void **)arg)[1];
    free(arg);
    unsigned char header[4], body[NET_MSG_MAX];
    for (;;) {
        if (!read_all(c->fd, header, 4)) break;
        uint32_t len = header[0] | (uint32_t)header[1] << 8 | (uint32_t)header[2] << 16 | (uint32_t)header[3] << 24;
        if (!len || len > NET_MSG_MAX + 1 || !read_all(c->fd, body, len)) break;
        NetEvent e;
        if (!decode(&e, (NetKind)body[0], body + 1, (int)len - 1)) break; /* malformed: drop the client */
        if (e.kind == NET_BYE) break;
        if (e.kind == NET_HELLO) {
            if ((uint32_t)e.id != NET_PROTOCOL) {
                send_refusal(c->fd, "protocol");
                break;
            }
            NetEvent hello = e;
            hello.from = c->id;
            pthread_mutex_lock(&n->lock);
            size_t out = 0; /* keep printable characters only */
            for (const char *src = e.text; *src && out + 1 < NET_NAME_MAX; src++)
                if ((unsigned char)*src >= ' ') n->names[c->id][out++] = *src;
            n->names[c->id][out] = 0;
            pthread_mutex_unlock(&n->lock);
            push(n, &hello);
            continue;
        }
        e.from = c->id;
        if (e.kind == NET_EDIT) {
            /* The host applies the edit through the game loop and echoes it
             * to the others, naming the author first. */
            push(n, &e);
            unsigned char out[17];
            unsigned char *q = out;
            put_u8(&q, (unsigned)c->id);
            put_i32(&q, e.x), put_i32(&q, e.y), put_i32(&q, e.z), put_u16(&q, e.id), put_u16(&q, e.state);
            broadcast(n, NET_EDIT, out, 17, -1); /* the author too: applying it confirms it */
        } else if (e.kind == NET_POS) {
            push(n, &e);
        } else if (e.kind == NET_CHAT) {
            push(n, &e);
            unsigned char out[NET_TEXT_MAX + 2];
            unsigned char *q = out;
            int text_len = (int)strlen(e.text);
            put_u8(&q, (unsigned)c->id), put_u8(&q, (unsigned)text_len);
            memcpy(q, e.text, (size_t)text_len);
            broadcast(n, NET_CHAT, out, len + 2, c->id);
        } else if (e.kind == NET_PING) {
            send_simple(c->fd, NET_PONG);
        }
    }
    NetEvent bye = { 0 };
    bye.kind = NET_BYE, bye.from = c->id;
    push(n, &bye);
    pthread_mutex_lock(&n->lock);
    close(c->fd);
    c->used = false;
    pthread_mutex_unlock(&n->lock);
    return NULL;
}

static void *accept_thread(void *arg) {
    Net *n = arg;
    while (!n->stopping) {
        struct sockaddr_in addr;
        socklen_t len = sizeof addr;
        int fd = accept(n->listen_fd, (struct sockaddr *)&addr, &len);
        if (fd < 0) {
            if (n->stopping) break;
            continue;
        }
        pthread_mutex_lock(&n->lock);
        int slot = -1, next_id = 1;
        for (int i = 0; i < NET_MAX_CLIENTS; i++) {
            if (n->clients[i].used && n->clients[i].id >= next_id) next_id = n->clients[i].id + 1;
            if (slot < 0 && !n->clients[i].used) slot = i;
        }
        if (slot < 0) {
            pthread_mutex_unlock(&n->lock);
            send_refusal(fd, "full");
            close(fd);
            continue;
        }
        Client *c = &n->clients[slot];
        c->fd = fd, c->id = next_id, c->used = true;
        /* Welcome: protocol, id filled by the game through net_welcome(). */
        void **args = malloc(2 * sizeof(void *));
        args[0] = n, args[1] = c;
        pthread_create(&c->thread, NULL, client_thread, args);
        pthread_mutex_unlock(&n->lock);
    }
    return NULL;
}

bool net_welcome(Net *n, int client_id, uint32_t seed, int64_t ox, int64_t oy, int64_t oz, float time01,
                 unsigned flags) {
    unsigned char body[64], *p = body;
    put_u32(&p, NET_PROTOCOL), put_u32(&p, seed);
    put_i64(&p, ox), put_i64(&p, oy), put_i64(&p, oz);
    put_f32(&p, time01), put_u8(&p, (unsigned)client_id), put_u8(&p, flags);
    pthread_mutex_lock(&n->lock);
    bool ok = false;
    for (int i = 0; i < NET_MAX_CLIENTS; i++)
        if (n->clients[i].used && n->clients[i].id == client_id) ok = send_msg(n->clients[i].fd, NET_WELCOME, body, (int)(p - body));
    pthread_mutex_unlock(&n->lock);
    return ok;
}

/* --- client side --------------------------------------------------------- */
static void *recv_thread(void *arg) {
    Net *n = arg;
    unsigned char header[4], body[NET_MSG_MAX];
    while (!n->stopping) {
        if (!read_all(n->fd, header, 4)) break;
        uint32_t len = header[0] | (uint32_t)header[1] << 8 | (uint32_t)header[2] << 16 | (uint32_t)header[3] << 24;
        if (!len || len > NET_MSG_MAX + 1 || !read_all(n->fd, body, len)) break;
        NetEvent e;
        NetKind kind = (NetKind)body[0];
        const unsigned char *payload = body + 1;
        int payload_len = (int)len - 1;
        /* Edits and chat relayed by the host start with their author's id. */
        int author = 0;
        if (kind == NET_EDIT || kind == NET_CHAT) {
            if (payload_len < 1) break;
            author = (int)get_u8(&payload);
            payload_len--;
        }
        if (!decode(&e, kind, payload, payload_len)) break;
        e.from = author;
        if (e.kind == NET_WELCOME) n->id = e.your_id;
        if (e.kind == NET_BYE) {
            push_text(n, NET_BYE, 0, "host closed");
            break;
        }
        if (e.kind == NET_PING) {
            send_simple(n->fd, NET_PONG);
            continue;
        }
        push(n, &e);
    }
    push_text(n, NET_BYE, 0, "disconnected");
    return NULL;
}

/* --- common -------------------------------------------------------------- */
static Net *net_new(bool host) {
    Net *n = calloc(1, sizeof *n);
    if (!n) return NULL;
    n->host = host;
    n->listen_fd = -1, n->fd = -1;
    pthread_mutex_init(&n->lock, NULL);
    return n;
}

Net *net_host(const char *ip, int port) {
    Net *n = net_new(true);
    if (!n) return NULL;
    n->listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (n->listen_fd < 0) return net_close(n), NULL;
    /* Rebind at once after a restart instead of waiting out TIME_WAIT. */
    int reuse = 1;
    setsockopt(n->listen_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);
    struct sockaddr_in addr = { 0 };
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    addr.sin_addr.s_addr = ip && *ip ? inet_addr(ip) : INADDR_ANY;
    if (bind(n->listen_fd, (struct sockaddr *)&addr, sizeof addr) || listen(n->listen_fd, NET_MAX_CLIENTS))
        return net_close(n), NULL;
    if (pthread_create(&n->accept_thread, NULL, accept_thread, n)) return net_close(n), NULL;
    return n;
}

Net *net_join(const char *ip, int port, const char *name) {
    Net *n = net_new(false);
    if (!n) return NULL;
    n->fd = socket(AF_INET, SOCK_STREAM, 0);
    if (n->fd < 0) return net_close(n), NULL;
    struct sockaddr_in addr = { 0 };
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    addr.sin_addr.s_addr = inet_addr(ip);
    if (connect(n->fd, (struct sockaddr *)&addr, sizeof addr)) return net_close(n), NULL;
    unsigned char body[NET_NAME_MAX + 5], *p = body;
    put_u32(&p, NET_PROTOCOL);
    size_t len = strlen(name);
    if (len >= NET_NAME_MAX) len = NET_NAME_MAX - 1;
    put_u8(&p, (unsigned)len);
    memcpy(p, name, len);
    if (!send_msg(n->fd, NET_HELLO, body, (int)(5 + len))) return net_close(n), NULL;
    pthread_create(&n->recv_thread, NULL, recv_thread, n);
    return n;
}

void net_close(Net *n) {
    if (!n) return;
    n->stopping = true;
    if (n->host) {
        if (n->listen_fd >= 0) shutdown(n->listen_fd, SHUT_RDWR);
        if (n->listen_fd >= 0) close(n->listen_fd);
        n->listen_fd = -1;
        if (n->accept_thread) pthread_join(n->accept_thread, NULL); /* only if it was started */
        pthread_mutex_lock(&n->lock);
        for (int i = 0; i < NET_MAX_CLIENTS; i++)
            if (n->clients[i].used) {
                send_simple(n->clients[i].fd, NET_BYE);
                shutdown(n->clients[i].fd, SHUT_RDWR);
            }
        pthread_mutex_unlock(&n->lock);
        for (int i = 0; i < NET_MAX_CLIENTS; i++)
            if (n->clients[i].used) pthread_join(n->clients[i].thread, NULL);
    } else if (n->fd >= 0) {
        send_simple(n->fd, NET_BYE);
        shutdown(n->fd, SHUT_RDWR);
        close(n->fd);
        n->fd = -1;
        if (n->recv_thread) pthread_join(n->recv_thread, NULL);
    }
    pthread_mutex_destroy(&n->lock);
    free(n);
}

int net_port(const Net *n) {
    struct sockaddr_in addr = { 0 };
    socklen_t len = sizeof addr;
    if (!n || !n->host || getsockname(n->listen_fd, (struct sockaddr *)&addr, &len)) return -1;
    return ntohs(addr.sin_port);
}
bool net_is_host(const Net *n) { return n && n->host; }
int net_id(const Net *n) { return n ? n->id : 0; }
const char *net_client_name(Net *n, int id) {
    static const char *fallback = "Player";
    if (!n || id <= 0 || id > NET_MAX_CLIENTS) return fallback;
    pthread_mutex_lock(&n->lock);
    const char *name = n->names[id][0] ? n->names[id] : fallback;
    pthread_mutex_unlock(&n->lock);
    return name;
}

int net_clients(Net *n) {
    int count = 0;
    pthread_mutex_lock(&n->lock);
    for (int i = 0; i < NET_MAX_CLIENTS; i++) count += n->clients[i].used;
    pthread_mutex_unlock(&n->lock);
    return count;
}

static bool client_send(Net *n, NetKind kind, const unsigned char *body, int len) {
    if (!n || n->host || n->fd < 0) return false;
    return send_msg(n->fd, kind, body, len);
}

bool net_send_pos(Net *n, Vector3 pos, float yaw, float pitch) {
    unsigned char body[20], *p = body;
    put_f32(&p, pos.x), put_f32(&p, pos.y), put_f32(&p, pos.z), put_f32(&p, yaw), put_f32(&p, pitch);
    return client_send(n, NET_POS, body, 20);
}

bool net_send_edit(Net *n, int x, int y, int z, unsigned id, unsigned state) {
    unsigned char body[16], *p = body;
    put_i32(&p, x), put_i32(&p, y), put_i32(&p, z), put_u16(&p, id), put_u16(&p, state);
    return client_send(n, NET_EDIT, body, 16);
}

/* The host's own line, in the shape clients receive relayed chat: author first. */
bool net_broadcast_chat(Net *n, const char *text) {
    if (!n || !n->host) return false;
    size_t len = strlen(text);
    if (len >= NET_TEXT_MAX) len = NET_TEXT_MAX - 1;
    unsigned char body[NET_TEXT_MAX + 2], *p = body;
    put_u8(&p, 0), put_u8(&p, (unsigned)len);
    memcpy(p, text, len);
    broadcast(n, NET_CHAT, body, (int)(len + 2), -1);
    return true;
}

bool net_send_chat(Net *n, const char *text) {
    unsigned char body[NET_TEXT_MAX + 1], *p = body;
    size_t len = strlen(text);
    if (len >= NET_TEXT_MAX) len = NET_TEXT_MAX - 1;
    put_u8(&p, (unsigned)len);
    memcpy(p, text, len);
    return client_send(n, NET_CHAT, body, (int)(len + 1));
}

bool net_broadcast_edit(Net *n, int x, int y, int z, unsigned id, unsigned state) {
    if (!n || !n->host) return false;
    unsigned char body[17], *p = body;
    put_u8(&p, 0); /* the host made this change */
    put_i32(&p, x), put_i32(&p, y), put_i32(&p, z), put_u16(&p, id), put_u16(&p, state);
    broadcast(n, NET_EDIT, body, 17, -1);
    return true;
}

bool net_send_peers(Net *n, const NetPeer *peers, int count) {
    if (!n || !n->host || count > NET_MAX_CLIENTS + 1) return false;
    unsigned char body[NET_MSG_MAX], *p = body;
    put_u8(&p, (unsigned)count);
    for (int i = 0; i < count; i++) {
        size_t len = strlen(peers[i].name);
        if (len >= NET_NAME_MAX) len = NET_NAME_MAX - 1;
        put_u8(&p, (unsigned)peers[i].id), put_u8(&p, (unsigned)len);
        memcpy(p, peers[i].name, len), p += len;
        put_f32(&p, peers[i].pos.x), put_f32(&p, peers[i].pos.y), put_f32(&p, peers[i].pos.z);
        put_f32(&p, peers[i].yaw), put_f32(&p, peers[i].pitch);
    }
    broadcast(n, NET_PEERS, body, (int)(p - body), -1);
    return true;
}

int net_poll(Net *n, NetEvent *out) {
    if (!n) return 0;
    pthread_mutex_lock(&n->lock);
    if (!n->count) {
        pthread_mutex_unlock(&n->lock);
        return 0;
    }
    *out = n->queue[n->head];
    n->head = (n->head + 1) % NET_QUEUE;
    n->count--;
    pthread_mutex_unlock(&n->lock);
    return 1;
}

/* --- LAN discovery -------------------------------------------------------- */

/* Replaces '|' (and drops control characters) so the reply stays one line. */
static void clean_name(char *name, size_t size, const char *in) {
    size_t n = 0;
    for (const char *p = in; *p && n + 1 < size; p++)
        name[n++] = (unsigned char)*p >= ' ' ? (*p == '|' ? ' ' : *p) : ' ';
    name[n] = 0;
    while (n && name[n - 1] == ' ') name[--n] = 0; /* trim trailing blanks */
    if (!n) snprintf(name, size, "WildLands");
}

static void scan_sleep(long ms) {
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

#define WLDP_MAGIC "WLDP1"
#define WLDP_PROBE_LEN 5
#define WLDP_NAME_MAX 32

/* Shared by both sides: the reply "WLDP1|<port>|<players>|<name>". */
static int wldp_reply(char *out, size_t size, int port, int players, const char *name) {
    return snprintf(out, size, "%s|%d|%d|%.31s", WLDP_MAGIC, port, players, name);
}

/* Host side: one socket, one thread, answering probes. */
static struct {
    int fd;
    pthread_t thread;
    volatile bool running;
    Net *host;                  /* for port and player count (locked calls) */
    char name[WLDP_NAME_MAX + 1];
} announce = { .fd = -1 };

static void *announce_thread(void *unused) {
    (void)unused;
    char buf[96], reply[96];
    while (announce.running) {
        struct sockaddr_in from = { 0 };
        socklen_t flen = sizeof from;
        ssize_t got = recvfrom(announce.fd, buf, sizeof buf - 1, 0, (struct sockaddr *)&from, &flen);
        if (got < 0) {
            if (!announce.running) break;
            continue; /* SO_RCVTIMEO woke us: check the flag and listen again */
        }
        buf[got > 0 ? got : 0] = 0;
        if (got != WLDP_PROBE_LEN || memcmp(buf, WLDP_MAGIC, WLDP_PROBE_LEN) != 0) continue;
        /* announce.host/name are written before the thread starts and cleared
         * only after it has been joined, so no lock is needed here. */
        Net *host = announce.host;
        int port = host ? net_port(host) : 0, players = host ? net_clients(host) + 1 : 1;
        if (port <= 0) continue;
        int len = wldp_reply(reply, sizeof reply, port, players, announce.name);
        sendto(announce.fd, reply, (size_t)len, 0, (struct sockaddr *)&from, flen);
    }
    return NULL;
}

bool net_discovery_announce(bool start, Net *host, const char *world_name) {
    if (!start) {
        if (announce.fd < 0) return true;
        announce.running = false;
        if (announce.fd >= 0) shutdown(announce.fd, SHUT_RDWR);
        pthread_join(announce.thread, NULL);
        close(announce.fd);
        announce.fd = -1;
        announce.host = NULL;
        return true;
    }
    if (announce.fd >= 0) return true; /* already announcing */
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return false;
    int reuse = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);
#ifdef SO_REUSEPORT
    setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &reuse, sizeof reuse);
#endif
    struct sockaddr_in addr = { 0 };
    addr.sin_family = AF_INET;
    addr.sin_port = htons(NET_DISCOVERY_PORT);
    addr.sin_addr.s_addr = INADDR_ANY;
    if (bind(fd, (struct sockaddr *)&addr, sizeof addr)) {
        close(fd);
        return false;
    }
    struct timeval tv = { .tv_sec = 0, .tv_usec = 200000 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    announce.host = host;
    clean_name(announce.name, sizeof announce.name, world_name && *world_name ? world_name : "");
    announce.fd = fd;
    announce.running = true;
    if (pthread_create(&announce.thread, NULL, announce_thread, NULL)) {
        announce.running = false;
        announce.fd = -1;
        close(fd);
        return false;
    }
    return true;
}

/* Client side: a thread that probes every ~1.5 s and keeps the last answers. */
static struct {
    pthread_t thread;
    volatile bool running;
    pthread_mutex_t lock;
    NetGame games[NET_JOIN_MAX];
    int count;
} scan = { .lock = PTHREAD_MUTEX_INITIALIZER };

static void scan_add(NetGame *list, int *count, const NetGame *g) {
    for (int i = 0; i < *count; i++)
        if (strcmp(list[i].ip, g->ip) == 0 && list[i].port == g->port) {
            list[i] = *g; /* refresh players and name */
            return;
        }
    if (*count < NET_JOIN_MAX) list[(*count)++] = *g;
}

static void *scan_thread(void *unused) {
    (void)unused;
    while (scan.running) {
        int fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (fd >= 0) {
            int broadcast = 1;
            setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &broadcast, sizeof broadcast);
            struct timeval tv = { .tv_sec = 0, .tv_usec = 50000 };
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
            const char *probe = WLDP_MAGIC;
            struct sockaddr_in to = { 0 };
            to.sin_family = AF_INET;
            to.sin_port = htons(NET_DISCOVERY_PORT);
            to.sin_addr.s_addr = inet_addr("127.0.0.1"); /* same-machine hosts */
            sendto(fd, probe, WLDP_PROBE_LEN, 0, (struct sockaddr *)&to, sizeof to);
            to.sin_addr.s_addr = inet_addr("255.255.255.255"); /* the LAN */
            sendto(fd, probe, WLDP_PROBE_LEN, 0, (struct sockaddr *)&to, sizeof to);
            NetGame found[NET_JOIN_MAX];
            int count = 0;
            for (int hop = 0; hop < 8 && scan.running; hop++) { /* up to ~0.4 s */
                char buf[96];
                struct sockaddr_in from = { 0 };
                socklen_t flen = sizeof from;
                ssize_t got = recvfrom(fd, buf, sizeof buf - 1, 0, (struct sockaddr *)&from, &flen);
                if (got <= 0) continue;
                buf[got] = 0;
                int port = 0, players = 0;
                char name[WLDP_NAME_MAX + 1] = { 0 };
                if (sscanf(buf, WLDP_MAGIC "|%d|%d|%31[^\n]", &port, &players, name) != 3) continue;
                if (port <= 0 || port > 65535 || players < 1 || players > 99) continue;
                NetGame game = { .port = port, .players = players };
                snprintf(game.ip, sizeof game.ip, "%s", inet_ntoa(from.sin_addr));
                clean_name(game.name, sizeof game.name, name);
                scan_add(found, &count, &game);
            }
            close(fd);
            pthread_mutex_lock(&scan.lock);
            memcpy(scan.games, found, sizeof found);
            scan.count = count;
            pthread_mutex_unlock(&scan.lock);
        }
        for (int rest = 0; rest < 30 && scan.running; rest++) scan_sleep(50); /* ~1.5 s between probes */
    }
    return NULL;
}

bool net_discover_start(void) {
    if (scan.running) return true;
    scan.running = true;
    if (pthread_create(&scan.thread, NULL, scan_thread, NULL)) {
        scan.running = false;
        return false;
    }
    return true;
}

void net_discover_stop(void) {
    if (!scan.running) return;
    scan.running = false;
    pthread_join(scan.thread, NULL);
    pthread_mutex_lock(&scan.lock);
    scan.count = 0;
    pthread_mutex_unlock(&scan.lock);
}

int net_discover_list(NetGame *out, int max) {
    if (!scan.running) return 0;
    pthread_mutex_lock(&scan.lock);
    int count = scan.count < max ? scan.count : max;
    for (int i = 0; i < count; i++) out[i] = scan.games[i];
    pthread_mutex_unlock(&scan.lock);
    return count;
}
