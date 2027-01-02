#define _POSIX_C_SOURCE 200809L /* clock_gettime and friends under -std=c99 */

#include "net.h"

#ifdef _WIN32
    /* raylib's Rectangle, CloseWindow, ShowCursor and LoadImage clash with
     * wingdi.h and winuser.h; excluding those sections (as raylib's own audio
     * backend does) leaves everything winsock needs. */
    #define NOGDI
    #define NOUSER
    typedef struct tagMSG *LPMSG; /* NOUSER drops it, the OLE headers still want it */
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #include <windows.h>
    #define sock_close(fd) closesocket(fd)
    #define MSG_NOSIGNAL 0 /* winsock never raises SIGPIPE */
    #ifndef SHUT_RDWR
        #define SHUT_RDWR SD_BOTH /* winsock's name for it */
    #endif
#else
    #include <arpa/inet.h>
    #include <netinet/in.h>
    #include <sys/socket.h>
    #include <sys/time.h>
    #include <unistd.h>
    #define sock_close(fd) close(fd)
#endif
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Winsock needs one WSAStartup per process before any socket exists. */
#ifdef _WIN32
static void net_startup(void) {
    static bool started;
    if (!started) {
        WSADATA data;
        WSAStartup(MAKEWORD(2, 2), &data);
        started = true;
    }
}
#else
    #define net_startup() ((void)0)
#endif

#define NET_QUEUE 64 /* NetEvent carries full entity snapshots: keep bursts short */
#define NET_MSG_MAX 4096

#define NET_BAN_MAX 16

typedef struct Client {
    int fd, id;
    bool used;
    pthread_t thread;
    char ip[48];      /* address accepted from */
    char version[24]; /* game version from HELLO */
    double budget;    /* rate limit: messages, refilled every second */
    double refill_at; /* clock time the budget was last refilled */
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
    char bans[NET_BAN_MAX][48];
    int ban_count;
    char expect_version[24]; /* host: refuse mismatches ("" = accept all) */
    pthread_mutex_t lock;
    NetEvent queue[NET_QUEUE];
    int head, count;
};

static double net_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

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
        ssize_t w = send(fd, (const char *)p, size, MSG_NOSIGNAL);
        if (w <= 0) return false;
        p += w, size -= (size_t)w;
    }
    return true;
}

static bool read_all(int fd, void *data, size_t size) {
    unsigned char *p = data;
    while (size) {
        ssize_t r = recv(fd, (char *)p, size, 0);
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
    if (len < 0 || len > NET_MSG_MAX) return false;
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
        p += name;
        /* The game version follows (older clients sent none). */
        int version = end - p >= 1 ? (int)get_u8(&p) : 0;
        if (version >= (int)sizeof e->version_buf || end - p < version) return false;
        if (version) memcpy(e->version_buf, p, (size_t)version);
        e->version_buf[version] = 0;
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
    case NET_STATE: {
        if (end - p < 3) return false;
        int nc = get_u8(&p), nd = get_u8(&p), ns = get_u8(&p);
        if (nc > NET_MAX_STATE_CRITTERS || nd > NET_MAX_STATE_DROPS || ns > NET_MAX_STATE_SHOTS) return false;
        for (int i = 0; i < nc; i++) {
            if (end - p < 27) return false; /* slot+kind+flags+profession+health+pos+yaw+speed */
            NetCritter *c = &e->critters[i];
            c->slot = get_u8(&p), c->kind = get_u8(&p);
            c->flags = get_u16(&p);
            c->profession = get_u8(&p);
            c->health = (float)get_u16(&p) * .1f;
            c->pos.x = get_f32(&p), c->pos.y = get_f32(&p), c->pos.z = get_f32(&p);
            c->yaw = get_f32(&p), c->speed = get_f32(&p);
        }
        for (int i = 0; i < nd; i++) {
            if (end - p < 22) return false; /* slot+item+count+wear+mods+tag+pos */
            NetDrop *d = &e->drops[i];
            d->slot = get_u8(&p);
            d->item = get_u16(&p);
            d->count = get_u8(&p), d->wear = get_u16(&p), d->mods = get_u16(&p), d->tag = get_u16(&p);
            d->pos.x = get_f32(&p), d->pos.y = get_f32(&p), d->pos.z = get_f32(&p);
        }
        for (int i = 0; i < ns; i++) {
            if (end - p < 14) return false;
            NetShot *h = &e->shots[i];
            h->slot = get_u8(&p), h->kind = get_u8(&p);
            h->pos.x = get_f32(&p), h->pos.y = get_f32(&p), h->pos.z = get_f32(&p);
        }
        e->critter_count = nc, e->drop_count = nd, e->shot_count = ns;
        return true;
    }
    case NET_STRIKE: {
        if (end - p < 15) return false;
        e->slot = get_u8(&p);
        e->damage = get_f32(&p);
        e->knockback = get_f32(&p), e->stun = get_f32(&p);
        e->critical = get_u8(&p) != 0;
        e->ailment = get_u8(&p);
        return true;
    }
    case NET_ACK: {
        if (end - p < 7) return false;
        e->slot = get_u8(&p);
        e->damage = get_f32(&p);
        e->critical = get_u8(&p) != 0;
        e->died = get_u8(&p) != 0;
        return true;
    }
    case NET_FIRE: {
        if (end - p < 33) return false;
        e->pos.x = get_f32(&p), e->pos.y = get_f32(&p), e->pos.z = get_f32(&p);
        e->dir.x = get_f32(&p), e->dir.y = get_f32(&p), e->dir.z = get_f32(&p);
        e->id = get_u8(&p); /* arrow type */
        e->yaw = get_f32(&p); /* speed */
        e->damage = get_f32(&p);
        return true;
    }
    case NET_PICKUP: {
        if (end - p < 1) return false;
        e->slot = get_u8(&p);
        return true;
    }
    case NET_FEED: {
        if (end - p < 3) return false;
        e->slot = get_u8(&p);
        e->items[0].id = get_u16(&p);
        e->item_count = 1;
        return true;
    }
    case NET_GRANT: {
        if (end - p < 9) return false;
        e->items[0].id = get_u16(&p);
        e->items[0].count = get_u8(&p);
        e->items[0].wear = get_u16(&p), e->items[0].mods = get_u16(&p), e->items[0].tag = get_u16(&p);
        e->item_count = 1;
        return true;
    }
    case NET_DROP_CMD: {
        if (end - p < 21) return false;
        e->items[0].id = get_u16(&p);
        e->items[0].count = get_u8(&p);
        e->items[0].wear = get_u16(&p), e->items[0].mods = get_u16(&p), e->items[0].tag = get_u16(&p);
        e->pos.x = get_f32(&p), e->pos.y = get_f32(&p), e->pos.z = get_f32(&p);
        e->item_count = 1;
        return true;
    }
    case NET_DAMAGE: {
        if (end - p < 6) return false;
        e->damage = get_f32(&p);
        e->damage_type = get_u8(&p);
        int cause_len = get_u8(&p);
        if (cause_len >= NET_TEXT_MAX || end - p < cause_len) return false;
        memcpy(e->text, p, (size_t)cause_len);
        e->text[cause_len] = 0;
        return true;
    }
    case NET_INV: {
        if (end - p < 1) return false;
        int count = get_u8(&p);
        if (count > NET_INV_SLOTS) return false;
        for (int i = 0; i < count; i++) {
            if (end - p < 10) return false;
            e->items[i].id = get_u16(&p);
            e->items[i].count = get_u8(&p);
            e->items[i].wear = get_u16(&p), e->items[i].mods = get_u16(&p), e->items[i].tag = get_u16(&p);
        }
        e->item_count = count;
        return true;
    }
    case NET_WORLD: {
        if (end - p < 5) return false;
        e->time01 = get_f32(&p);
        e->weather = get_u8(&p);
        return true;
    }
    case NET_TELEPORT: {
        if (end - p < 12) return false;
        e->pos.x = get_f32(&p), e->pos.y = get_f32(&p), e->pos.z = get_f32(&p);
        return true;
    }
    case NET_NOTICE: {
        int text_len = (int)get_u8(&p);
        if (text_len >= NET_TEXT_MAX || end - p < text_len) return false;
        memcpy(e->text, p, (size_t)text_len);
        e->text[text_len] = 0;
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
        if (!read_all(c->fd, header, 4)) {
            fprintf(stderr, "NET: host reader: client %d went away\n", c->id);
            break;
        }
        bool break_out = false;
        uint32_t len = header[0] | (uint32_t)header[1] << 8 | (uint32_t)header[2] << 16 | (uint32_t)header[3] << 24;
        if (!len || len > NET_MSG_MAX + 1 || !read_all(c->fd, body, len)) break;
        NetEvent e;
        if (!decode(&e, (NetKind)body[0], body + 1, (int)len - 1)) {
            fprintf(stderr, "NET: host reader: decode rejected kind %d len %d from client %d\n", (int)body[0],
                        (int)len - 1, c->id);
            break; /* malformed: drop the client */
        }
        /* Rate limit: 40 messages per second, burst 30. POS at 10 Hz plus
         * commands and inventory syncs stays far below it. */
        double now = net_now();
        c->budget = fmin(30, c->budget + (now - c->refill_at) * 40);
        c->refill_at = now;
        if (--c->budget < 0) {
            fprintf(stderr, "NET: host reader: client %d flooded\n", c->id);
            send_refusal(c->fd, "flood");
            break;
        }
        /* Only a client may talk like a client: anything else is a protocol
         * violation and drops the connection. */
        switch (e.kind) {
        case NET_HELLO:
        case NET_POS:
        case NET_EDIT:
        case NET_CHAT:
        case NET_PING:
        case NET_PONG:
        case NET_BYE:
        case NET_STRIKE:
        case NET_FIRE:
        case NET_PICKUP:
        case NET_FEED:
        case NET_INV:
        case NET_DROP_CMD:
            break;
        default:
            break_out = true;
            break;
        }
        if (break_out) {
            fprintf(stderr, "NET: host reader: client %d sent host-only kind %d\n", c->id, (int)e.kind);
            break;
        }
        if (e.kind == NET_BYE) break;
        if (e.kind == NET_HELLO) {
            if ((uint32_t)e.id != NET_PROTOCOL) {
                send_refusal(c->fd, "protocol");
                break;
            }
            pthread_mutex_lock(&n->lock);
            bool version_ok = !n->expect_version[0] || !strcmp(n->expect_version, e.version_buf);
            pthread_mutex_unlock(&n->lock);
            if (!version_ok) {
                send_refusal(c->fd, "version");
                break;
            }
            snprintf(c->version, sizeof c->version, "%s", e.version_buf);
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
        if (e.kind == NET_STRIKE || e.kind == NET_FIRE || e.kind == NET_PICKUP || e.kind == NET_FEED ||
            e.kind == NET_INV || e.kind == NET_DROP_CMD) {
            push(n, &e); /* commands: applied by the host's game loop */
        } else if (e.kind == NET_EDIT) {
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
            if (e.text[0] == '/') continue; /* a command: only the host decides */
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
    sock_close(c->fd);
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
            sock_close(fd);
            continue;
        }
        Client *c = &n->clients[slot];
        c->fd = fd, c->id = next_id, c->used = true;
        snprintf(c->ip, sizeof c->ip, "%s", inet_ntoa(addr.sin_addr));
        c->budget = 30, c->refill_at = net_now();
        c->version[0] = 0;
        bool banned = false; /* the accept lock is held: the list is stable */
        for (int i = 0; i < n->ban_count; i++)
            if (!strcmp(n->bans[i], c->ip)) banned = true;
        if (banned) {
            c->used = false;
            pthread_mutex_unlock(&n->lock); /* the loop's tail is skipped */
            send_refusal(fd, "banned");
            sock_close(fd);
            continue;
        }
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
            if (payload_len < 1) {
                fprintf(stderr, "NET: client reader: short relay frame (kind %d)\n", (int)kind);
                break;
            }
            author = (int)get_u8(&payload);
            payload_len--;
        }
        if (!decode(&e, kind, payload, payload_len)) {
            fprintf(stderr, "NET: client reader: decode rejected kind %d len %d\n", (int)kind, payload_len);
            break;
        }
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
    net_startup();
    n->listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (n->listen_fd < 0) return net_close(n), NULL;
    /* Rebind at once after a restart instead of waiting out TIME_WAIT. */
    int reuse = 1;
    setsockopt(n->listen_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuse, sizeof reuse);
    struct sockaddr_in addr = { 0 };
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    addr.sin_addr.s_addr = ip && *ip ? inet_addr(ip) : INADDR_ANY;
    if (bind(n->listen_fd, (struct sockaddr *)&addr, sizeof addr) || listen(n->listen_fd, NET_MAX_CLIENTS))
        return net_close(n), NULL;
    if (pthread_create(&n->accept_thread, NULL, accept_thread, n)) return net_close(n), NULL;
    return n;
}

Net *net_join(const char *ip, int port, const char *name, const char *game_version) {
    Net *n = net_new(false);
    if (!n) return NULL;
    net_startup();
    n->fd = socket(AF_INET, SOCK_STREAM, 0);
    if (n->fd < 0) return net_close(n), NULL;
    struct sockaddr_in addr = { 0 };
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    addr.sin_addr.s_addr = inet_addr(ip);
    if (connect(n->fd, (struct sockaddr *)&addr, sizeof addr)) return net_close(n), NULL;
    unsigned char body[NET_NAME_MAX + 30], *p = body;
    put_u32(&p, NET_PROTOCOL);
    size_t len = strlen(name);
    if (len >= NET_NAME_MAX) len = NET_NAME_MAX - 1;
    put_u8(&p, (unsigned)len);
    memcpy(p, name, len);
    p += len;
    size_t vlen = game_version ? strlen(game_version) : 0;
    if (vlen >= 23) vlen = 23;
    put_u8(&p, (unsigned)vlen);
    if (vlen) memcpy(p, game_version, vlen);
    if (!send_msg(n->fd, NET_HELLO, body, (int)(6 + len + vlen))) return net_close(n), NULL;
    pthread_create(&n->recv_thread, NULL, recv_thread, n);
    return n;
}

void net_close(Net *n) {
    if (!n) return;
    n->stopping = true;
    if (n->host) {
        if (n->listen_fd >= 0) shutdown(n->listen_fd, SHUT_RDWR);
        if (n->listen_fd >= 0) sock_close(n->listen_fd);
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
        sock_close(n->fd);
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

/* --- entity replication --------------------------------------------------- */

/* Host: send to one client. */
static bool send_to(Net *n, int client_id, NetKind kind, const unsigned char *body, int len) {
    if (!n || !n->host) return false;
    bool ok = false;
    pthread_mutex_lock(&n->lock);
    for (int i = 0; i < NET_MAX_CLIENTS; i++)
        if (n->clients[i].used && n->clients[i].id == client_id) ok = send_msg(n->clients[i].fd, kind, body, len);
    pthread_mutex_unlock(&n->lock);
    return ok;
}

bool net_send_state(Net *n, const NetCritter *critters, int critter_count, const NetDrop *drops, int drop_count,
                    const NetShot *shots, int shot_count) {
    if (!n || !n->host) return false;
    if (critter_count > NET_MAX_STATE_CRITTERS) critter_count = NET_MAX_STATE_CRITTERS;
    if (drop_count > NET_MAX_STATE_DROPS) drop_count = NET_MAX_STATE_DROPS;
    if (shot_count > NET_MAX_STATE_SHOTS) shot_count = NET_MAX_STATE_SHOTS;
    unsigned char body[NET_MSG_MAX], *p = body;
    put_u8(&p, (unsigned)critter_count), put_u8(&p, (unsigned)drop_count), put_u8(&p, (unsigned)shot_count);
    for (int i = 0; i < critter_count; i++) {
        const NetCritter *c = critters + i;
        put_u8(&p, (unsigned)c->slot), put_u8(&p, (unsigned)c->kind);
        put_u16(&p, (unsigned)c->flags & 0xffff);
        put_u8(&p, (unsigned)c->profession);
        put_u16(&p, (unsigned)(c->health * 10 + .5f));
        put_f32(&p, c->pos.x), put_f32(&p, c->pos.y), put_f32(&p, c->pos.z);
        put_f32(&p, c->yaw), put_f32(&p, c->speed);
    }
    for (int i = 0; i < drop_count; i++) {
        const NetDrop *d = drops + i;
        put_u8(&p, (unsigned)d->slot);
        put_u16(&p, d->item & 0xffff);
        put_u8(&p, (unsigned)d->count);
        put_u16(&p, (unsigned)d->wear), put_u16(&p, (unsigned)d->mods), put_u16(&p, (unsigned)d->tag);
        put_f32(&p, d->pos.x), put_f32(&p, d->pos.y), put_f32(&p, d->pos.z);
    }
    for (int i = 0; i < shot_count; i++) {
        const NetShot *h = shots + i;
        put_u8(&p, (unsigned)h->slot), put_u8(&p, (unsigned)h->kind);
        put_f32(&p, h->pos.x), put_f32(&p, h->pos.y), put_f32(&p, h->pos.z);
    }
    broadcast(n, NET_STATE, body, (int)(p - body), -1);
    return true;
}

bool net_send_strike(Net *n, int slot, float damage, bool critical, float knockback, float stun, unsigned ailment) {
    unsigned char body[16], *p = body;
    put_u8(&p, (unsigned)slot);
    put_f32(&p, damage);
    put_f32(&p, knockback), put_f32(&p, stun);
    put_u8(&p, critical ? 1 : 0);
    put_u8(&p, ailment & 0xff);
    return client_send(n, NET_STRIKE, body, (int)(p - body));
}

bool net_send_ack(Net *n, int client_id, int slot, float damage, bool critical, bool died) {
    unsigned char body[8], *p = body;
    put_u8(&p, (unsigned)slot);
    put_f32(&p, damage);
    put_u8(&p, critical ? 1 : 0);
    put_u8(&p, died ? 1 : 0);
    return send_to(n, client_id, NET_ACK, body, (int)(p - body));
}

bool net_send_fire(Net *n, Vector3 from, Vector3 dir, int kind, float speed, float damage) {
    unsigned char body[33], *p = body; /* 12 + 12 + 1 + 4 + 4 */
    put_f32(&p, from.x), put_f32(&p, from.y), put_f32(&p, from.z);
    put_f32(&p, dir.x), put_f32(&p, dir.y), put_f32(&p, dir.z);
    put_u8(&p, (unsigned)kind);
    put_f32(&p, speed);
    put_f32(&p, damage);
    return client_send(n, NET_FIRE, body, (int)(p - body));
}

bool net_send_pickup(Net *n, int slot) {
    unsigned char body[1], *p = body;
    put_u8(&p, (unsigned)slot);
    return client_send(n, NET_PICKUP, body, (int)(p - body));
}

bool net_send_grant(Net *n, int client_id, const NetItem *item) {
    unsigned char body[10], *p = body;
    put_u16(&p, item->id & 0xffff);
    put_u8(&p, (unsigned)item->count);
    put_u16(&p, (unsigned)item->wear), put_u16(&p, (unsigned)item->mods), put_u16(&p, (unsigned)item->tag);
    return send_to(n, client_id, NET_GRANT, body, (int)(p - body));
}

bool net_send_damage(Net *n, int client_id, float amount, int damage_type, const char *cause) {
    unsigned char body[NET_TEXT_MAX + 6], *p = body;
    put_f32(&p, amount);
    put_u8(&p, (unsigned)damage_type);
    int len = cause ? (int)strlen(cause) : 0;
    if (len >= NET_TEXT_MAX) len = NET_TEXT_MAX - 1;
    put_u8(&p, (unsigned)len);
    if (len) memcpy(p, cause, (size_t)len);
    p += len;
    return send_to(n, client_id, NET_DAMAGE, body, (int)(p - body));
}

bool net_send_feed(Net *n, int slot, unsigned item) {
    unsigned char body[3], *p = body;
    put_u8(&p, (unsigned)slot), put_u16(&p, item & 0xffff);
    return client_send(n, NET_FEED, body, (int)(p - body));
}

static int put_items(unsigned char *p, const NetItem *items, int count) {
    if (count > NET_INV_SLOTS) count = NET_INV_SLOTS;
    put_u8(&p, (unsigned)count);
    for (int i = 0; i < count; i++) {
        put_u16(&p, items[i].id & 0xffff);
        put_u8(&p, (unsigned)items[i].count);
        put_u16(&p, (unsigned)items[i].wear), put_u16(&p, (unsigned)items[i].mods), put_u16(&p, (unsigned)items[i].tag);
    }
    return 1 + count * 10;
}

bool net_send_inventory(Net *n, int client_id, const NetItem *items, int count) {
    unsigned char body[NET_MSG_MAX];
    int len = put_items(body, items, count);
    return send_to(n, client_id, NET_INV, body, len);
}

bool net_send_inventory_up(Net *n, const NetItem *items, int count) {
    unsigned char body[NET_MSG_MAX];
    int len = put_items(body, items, count);
    return client_send(n, NET_INV, body, len);
}

bool net_send_drop_cmd(Net *n, const NetItem *item, Vector3 at) {
    unsigned char body[22], *p = body;
    put_u16(&p, item->id & 0xffff);
    put_u8(&p, (unsigned)item->count);
    put_u16(&p, (unsigned)item->wear), put_u16(&p, (unsigned)item->mods), put_u16(&p, (unsigned)item->tag);
    put_f32(&p, at.x), put_f32(&p, at.y), put_f32(&p, at.z);
    return client_send(n, NET_DROP_CMD, body, (int)(p - body));
}

bool net_send_notice_to(Net *n, int client_id, const char *text) {
    if (!n || !n->host || !text) return false;
    size_t len = strlen(text);
    if (len >= NET_TEXT_MAX) len = NET_TEXT_MAX - 1;
    unsigned char body[NET_TEXT_MAX + 1], *p = body;
    put_u8(&p, (unsigned)len);
    memcpy(p, text, len);
    return send_to(n, client_id, NET_NOTICE, body, (int)(len + 1));
}

bool net_kick(Net *n, int client_id, const char *reason) {
    if (!n || !n->host) return false;
    char text[NET_TEXT_MAX];
    snprintf(text, sizeof text, "Kicked: %.80s", reason && *reason ? reason : "by the host");
    pthread_mutex_lock(&n->lock);
    bool found = false;
    for (int i = 0; i < NET_MAX_CLIENTS; i++)
        if (n->clients[i].used && n->clients[i].id == client_id) {
            /* The notice goes first; the close makes the client's reader end. */
            size_t len = strlen(text);
            unsigned char body[NET_TEXT_MAX + 1], *p = body;
            put_u8(&p, (unsigned)len);
            memcpy(p, text, len);
            send_msg(n->clients[i].fd, NET_NOTICE, body, (int)(len + 1));
            shutdown(n->clients[i].fd, SHUT_RDWR);
            found = true;
        }
    pthread_mutex_unlock(&n->lock);
    return found;
}

bool net_ban_ip(Net *n, const char *ip) {
    if (!n || !n->host || !ip || !*ip) return false;
    pthread_mutex_lock(&n->lock);
    for (int i = 0; i < n->ban_count; i++)
        if (!strcmp(n->bans[i], ip)) {
            pthread_mutex_unlock(&n->lock);
            return true; /* already banned */
        }
    bool added = false;
    if (n->ban_count < NET_BAN_MAX) {
        snprintf(n->bans[n->ban_count], sizeof n->bans[0], "%.47s", ip);
        n->ban_count++;
        added = true;
    }
    pthread_mutex_unlock(&n->lock);
    return added;
}

bool net_ban_client(Net *n, int client_id) {
    char ip[48];
    if (!net_client_ip(n, client_id, ip, sizeof ip)) return false;
    if (!net_ban_ip(n, ip)) return false;
    return net_kick(n, client_id, "banned");
}

bool net_client_ip(Net *n, int client_id, char *out, size_t size) {
    if (!n || !n->host || !out || !size) return false;
    pthread_mutex_lock(&n->lock);
    bool found = false;
    for (int i = 0; i < NET_MAX_CLIENTS; i++)
        if (n->clients[i].used && n->clients[i].id == client_id) {
            snprintf(out, size, "%s", n->clients[i].ip);
            found = true;
        }
    pthread_mutex_unlock(&n->lock);
    return found;
}

const char *net_client_version(Net *n, int client_id) {
    static const char *empty = "";
    static char buf[24];
    if (!n || !n->host) return empty;
    pthread_mutex_lock(&n->lock);
    const char *out = empty;
    for (int i = 0; i < NET_MAX_CLIENTS; i++)
        if (n->clients[i].used && n->clients[i].id == client_id) {
            snprintf(buf, sizeof buf, "%s", n->clients[i].version);
            out = buf;
        }
    pthread_mutex_unlock(&n->lock);
    return out;
}

void net_expect_version(Net *n, const char *game_version) {
    if (!n || !n->host) return;
    pthread_mutex_lock(&n->lock);
    snprintf(n->expect_version, sizeof n->expect_version, "%.23s", game_version ? game_version : "");
    pthread_mutex_unlock(&n->lock);
}

bool net_send_world(Net *n, float time01, int weather) {
    if (!n || !n->host) return false;
    unsigned char body[5], *p = body;
    put_f32(&p, time01), put_u8(&p, (unsigned)weather);
    broadcast(n, NET_WORLD, body, 5, -1);
    return true;
}

bool net_send_teleport(Net *n, int client_id, Vector3 pos) {
    unsigned char body[12], *p = body;
    put_f32(&p, pos.x), put_f32(&p, pos.y), put_f32(&p, pos.z);
    return send_to(n, client_id, NET_TELEPORT, body, 12);
}

bool net_send_notice(Net *n, const char *text) {
    if (!n || !n->host) return false;
    size_t len = strlen(text);
    if (len >= NET_TEXT_MAX) len = NET_TEXT_MAX - 1;
    unsigned char body[NET_TEXT_MAX + 1], *p = body;
    put_u8(&p, (unsigned)len);
    memcpy(p, text, len);
    broadcast(n, NET_NOTICE, body, (int)(len + 1), -1);
    return true;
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
        ssize_t got =
            recvfrom(announce.fd, (char *)buf, sizeof buf - 1, 0, (struct sockaddr *)&from, &flen);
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
        sendto(announce.fd, (const char *)reply, (size_t)len, 0, (struct sockaddr *)&from, flen);
    }
    return NULL;
}

bool net_discovery_announce(bool start, Net *host, const char *world_name) {
    if (!start) {
        if (announce.fd < 0) return true;
        announce.running = false;
        if (announce.fd >= 0) shutdown(announce.fd, SHUT_RDWR);
        pthread_join(announce.thread, NULL);
        sock_close(announce.fd);
        announce.fd = -1;
        announce.host = NULL;
        return true;
    }
    if (announce.fd >= 0) return true; /* already announcing */
    net_startup();
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return false;
    int reuse = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuse, sizeof reuse);
#ifdef SO_REUSEPORT
    setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, (const char *)&reuse, sizeof reuse);
#endif
    struct sockaddr_in addr = { 0 };
    addr.sin_family = AF_INET;
    addr.sin_port = htons(NET_DISCOVERY_PORT);
    addr.sin_addr.s_addr = INADDR_ANY;
    if (bind(fd, (struct sockaddr *)&addr, sizeof addr)) {
        sock_close(fd);
        return false;
    }
    struct timeval tv = { .tv_sec = 0, .tv_usec = 200000 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof tv);
    announce.host = host;
    clean_name(announce.name, sizeof announce.name, world_name && *world_name ? world_name : "");
    announce.fd = fd;
    announce.running = true;
    if (pthread_create(&announce.thread, NULL, announce_thread, NULL)) {
        announce.running = false;
        announce.fd = -1;
        sock_close(fd);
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
        net_startup();
        int fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (fd >= 0) {
            int broadcast = 1;
            setsockopt(fd, SOL_SOCKET, SO_BROADCAST, (const char *)&broadcast, sizeof broadcast);
            struct timeval tv = { .tv_sec = 0, .tv_usec = 50000 };
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof tv);
            const char *probe = WLDP_MAGIC;
            struct sockaddr_in to = { 0 };
            to.sin_family = AF_INET;
            to.sin_port = htons(NET_DISCOVERY_PORT);
            to.sin_addr.s_addr = inet_addr("127.0.0.1"); /* same-machine hosts */
            sendto(fd, (const char *)probe, WLDP_PROBE_LEN, 0, (struct sockaddr *)&to, sizeof to);
            to.sin_addr.s_addr = inet_addr("255.255.255.255"); /* the LAN */
            sendto(fd, (const char *)probe, WLDP_PROBE_LEN, 0, (struct sockaddr *)&to, sizeof to);
            NetGame found[NET_JOIN_MAX];
            int count = 0;
            for (int hop = 0; hop < 8 && scan.running; hop++) { /* up to ~0.4 s */
                char buf[96];
                struct sockaddr_in from = { 0 };
                socklen_t flen = sizeof from;
                ssize_t got =
                    recvfrom(fd, (char *)buf, sizeof buf - 1, 0, (struct sockaddr *)&from, &flen);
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
            sock_close(fd);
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
