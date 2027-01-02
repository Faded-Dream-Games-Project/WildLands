/* LAN protocol over loopback: one host, two clients in this process. Join,
 * welcome, positions, block edits, chat, peer lists, refusal and leaving. */
#define _POSIX_C_SOURCE 200809L

#include "net.h"
#define TEST_VERSION "0.4.0"

#include <arpa/inet.h>
#include <assert.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void msleep(long ms) {
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

/* Drains n for up to seconds, calling visit on every event; stops early when
 * visit returns true. Returns true when an event matched. */
static bool wait_event(Net *n, bool (*visit)(NetEvent *, void *), void *ctx, double seconds) {
    double until = now() + seconds;
    while (now() < until) {
        NetEvent e;
        while (net_poll(n, &e)) {
            if (getenv("NET_TRACE")) fprintf(stderr, "  event kind %d from %d\n", (int)e.kind, e.from);
            if (visit(&e, ctx)) return true;
        }
        msleep(2);
    }
    return false;
}

typedef struct { Net *host; int welcomed; } HostCtx;
static bool host_visit(NetEvent *e, void *ctx) {
    HostCtx *h = ctx;
    if (e->kind == NET_HELLO) {
        h->welcomed++;
        assert(net_welcome(h->host, e->from, 4242, 3, -5, 7, .25f, NET_WELCOME_SEASONS));
    }
    return false;
}
static bool always_host(NetEvent *e, void *ctx) { return host_visit(e, ctx); }

static bool is_welcome(NetEvent *e, void *ctx) {
    int *id = ctx;
    if (e->kind != NET_WELCOME) return false;
    assert(e->seed == 4242 && e->origin_x == 3 && e->origin_y == -5 && e->origin_z == 7 && e->time01 == .25f);
    assert(e->flags == NET_WELCOME_SEASONS); /* the flags byte survives the round trip */
    *id = e->your_id;
    return true;
}

typedef struct { NetKind kind; int from; int x, y, z, id; const char *text; NetEvent last; } Want;
static bool want(NetEvent *e, void *ctx) {
    Want *w = ctx;
    if (e->kind != w->kind || (w->from && e->from != w->from)) return false;
    if (w->kind == NET_EDIT) assert(e->x == w->x && e->y == w->y && e->z == w->z && (int)e->id == w->id);
    if (w->kind == NET_CHAT) assert(!strcmp(e->text, w->text));
    if (w->kind == NET_POS) assert(e->pos.x == 1 && e->pos.y == 2 && e->pos.z == 3);
    w->last = *e;
    return true;
}

static bool count_peers(NetEvent *e, void *ctx) {
    int *count = ctx;
    if (e->kind != NET_PEERS) return false;
    assert(e->peer_count >= 1 && e->peers[0].id == 0);
    for (int i = 0; i < e->peer_count; i++) assert(e->peers[i].name[0]);
    *count = e->peer_count;
    return true;
}

int main(void) {
    Net *host = net_host("127.0.0.1", 0);
    assert(host && net_is_host(host) && net_port(host) > 0);
    int port = net_port(host);
    Net *a = net_join("127.0.0.1", port, "Ann", TEST_VERSION), *b = net_join("127.0.0.1", port, "Ben", TEST_VERSION);
    assert(a && b && !net_is_host(a) && !net_send_pos(host, (Vector3){ 0 }, 0, 0)); /* host does not use client sends */
    HostCtx hc = { host, 0 };
    wait_event(host, always_host, &hc, 2); /* welcomes both */
    assert(hc.welcomed == 2);
    int id_a = -1, id_b = -1;
    assert(wait_event(a, is_welcome, &id_a, 3) && wait_event(b, is_welcome, &id_b, 3));
    assert(id_a >= 1 && id_b >= 1 && id_a != id_b && net_clients(host) == 2);
    /* Ann moves, edits a block and talks; the host sees it and Ben gets the edit and chat. */
    assert(net_send_pos(a, (Vector3){ 1, 2, 3 }, .5f, 0));
    assert(net_send_edit(a, 10, -20, 30, 5, 1));
    assert(net_send_chat(a, "hello from Ann"));
    Want pos = { 0 }, edit = { 0 }, chat = { 0 };
    pos.kind = NET_POS, pos.from = id_a;
    edit.kind = NET_EDIT, edit.from = id_a, edit.x = 10, edit.y = -20, edit.z = 30, edit.id = 5;
    chat.kind = NET_CHAT, chat.from = id_a, chat.text = "hello from Ann";
    assert(wait_event(host, want, &pos, 3) && wait_event(host, want, &edit, 3) && wait_event(host, want, &chat, 3));
    edit.from = id_a;
    assert(wait_event(b, want, &edit, 3) && wait_event(b, want, &chat, 3));
    assert(wait_event(a, want, &edit, 3)); /* the host echoes edits to everyone else too */
    /* The host's own line reaches every client as coming from the host; a
     * client cannot broadcast. */
    assert(!net_broadcast_chat(a, "nope") && net_broadcast_chat(host, "welcome both"));
    Want host_chat = { 0 };
    host_chat.kind = NET_CHAT, host_chat.text = "welcome both";
    assert(wait_event(a, want, &host_chat, 3) && host_chat.last.from == 0);
    assert(wait_event(b, want, &host_chat, 3) && host_chat.last.from == 0);
    /* The host lists everyone; Ben sees the host and Ann by name. */
    NetPeer peers[3] = { { .name = "Host" }, { 0 }, { 0 } };
    peers[1].id = id_a;
    snprintf(peers[1].name, sizeof peers[1].name, "Ann");
    peers[1].pos = (Vector3){ 1, 2, 3 }, peers[1].yaw = .5f;
    peers[2].id = id_b, snprintf(peers[2].name, sizeof peers[2].name, "Ben");
    assert(net_send_peers(host, peers, 3));
    int count = 0;
    assert(wait_event(b, count_peers, &count, 3) && count == 3);
    assert(!net_send_peers(a, peers, 3)); /* clients cannot */
    /* A client speaking the wrong protocol is refused with a reason. */
    int raw = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr = { 0 };
    addr.sin_family = AF_INET, addr.sin_port = htons((uint16_t)port), addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    assert(connect(raw, (struct sockaddr *)&addr, sizeof addr) == 0);
    unsigned char hello[] = { 9, 0, 0, 0, NET_HELLO, 99, 0, 0, 0, 3, 'B', 'a', 'd' }; /* length counts kind + body */
    assert(send(raw, hello, sizeof hello, 0) == sizeof hello);
    unsigned char reply[64] = { 0 };
    ssize_t got = recv(raw, reply, sizeof reply, 0);
    assert(got > 6 && reply[4] == NET_REFUSED && !strcmp((const char *)reply + 6, "protocol"));
    close(raw);
    msleep(20);
    assert(net_clients(host) == 2); /* the refused socket never became a client */
    /* Leaving: the host hears about it. */
    net_close(a);
    Want bye = { 0 };
    bye.kind = NET_BYE, bye.from = id_a;
    assert(wait_event(host, want, &bye, 3));
    msleep(10);
    assert(net_clients(host) == 1);
    net_close(b);

    /* Safety: a wrong game version is refused; banned addresses cannot
     * reconnect; flooding is cut off; and a client speaking host-only
     * kinds is dropped. */
    net_close(host);
    host = net_host("127.0.0.1", 0);
    port = net_port(host);
    net_expect_version(host, TEST_VERSION);
    hc = (HostCtx){ host, 0 }; /* the old pointer was freed by net_close */
    Net *wrong = net_join("127.0.0.1", port, "OldTimer", "0.0.1");
    assert(wrong);
    assert(wait_event(host, always_host, &hc, 2) == false && hc.welcomed == 0); /* never welcomed */
    NetEvent refused_ev;
    bool got_refusal = false;
    char refusal_text[NET_TEXT_MAX] = { 0 };
    for (int i = 0; i < 500 && !got_refusal; i++) {
        msleep(2);
        while (net_poll(wrong, &refused_ev))
            if (refused_ev.kind == NET_REFUSED) got_refusal = true, snprintf(refusal_text, sizeof refusal_text, "%s", refused_ev.text);
    }
    assert(got_refusal && !strcmp(refusal_text, "version"));
    net_close(wrong);
    /* Matching version joins fine and can be kicked with a reason. */
    Net *good = net_join("127.0.0.1", port, "OK", TEST_VERSION);
    assert(good);
    int good_id = -1;
    for (int i = 0; i < 800 && good_id < 0; i++) { /* wait for the HELLO */
        NetEvent probe;
        while (net_poll(host, &probe))
            if (probe.kind == NET_HELLO) {
                net_welcome(host, probe.from, 1, 0, 0, 0, 0, 0);
                good_id = probe.from;
            }
        msleep(2);
    }
    char ip[48];
    assert(good_id >= 0 && net_client_ip(host, good_id, ip, sizeof ip) && !strcmp(ip, "127.0.0.1"));
    assert(!strcmp(net_client_version(host, good_id), TEST_VERSION));
    assert(net_kick(host, good_id, "testing"));
    assert(wait_event(good, want, &(Want){ .kind = NET_BYE }, 3));
    net_close(good);
    /* Banning: the address is refused on reconnect. */
    assert(net_ban_ip(host, "127.0.0.1"));
    Net *banned_join = net_join("127.0.0.1", port, "Again", TEST_VERSION);
    assert(banned_join);
    bool banned_refusal = false;
    refusal_text[0] = 0;
    for (int i = 0; i < 500 && !banned_refusal; i++) {
        msleep(2);
        while (net_poll(banned_join, &refused_ev))
            if (refused_ev.kind == NET_REFUSED)
                banned_refusal = true, snprintf(refusal_text, sizeof refusal_text, "%s", refused_ev.text);
    }
    assert(banned_refusal && !strcmp(refusal_text, "banned"));
    net_close(banned_join);
    net_close(host);

    /* Rate limits: a burst far above the budget is cut off. */
    host = net_host("127.0.0.1", 0);
    port = net_port(host);
    Net *flood = net_join("127.0.0.1", port, "Flood", TEST_VERSION);
    assert(flood);
    hc = (HostCtx){ host, 0 };
    int welcomer_id = -1;
    for (int i = 0; i < 800 && welcomer_id < 0; i++) {
        NetEvent probe;
        while (net_poll(host, &probe))
            if (probe.kind == NET_HELLO) {
                net_welcome(host, probe.from, 1, 0, 0, 0, 0, 0);
                welcomer_id = probe.from;
            }
        msleep(2);
    }
    assert(welcomer_id >= 0);
    (void)welcomer_id;
    for (int i = 0; i < 200; i++) net_send_pos(flood, (Vector3){ i, 0, 0 }, 0, 0); /* the host cuts us off mid-burst */
    bool flood_cut = false;
    refusal_text[0] = 0;
    for (int i = 0; i < 800 && !flood_cut; i++) {
        msleep(2);
        while (net_poll(flood, &refused_ev))
            if (refused_ev.kind == NET_REFUSED)
                flood_cut = true, snprintf(refusal_text, sizeof refusal_text, "%s", refused_ev.text);
    }
    assert(flood_cut && !strcmp(refusal_text, "flood"));
    net_close(flood);
    net_close(host);

    /* LAN discovery: while the host announces, a scan finds it by name, port
     * and address (the scan also probes 127.0.0.1); after announcing stops,
     * the next scan cycles report nothing. A fresh host: the earlier ones
     * were closed by the hardening checks above. */
    host = net_host("127.0.0.1", 0);
    port = net_port(host);
    assert(host && port > 0);
    assert(net_discovery_announce(true, host, "Test World|with pipes"));
    assert(net_discover_start());
    NetGame games[NET_JOIN_MAX];
    int found = 0;
    for (int i = 0; i < 400 && !found; i++) { /* up to ~4 s for a scan cycle */
        msleep(10);
        int games_n = net_discover_list(games, NET_JOIN_MAX);
        for (int g = 0; g < games_n; g++)
            if (games[g].port == port && !strcmp(games[g].ip, "127.0.0.1")) found = games_n;
    }
    assert(found && !strcmp(games[0].name, "Test World with pipes")); /* '|' is stripped */
    assert(games[0].players >= 1);
    net_discovery_announce(false, NULL, NULL);
    int still = 1;
    for (int i = 0; i < 600 && still; i++) { /* two scan cycles without an answer */
        msleep(10);
        int games_n = net_discover_list(games, NET_JOIN_MAX);
        still = 0;
        for (int g = 0; g < games_n; g++)
            if (games[g].port == port && !strcmp(games[g].ip, "127.0.0.1")) still = 1;
    }
    assert(!still);
    net_discover_stop();
    assert(net_discover_list(games, NET_JOIN_MAX) == 0);
    net_close(host);
    /* Nothing listens there any more. */
    assert(!net_join("127.0.0.1", port, "Late", TEST_VERSION));
    assert(!net_poll(NULL, &(NetEvent){ 0 }) && net_port(NULL) == -1);
    puts("Network tests passed");
    return 0;
}
