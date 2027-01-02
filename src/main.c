#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#include <sys/wait.h>
#else
#include <process.h>
#endif
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <dirent.h>
#include <unistd.h>

#include "raylib.h"
#include "rlgl.h"
#include "raymath.h"
#include "background_save.h"

#include "assets.h"
#include "combat.h"
#include "blocks.h"
#include "bundle.h"
#include "drops.h"
#include "entity.h"
#include "command.h"
#include "hud.h"
#include "remote.h"
#include "inv_ui.h"
#include "workshop.h"
#include "inventory.h"
#include "items.h"
#include "menu.h"
#include "player.h"
#include "save.h"
#include "settings.h"
#include "sky.h"
#include "survival.h"
#include "survival_env.h"
#include "weather.h"
#include "render.h"
#include "ui.h"
#include "i18n.h"
#include "crash.h"
#include "mods.h"
#include "viewmodel.h"
#include "world.h"

#define AUTOSAVE_SECONDS 45.0
#define MAX_TOAST 160
#define SHOTS_DIR_NAME "screenshots"

typedef enum GameState {
    STATE_MENU = 0,
    STATE_PLAYING,
    STATE_PAUSED,
    STATE_DEAD /* death screen; the world keeps rendering behind it */
} GameState;

typedef struct Options {
    bool has_seed;
    uint32_t seed;
    const char *saves_override;
    char load_file[SAVE_FILE_MAX];
    char repair_file[SAVE_FILE_MAX];
    bool has_load;
    const char *world_name;
    bool safe_mode;
    int width, height;
    bool force_menu;
    const char *menu_screen;    /* "main", "worlds", "new" or "settings" */
    int settings_tab;          /* 0 video, 1 controls, 2 gameplay (for --menu-screen settings) */
    int max_frames;
    const char *shot_path;
    const char *script_path; /* --script: input playback for smoke tests */
    bool pos_override;
    double pos_x, pos_y, pos_z;
    bool look_override;
    float look_yaw, look_pitch;
    bool fly_start;
    bool start_paused;
    bool start_inventory;
    float spin_dps;
    bool time_override;
    float days;
    const char *weather, *realm;
    bool seasons;
    int difficulty; /* Difficulty for --world and temporary worlds, -1 = Normal */
    int die_type;   /* testing: apply a lethal hit of this DamageType on the first frame, -1 = none */
    bool edit_override;
    long long edit_x, edit_y, edit_z;
    int edit_id;
    int server_port;      /* --server PORT: host without playing (hidden window) */
    const char *say_text; /* testing: submit this chat line after a delay */
    const char *op_list;  /* --op NAME,NAME: operators besides the host */
    const char *player_name; /* --name: the joining player's name */
} Options;

/* A client's record on the host: last known pose and an inventory mirror. */
typedef struct LanClient {
    bool valid;
    Vector3 pos;
    float yaw, pitch;
    Inventory inv;   /* the host's copy, updated by the client's syncs */
    double hurt_cd;  /* seconds until contact damage may be sent again */
} LanClient;

typedef struct Game {
    Assets assets;
    World world;
    Ecs ecs;                    /* entity store: creatures, drops and arrows */
    Critters critters;
    Audio audio;
    Mods mods;
    int mods_count;
    Net *net;        /* LAN session while playing */
    float net_timer; /* seconds until the next position update */
    RemoteBlend remote;            /* client: snapshot targets per entity slot */
    LanClient lan[NET_MAX_CLIENTS + 1]; /* host: per-client pose and inventory mirror */
    double inv_timer;              /* client: seconds until the inventory sync check */
    uint32_t inv_crc_sent;         /* client: inventory version the host last received */
    int raid_notice, boss_notice;  /* host: counters already announced to clients */
    bool server;                    /* --server: host without playing */
    bool said;                      /* --say submitted */
    char op_names[8][NET_NAME_MAX]; /* storage for operator names */
    const char *ops[8];             /* pointers into op_names (command_allowed's type) */
    int op_count;
    Player player;
    Survival survival;          /* health, hunger, stamina, effects and world rules */
    SurvivalEnv env;            /* last sampled surroundings */
    Vector3 last_feet;          /* previous position, for movement and falls */
    Inventory inv;
    ItemDrops drops;
    Projectiles projectiles;    /* arrows in flight */
    ViewModel view;             /* first-person hand and held item */
    InventoryUI inv_ui;
    Workshop work;
    Menu menu;
    SaveInfo saves[SAVE_LIST_MAX];
    int save_count;
    SaveData session;              /* metadata for the active gameplay world */
    char saves_dir[1200];
    char settings_path[1300];
    char shots_dir[1200];
    Settings settings;             /* live settings (menu edits a copy) */
    Keybinds binds;
    Sky sky;
    Weather weather;
    GameState state;
    double session_clock_start;    /* GetTime() at the last save/creation */
    bool persistent;               /* true when session.file is a real save on disk */
    double run_time;               /* menu backdrop animation time */
    char toast[MAX_TOAST];
    float toast_timer;
    int autosave_count;
    BackgroundSave *writer;
    int input_guard;               /* frames to ignore player input after capturing the mouse */
    bool shot_mode;                /* F2 photo mode: HUD hidden for one frame */
    double autosave_timer;
    float tip_time;
#ifndef _WIN32
    pid_t folder_process;
#endif
    bool first_run;                /* welcome toast on the first session */
    double traveled_blocks;        /* distance walked this session (stats) */
    float walk_remainder;          /* partial blocks carried into the walking statistic */
    Vector3 last_pos_for_stats;
} Game;

/* ------------------------------------------------------------------------- */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------- */

static void print_usage(const char *prog) {
    printf("WildLands (early prototype)\n");
    printf("Usage: %s [options]\n", prog);
    printf("\n");
    printf("  --menu              start at the main menu (default)\n");
    printf("  --world NAME        create a new saved world and start playing it\n");
    printf("  --load FILE         start playing a saved world from the saves folder\n");
    printf("  --seed N            world seed (for --world, the menu backdrop, or a test world)\n");
    printf("  --saves DIR         override the saves folder (default: saved_worlds next to the executable)\n");
    printf("  --host PORT         open the world to other players on the network\n");
    printf("  --join IP:PORT      join another player's world (temporary copy of the host's world)\n");
    printf("  --window WxH        initial window size, minimum 800x500\n");
    printf("  --safe-mode         use a smaller window without MSAA or HiDPI\n");
#ifdef __linux__
    printf("  --gpu MODE          Mesa graphics: integrated, discrete or software\n");
#endif
    printf("  --help              show this help\n");
    printf("\n");
    printf("Testing options:\n");
    printf("  --menu-screen NAME  main, worlds, new, join, settings, mods, news, credits or import\n");
    printf("  --server PORT       host a saved world without playing (hidden window; needs a display session)\n");
    printf("  --name NAME         the player name used when joining (default Player)\n");
    printf("  --op NAME,NAME      operators allowed host commands on a --server\n");
    printf("  --frames N          run N frames then exit\n");
    printf("  --screenshot PATH   save a screenshot while running\n");
    printf("  --realm NAME        surface, aether, hollow or beyond\n");
    printf("  --seasons           enable seasonal terrain for this world\n");
    printf("  --difficulty NAME   peaceful, easy, normal, hard or hardcore\n");
    printf("  --weather NAME      set weather (e.g. Thunderstorm, Fog or Blizzard)\n");
    printf("  --time DAYS         set the sky clock (0 sunrise, .25 noon, .75 midnight)\n");
    printf("  --pos X,Y,Z         override the initial player position\n");
    printf("  --look YAW,PITCH    override the initial view in degrees\n");
    printf("  --fly               start in flying mode\n");
    printf("  --start-inventory   start with inventory open\n");
    printf("  --start-paused      start with the pause menu open\n");
    printf("  --spin DEG_PER_SEC  continuously rotate the view\n");
    printf("  --edit X,Y,Z,ID     apply a block edit after starting (testing saves)\n");
    printf("  --repair FILE       salvage a damaged world into '<name> (repaired).wlw' and exit\n");
    printf("  --script FILE       play input commands (wait/key/move/click/shot/quit) and exit\n");
    printf("\n");
    printf("Without --menu/--world/--load the game opens the main menu. Passing --seed,\n");
    printf("--pos, --look, --fly or --spin starts a temporary unsaved world directly.\n");
    printf("\n");
    printf("Assets are loaded at runtime from the 'assets' folder next to the\n");
    printf("executable (for example build/bin/assets). Set WILDLANDS_ASSETS to override it.\n");
    printf("Worlds are saved in 'saved_worlds' next to the executable. Set WILDLANDS_SAVES\n");
    printf("or pass --saves DIR to store them somewhere else.\n");
}

static double now_seconds(void) {
    return GetTime();
}

static uint64_t now_unix(void) {
    return (uint64_t)time(NULL);
}

static uint32_t random_seed(void) {
    uint64_t x = (uint64_t)time(NULL);
    x ^= (uint64_t)clock() * 0x9e3779b97f4a7c15ULL;
    x ^= (uint64_t)(uintptr_t)&x * 0xbf58476d1ce4e5b9ULL;
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    x ^= x >> 31;
    uint32_t s = (uint32_t)(x ^ (x >> 32));
    if (s == 0) s = 0x51ed270bu;
    return s;
}

static uint32_t normalize_seed(uint32_t seed) {
    return seed ? seed : 0x51ed270bu;
}

static void set_toast(Game *g, const char *msg, float seconds) {
    snprintf(g->toast, sizeof(g->toast), "%.*s", (int)sizeof(g->toast) - 1, msg ? msg : "");
    g->toast_timer = seconds;
}

static void welcome(Game *g) {
    if (!g->first_run) return;
    g->first_run = false;
    set_toast(g,
              TextFormat("Welcome to WildLands! %s for help, %s to pause.",
                         keybinds_name(g->binds.keys[BIND_TOGGLE_HELP]),
                         keybinds_name(g->binds.keys[BIND_PAUSE])),
              5);
}

static void init_starter_inventory(Inventory *inv) {
    inventory_init(inv);
    /* A small kit lets new players build right away without skipping crafting:
     * break trees/stone to gather more, or turn planks into sticks and tables. */
    inventory_add(inv, BLOCK_PLANKS, 16);
    inventory_add(inv, BLOCK_TORCH, 4);
}

/* True when a crafting table block is within roughly 4.5 blocks of the player. */
static bool crafting_table_near(const World *w, Vector3 feet) {
    int bx = (int)floorf(feet.x);
    int by = (int)floorf(feet.y + 0.9f);
    int bz = (int)floorf(feet.z);
    const int reach = 4;
    for (int dy = -reach; dy <= reach; dy++) {
        int y = by + dy;
        for (int dz = -reach; dz <= reach; dz++) {
            for (int dx = -reach; dx <= reach; dx++) {
                int x = bx + dx;
                int z = bz + dz;
                if (world_block(w, x, y, z) != BLOCK_CRAFTING_TABLE) continue;
                float cx = (float)x + 0.5f - feet.x;
                float cy = (float)y + 0.5f - (feet.y + 0.9f);
                float cz = (float)z + 0.5f - feet.z;
                if (cx * cx + cy * cy + cz * cz <= 4.5f * 4.5f) return true;
            }
        }
    }
    return false;
}

/* Closes the inventory screen, returns held/crafting items and spills any
 * overflow as item drops at the player's feet. */
static void close_inventory_ui(Game *g) {
    ItemStack leftovers[INV_UI_MAX_LEFTOVERS];
    int n = inv_ui_close(&g->inv_ui, &g->inv, leftovers, INV_UI_MAX_LEFTOVERS);
    for (int i = 0; i < n; i++) {
        if (stack_is_empty(&leftovers[i])) continue;
        Vector3 p = { g->player.pos.x, g->player.pos.y + 1.0f, g->player.pos.z };
        drops_stack(&g->drops, p, leftovers[i]);
    }
}

#define AI_PATHS_PER_TICK 3 /* routes computed per entity tick, across all creatures */

/* Creature minds ask the game to open doors and to break wooden barriers at
 * local cells; the world is edited through the regular paths. */
static void ai_open_door(void *ctx, int x, int y, int z) {
    Workshop *a = ctx;
    machine_use(a, (Coord){ a->world->origin.x * 16 + x, a->world->origin.y * 16 + y, a->world->origin.z * 16 + z });
}

static void ai_smash(void *ctx, int x, int y, int z) {
    World *w = ctx;
    Coord at = { w->origin.x * 16 + x, w->origin.y * 16 + y, w->origin.z * 16 + z };
    world_edit(w, (BlockEdit){ at.x, at.y, at.z, BLOCK_AIR });
}

/* One entity step: the physics pass of the fixed 20 Hz tick, then the mind,
 * drop and projectile systems. Arrows hit creatures through the workshop's
 * target list, which is rebuilt before the tick and applied after it. */
/* A boss slam: hurts the player when they stand within the radius. */
static void ai_smite(void *ctx, float x, float y, float z, float radius, float damage) {
    Game *g = ctx;
    Vector3 at = { x, y, z };
    if (Vector3Distance(g->player.pos, at) > radius) return;
    survival_hit(&g->survival, damage * damage_scale(g->survival.rules.difficulty), DMG_MOB, "the Hollow Warden", 0);
}

static int lan_port_wanted;      /* --host <port> */
static char lan_join_wanted[80]; /* --join <ip:port> */

/* Splits "ip:port" (either part optional; defaults 127.0.0.1 and 7777). */
static void lan_parse(const char *text, char *ip, size_t ip_size, int *port) {
    *port = 7777;
    snprintf(ip, ip_size, "127.0.0.1");
    const char *colon = strchr(text, ':');
    if (colon) {
        int host_len = (int)(colon - text);
        if (host_len) snprintf(ip, ip_size, "%.*s", host_len < (int)ip_size - 1 ? host_len : (int)ip_size - 1, text);
        *port = atoi(colon + 1);
    } else if (*text) {
        snprintf(ip, ip_size, "%.63s", text);
    }
    if (*port <= 0 || *port > 65535) *port = 7777;
}

/* Who sent a relayed message: the host's own name table, or the peer list. */
static const char *lan_name(Game *g, int id) {
    static char fallback[24];
    if (!id) return "Host";
    const char *name = net_is_host(g->net) ? net_client_name(g->net, id) : NULL;
    if (!name)
        for (int i = 0; i < g->work.peer_count; i++)
            if (g->work.peers[i].id == id) name = g->work.peers[i].name;
    if (name && name[0]) return name;
    snprintf(fallback, sizeof fallback, "Player %d", id);
    return fallback;
}

static bool start_new_world(Game *g, const char *name, uint32_t seed, bool persistent, bool seasons,
                            int difficulty, char *err, size_t err_size);

/* Opens this world to the LAN: host socket, workshop wiring and discovery.
 * Clients must run the same game version; a mismatch is refused at hello. */
static bool lan_open(Game *g, int port) {
    if (g->net) return false;
    g->net = net_host("0.0.0.0", port);
    if (!g->net) return false;
    net_expect_version(g->net, WILDLANDS_VERSION);
    workshop_set_net(&g->work, g->net);
    net_discovery_announce(true, g->net, g->persistent ? g->session.name : "Temporary world");
    TraceLog(LOG_INFO, "LAN: hosting on port %d", net_port(g->net));
    return true;
}

/* Closes a LAN session (hosting or joined). Stops the discovery answerer
 * before the session: it reads the session's port and player count. */
static void lan_close(Game *g) {
    net_discovery_announce(false, NULL, NULL);
    if (g->net) net_close(g->net);
    g->net = NULL;
    workshop_set_net(&g->work, NULL);
}

static Vector3 relative_to(World *w, Coord at); /* defined with the world helpers */

/* A refusal reason in plain words. */
static const char *lan_refusal_text(const char *reason) {
    if (strcmp(reason, "full") == 0) return "That world is full";
    if (strcmp(reason, "version") == 0) return "The host runs a different WildLands version";
    if (strcmp(reason, "protocol") == 0) return "The host speaks a different protocol";
    if (strcmp(reason, "banned") == 0) return "You are banned from that world";
    return "The host refused the connection";
}

/* Moves this player to an absolute world position. */
static void teleport_player(Game *g, Vector3 world_pos) {
    Coord at = { (int64_t)floorf(world_pos.x), (int64_t)floorf(world_pos.y), (int64_t)floorf(world_pos.z) };
    g->world.origin = chunk_of(at.x, at.y, at.z);
    g->player.pos = relative_to(&g->world, at);
    g->player.vel = (Vector3){ 0 };
    world_prepare_area(&g->world, g->player.pos);
    g->last_pos_for_stats = g->player.pos;
    g->last_feet = g->player.pos;
    critters_clear(&g->critters); /* the spawner refills around the destination */
    critters_spawn_initial(&g->critters, &g->world, g->player.pos);
}

/* A message for one player: the host player sees it locally, a client gets a
 * network notice. Always logged (the dedicated server's console). */
static void lan_reply(Game *g, int to, const char *text) {
    TraceLog(LOG_INFO, "LAN reply to %d: %s", to, text);
    if (to == 0) feedback(&g->work, text);
    else net_send_notice_to(g->net, to, text);
}

/* The client id behind a player name, -1 when nobody matches. */
static int lan_client_by_name(Game *g, const char *name) {
    for (int id = 1; id <= NET_MAX_CLIENTS; id++)
        if (strcmp(net_client_name(g->net, id), name) == 0 && g->lan[id].valid) return id;
    return -1;
}

/* Executes a parsed command for the sender (id 0 = the host player). */
static void lan_command(Game *g, int from, const Command *c, const char *sender) {
    if (!command_allowed(c, from == 0, sender, (const char *const *)g->ops, g->op_count)) {
        lan_reply(g, from, "Only the host may do that");
        return;
    }
    char line[128];
    switch (c->kind) {
    case CMD_HELP:
        lan_reply(g, from, command_help());
        break;
    case CMD_TP:
        if (from == 0) teleport_player(g, (Vector3){ c->x, c->y, c->z });
        else net_send_teleport(g->net, from, (Vector3){ c->x, c->y, c->z });
        snprintf(line, sizeof line, "Teleported to %.0f %.0f %.0f", c->x, c->y, c->z);
        lan_reply(g, from, line);
        break;
    case CMD_TIME:
        g->sky.time01 = c->time01;
        snprintf(line, sizeof line, "Time set to %.2f", c->time01);
        lan_reply(g, from, line);
        break;
    case CMD_WEATHER:
        weather_force(&g->weather, (WeatherKind)c->weather);
        snprintf(line, sizeof line, "Weather set to %s", weather_name(&g->weather));
        lan_reply(g, from, line);
        break;
    case CMD_GIVE: {
        ItemId id = item_from_name(c->item);
        if (!id) {
            snprintf(line, sizeof line, "No item called '%s'", c->item);
            lan_reply(g, from, line);
            break;
        }
        if (from == 0) {
            inventory_add(&g->inv, id, c->count);
            feedback(&g->work, TextFormat("Given %s x%d", item_name(id), c->count));
        } else {
            net_send_grant(g->net, from, &(NetItem){ id, c->count, 0, 0, 0 });
        }
        snprintf(line, sizeof line, "Given %s x%d", item_name(id), c->count);
        TraceLog(LOG_INFO, "LAN reply to %d: %s", from, line);
        break;
    }
    case CMD_KICK:
    case CMD_BAN: {
        if (strcmp(c->target, "Host") == 0 || strcmp(c->target, "Server") == 0) {
            lan_reply(g, from, "The host cannot be kicked");
            break;
        }
        int id = lan_client_by_name(g, c->target);
        if (id < 0) {
            snprintf(line, sizeof line, "No player called '%s'", c->target);
            lan_reply(g, from, line);
            break;
        }
        if (c->kind == CMD_KICK) net_kick(g->net, id, "by command");
        else net_ban_client(g->net, id);
        snprintf(line, sizeof line, "%s %s", c->kind == CMD_KICK ? "Kicked" : "Banned", c->target);
        lan_reply(g, from, line);
        break;
    }
    default:
        break;
    }
}

/* A chat line this player typed (or --say submitted): commands run locally
 * when we are the host, otherwise they travel to the host like chat. */
static void lan_chat(Game *g, const char *text) {
    if (!text[0]) return;
    if (text[0] == '/') {
        Command c = command_parse(text);
        if (c.error[0]) { /* malformed: show why, send nothing */
            feedback(&g->work, c.error);
            return;
        }
        if (!g->net || net_is_host(g->net)) lan_command(g, 0, &c, g->server ? "Server" : "Host");
        else net_send_chat(g->net, text); /* the host parses and answers */
        return;
    }
    if (g->net && net_is_host(g->net)) {
        net_broadcast_chat(g->net, text);
        feedback(&g->work, TextFormat("Host: %s", text));
    } else if (g->net) {
        net_send_chat(g->net, text);
    } else {
        feedback(&g->work, text); /* single player: just show the line */
    }
}

/* Connects to a host, waits for its WELCOME and loads a temporary copy of its
 * world (same seed, seasons and clock), so the joining player's saves are
 * never touched. err is set when the join fails. */
static bool start_joined_world(Game *g, const char *ip, int port, const char *player_name, char *err,
                               size_t err_size) {
    err[0] = 0;
    g->net = net_join(ip, port, player_name && *player_name ? player_name : "Player", WILDLANDS_VERSION);
    NetEvent host = { 0 };
    bool welcomed = false;
    if (g->net)
        for (int i = 0; i < 1500 && !welcomed && !err[0]; i++) { /* up to ~3 s */
            NetEvent e;
            while (net_poll(g->net, &e)) {
                if (e.kind == NET_WELCOME)
                    welcomed = true, host = e;
                else if (e.kind == NET_REFUSED)
                    snprintf(err, err_size, "%s", lan_refusal_text(e.text));
                else if (e.kind == NET_BYE)
                    snprintf(err, err_size, "The host closed the connection");
            }
            if (!welcomed && !err[0]) WaitTime(.002);
        }
    if (!g->net) {
        snprintf(err, err_size, "Could not reach a host at %s:%d", ip, port);
        return false;
    }
    if (!welcomed && !err[0]) snprintf(err, err_size, "No answer from %s:%d", ip, port);
    if (!welcomed) {
        lan_close(g);
        return false;
    }
    bool seasons = (host.flags & NET_WELCOME_SEASONS) != 0;
    if (!start_new_world(g, NULL, host.seed, false, seasons, -1, err, err_size)) {
        lan_close(g);
        return false;
    }
    g->sky.time01 = host.time01;
    critters_clear(&g->critters); /* the host owns every creature from here on */
    remote_blend_init(&g->remote);
    workshop_set_net(&g->work, g->net);
    feedback(&g->work, "Joined the host's world");
    TraceLog(LOG_INFO, "LAN: welcomed as client %d", net_id(g->net));
    return true;
}

/* LAN session: starts it when asked, drains events (block edits, chat,
 * positions, entity replication), sends this player's position ten times a
 * second and, on the host, a snapshot of the world it owns. */
static void net_tick(Game *g, float dt) {
    if (!g->net && lan_port_wanted > 0) {
        /* Hosting; a failed start (port busy) is retried once a second. */
        g->net_timer -= dt;
        if (g->net_timer > 0) return;
        g->net_timer = 1;
        if (!lan_open(g, lan_port_wanted)) {
            feedback(&g->work, TextFormat("Port %d is busy; retrying", lan_port_wanted));
            return;
        }
        feedback(&g->work, TextFormat("World opened on port %d", net_port(g->net)));
    }
    Net *n = g->net;
    if (!n) return;
    Coord o = g->world.origin;
    bool host = net_is_host(n);
    NetEvent e;
    while (net_poll(n, &e)) {
        switch (e.kind) {
        case NET_HELLO: {
            net_welcome(n, e.from, g->session.seed, o.x, o.y, o.z, g->sky.time01,
                        g->world.seasons ? NET_WELCOME_SEASONS : 0u);
            feedback(&g->work, TextFormat("%s joined", e.text));
            TraceLog(LOG_INFO, "LAN: client %d (%s) joined", e.from, e.text);
            /* The host owns inventories: a joining player starts with the
             * standard kit, assigned here and sent down. */
            LanClient *lc = e.from >= 0 && e.from <= NET_MAX_CLIENTS ? &g->lan[e.from] : NULL;
            if (lc) {
                memset(lc, 0, sizeof *lc);
                lc->valid = true;
                init_starter_inventory(&lc->inv);
                NetItem items[NET_INV_SLOTS] = { 0 };
                for (int i = 0; i < NET_INV_SLOTS && i < INVENTORY_SLOTS; i++)
                    items[i] = (NetItem){ lc->inv.slots[i].id, lc->inv.slots[i].count, lc->inv.slots[i].wear,
                                          lc->inv.slots[i].mods, lc->inv.slots[i].tag };
                net_send_inventory(n, e.from, items, INVENTORY_SLOTS);
            }
            break;
        }
        case NET_WELCOME:
            feedback(&g->work, "Joined the host's world");
            TraceLog(LOG_INFO, "LAN: welcomed as client %d", net_id(n));
            break;
        case NET_REFUSED:
            feedback(&g->work, TextFormat("Refused: %s", e.text));
            lan_close(g);
            return;
        case NET_EDIT: {
            /* World coordinates to the local frame; applied without echoing. */
            g->work.applying_remote = true;
            world_edit(&g->world, (BlockEdit){ e.x - o.x * 16, e.y - o.y * 16, e.z - o.z * 16, (BlockId)e.id,
                                               (uint16_t)e.state });
            g->work.applying_remote = false;
            break;
        }
        case NET_CHAT: {
            const char *sender = lan_name(g, e.from);
            if (e.text[0] == '/') { /* a command from a client: we execute it */
                Command c = command_parse(e.text);
                if (c.error[0]) lan_reply(g, e.from, c.error);
                else lan_command(g, e.from, &c, sender);
                break;
            }
            feedback(&g->work, TextFormat("%s: %s", sender, e.text));
            break;
        }
        case NET_POS: {
            workshop_peer_moved(&g->work, e.from, e.pos, e.yaw, e.pitch, net_client_name(n, e.from));
            LanClient *lc = e.from >= 0 && e.from <= NET_MAX_CLIENTS ? &g->lan[e.from] : NULL;
            if (lc) lc->valid = true, lc->pos = e.pos, lc->yaw = e.yaw, lc->pitch = e.pitch;
            break;
        }
        case NET_PEERS: {
            Workshop *a = &g->work;
            for (int i = 0; i < e.peer_count; i++)
                if (e.peers[i].id != net_id(n))
                    workshop_peer_moved(a, e.peers[i].id, e.peers[i].pos, e.peers[i].yaw, e.peers[i].pitch,
                                        e.peers[i].name);
            break;
        }
        case NET_STATE:
            /* The host's entities replace everything we simulate locally. */
            remote_apply(&g->critters, &g->drops, &g->projectiles, &g->remote, e.critters, e.critter_count, e.drops,
                         e.drop_count, e.shots, e.shot_count, o.x, o.y, o.z);
            break;
        case NET_STRIKE: {
            /* A client's melee: apply it here, where the creature lives. */
            bool died = workshop_remote_strike(&g->work, e.slot, e.damage, e.critical, e.knockback, e.stun,
                                               e.ailment);
            net_send_ack(n, e.from, e.slot, e.damage, e.critical, died);
            break;
        }
        case NET_ACK: {
            /* Our strike landed: flash the local copy; count the defeat. */
            Workshop *a = &g->work;
            if (e.slot >= 0 && e.slot < MAX_CRITTERS && a->critters->items[e.slot].active) {
                Critter *c = a->critters->items + e.slot;
                c->hurt = fmaxf(c->hurt, .3f);
                if (e.died) {
                    c->dying = 1.2f;
                    rig_player_set(&c->player, &a->critters->rigs[c->kind], CRIG_DIE);
                    workshop_defeated(a, c);
                    feedback(a, "Defeated");
                }
            }
            a->hit_marker = .18f;
            break;
        }
        case NET_FIRE: {
            /* The host owns projectiles: spawn this client's arrow. */
            Vector3 from = { e.pos.x - o.x * 16, e.pos.y - o.y * 16, e.pos.z - o.z * 16 };
            projectiles_fire(&g->projectiles, from.x, from.y, from.z, e.dir.x, e.dir.y, e.dir.z, e.yaw, e.damage,
                             (ArrowType)(e.id % ARROW_TYPE_COUNT));
            if (g->work.audio) audio_play(g->work.audio, SFX_BOW, .6f);
            break;
        }
        case NET_PICKUP: {
            /* Grant the drop to the asking client and remove it here. */
            if (e.slot >= 0 && e.slot < MAX_ITEM_DROPS && g->drops.items[e.slot].active) {
                ItemDropEntity *d = g->drops.items + e.slot;
                NetItem item = { d->id, d->count, d->wear, d->mods, d->tag };
                net_send_grant(n, e.from, &item);
                drops_remove(&g->drops, d);
            }
            break;
        }
        case NET_GRANT: {
            /* An item the host handed us (a granted pickup). */
            ItemStack stack = { e.items[0].id, e.items[0].count, e.items[0].wear, e.items[0].mods, e.items[0].tag };
            int taken = stack.count - fmaxf(0, inventory_add_stack(&g->inv, stack));
            if (taken > 0) {
                if (g->work.audio) audio_play(g->work.audio, SFX_PICKUP, .5f);
                progress_add(&g->session.progress, STAT_ITEMS_PICKED_UP, (uint64_t)taken);
                if (stack.id == BLOCK_LOG) progress_add(&g->session.progress, STAT_LOGS_COLLECTED, (uint64_t)taken);
            }
            break;
        }
        case NET_DAMAGE: {
            /* A creature the host owns wounded us. */
            float block = 1 - (1 - workshop_protection(&g->work)) *
                                 combat_block_factor(&g->survival, g->player.blocking);
            survival_hit(&g->survival, e.damage, e.damage_type, e.text[0] ? e.text : "a creature", block);
            if (g->work.audio) audio_play(g->work.audio, SFX_HURT, .7f);
            break;
        }
        case NET_FEED: {
            if (e.slot >= 0 && e.slot < MAX_CRITTERS && g->critters.items[e.slot].active)
                critter_feed(&g->critters, g->critters.items + e.slot, e.items[0].id, NULL, 0);
            break;
        }
        case NET_INV: {
            if (host) {
                LanClient *lc = e.from >= 0 && e.from <= NET_MAX_CLIENTS ? &g->lan[e.from] : NULL;
                if (lc)
                    for (int i = 0; i < e.item_count && i < INVENTORY_SLOTS; i++)
                        lc->inv.slots[i] = (ItemStack){ e.items[i].id, e.items[i].count, e.items[i].wear,
                                                        e.items[i].mods, e.items[i].tag };
            } else {
                /* The host's copy wins (the joining kit). */
                for (int i = 0; i < INVENTORY_SLOTS; i++) g->inv.slots[i] = (ItemStack){ 0 };
                for (int i = 0; i < e.item_count && i < INVENTORY_SLOTS; i++)
                    g->inv.slots[i] = (ItemStack){ e.items[i].id, e.items[i].count, e.items[i].wear, e.items[i].mods,
                                                   e.items[i].tag };
                feedback(&g->work, "The host equipped you with a starter kit");
            }
            break;
        }
        case NET_DROP_CMD: {
            /* A client dropped an item into the world we own. */
            Vector3 at = { e.pos.x - o.x * 16, e.pos.y - o.y * 16, e.pos.z - o.z * 16 };
            drops_spawn(&g->drops, at, e.items[0].id, e.items[0].count);
            break;
        }
        case NET_WORLD:
            g->sky.time01 = e.time01;
            if (e.weather != (int)g->weather.kind) weather_force(&g->weather, (WeatherKind)e.weather);
            break;
        case NET_TELEPORT:
            teleport_player(g, e.pos);
            feedback(&g->work, "Teleported");
            break;
        case NET_NOTICE:
            TraceLog(LOG_INFO, "LAN: notice: %s", e.text);
            feedback(&g->work, e.text);
            break;
        case NET_BYE:
            if (e.from) {
                workshop_peer_gone(&g->work, e.from);
                if (e.from <= NET_MAX_CLIENTS) g->lan[e.from].valid = false;
                feedback(&g->work, TextFormat("%s left", lan_name(g, e.from)));
            } else {
                TraceLog(LOG_INFO, "LAN: disconnected from the host (bye)");
                feedback(&g->work, "Disconnected from the host");
                lan_close(g);
                return;
            }
            break;
        default:
            break;
        }
    }
    g->net_timer -= dt;
    if (g->net_timer > 0) return;
    g->net_timer = .1f;
    Vector3 at = { o.x * 16 + g->player.pos.x, o.y * 16 + g->player.pos.y, o.z * 16 + g->player.pos.z };
    if (host) {
        NetPeer peers[NET_MAX_CLIENTS + 1];
        int count = 1;
        peers[0] = (NetPeer){ 0, "Host", at, g->player.yaw, g->player.pitch, 0 };
        for (int i = 0; i < g->work.peer_count && count < NET_MAX_CLIENTS + 1; i++) peers[count++] = g->work.peers[i];
        net_send_peers(n, peers, count);
        net_send_world(n, g->sky.time01, (int)g->weather.kind); /* /time and /weather reach everyone */
        /* The world we own, streamed: creatures, drops and arrows. */
        NetCritter nc[NET_MAX_STATE_CRITTERS];
        NetDrop nd[NET_MAX_STATE_DROPS];
        NetShot ns[NET_MAX_STATE_SHOTS];
        int cn, dn, sn;
        remote_snapshot(&g->critters, &g->drops, &g->projectiles, o.x, o.y, o.z, nc, &cn, nd, &dn, ns, &sn);
        net_send_state(n, nc, cn, nd, dn, ns, sn);
        /* Contact damage against remote players, using the same rule as the
         * local one (the client's own armour applies on arrival). */
        if (!g->session.workshop.creative && !survival_has(&g->survival, FX_INVISIBILITY)) {
            for (int id = 1; id <= NET_MAX_CLIENTS; id++) {
                LanClient *lc = &g->lan[id];
                if (!lc->valid) continue;
                lc->hurt_cd -= .1f;
                if (lc->hurt_cd > 0) continue;
                const Critter *threat = critters_threat(&g->critters, lc->pos, 1.6f);
                if (threat) {
                    float amount = critter_damage(threat) * damage_scale(g->survival.rules.difficulty);
                    net_send_damage(n, id, amount, DMG_MOB, critter_name(threat));
                    lc->hurt_cd = 1;
                }
            }
        }
        /* Announce raids and waking bosses to everyone. */
        if (g->critters.raids != g->raid_notice) {
            g->raid_notice = g->critters.raids;
            net_send_notice(n, "Raiders are coming to the village");
        }
        if (g->critters.bosses_woken != g->boss_notice) {
            g->boss_notice = g->critters.bosses_woken;
            const Critter *boss = critters_boss(&g->critters, g->player.pos, 64);
            char roar[64];
            snprintf(roar, sizeof roar, "The %s awakens", boss ? critter_name(boss) : "guardian");
            net_send_notice(n, roar);
        }
    } else {
        net_send_pos(n, at, g->player.yaw, g->player.pitch);
        /* Keep the host's mirror of our inventory current (it grants pickups
         * and can refuse when the join kit is assigned). */
        g->inv_timer -= .1f;
        if (g->inv_timer <= 0) {
            g->inv_timer = .5f;
            uint32_t crc = 2166136261u;
            for (int i = 0; i < INVENTORY_SLOTS; i++) {
                const ItemStack *s = &g->inv.slots[i];
                crc = (crc ^ (uint32_t)(s->id * 31 + s->count + s->wear + s->mods + s->tag)) * 16777619u;
            }
            if (crc != g->inv_crc_sent) {
                g->inv_crc_sent = crc;
                NetItem items[NET_INV_SLOTS] = { 0 };
                for (int i = 0; i < NET_INV_SLOTS && i < INVENTORY_SLOTS; i++)
                    items[i] = (NetItem){ g->inv.slots[i].id, g->inv.slots[i].count, g->inv.slots[i].wear,
                                          g->inv.slots[i].mods, g->inv.slots[i].tag };
                net_send_inventory_up(n, items, INVENTORY_SLOTS);
            }
        }
        remote_request_pickups(&g->drops, g->player.pos, &g->remote, n, 0);
    }
}

static void simulate(Game *g, float dt) {
    EcsWorldOps ops = critters_world_ops(&g->world);
    if (g->net && !net_is_host(g->net)) {
        /* A network client does not simulate the world: the host owns the
         * creatures, drops and arrows. Ticks keep running so rendering
         * interpolation stays alive; the blend pass chases the snapshots. */
        ecs_update(&g->ecs, &ops, NULL, NULL, 0, dt);
        remote_blend(&g->critters, &g->drops, &g->projectiles, &g->remote, dt);
        return;
    }
    bool raining = g->weather.kind == WEATHER_RAIN || g->weather.kind == WEATHER_HEAVY_RAIN ||
                   g->weather.kind == WEATHER_STORM || g->weather.kind == WEATHER_SNOW ||
                   g->weather.kind == WEATHER_BLIZZARD;
    CritterContext cc = { &g->critters, &g->world, g->player.pos, sky_daylight(&g->sky) < .3f, raining,
                          AI_PATHS_PER_TICK,
                          Vector3Add(g->player.pos, (Vector3){ 0, 1.2f, 0 }), ai_open_door, &g->work, ai_smash,
                          &g->world, ai_smite, g, g->work.clock };
    DropsContext dc = { &g->drops, &g->inv, g->player.pos, &g->session.progress, &g->audio };
    workshop_prepare_projectiles(&g->work);
    EcsSystem systems[] = { critters_tick, drops_tick, projectiles_tick };
    void *contexts[] = { &cc, &dc, &g->work.shots };
    ecs_update(&g->ecs, &ops, systems, contexts, 3, dt);
    workshop_apply_projectiles(&g->work);
}

/* Copy the menu's working settings into the live ones and apply anything with
 * an immediate effect (window flags, player camera, day length). */
static void stream_world(Game *g, float dt) {
    Camera3D cam = player_camera(&g->player);
    world_update(&g->world, g->player.pos, Vector3Subtract(cam.target, cam.position), g->player.vel, dt);
}

static void shift_origin(Game *g) {
    Vector3 shift = world_rebase(&g->world, &g->player.pos);
    if (!shift.x && !shift.y && !shift.z) return;
    g->work.spark = Vector3Subtract(g->work.spark, shift);
    g->last_pos_for_stats = Vector3Subtract(g->last_pos_for_stats, shift);
    ecs_shift(&g->ecs, Vector3Negate(shift));
    for (int i = 0; i < MAX_CRITTERS; i++) {
        Critter *c = &g->critters.items[i];
        if (c->active) c->pos = Vector3Subtract(c->pos, shift);
    }
    for (int i = 0; i < MAX_ITEM_DROPS; i++) {
        ItemDropEntity *e = &g->drops.items[i];
        if (e->active) e->pos = Vector3Subtract(e->pos, shift);
    }
    Weather *wx = &g->weather;
    wx->bolt = Vector3Subtract(wx->bolt, shift);
    for (int i = 0; i < WEATHER_PARTICLES_MAX; i++)
        if (wx->active[i]) wx->parts[i] = Vector3Subtract(wx->parts[i], shift);
    BlockRayHit *hit = &g->player.target;
    hit->x -= shift.x;
    hit->px -= shift.x;
    hit->y -= shift.y;
    hit->py -= shift.y;
    hit->z -= shift.z;
    hit->pz -= shift.z;
}
static BiomeId player_biome(const Game *g) {
    Coord o = g->world.origin;
    Vector3 pos = g->player.pos;
    return biome_at_height(&g->world, o.x * 16 + (int)floorf(pos.x), o.y * 16 + (int)floorf(pos.y),
                           o.z * 16 + (int)floorf(pos.z));
}

static void apply_live_settings(Game *g, const Settings *s) {
    Settings *old = &g->settings;
    bool world_active = (g->state == STATE_PLAYING || g->state == STATE_PAUSED);

    if (s->vsync != old->vsync || s->fps_limit != old->fps_limit) {
        if (s->vsync) SetWindowState(FLAG_VSYNC_HINT);
        else ClearWindowState(FLAG_VSYNC_HINT);
        settings_apply_window(s);
    }

    if (world_active && s->render_distance != old->render_distance) {
        world_set_load_radius(&g->world, s->render_distance);
        /* Prune chunks beyond the new radius immediately. */
        stream_world(g, 0);
    }
    if (world_active && s->day_length_min != old->day_length_min && !g->survival.rules.day_length_min) {
        sky_set_day_length(&g->sky, (float)s->day_length_min * 60.0f); /* world follows on Default */
    }
    if (!old->guided_tips && s->guided_tips) g->tip_time = 0;
    g->settings = *s;
}

static void show_assets_error(const char *err) {
    while (!WindowShouldClose()) {
        BeginDrawing();
        ClearBackground((Color){ 22, 24, 32, 255 });
        DrawText("WildLands could not load its assets", 40, 40, 28, (Color){ 255, 130, 130, 255 });
        int y = 96;
        int len = (int)strlen(err);
        char line[128];
        int pos = 0;
        while (pos < len && y < GetScreenHeight() - 80) {
            int chunk = len - pos;
            if (chunk > 108) chunk = 108;
            if (pos + chunk < len) {
                int cut = chunk;
                while (cut > 20 && err[pos + cut] != ' ') cut--;
                if (err[pos + cut] == ' ') chunk = cut;
            }
            if (chunk >= (int)sizeof(line)) chunk = (int)sizeof(line) - 1;
            memcpy(line, err + pos, (size_t)chunk);
            line[chunk] = '\0';
            DrawText(line, 40, y, 18, RAYWHITE);
            y += 26;
            pos += chunk;
            while (pos < len && err[pos] == ' ') pos++;
        }
        DrawText("Press Esc or close the window.", 40, GetScreenHeight() - 56, 18, (Color){ 180, 190, 205, 255 });
        EndDrawing();
        if (IsKeyPressed(KEY_ESCAPE)) break;
    }
    CloseWindow();
}

/* ------------------------------------------------------------------------- */
/* Saves folder / session helpers                                            */
/* ------------------------------------------------------------------------- */

static void resolve_saves_dir(const char *exe_dir, const char *cli_override, char *out, size_t out_size) {
    const char *env = getenv("WILDLANDS_SAVES");
    if (cli_override && cli_override[0]) {
        snprintf(out, out_size, "%s", cli_override);
    } else if (env && env[0]) {
        snprintf(out, out_size, "%s", env);
    } else {
        snprintf(out, out_size, "%s/%s", exe_dir, SAVE_DIR_NAME);
    }
}

static void refresh_saves(Game *g) {
    g->save_count = save_list(g->saves_dir, g->saves, SAVE_LIST_MAX);
    menu_worlds_changed(&g->menu, g->save_count);
    /* Thumbnails live inside the saves folder. */
    snprintf(g->menu.thumbs_dir, sizeof(g->menu.thumbs_dir), "%s/thumbs", g->saves_dir);
}

/* Settings load once at startup; the menu edits a working copy and this
 * applies + persists it. */
static void load_settings(Game *g) {
    settings_defaults(&g->settings);
    keybinds_defaults(&g->binds);
    settings_path(g->assets.exe_dir, g->settings_path, sizeof(g->settings_path));
    settings_load(&g->settings, g->settings_path);
    keybinds_load(&g->binds, g->settings_path);
    if (!g->settings.vsync) ClearWindowState(FLAG_VSYNC_HINT);
    settings_apply_window(&g->settings);
    /* Write defaults on first run so players can discover and edit the file. */
    if (!FileExists(g->settings_path) &&
        (!settings_save(&g->settings, g->settings_path) || !keybinds_save(&g->binds, g->settings_path)))
        menu_set_error(&g->menu, "Cannot write config. Set WILDLANDS_CONFIG to a writable file path.");
}

static void commit_settings(Game *g, const Settings *s, const Keybinds *kb) {
    apply_live_settings(g, s);
    if (kb) g->binds = *kb;
    if (!settings_save(&g->settings, g->settings_path) || !keybinds_save(&g->binds, g->settings_path))
        menu_set_error(&g->menu, "Settings only applied for this session. Check config folder permissions.");
    else
        set_toast(g, "Settings saved", 2.5f);
}

static void stop_world(Game *g) {
    save_finish(&g->writer, true, NULL, 0);
    critters_shutdown(&g->critters);
    world_shutdown(&g->world);
}

/* Empties the entity store between worlds. Every domain table lets go of its
 * entities while the handles are still valid, then the store starts again. */
static void reset_entities(Game *g) {
    critters_clear(&g->critters);
    drops_init(&g->drops, NULL);
    projectiles_init(&g->projectiles, NULL);
    ecs_init(&g->ecs);
}

static void seed_critters(Critters *cs, uint32_t world_seed) {
    cs->rng = world_seed * 2654435761u ^ 0x9e3779b9u;
    if (cs->rng == 0) cs->rng = 1;
}

/* Spawn lookup only needs the seed, so a zeroed probe World is enough. */
static void find_spawn_for_seed(uint32_t seed, float *sx, float *sy, float *sz) {
    World probe;
    memset(&probe, 0, sizeof(probe));
    probe.seed = seed;
    world_find_spawn(&probe, sx, sy, sz);
}

static void start_backdrop(Game *g, uint32_t seed) {
    seed = normalize_seed(seed);
    survival_defaults(&g->survival);
    world_init(&g->world, seed, g->assets.atlas, &g->assets.block_models);
    world_set_load_radius(&g->world, g->settings.render_distance);
    float sx = 0.0f, sy = 40.0f, sz = 0.0f;
    world_find_spawn(&g->world, &sx, &sy, &sz);
    world_prepare_area(&g->world, (Vector3){ sx, sy, sz });

    player_init(&g->player, sx, sy + 8.0f, sz);
    g->player.flying = true;
    g->player.yaw = 1.84f;
    g->player.pitch = -0.07f;

    reset_entities(g);
    critters_init(&g->critters, &g->assets, &g->ecs);
    g->critters.drops = &g->drops;
    g->critters.projectiles = &g->projectiles;
    seed_critters(&g->critters, seed);
    g->session.workshop.enchant_rng = seed ^ 0x51ab3c7du;
    critters_spawn_initial(&g->critters, &g->world, g->player.pos);

    sky_init(&g->sky, (float)g->settings.day_length_min * 60.0f);
    weather_init(&g->weather, seed);
    inventory_init(&g->inv);
    drops_init(&g->drops, &g->ecs);
    projectiles_init(&g->projectiles, &g->ecs);
    inv_ui_init(&g->inv_ui);
    workshop_init(&g->work, &g->world, &g->player, &g->inv, &g->session.workshop, &g->survival, &g->critters,
                  &g->drops, &g->projectiles);
    workshop_set_progress(&g->work, &g->session.progress);
    g->last_feet = g->player.pos;

    g->persistent = false;
    g->run_time = 0.0;
    g->toast_timer = 0.0f;
    g->toast[0] = '\0';
    if (getenv("WILDLANDS_DEBUG")) {
        fprintf(stderr, "WildLands: menu backdrop seed=%u chunks=%d\n", seed, g->world.chunk_count);
    }
}

static bool start_new_world(Game *g, const char *name, uint32_t seed, bool persistent, bool seasons,
                            int difficulty, char *err, size_t err_size) {
    seed = normalize_seed(seed);
    survival_defaults(&g->survival);
    if (difficulty >= 0 && difficulty < DIFF_COUNT) g->survival.rules.difficulty = (uint8_t)difficulty;
    float sx = 0.0f, sy = 40.0f, sz = 0.0f;
    find_spawn_for_seed(seed, &sx, &sy, &sz);

    Player tmp;
    player_init(&tmp, sx, sy, sz);
    init_starter_inventory(&g->inv);

    SaveData initial;
    save_data_init(&initial);
    if (persistent) {
        save_clean_name(name, initial.name, sizeof(initial.name));
        if (!save_ensure_dir(g->saves_dir)) {
            snprintf(err, err_size, "Could not create the saves folder: %.400s", g->saves_dir);
            return false;
        }
        save_make_unique_file(g->saves_dir, initial.name, initial.file, sizeof(initial.file));
        if (!initial.file[0]) {
            snprintf(err, err_size, "Cannot create a unique save. Check the saves folder permissions.");
            return false;
        }
        initial.days = .22f;
        initial.health = SV_MAX_HEALTH;
        initial.survival = g->survival;
        initial.seasons = seasons;
        initial.seed = seed;
        initial.created_at = now_unix();
        initial.last_played = initial.created_at;
        initial.play_seconds = 0;
        initial.px = tmp.pos.x;
        initial.py = tmp.pos.y;
        initial.pz = tmp.pos.z;
        initial.yaw = tmp.yaw;
        initial.pitch = tmp.pitch;
        initial.flying = 0;
        initial.hotbar = (uint8_t)tmp.hotbar_index;
        memcpy(initial.inv, g->inv.slots, sizeof(initial.inv));
        if (save_write(g->saves_dir, &initial, err, err_size) != 0) {
            return false;
        }
    }

    stop_world(g);
    world_init(&g->world, seed, g->assets.atlas, &g->assets.block_models);
    g->world.seasons = seasons;
    world_set_load_radius(&g->world, g->settings.render_distance);
    world_prepare_area(&g->world, (Vector3){ sx, sy, sz });
    player_init(&g->player, sx, sy, sz);
    reset_entities(g);
    critters_init(&g->critters, &g->assets, &g->ecs);
    g->critters.drops = &g->drops;
    g->critters.projectiles = &g->projectiles;
    seed_critters(&g->critters, seed);
    g->session.workshop.enchant_rng = seed ^ 0x51ab3c7du;
    critters_spawn_initial(&g->critters, &g->world, g->player.pos);
    sky_init(&g->sky, (float)g->settings.day_length_min * 60.0f);
    weather_init(&g->weather, seed);
    drops_init(&g->drops, &g->ecs);
    projectiles_init(&g->projectiles, &g->ecs);
    inv_ui_init(&g->inv_ui);
    workshop_init(&g->work, &g->world, &g->player, &g->inv, &g->session.workshop, &g->survival, &g->critters,
                  &g->drops, &g->projectiles);
    workshop_set_progress(&g->work, &g->session.progress);
    g->last_feet = g->player.pos;

    save_data_free(&g->session);
    save_data_init(&g->session);
    g->session.seed = seed;
    g->persistent = persistent;
    if (persistent) {
        snprintf(g->session.file, sizeof(g->session.file), "%s", initial.file);
        snprintf(g->session.name, sizeof(g->session.name), "%s", initial.name);
        g->session.created_at = initial.created_at;
        g->session.last_played = initial.last_played;
        g->session.play_seconds = 0;
    }
    memcpy(g->session.inv, g->inv.slots, sizeof(g->session.inv));
    g->last_pos_for_stats = g->player.pos;
    g->session_clock_start = now_seconds();
    g->tip_time = 0;
    g->autosave_timer = 0;
    g->autosave_count = 0;
    g->toast_timer = 0.0f;
    g->toast[0] = '\0';

    if (getenv("WILDLANDS_DEBUG")) {
        fprintf(stderr,
                "WildLands: new world '%s' seed=%u file=%s persistent=%d spawn=(%.1f, %.1f, %.1f) chunks=%d saves=%s\n",
                g->session.name, seed, persistent ? g->session.file : "(none)", persistent ? 1 : 0,
                sx, sy, sz, g->world.chunk_count, g->saves_dir);
    }
    return true;
}

static bool start_loaded_world(Game *g, SaveData *sd, const char *file, char *err, size_t err_size) {
    stop_world(g);
    world_init(&g->world, sd->seed, g->assets.atlas, &g->assets.block_models);
    world_set_load_radius(&g->world, g->settings.render_distance);
    g->world.regions = sd->regions;
    g->world.legacy_terrain = sd->legacy_terrain;
    g->world.classic = sd->classic;
    g->world.seasons = sd->seasons;
    g->world.season = (int)(sd->days / 4) % 4;
    g->world.origin = sd->origin;
    uint64_t now = now_unix();
    g->world.sim_time = (double)sd->sim_seconds;
    if (sd->last_played && sd->last_played < now) g->world.sim_time += now - sd->last_played;
    if (!world_set_edits(&g->world, sd->edits, (int)sd->edit_count)) {
        snprintf(err, err_size, "Insufficient memory to migrate world");
        world_shutdown(&g->world);
        return false;
    }
    Vector3 pos = { sd->px, sd->py, sd->pz };
    if (!isfinite(pos.x) || !isfinite(pos.y) || !isfinite(pos.z) || fabsf(pos.x) > WORLD_LIMIT ||
        fabsf(pos.y) > WORLD_LIMIT || fabsf(pos.z) > WORLD_LIMIT) {
        g->world.origin = (Coord){ 0 };
        world_find_spawn(&g->world, &pos.x, &pos.y, &pos.z);
    }
    world_rebase(&g->world, &pos);
    world_prepare_area(&g->world, pos);
    if (g->world.region_error) {
        snprintf(err, err_size, "Cannot read a saved region. Check the world folder and backups.");
        world_shutdown(&g->world);
        return false;
    }
    player_init(&g->player, pos.x, pos.y, pos.z);
    if (isfinite(sd->yaw)) g->player.yaw = sd->yaw;
    if (isfinite(sd->pitch)) {
        float pitch = sd->pitch;
        if (pitch > 1.5533f) pitch = 1.5533f;
        if (pitch < -1.5533f) pitch = -1.5533f;
        g->player.pitch = pitch;
    }
    g->player.flying = sd->flying != 0;
    if (sd->hotbar < HOTBAR_SLOTS) g->player.hotbar_index = sd->hotbar;

    inventory_init(&g->inv);
    for (int i = 0; i < INVENTORY_SLOTS; i++) g->inv.slots[i] = sd->inv[i];
    inventory_sanitize(&g->inv);
    reset_entities(g);
    drops_init(&g->drops, &g->ecs);
    projectiles_init(&g->projectiles, &g->ecs);
    inv_ui_init(&g->inv_ui);
    g->survival = sd->survival;
    workshop_init(&g->work, &g->world, &g->player, &g->inv, &g->session.workshop, &g->survival, &g->critters,
                  &g->drops, &g->projectiles);
    workshop_set_progress(&g->work, &g->session.progress);
    g->last_feet = g->player.pos;

    /* If the saved position is now inside blocks (e.g. edited terrain), lift out. */
    int bx = (int)floorf(g->player.pos.x);
    int bz = (int)floorf(g->player.pos.z);
    int feet = (int)floorf(g->player.pos.y);
    for (int y = feet; y < feet + 2 * CHUNK_SIZE; y++) {
        if (!world_loaded(&g->world, bx, y + 1, bz)) break;
        if (!block_is_solid(world_block(&g->world, bx, y, bz)) &&
            !block_is_solid(world_block(&g->world, bx, y + 1, bz))) {
            if (y != feet) g->player.pos.y = (float)y;
            break;
        }
    }

    critters_init(&g->critters, &g->assets, &g->ecs);
    g->critters.drops = &g->drops;
    g->critters.projectiles = &g->projectiles;
    seed_critters(&g->critters, sd->seed);
    /* Saved animals and pets come back where they were; the rest spawn by rule. */
    critters_restore(&g->critters, &g->world, sd->creatures, sd->creature_count, g->world.origin.x, g->world.origin.y,
                     g->world.origin.z);
    npcs_restore(&g->critters, &g->world, sd->npcs, sd->npc_count, g->world.origin.x, g->world.origin.y,
                 g->world.origin.z);
    critters_spawn_initial(&g->critters, &g->world, g->player.pos);
    sky_init(&g->sky, g->survival.rules.day_length_min
                          ? (float)g->survival.rules.day_length_min * 60.0f
                          : (float)g->settings.day_length_min * 60.0f);
    weather_init(&g->weather, sd->seed);

    save_data_free(&g->session);
    save_data_init(&g->session);
    snprintf(g->session.file, sizeof(g->session.file), "%s", file);
    snprintf(g->session.name, sizeof(g->session.name), "%s", sd->name);
    g->sky.origin = g->world.origin;
    g->session.regions = sd->regions;
    sd->regions = NULL;
    g->session.planet = sd->planet;
    g->session.dimension = sd->dimension;
    g->session.legacy_terrain = sd->legacy_terrain;
    g->session.classic = sd->classic;
    g->session.workshop = sd->workshop;
    g->sky.day_count = floorf(sd->days);
    g->sky.time01 = sd->days - g->sky.day_count;
    g->sky.realm = sd->classic ? SURFACE : realm_at(g->world.origin.y * 16);
    g->session.survival = g->survival;
    g->session.seed = sd->seed;
    g->session.created_at = sd->created_at;
    g->session.last_played = sd->last_played;
    g->session.play_seconds = sd->play_seconds;
    memcpy(g->session.inv, g->inv.slots, sizeof(g->session.inv));
    g->persistent = true;
    g->last_pos_for_stats = g->player.pos;
    g->session_clock_start = now_seconds();
    g->tip_time = 0;
    g->autosave_timer = 0;
    g->autosave_count = 0;
    g->toast_timer = 0.0f;
    g->toast[0] = '\0';

    if (getenv("WILDLANDS_DEBUG")) {
        fprintf(stderr,
                "WildLands: loaded world '%s' seed=%u file=%s edits=%u player=(%.1f, %.1f, %.1f) chunks=%d\n",
                g->session.name, sd->seed, file, sd->edit_count + save_region_edits(g->world.regions),
                g->world.origin.x * 16.0 + g->player.pos.x, g->world.origin.y * 16.0 + g->player.pos.y,
                g->world.origin.z * 16.0 + g->player.pos.z, g->world.chunk_count);
    }
    return true;
}

/* Saves a small thumbnail of the current view next to the saves folder as
 * thumbs/<file>.png (best effort; failure is silent). */
static void save_thumbnail(Game *g) {
    char thumb_dir[1300], thumb_path[1500];
    snprintf(thumb_dir, sizeof(thumb_dir), "%s/thumbs", g->saves_dir);
    if (!save_ensure_dir(thumb_dir)) return;
    /* Name the thumbnail after the save without the .wlw extension. */
    char base[SAVE_FILE_MAX];
    snprintf(base, sizeof(base), "%s", g->session.file);
    char *dot = strrchr(base, '.');
    if (dot && strcmp(dot, ".wlw") == 0) *dot = '\0';
    snprintf(thumb_path, sizeof(thumb_path), "%s/%s.png", thumb_dir, base);

    int w = 240, h = 135;
    RenderTexture2D rt = LoadRenderTexture(w, h);
    if (rt.id == 0) return;

    Camera3D camera = player_camera_settings(&g->player, &g->settings);
    BeginTextureMode(rt);
    ClearBackground(sky_color_horizon(&g->sky));
    sky_draw(&g->sky, camera, w, h);
    render_prepare(&g->world, &g->sky, &g->weather, camera, w, h);
    BeginMode3D(camera);
    world_render_opaque(&g->world);
    sky_draw_clouds(&g->sky);
    world_render_water(&g->world);
    world_render_transparent(&g->world);
    EndMode3D();
    EndTextureMode();

    Image img = LoadImageFromTexture(rt.texture);
    if (img.data) {
        ImageFlipVertical(&img);
        ExportImage(img, thumb_path);
        UnloadImage(img);
    }
    UnloadRenderTexture(rt);
}

static bool save_game(Game *g, char *err, size_t err_size, bool background) {
    if (g->world.region_error) {
        snprintf(err, err_size, "Unreadable region. Save stopped to preserve existing files.");
        return false;
    }
    if (!background) save_finish(&g->writer, true, NULL, 0);
    if (!g->persistent || g->session.file[0] == '\0') {
        snprintf(err, err_size, "Temporary test worlds are not saved to disk");
        return false;
    }

    double now = now_seconds();
    double elapsed = now - g->session_clock_start;
    if (elapsed < 0.0) elapsed = 0.0;

    int edit_count = 0;
    BlockEdit *edits = world_edit_list(&g->world, &edit_count);

    SaveData out = g->session;
    out.origin = g->world.origin;
    out.creature_count = critters_collect(&g->critters, g->player.pos, g->world.origin.x, g->world.origin.y,
                                          g->world.origin.z, out.creatures, CREATURE_RECORD_MAX);
    out.npc_count = npcs_collect(&g->critters, g->player.pos, g->world.origin.x, g->world.origin.y, g->world.origin.z,
                                 out.npcs, NPC_RECORD_MAX);
    out.days = sky_day_index(&g->sky);
    out.seasons = g->world.seasons;
    out.health = g->survival.health;
    out.survival = g->survival;
    out.sim_seconds = (uint64_t)g->world.sim_time;
    out.px = g->player.pos.x;
    out.py = g->player.pos.y;
    out.pz = g->player.pos.z;
    out.yaw = g->player.yaw;
    out.pitch = g->player.pitch;
    out.flying = g->player.flying ? 1 : 0;
    out.hotbar = (uint8_t)g->player.hotbar_index;
    out.play_seconds = g->session.play_seconds + (uint64_t)elapsed;
    out.last_played = now_unix();
    memcpy(out.inv, g->inv.slots, sizeof(out.inv));
    out.edits = edits;
    out.edit_count = (uint32_t)(edit_count > 0 ? edit_count : 0);
    out.edit_cap = 0;

    if (background) {
        if (g->writer || !(g->writer = save_begin(g->saves_dir, &out))) {
            snprintf(err, err_size, "Cannot start background save");
            return false;
        }
    } else {
        if (save_write(g->saves_dir, &out, err, err_size) != 0) return false;
        save_thumbnail(g);
    }

    g->session.play_seconds = out.play_seconds;
    g->session.last_played = out.last_played;
    memcpy(g->session.inv, g->inv.slots, sizeof(g->session.inv));
    g->session_clock_start = now;
    return true;
}

static bool save_current_world(Game *g, char *err, size_t err_size) {
    return save_game(g, err, err_size, false);
}
static void return_to_title(Game *g) {
    stop_world(g);
    save_data_free(&g->session);
    save_data_init(&g->session);
    g->persistent = false;
    start_backdrop(g, random_seed());
    refresh_saves(g);
    g->menu.screen = MENU_SCREEN_MAIN;
    g->menu.main_selected = 0;
    g->menu.delete_confirm = -1;
    g->menu.last_click_index = -1;
    g->menu.error_timer = 0.0f;
    g->menu.error[0] = '\0';
    g->state = STATE_MENU;
    EnableCursor();
}

static void travel(Game *g, Realm realm) {
    Player *p = &g->player;
    g->world.origin = (Coord){ 0, realm_base(realm) / 16, 0 };
    g->sky.origin = g->world.origin;
    g->sky.realm = realm;
    p->pos = (Vector3){ .5f, 29, .5f };
    p->vel = (Vector3){ 0 };
    p->target = (BlockRayHit){ 0 };
    p->yaw = 0;
    p->pitch = 0;
    g->last_feet = p->pos;
    g->survival.fall = 0;
    if (g->world.classic) world_find_spawn(&g->world, &p->pos.x, &p->pos.y, &p->pos.z);
    g->last_pos_for_stats = p->pos;
    world_prepare_area(&g->world, p->pos);
    critters_clear(&g->critters);
    critters_spawn_initial(&g->critters, &g->world, p->pos);
    memset(g->weather.active, 0, sizeof g->weather.active);
    drops_init(&g->drops, &g->ecs);
    projectiles_init(&g->projectiles, &g->ecs);
    set_toast(g, realm_name(realm), 3);
}

/* Spills the inventory and equipment at the death spot. Used when a world
 * does not keep the inventory; creative players lose nothing. */
static void drop_everything(Game *g) {
    Vector3 at = { g->player.pos.x, g->player.pos.y + .8f, g->player.pos.z };
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        drops_stack(&g->drops, at, g->inv.slots[i]);
        g->inv.slots[i] = stack_empty();
    }
    for (int i = 0; i < EQUIP_SLOTS; i++) {
        drops_stack(&g->drops, at, g->session.workshop.gear[i]);
        g->session.workshop.gear[i] = stack_empty();
    }
}

/* Buries the player's items in a gravestone at the death spot: the block is
 * a world edit (so it persists and travels over the LAN), the items live in
 * its container store. Returns false when there is no room, in which case
 * the caller drops everything instead. */
static bool place_gravestone(Game *g) {
    Coord o = g->world.origin;
    int bx = (int)floorf(g->player.pos.x), by = (int)floorf(g->player.pos.y), bz = (int)floorf(g->player.pos.z);
    /* Feet cell first (drownings, cave-ins), else one above (fall damage). */
    for (int dy = 0; dy <= 2; dy++) {
        int y = by + dy;
        BlockId old = world_block(&g->world, bx, y, bz);
        if (old != BLOCK_AIR && !block_is_replaceable(old)) continue;
        world_edit(&g->world, (BlockEdit){ bx, y, bz, BLOCK_GRAVESTONE, 0 });
        if (g->net && net_is_host(g->net)) /* clients see the grave appear */
            net_broadcast_edit(g->net, o.x * 16 + bx, o.y * 16 + y, o.z * 16 + bz, BLOCK_GRAVESTONE, 0);
        stream_world(g, 0);
        int k = store_at(&g->work, (Coord){ o.x * 16 + bx, o.y * 16 + y, o.z * 16 + bz }, BLOCK_GRAVESTONE, true);
        if (k < 0) return false;
        workshop_bury(&g->session.workshop.stores[k], &g->inv, g->session.workshop.gear); /* leftovers drop below */
        return true;
    }
    return false;
}

static void enter_death(Game *g) {
    if (g->inv_ui.open) close_inventory_ui(g);
    g->work.panel = CLOSED;
    g->work.riding = false;
    g->work.ride_pet = g->work.lead = -1;
    g->work.eating = 0;
    if (!g->survival.rules.keep_inventory && !g->session.workshop.creative) {
        /* Items go into a gravestone at the death spot first (the world the
         * host owns must place it, so joined clients keep their items
         * instead); whatever did not fit still drops where the player fell. */
        bool buried = false;
        if (!g->net || net_is_host(g->net)) buried = place_gravestone(g);
        drop_everything(g); /* drops only what the grave could not take */
        (void)buried;
    }
    g->menu.death_selected = 0;
    g->menu.death_confirm = false;
    g->state = STATE_DEAD;
    EnableCursor();
}

/* Absolute cell centre expressed in the world's local frame. */
static Vector3 relative_to(World *w, Coord at) {
    return (Vector3){ at.x - w->origin.x * 16 + .5f, at.y - w->origin.y * 16, at.z - w->origin.z * 16 + .5f };
}

/* Puts the player back at a bed or the world spawn with a fresh body. */
static void respawn(Game *g, bool at_bed) {
    float sx = 0, sy = 40, sz = 0;
    find_spawn_for_seed(g->world.seed, &sx, &sy, &sz);
    Coord world_spawn = { (int64_t)floorf(sx), (int64_t)floorf(sy), (int64_t)floorf(sz) };
    Coord at;
    survival_respawn(&g->survival, world_spawn, at_bed, &at);
    bool bed = at_bed && g->survival.has_spawn;
    if (bed) {
        /* Beds can be broken or buried while the player is away. */
        g->world.origin = chunk_of(at.x, at.y, at.z);
        world_prepare_area(&g->world, relative_to(&g->world, at));
        if (!survival_bed_intact(&g->world, at)) {
            survival_respawn(&g->survival, world_spawn, false, &at);
            bed = false;
        }
    }
    g->world.origin = chunk_of(at.x, at.y, at.z);
    g->sky.origin = g->world.origin;
    g->sky.realm = g->world.classic ? SURFACE : realm_at(at.y);
    Vector3 pos = relative_to(&g->world, at);
    if (bed) pos.y += 1;
    world_prepare_area(&g->world, pos);
    /* Lift out if the spawn cell is buried by edits. */
    for (int i = 0; i < 2 * CHUNK_SIZE && (block_is_solid(world_block(&g->world, (int)pos.x, (int)pos.y, (int)pos.z)) ||
                                           block_is_solid(world_block(&g->world, (int)pos.x, (int)pos.y + 1, (int)pos.z)));
         i++)
        pos.y += 1;
    float yaw = g->player.yaw, pitch = g->player.pitch;
    player_init(&g->player, pos.x, pos.y, pos.z);
    g->player.yaw = yaw;
    g->player.pitch = pitch;
    if (g->survival.has_death && !g->survival.rules.keep_inventory)
        set_toast(g, TextFormat("Your items rest at %lld, %lld, %lld", (long long)g->survival.death.x,
                                (long long)g->survival.death.y, (long long)g->survival.death.z),
                  5.0f);
    g->player.flying = false;
    g->last_feet = g->player.pos;
    g->last_pos_for_stats = g->player.pos;
    critters_clear(&g->critters);
    critters_spawn_initial(&g->critters, &g->world, g->player.pos);
    memset(g->weather.active, 0, sizeof g->weather.active);
    drops_init(&g->drops, &g->ecs);
    projectiles_init(&g->projectiles, &g->ecs);
    g->work.ride_pet = g->work.lead = -1;
    g->work.riding = false;
    g->work.event = (Coord){ 0, WORLD_LIMIT, 0 };
    g->state = STATE_PLAYING;
    g->input_guard = 3;
    g->menu.error_timer = 0;
    g->menu.error[0] = '\0';
    DisableCursor();
    set_toast(g, at_bed && !bed ? "Your bed was missing. Returned to the world spawn" : "Respawned", 3);
}

static void environment_tick(Game *g, float dt, bool input) {
    Player *p = &g->player;
    World *w = &g->world;
    Survival *sv = &g->survival;
    Vector3 pos = p->pos;
    int x = floorf(pos.x), y = floorf(pos.y), z = floorf(pos.z);
    int64_t altitude = w->origin.y * 16 + y;
    Realm realm = w->classic ? SURFACE : realm_at(altitude);
    if (input && IsKeyPressed(KEY_G) && !w->classic &&
        (p->target.block == BLOCK_PORTAL || world_block(w, x, y, z) == BLOCK_PORTAL)) {
        travel(g, (realm + 1) % 4);
        return;
    }
    bool toggle = input && IsKeyPressed(KEY_F6) && !w->classic;
    int season = (int)(sky_day_index(&g->sky) / 4) % 4;
    if (toggle) w->seasons = !w->seasons;
    if (toggle || (w->seasons && season != w->season)) {
        w->season = season;
        world_prepare_area(w, pos);
        set_toast(g, w->seasons ? "Seasons enabled" : "Seasons disabled", 2);
    }
    weather_tick(&g->weather, &g->sky, w, pos, dt, g->settings.particles, p->in_water);
    g->work.weather_kind = (int)g->weather.kind;

    /* The survival rules run on a fixed 20 Hz step fed by the surroundings. */
    bool creative = g->session.workshop.creative != 0;
    ItemId held = g->inv.slots[p->hotbar_index].id;
    survival_probe(&g->env, w, pos, p->on_ground, p->sprinting, p->flying, creative, held, &g->sky, &g->weather,
                   &g->last_feet);
    float protection = workshop_protection(&g->work);
    if (!g->server) /* the dedicated server's parked player neither starves nor drowns */
        survival_update(sv, &g->env, protection, workshop_insulation(&g->work), dt);
    if (sv->hurt > 0) workshop_wear_gear(&g->work, dt);
    /* Hostile or angry creatures wound on contact unless the player is unseen. */
    if (!creative && !survival_has(sv, FX_INVISIBILITY) && !g->server && !(g->net && !net_is_host(g->net))) {
        const Critter *threat = critters_threat(&g->critters, pos, 1.6f);
        if (threat)
            survival_hit(sv, critter_damage(threat) * damage_scale(sv->rules.difficulty), DMG_MOB, critter_name(threat),
                         1 - (1 - protection) * combat_block_factor(sv, p->blocking));
    }
    /* Falling out of a realm is fatal. */
    if (realm != SURFACE && altitude < realm_base(realm) - 105) survival_hit(sv, 1000, DMG_FALL, NULL, 0);
    /* A bed used at night skips to dawn and leaves the player rested. */
    if (g->work.slept) {
        g->work.slept = false;
        g->sky.time01 = 0;
        survival_sleep(sv);
        set_toast(g, "You slept until dawn", 3);
    }
    if (sv->died) enter_death(g);
}

static void apply_player_overrides(Game *g, const Options *o) {
    if (o->time_override) {
        g->sky.day_count = floorf(o->days);
        g->sky.time01 = o->days - g->sky.day_count;
    }
    if (o->weather) {
        for (int i = 0; i < WEATHER_COUNT; i++) {
            Weather temp = { .kind = i };
            if (!strcmp(o->weather, weather_name(&temp))) weather_force(&g->weather, i);
        }
    }
    if (o->seasons && !g->world.classic && (!g->world.seasons || o->time_override)) {
        g->world.seasons = true;
        g->world.season = (int)(sky_day_index(&g->sky) / 4) % 4;
        if (!o->pos_override && !o->realm) world_prepare_area(&g->world, g->player.pos);
    }
    if (o->realm && !g->world.classic) {
        const char *names[] = { "surface", "aether", "hollow", "beyond" };
        for (int i = 0; i < 4; i++)
            if (!strcmp(o->realm, names[i])) travel(g, i);
    }
    if (o->pos_override) {
        Coord origin = { (int64_t)floor(o->pos_x / 16), (int64_t)floor(o->pos_y / 16),
                         (int64_t)floor(o->pos_z / 16) };
        g->world.origin = origin;
        g->sky.origin = origin;
        g->player.pos =
            (Vector3){ o->pos_x - origin.x * 16, o->pos_y - origin.y * 16, o->pos_z - origin.z * 16 };
        g->last_pos_for_stats = g->player.pos;
        g->last_feet = g->player.pos;
        world_prepare_area(&g->world, g->player.pos);
        critters_clear(&g->critters);
        g->critters.night = sky_daylight(&g->sky) < .3f; /* the clock override applies to the fresh spawn */
        critters_spawn_initial(&g->critters, &g->world, g->player.pos);
        g->player.vel.x = 0.0f;
        g->player.vel.y = 0.0f;
        g->player.vel.z = 0.0f;
    }
    if (o->look_override) {
        g->player.yaw = o->look_yaw * DEG2RAD;
        float pitch = o->look_pitch * DEG2RAD;
        if (pitch > 1.5533f) pitch = 1.5533f;
        if (pitch < -1.5533f) pitch = -1.5533f;
        g->player.pitch = pitch;
    }
    if (o->fly_start) g->player.flying = true;
    if (o->edit_override) {
        if (o->edit_id >= 0 && o->edit_id <= UINT16_MAX) {
            world_edit(&g->world, (BlockEdit){ o->edit_x, o->edit_y, o->edit_z, (BlockId)o->edit_id });
            stream_world(g, 0);
        }
    }
}

/* Arrows in flight: a short line along the flight path, tinted by arrow type.
 * The line is drawn between the previous and the interpolated position. */
static void render_projectiles(const Projectiles *p) {
    static const Color tints[ARROW_TYPE_COUNT] = { { 230, 220, 190, 255 }, { 255, 120, 40, 255 },
                                                   { 150, 220, 255, 255 }, { 140, 220, 80, 255 },
                                                   { 255, 240, 90, 255 } };
    if (!p->ecs) return;
    for (int i = 0; i < MAX_PROJECTILES; i++) {
        const Projectile *pr = p->items + i;
        if (!pr->active || !ecs_alive(p->ecs, pr->entity)) continue;
        int slot = ecs_slot(pr->entity);
        Vector3 tip;
        ecs_render_pos(p->ecs, pr->entity, &tip);
        Vector3 tail = p->ecs->transform[slot].prev;
        DrawLine3D(tail, tip, tints[pr->kind % ARROW_TYPE_COUNT]);
        DrawCube(tip, .08f, .08f, .08f, tints[pr->kind % ARROW_TYPE_COUNT]);
    }
}

/* ------------------------------------------------------------------------- */
/* Menu / pause event handling                                               */
/* ------------------------------------------------------------------------- */

static void open_folder(Game *g, const char *path) {
    if (!save_ensure_dir(path)) {
        menu_set_error(&g->menu, "Cannot access that folder. Check save permissions.");
        return;
    }
    /* Pass paths as arguments, never as shell commands. */
#ifdef _WIN32
    if (_spawnlp(_P_NOWAIT, "explorer.exe", "explorer.exe", path, NULL) == -1)
        menu_set_error(&g->menu, "Could not start Explorer.");
#else
    const char *opener =
#ifdef __APPLE__
        "open";
#else
        "xdg-open";
#endif
    if (g->folder_process > 0) return;
    pid_t pid = fork();
    if (pid == 0) {
        if (chdir(path) == 0) execlp(opener, opener, ".", (char *)NULL);
        _exit(1);
    }
    g->folder_process = pid;
    if (pid < 0) menu_set_error(&g->menu, "Could not open the folder.");
#endif
}

static void handle_menu_event(Game *g, const MenuEvent *ev, bool *quit) {
    switch (ev->type) {
    case MENU_EVENT_OPEN_SETTINGS: menu_open_settings(&g->menu, &g->settings, &g->binds, false); break;
    case MENU_EVENT_OPEN_MODS: menu_open_mods(&g->menu, &g->settings); break;

    case MENU_EVENT_MODS_CHANGED:
        /* Only the title menu offers the mods screen, so no world is loaded
         * and runtime block and item ids may shift safely. */
        snprintf(g->settings.disabled_mods, sizeof g->settings.disabled_mods, "%s",
                 g->menu.settings_view.disabled_mods);
        g->mods_count =
            mods_scan(&g->mods, g->assets.exe_dir, WILDLANDS_VERSION, g->settings.disabled_mods);
        mods_load_data(&g->mods);
        if (!settings_save(&g->settings, g->settings_path))
            menu_set_error(&g->menu, "Mod list kept for this session only. Check config permissions.");
        break;

    case MENU_EVENT_OPEN_MODS_FOLDER: {
        char path[1320];
        snprintf(path, sizeof path, "%s/mods", g->assets.exe_dir);
        save_ensure_dir(path);
        open_folder(g, path);
        break;
    }
    case MENU_EVENT_SHOW_WORLDS:
        refresh_saves(g);
        g->menu.error_timer = 0.0f;
        g->menu.error[0] = '\0';
        break;

    case MENU_EVENT_SHOW_NEW_WORLD:
    case MENU_EVENT_SHOW_MAIN:
        g->menu.error_timer = 0.0f;
        g->menu.error[0] = '\0';
        break;

    case MENU_EVENT_OPEN_EXPORTS: {
        char path[1320];
        snprintf(path, sizeof path, "%s/exports", g->saves_dir);
        open_folder(g, path);
        break;
    }
    case MENU_EVENT_EXPORT: {
        char name[96], err[256];
        if (!bundle_export(g->saves_dir, ev->file, name, sizeof name, err, sizeof err))
            menu_set_error(&g->menu, err);
        else
            set_toast(g, TextFormat("Saved to exports/%s", name), 5);
        break;
    }
    case MENU_EVENT_IMPORT: {
        char file[SAVE_FILE_MAX], err[256];
        if (g->save_count >= SAVE_LIST_MAX) {
            menu_set_error(&g->menu, "The world list is full. Choose another saves folder.");
        } else if (!bundle_import(g->saves_dir, g->menu.import_path, file, sizeof file, err, sizeof err)) {
            menu_set_error(&g->menu, err);
        } else {
            refresh_saves(g);
            for (int i = 0; i < g->save_count; i++)
                if (!strcmp(file, g->saves[i].file)) g->menu.world_selected = i;
            g->menu.screen = MENU_SCREEN_WORLDS;
            g->menu.error_timer = 0;
            set_toast(g, TextFormat("Imported %s", file), 4);
        }
        break;
    }
    case MENU_EVENT_DELETE_WORLD: {
        char err[256];
        if (save_delete(g->saves_dir, ev->file, err, sizeof(err)) != 0) {
            menu_set_error(&g->menu, err);
        }
        refresh_saves(g);
        break;
    }

    case MENU_EVENT_LOAD_WORLD: {
        SaveData sd;
        char err[512];
        if (save_open(g->saves_dir, ev->file, &sd, err, sizeof(err)) != 0) {
            menu_set_error(&g->menu, err);
            refresh_saves(g);
            break;
        }
        if (!start_loaded_world(g, &sd, ev->file, err, sizeof err)) {
            save_data_free(&sd);
            start_backdrop(g, random_seed());
            menu_set_error(&g->menu, err);
            break;
        }
        save_data_free(&sd);
        g->menu.error_timer = 0.0f;
        g->menu.error[0] = '\0';
        if (g->survival.died && g->survival.rules.difficulty == DIFF_HARDCORE) {
            g->state = STATE_DEAD;
            EnableCursor();
        } else if (g->survival.died)
            respawn(g, false);
        else {
            g->state = STATE_PLAYING;
            g->input_guard = 3;
            DisableCursor();
        }
        welcome(g);
        break;
    }

    case MENU_EVENT_JOIN_GAME: {
        char ip[64];
        int port;
        char err[512];
        lan_parse(ev->name, ip, sizeof ip, &port);
        if (start_joined_world(g, ip, port, ev->player, err, sizeof err)) {
            g->menu.error_timer = 0.0f;
            g->menu.error[0] = '\0';
            g->state = STATE_PLAYING;
            g->input_guard = 3;
            DisableCursor();
            welcome(g);
        } else {
            start_backdrop(g, random_seed());
            g->state = STATE_MENU;
            menu_set_error(&g->menu, err);
            g->menu.screen = MENU_SCREEN_JOIN;
        }
        break;
    }

    case MENU_EVENT_CREATE_WORLD: {
        char err[512];
        uint32_t seed = ev->seed ? ev->seed : random_seed();
        if (start_new_world(g, ev->name, seed, true, ev->seasons, ev->difficulty, err, sizeof(err))) {
            g->state = STATE_PLAYING;
            g->menu.error_timer = 0.0f;
            g->menu.error[0] = '\0';
            g->input_guard = 3;
            DisableCursor();
            welcome(g);
        } else {
            menu_set_error(&g->menu, err);
        }
        break;
    }

    case MENU_EVENT_RENAME_WORLD: {
        char err[256];
        if (save_rename(g->saves_dir, ev->file, ev->name, err, sizeof(err)) != 0) {
            menu_set_error(&g->menu, err);
        } else {
            char msg[MAX_TOAST];
            snprintf(msg, sizeof(msg), "Renamed to '%s'", ev->name);
            set_toast(g, msg, 3.0f);
        }
        refresh_saves(g);
        break;
    }

    case MENU_EVENT_COPY_SEED: {
        char seed_text[32];
        snprintf(seed_text, sizeof(seed_text), "%u", ev->seed);
        SetClipboardText(seed_text);
        char msg[MAX_TOAST];
        snprintf(msg, sizeof(msg), "Seed %u copied to clipboard (paste it when creating a world)", ev->seed);
        set_toast(g, msg, 4.0f);
        break;
    }

    case MENU_EVENT_QUIT:
        *quit = true;
        break;

    case MENU_EVENT_SETTINGS_CHANGED:
        /* Live-apply the working copy while the settings screen is open. */
        apply_live_settings(g, &g->menu.settings_view);
        g->binds = g->menu.binds_view;
        break;

    case MENU_EVENT_SETTINGS_SAVED:
        commit_settings(g, &g->menu.settings_view, &g->menu.binds_view);
        break;

    default:
        break;
    }
}

static void handle_pause_event(Game *g, const MenuEvent *ev, bool *quit) {
    switch (ev->type) {
    case MENU_EVENT_RESUME:
        g->state = STATE_PLAYING;
        g->player.break_cd = 0.2f;
        g->player.place_cd = 0.2f;
        g->input_guard = 3;
        g->menu.error_timer = 0.0f;
        g->menu.error[0] = '\0';
        DisableCursor();
        break;

    case MENU_EVENT_SAVE: {
        char err[512];
        if (save_current_world(g, err, sizeof(err))) {
            set_toast(g, "World saved", 3.0f);
            g->menu.error_timer = 0.0f;
            g->menu.error[0] = '\0';
        } else {
            menu_set_error(&g->menu, err);
        }
        break;
    }

    case MENU_EVENT_SAVE_QUIT_TITLE: {
        if (g->persistent) {
            char err[512];
            if (!save_current_world(g, err, sizeof(err))) {
                menu_set_error(&g->menu, err);
                break;
            }
        }
        return_to_title(g);
        break;
    }

    case MENU_EVENT_QUIT_DESKTOP: {
        if (g->persistent) {
            char err[512];
            if (!save_current_world(g, err, sizeof(err))) {
                menu_set_error(&g->menu, err);
                fprintf(stderr, "WildLands: could not save before quitting: %s\n", err);
                break;
            }
        }
        /* State MENU prevents a duplicate save-on-exit; we break out right after. */
        g->state = STATE_MENU;
        *quit = true;
        break;
    }

    case MENU_EVENT_OPEN_SETTINGS:
        menu_open_settings(&g->menu, &g->settings, &g->binds, true);
        break;

    case MENU_EVENT_OPEN_RULES:
        g->menu.screen = MENU_SCREEN_RULES;
        g->menu.rules_selected = 0;
        break;

    case MENU_EVENT_OPEN_SAVES_FOLDER: open_folder(g, g->saves_dir); break;

    case MENU_EVENT_OPEN_LAN:
        if (g->net && !net_is_host(g->net)) {
            menu_set_error(&g->menu, "Leave this joined world before opening your own.");
        } else if (g->net) {
            lan_close(g);
            set_toast(g, "LAN session closed", 2.5f);
        } else {
            int port = 0;
            for (int p = 7777; p <= 7784 && !port; p++)
                if (lan_open(g, p)) port = net_port(g->net);
            if (port)
                set_toast(g, TextFormat("World opened on port %d", port), 3.0f);
            else
                menu_set_error(&g->menu, "No free port in 7777-7784.");
        }
        break;

    case MENU_EVENT_SETTINGS_CHANGED:
        apply_live_settings(g, &g->menu.settings_view);
        g->binds = g->menu.binds_view;
        break;

    case MENU_EVENT_SETTINGS_SAVED:
        commit_settings(g, &g->menu.settings_view, &g->menu.binds_view);
        /* After leaving the settings screen the pause menu shows again. */
        break;

    default:
        break;
    }
}

static void handle_death_event(Game *g, const MenuEvent *ev) {
    char err[512];
    switch (ev->type) {
    case MENU_EVENT_RESPAWN: respawn(g, true); break;
    case MENU_EVENT_RESPAWN_WORLD: respawn(g, false); break;
    case MENU_EVENT_SAVE_QUIT_TITLE:
        /* A hardcore world stays dead on disk; other worlds respawn on load. */
        if (g->persistent && !save_current_world(g, err, sizeof err)) {
            menu_set_error(&g->menu, err);
            break;
        }
        return_to_title(g);
        break;
    case MENU_EVENT_DELETE_WORLD:
        if (g->persistent && save_delete(g->saves_dir, g->session.file, err, sizeof err) != 0) {
            menu_set_error(&g->menu, err);
            break;
        }
        return_to_title(g);
        break;
    default: break;
    }
}

/* ------------------------------------------------------------------------- */
/* Entry point                                                               */
/* ------------------------------------------------------------------------- */

#ifdef __linux__
static bool use_software_gl(void) {
    /* On GLVND systems the vendor may otherwise stay on the discrete GPU. */
    return setenv("__GLX_VENDOR_LIBRARY_NAME", "mesa", 1) == 0 &&
           setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1) == 0;
}
#endif

/* --script: a tiny input playback for smoke tests. Each line is a command:
 *   wait FRAMES          pause before the next command
 *   key NAME down|up     press or release (letters, digits, or the names below)
 *   move X Y | click X Y mouse movement / click in window coordinates
 *   shot PATH            save a screenshot this frame (relative to the cwd)
 *   quit                 end the session
 * Events are injected as raylib automation events, the same mechanism the
 * UI tests use, so no desktop input is touched. */
static struct {
    FILE *f;
    char line[160];
    int wait;            /* frames left before the next command runs */
    bool click_release;  /* finish last frame's click this frame */
    char shot[1400];     /* screenshot to take during the coming draw */
    bool quit, failed;
} script;

static int script_key(const char *name) {
    static const struct { const char *name; int code; } NAMED[] = {
        { "space", KEY_SPACE },   { "enter", KEY_ENTER },      { "escape", KEY_ESCAPE },
        { "tab", KEY_TAB },       { "up", KEY_UP },            { "down", KEY_DOWN },
        { "left", KEY_LEFT },     { "right", KEY_RIGHT },      { "shift", KEY_LEFT_SHIFT },
        { "ctrl", KEY_LEFT_CONTROL },
        { "f1", KEY_F1 },         { "f2", KEY_F2 },            { "f3", KEY_F3 },
        { "f4", KEY_F4 },         { "f5", KEY_F5 },            { "f6", KEY_F6 },
    };
    if (strlen(name) == 1) {
        if (*name >= 'a' && *name <= 'z') return KEY_A + (*name - 'a');
        if (*name >= 'A' && *name <= 'Z') return KEY_A + (*name - 'A');
        if (*name >= '0' && *name <= '9') return KEY_ZERO + (*name - '0');
    }
    for (size_t i = 0; i < sizeof NAMED / sizeof NAMED[0]; i++)
        if (strcmp(name, NAMED[i].name) == 0) return NAMED[i].code;
    return 0;
}

/* Raylib 6.2 automation event types (rcore.c), as the UI tests use them. */
enum { SCRIPT_KEY_UP = 1, SCRIPT_KEY_DOWN = 2, SCRIPT_RELEASE = 5, SCRIPT_CLICK = 6, SCRIPT_MOVE = 7 };

static void script_fail(const char *what) {
    fprintf(stderr, "WildLands: script: %s (line '%s')\n", what, script.line);
    script.failed = true;
    fclose(script.f);
    script.f = NULL;
}

static void script_step(void) {
    if (!script.f) return;
    if (script.click_release) {
        script.click_release = false;
        PlayAutomationEvent((AutomationEvent){ .type = SCRIPT_RELEASE, .params = { 0, 0 } });
    }
    if (script.wait > 0) {
        script.wait--;
        return;
    }
    while (fgets(script.line, sizeof script.line, script.f)) {
        char *p = script.line;
        while (*p == ' ' || *p == '\t') p++;
        char *end = p + strlen(p);
        while (end > p && (end[-1] == '\n' || end[-1] == '\r' || end[-1] == ' ')) *--end = 0;
        if (!*p || *p == '#') continue;
        char a[64], b[64], c[64];
        int x, y;
        if (sscanf(p, "wait %d", &x) == 1 && x >= 0) {
            script.wait = x;
            return;
        }
        if (sscanf(p, "key %63s %63s", b, c) == 2) {
            int key = script_key(b);
            if (!key || (strcmp(c, "down") != 0 && strcmp(c, "up") != 0)) {
                script_fail("unknown key or action");
                return;
            }
            PlayAutomationEvent((AutomationEvent){ .type = strcmp(c, "down") == 0 ? SCRIPT_KEY_DOWN
                                                                                    : SCRIPT_KEY_UP,
                                                   .params = { key, 0 } });
            return;
        }
        if (sscanf(p, "move %d %d", &x, &y) == 2) {
            PlayAutomationEvent((AutomationEvent){ .type = SCRIPT_MOVE, .params = { x, y } });
            return;
        }
        if (sscanf(p, "click %d %d", &x, &y) == 2) {
            PlayAutomationEvent((AutomationEvent){ .type = SCRIPT_MOVE, .params = { x, y } });
            PlayAutomationEvent((AutomationEvent){ .type = SCRIPT_CLICK, .params = { 0, 0 } });
            script.click_release = true;
            return;
        }
        if (sscanf(p, "shot %63s", a) == 1) {
            snprintf(script.shot, sizeof script.shot, "%s", a);
            return;
        }
        if (strcmp(p, "quit") == 0) {
            script.quit = true;
            fclose(script.f);
            script.f = NULL;
            return;
        }
        if (sscanf(p, "%63s", a) == 1) {
            script_fail("unknown command");
            return;
        }
    }
    fclose(script.f);
    script.f = NULL;
}

int main(int argc, char **argv) {
    Options opt;
    memset(&opt, 0, sizeof(opt));
    opt.difficulty = -1; /* not specified: new worlds use Normal */
    opt.die_type = -1;
    opt.safe_mode = getenv("WILDLANDS_SAFE_MODE") != NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) {
            opt.seed = (uint32_t)strtoul(argv[++i], NULL, 10);
            opt.has_seed = true;
        } else if (!strcmp(argv[i], "--window") && i + 1 < argc) {
            if (sscanf(argv[++i], "%dx%d", &opt.width, &opt.height) != 2 || opt.width < 800 ||
                opt.height < 500 || opt.width > 16384 || opt.height > 16384) {
                fprintf(stderr, "WildLands: use --window WIDTHxHEIGHT (minimum 800x500)\n");
                return 1;
            }
        } else if (!strcmp(argv[i], "--safe-mode")) {
            opt.safe_mode = true;
#ifdef __linux__
        } else if (!strcmp(argv[i], "--gpu") && i + 1 < argc) {
            const char *gpu = argv[++i];
            if (!strcmp(gpu, "software")) {
                if (!use_software_gl()) return 1;
            } else if (!strcmp(gpu, "discrete"))
                setenv("DRI_PRIME", "1", 1);
            else if (!strcmp(gpu, "integrated"))
                setenv("DRI_PRIME", "0", 1);
            else {
                fprintf(stderr, "Invalid --gpu mode\n");
                return 1;
            }
#endif
        } else if (strcmp(argv[i], "--saves") == 0 && i + 1 < argc) {
            opt.saves_override = argv[++i];
        } else if (strcmp(argv[i], "--repair") == 0 && i + 1 < argc) {
            const char *file = argv[++i];
            size_t len = strlen(file);
            size_t ext_len = strlen(SAVE_EXT);
            bool has_ext = len > ext_len && strcmp(file + len - ext_len, SAVE_EXT) == 0;
            int n = snprintf(opt.repair_file, sizeof(opt.repair_file), "%s%s", file, has_ext ? "" : SAVE_EXT);
            if (n <= 0 || (size_t)n >= sizeof(opt.repair_file)) {
                fprintf(stderr, "WildLands: save file name is too long\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--load") == 0 && i + 1 < argc) {
            const char *file = argv[++i];
            size_t len = strlen(file);
            size_t ext_len = strlen(SAVE_EXT);
            bool has_ext = len > ext_len && strcmp(file + len - ext_len, SAVE_EXT) == 0;
            int n = snprintf(opt.load_file, sizeof(opt.load_file), "%s%s", file, has_ext ? "" : SAVE_EXT);
            if (n <= 0 || (size_t)n >= sizeof(opt.load_file)) {
                fprintf(stderr, "WildLands: save file name is too long\n");
                return 1;
            }
            opt.has_load = true;
        } else if (strcmp(argv[i], "--world") == 0 && i + 1 < argc) {
            opt.world_name = argv[++i];
        } else if (strcmp(argv[i], "--menu") == 0) {
            opt.force_menu = true;
        } else if (strcmp(argv[i], "--menu-screen") == 0 && i + 1 < argc) {
            opt.menu_screen = argv[++i];
            opt.force_menu = true;
            if (strcmp(opt.menu_screen, "main") != 0 && strcmp(opt.menu_screen, "worlds") != 0 &&
                strcmp(opt.menu_screen, "new") != 0 && strcmp(opt.menu_screen, "settings") != 0 &&
                strcmp(opt.menu_screen, "join") != 0 && strcmp(opt.menu_screen, "news") != 0 &&
                strcmp(opt.menu_screen, "credits") != 0 && strcmp(opt.menu_screen, "mods") != 0 &&
                strcmp(opt.menu_screen, "import") != 0) {
                fprintf(stderr, "WildLands: --menu-screen must be main, worlds, new, settings, mods, news, "
                                "credits or import\n");
                return 1;
            }
        } else if (strcmp(argv[i], "--settings-tab") == 0 && i + 1 < argc) {
            opt.settings_tab = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            opt.max_frames = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            opt.shot_path = argv[++i];
        } else if (strcmp(argv[i], "--script") == 0 && i + 1 < argc) {
            opt.script_path = argv[++i];
        } else if (!strcmp(argv[i], "--realm") && i + 1 < argc) {
            opt.realm = argv[++i];
        } else if (!strcmp(argv[i], "--die") && i + 1 < argc) {
            /* Testing: kill the player on the first frame with a damage type. */
            static const char *types[] = { "generic", "fall", "fire", "lava", "drowning", "freezing", "heat",
                                           "suffocation", "starvation", "dehydration", "poison", "thorns",
                                           "lightning", "mob", "magic" };
            const char *want = argv[++i];
            for (int d = 0; d < DMG_COUNT && opt.die_type < 0; d++)
                if (!strcmp(want, types[d])) opt.die_type = d;
            if (opt.die_type < 0) {
                fprintf(stderr, "WildLands: --die needs a damage type such as fall, lava or mob\n");
                return 1;
            }
        } else if (!strcmp(argv[i], "--seasons")) {
            opt.seasons = true;
        } else if (!strcmp(argv[i], "--difficulty") && i + 1 < argc) {
            static const char *names[] = { "peaceful", "easy", "normal", "hard", "hardcore" };
            const char *want = argv[++i];
            int d;
            for (d = 0; d < DIFF_COUNT && strcmp(want, names[d]); d++)
                ;
            if (d == DIFF_COUNT) {
                fprintf(stderr, "WildLands: --difficulty must be peaceful, easy, normal, hard or hardcore\n");
                return 1;
            }
            opt.difficulty = d;
        } else if (!strcmp(argv[i], "--weather") && i + 1 < argc) {
            opt.weather = argv[++i];
        } else if (!strcmp(argv[i], "--time") && i + 1 < argc) {
            opt.days = strtof(argv[++i], NULL);
            opt.time_override = isfinite(opt.days) && opt.days >= 0 && opt.days < 100000;
        } else if (strcmp(argv[i], "--pos") == 0 && i + 1 < argc) {
            if (sscanf(argv[++i], "%lf,%lf,%lf", &opt.pos_x, &opt.pos_y, &opt.pos_z) == 3 &&
                fabs(opt.pos_x) < WORLD_LIMIT && fabs(opt.pos_y) < WORLD_LIMIT &&
                fabs(opt.pos_z) < WORLD_LIMIT)
                opt.pos_override = true;
        } else if (strcmp(argv[i], "--look") == 0 && i + 1 < argc) {
            if (sscanf(argv[++i], "%f,%f", &opt.look_yaw, &opt.look_pitch) == 2) opt.look_override = true;
        } else if (!strcmp(argv[i], "--host") && i + 1 < argc) {
            lan_port_wanted = atoi(argv[++i]);
            if (lan_port_wanted <= 0 || lan_port_wanted > 65535) lan_port_wanted = 0;
        } else if (!strcmp(argv[i], "--join") && i + 1 < argc) {
            snprintf(lan_join_wanted, sizeof lan_join_wanted, "%.79s", argv[++i]);
        } else if (strcmp(argv[i], "--fly") == 0) {
            opt.fly_start = true;
        } else if (!strcmp(argv[i], "--start-inventory")) {
            opt.start_inventory = true;
        } else if (strcmp(argv[i], "--start-paused") == 0) {
            opt.start_paused = true;
        } else if (strcmp(argv[i], "--spin") == 0 && i + 1 < argc) {
            opt.spin_dps = (float)atof(argv[++i]);
        } else if (strcmp(argv[i], "--edit") == 0 && i + 1 < argc) {
            if (sscanf(argv[++i], "%lld,%lld,%lld,%d", &opt.edit_x, &opt.edit_y, &opt.edit_z, &opt.edit_id) ==
                4) {
                opt.edit_override = fabs((double)opt.edit_x) < WORLD_LIMIT &&
                                    fabs((double)opt.edit_y) < WORLD_LIMIT &&
                                    fabs((double)opt.edit_z) < WORLD_LIMIT;
            }
        } else if (strcmp(argv[i], "--server") == 0 && i + 1 < argc) {
            opt.server_port = atoi(argv[++i]);
            if (opt.server_port <= 0 || opt.server_port > 65535) opt.server_port = 0;
        } else if (strcmp(argv[i], "--say") == 0 && i + 1 < argc) {
            opt.say_text = argv[++i];
        } else if (strcmp(argv[i], "--name") == 0 && i + 1 < argc) {
            opt.player_name = argv[++i];
        } else if (strcmp(argv[i], "--op") == 0 && i + 1 < argc) {
            opt.op_list = argv[++i];
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        }
    }

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT |
                   (opt.safe_mode ? 0 : FLAG_MSAA_4X_HINT | FLAG_WINDOW_HIGHDPI) |
                   (opt.server_port ? FLAG_WINDOW_HIDDEN : 0));
    /* --repair is a command-line tool: salvage the world and exit before any
     * window or audio device is opened, so it also works headless. */
    if (opt.repair_file[0]) {
        char exe[1300], saves[1300];
        const char *slash = strrchr(argv[0], '/');
        if (slash)
            snprintf(exe, sizeof exe, "%.*s", (int)(slash - argv[0]), argv[0]);
        else
            snprintf(exe, sizeof exe, ".");
        resolve_saves_dir(exe, opt.saves_override, saves, sizeof saves);
        SaveData sd;
        char report[512];
        int rc = save_repair(saves, opt.repair_file, &sd, report, sizeof report);
        printf("%s\n", report);
        if (rc == 0) save_data_free(&sd);
        return rc == 0 ? 0 : 1;
    }

    if (!opt.width) {
        opt.width = opt.safe_mode ? 960 : 1280;
        opt.height = opt.safe_mode ? 540 : 720;
    }
    InitWindow(opt.width, opt.height, "WildLands");
    if (!IsWindowReady()) {
#ifdef __linux__
        /* Start fresh: raylib's context flags and GL loader persist across InitWindow calls. */
        if (!getenv("WILDLANDS_GL_RETRY") && (getenv("DISPLAY") || getenv("WAYLAND_DISPLAY"))) {
            fprintf(stderr, "WildLands: retrying with software OpenGL and safe window settings.\n");
            if (!setenv("WILDLANDS_GL_RETRY", "1", 1) && !setenv("WILDLANDS_SAFE_MODE", "1", 1) &&
                use_software_gl())
                execvp(argv[0], argv);
        }
#endif
        fprintf(stderr, "WildLands: failed to create a window\n");
        return 1;
    }
    SetWindowMinSize(800, 500);
    SetExitKey(KEY_NULL);

    static Game g;
    memset(&g, 0, sizeof(g));
    if (opt.server_port && !opt.world_name && !opt.has_load) {
        fprintf(stderr, "WildLands: --server needs --world NAME or --load FILE (the world must be saved).\n");
        return 1;
    }
    /* Operators from --op: they may run host commands on a dedicated server. */
    if (opt.op_list)
        for (const char *p = opt.op_list; *p && g.op_count < 8;) {
            while (*p == ' ' || *p == ',') p++;
            size_t n = 0;
            static char buf[256];
            while (*p && *p != ',' && n + 1 < sizeof buf) buf[n++] = *p++;
            buf[n] = 0;
            while (n && buf[n - 1] == ' ') buf[--n] = 0;
            if (n) {
                snprintf(g.op_names[g.op_count], sizeof g.op_names[0], "%.15s", buf);
                g.ops[g.op_count] = g.op_names[g.op_count];
                g.op_count++;
            }
        }
    save_data_init(&g.session);
    char err[1024];
    /* Mods are found before assets load so resource packs can replace files.
     * The disabled list lives in the settings file, so that is read first
     * (load_settings later re-reads it once the config path is final). */
    {
        char exe[1300];
        const char *slash = strrchr(argv[0], '/');
        if (slash)
            snprintf(exe, sizeof exe, "%.*s", (int)(slash - argv[0]), argv[0]);
        else
            snprintf(exe, sizeof exe, ".");
        char cfg[1300];
        settings_path(exe, cfg, sizeof cfg);
        settings_load(&g.settings, cfg);
        g.mods_count = mods_scan(&g.mods, exe, WILDLANDS_VERSION, g.settings.disabled_mods);
    }
    if (!assets_load(&g.assets, argv[0], err, sizeof(err))) {
        fprintf(stderr, "WildLands: %s\n", err);
        show_assets_error(err);
        return 1;
    }
    viewmodel_init(&g.view, g.assets.root);
    workshop_set_viewmodel(&g.work, &g.view);
    audio_init(&g.audio, g.assets.root); /* silent when there is no audio device */
    mods_load_data(&g.mods);
    i18n_scan(g.assets.root);
    i18n_load(g.settings.language);
    ui_apply_theme(g.settings.high_contrast, g.settings.colour_blind);
    {
        char report[1500];
        snprintf(report, sizeof report, "%s%scrash_report.txt", g.assets.exe_dir,
                 g.assets.exe_dir[0] && g.assets.exe_dir[strlen(g.assets.exe_dir) - 1] != '/' ? "/" : "");
        crash_install(report, WILDLANDS_VERSION);
    }
    workshop_set_audio(&g.work, &g.audio);

    /* First-run welcome for a new configuration. */
    {
        char probe[1300];
        settings_path(g.assets.exe_dir, probe, sizeof(probe));
        g.first_run = !FileExists(probe);
    }

    sky_renderer_init(g.assets.root);
    render_init(g.assets.root, g.assets.atlas);
    menu_init(&g.menu, g.assets.root);
    load_settings(&g);

    resolve_saves_dir(g.assets.exe_dir, opt.saves_override, g.saves_dir, sizeof(g.saves_dir));
    bool writable = save_ensure_dir(g.saves_dir) && access(g.saves_dir, W_OK) == 0;
    if (!writable) {
        fprintf(stderr, "WildLands: cannot write to %s. Use --saves DIR.\n", g.saves_dir);
        menu_set_error(&g.menu,
                       "Cannot write worlds here. Restart with --saves DIR using a writable folder.");
    }

    /* Crash recovery: promote any valid .tmp files left by interrupted saves. */
    {
        DIR *d = writable ? opendir(g.saves_dir) : NULL;
        if (d) {
            struct dirent *ent;
            while ((ent = readdir(d)) != NULL) {
                const char *n = ent->d_name;
                size_t len = strlen(n);
                if (len > 8 && strcmp(n + len - 8, ".wlw.tmp") == 0) {
                    char base[SAVE_FILE_MAX];
                    size_t blen = len - 4;   /* strip ".tmp" */
                    if (blen < sizeof(base)) {
                        memcpy(base, n, blen);
                        base[blen] = '\0';
                        char rerr[256];
                        if (save_recover_tmp(g.saves_dir, base, rerr, sizeof(rerr))) {
                            fprintf(stderr, "WildLands: recovered interrupted save '%s'\n", base);
                        }
                    }
                }
            }
            closedir(d);
        }
    }
    snprintf(g.shots_dir, sizeof(g.shots_dir), "%s/%s", g.assets.exe_dir, SHOTS_DIR_NAME);
    save_ensure_dir(g.shots_dir);
    g.menu.settings_view = g.settings;
    g.menu.binds_view = g.binds;
    refresh_saves(&g);

    bool direct_requested =
        !opt.force_menu &&
        (opt.realm || opt.weather || opt.seasons || opt.time_override || opt.has_seed || opt.has_load ||
         opt.world_name != NULL || opt.pos_override || opt.look_override || opt.fly_start ||
         opt.start_paused || opt.start_inventory || opt.spin_dps != 0.0f || opt.edit_override ||
         opt.difficulty >= 0 || opt.die_type >= 0 || lan_join_wanted[0]);

    bool started = false;
    char direct_err[512];
    direct_err[0] = '\0';

    if (direct_requested) {
        if (lan_join_wanted[0]) {
            /* Joining: connect first, then load the host's seed and clock in a
             * temporary world, so everyone builds the same land. */
            char ip[64];
            int port;
            lan_parse(lan_join_wanted, ip, sizeof ip, &port);
            started = start_joined_world(&g, ip, port, opt.player_name, direct_err, sizeof direct_err);
        } else if (opt.has_load) {
            SaveData sd;
            if (save_open(g.saves_dir, opt.load_file, &sd, direct_err, sizeof(direct_err)) == 0) {
                started = start_loaded_world(&g, &sd, opt.load_file, direct_err, sizeof(direct_err));
                save_data_free(&sd);
            }
        } else if (opt.world_name != NULL) {
            uint32_t seed = opt.has_seed ? opt.seed : random_seed();
            started =
                start_new_world(&g, opt.world_name, seed, true, opt.seasons, opt.difficulty, direct_err,
                                sizeof(direct_err));
        } else {
            uint32_t seed = opt.has_seed ? normalize_seed(opt.seed) : random_seed();
            started = start_new_world(&g, NULL, seed, false, opt.seasons, opt.difficulty, direct_err,
                                      sizeof(direct_err));
        }
        if (started) {
            apply_player_overrides(&g, &opt);
            if (opt.server_port) { /* serve without playing: park the host player */
                g.server = true;
                g.player.flying = true;
                opt.start_paused = false;
                opt.start_inventory = false;
                if (!lan_open(&g, opt.server_port))
                    fprintf(stderr, "WildLands: could not open port %d\n", opt.server_port);
                else
                    fprintf(stderr, "WildLands: serving '%s' on port %d\n",
                            g.persistent ? g.session.name : "world", net_port(g.net));
            }
            if (g.survival.died && g.survival.rules.difficulty == DIFF_HARDCORE) {
                g.state = STATE_DEAD;
                EnableCursor();
                opt.start_paused = false;
                opt.start_inventory = false;
            } else if (g.survival.died)
                respawn(&g, false);
            if (g.state == STATE_DEAD) {
                welcome(&g);
            } else if (opt.die_type >= 0) {
                survival_hit(&g.survival, 1000, opt.die_type, opt.die_type == DMG_MOB ? "a test creature" : NULL, 0);
                g.state = STATE_DEAD;
                EnableCursor();
            } else if (opt.start_paused) {
                g.state = STATE_PAUSED;
                EnableCursor();
            } else {
                g.state = STATE_PLAYING;
                g.input_guard = 3;
                if (opt.start_inventory) {
                    inv_ui_open(&g.inv_ui, &g.inv);
                    EnableCursor();
                } else
                    DisableCursor();
            }
            welcome(&g);
            refresh_saves(&g);
        } else {
            fprintf(stderr, "WildLands: %s\n", direct_err);
        }
    }

    if (!started) {
        uint32_t backdrop_seed = opt.has_seed ? normalize_seed(opt.seed) : random_seed();
        start_backdrop(&g, backdrop_seed);
        g.state = STATE_MENU;
        EnableCursor();
        refresh_saves(&g);
        if (opt.menu_screen && strcmp(opt.menu_screen, "worlds") == 0) {
            g.menu.screen = MENU_SCREEN_WORLDS;
            refresh_saves(&g);
        } else if (opt.menu_screen && strcmp(opt.menu_screen, "news") == 0) {
            g.menu.screen = MENU_SCREEN_NEWS;
        } else if (opt.menu_screen && strcmp(opt.menu_screen, "credits") == 0) {
            g.menu.screen = MENU_SCREEN_CREDITS;
        } else if (opt.menu_screen && strcmp(opt.menu_screen, "import") == 0) {
            g.menu.screen = MENU_SCREEN_IMPORT;
        } else if (opt.menu_screen && strcmp(opt.menu_screen, "join") == 0) {
            g.menu.screen = MENU_SCREEN_JOIN;
        } else if (opt.menu_screen && strcmp(opt.menu_screen, "mods") == 0) {
            menu_open_mods(&g.menu, &g.settings);
        } else if (opt.menu_screen && strcmp(opt.menu_screen, "new") == 0) {
            menu_open_new_world(&g.menu);
        } else if (opt.menu_screen && strcmp(opt.menu_screen, "settings") == 0) {
            menu_open_settings(&g.menu, &g.settings, &g.binds, false);
            if (opt.settings_tab >= 0 && opt.settings_tab <= 2) g.menu.settings_tab = opt.settings_tab;
        } else {
            g.menu.screen = MENU_SCREEN_MAIN;
        }
        if (direct_err[0] != '\0') menu_set_error(&g.menu, direct_err);
    }

    if (getenv("WILDLANDS_DEBUG")) {
        fprintf(stderr, "WildLands: saves=%s saves_found=%d state=%d\n",
                g.saves_dir, g.save_count, (int)g.state);
    }

    int frame = 0;
    int shot_frame = -1;
    if (opt.shot_path) {
        shot_frame = opt.max_frames > 0 ? (opt.max_frames > 30 ? opt.max_frames - 20 : opt.max_frames / 2) : 90;
    }
    if (opt.script_path) {
        script.f = fopen(opt.script_path, "rb");
        if (!script.f) {
            fprintf(stderr, "WildLands: could not open script '%s'\n", opt.script_path);
            return 1;
        }
    }
    bool quit = false;

    while (!WindowShouldClose() && !quit) {
        script_step();
        if (script.quit) break;
#ifndef _WIN32
        int status_code = 0;
        if (g.folder_process > 0 && waitpid(g.folder_process, &status_code, WNOHANG) != 0) {
            g.folder_process = 0;
            if (status_code != 0) menu_set_error(&g.menu, "Could not open the folder in your file manager.");
        }
#endif
        float dt = GetFrameTime();
        if (dt > 0.1f) dt = 0.1f;
        if (dt < 0.0f) dt = 0.0f;

        int w = GetScreenWidth();
        int h = GetScreenHeight();

        if (g.state == STATE_MENU) {
            stream_world(&g, dt);
            g.run_time += (double)dt;
            g.player.yaw += dt * 0.035f;
            g.player.pitch = -0.24f + sinf((float)g.run_time * 0.23f) * 0.022f;
            simulate(&g, dt);
            sky_update(&g.sky, dt, g.player.pos.x, g.player.pos.z, g.settings.clouds);
            g.sky.time01 = 0.24f;
            BeginDrawing();
            /* ClearBackground also clears the depth buffer; the 2D sky gradient below only
             * touches color, so without this the 3D world is depth-tested against stale data. */
            Camera3D camera = player_camera_settings(&g.player, &g.settings);
            ClearBackground(sky_color_horizon(&g.sky));
            sky_draw(&g.sky, camera, w, h);
            render_prepare(&g.world, &g.sky, &g.weather, camera, w, h);
            BeginMode3D(camera);
            world_render_opaque(&g.world);
            critters_render(&g.critters, camera, dt);
            sky_draw_clouds(&g.sky);
            world_render_water(&g.world);
            world_render_transparent(&g.world);
            EndMode3D();

            MenuEvent ev = menu_draw_screen(&g.menu, dt, g.saves, g.save_count);
            if (g.toast_timer > 0) g.toast_timer -= dt;
            if (g.toast_timer > 0 && g.menu.error_timer <= 0) {
                int ty = g.menu.screen == MENU_SCREEN_MAIN ? 6 : h - 22;
                ui_center(g.toast, w / 2, ty, ui_fit(g.toast, 16, w - 36), WHITE);
            }

            if (opt.shot_path && frame == shot_frame) {
                rlDrawRenderBatchActive();
                TakeScreenshot(opt.shot_path);
            }
            if (script.shot[0]) {
                rlDrawRenderBatchActive();
                TakeScreenshot(script.shot);
                script.shot[0] = 0;
            }
            EndDrawing();

            handle_menu_event(&g, &ev, &quit);
        } else {
            bool playing = (g.state == STATE_PLAYING);
            bool pause = IsKeyPressed(g.binds.keys[BIND_PAUSE]) || IsKeyPressed(KEY_ESCAPE);
            bool entering_pause = playing && !g.inv_ui.open && !g.work.panel && pause;
            if (playing && g.work.panel) {
                if (pause) {
                    g.work.panel = CLOSED;
                    g.work.searching = false;
                    DisableCursor();
                    g.input_guard = 3;
                }
            } else if (playing && g.inv_ui.open) {
                if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_I)) {
                    close_inventory_ui(&g);
                    g.player.break_cd = 0.2f;
                    g.player.place_cd = 0.2f;
                    g.input_guard = 3;
                    DisableCursor();
                }
            } else if (playing && pause) {
                g.state = STATE_PAUSED;
                g.menu.pause_selected = 0;
                g.menu.error_timer = 0.0f;
                g.menu.error[0] = '\0';
                EnableCursor();
            } else if (playing && IsKeyPressed(KEY_I)) {
                inv_ui_open(&g.inv_ui, &g.inv);
                g.player.break_cd = 0.2f;
                g.player.place_cd = 0.2f;
                EnableCursor();
            } else if (g.state == STATE_PAUSED && pause && g.menu.screen != MENU_SCREEN_SETTINGS) {
                g.state = STATE_PLAYING;
                g.player.break_cd = 0.2f;
                g.player.place_cd = 0.2f;
                g.input_guard = 3;
                g.menu.error_timer = 0.0f;
                g.menu.error[0] = '\0';
                DisableCursor();
            }

            playing = (g.state == STATE_PLAYING);
            bool inventory_open = playing && g.inv_ui.open;
            bool gameplay_input = playing && !g.server && !inventory_open && !g.work.panel && !g.work.chat_open;
            if (g.toast_timer > 0.0f) g.toast_timer -= dt;

            /* F2 = screenshot: photo mode hides the HUD for the shot. F1 toggles
             * help, F3 toggles the debug overlay (both persist via settings). */
            if (gameplay_input) {
                if (IsKeyPressed(KEY_F2)) {
                    g.shot_mode = true;          /* hide HUD this frame */
                }
                if (IsKeyPressed(g.binds.keys[BIND_TOGGLE_HELP])) {
                    g.settings.show_help = !g.settings.show_help;
                }
                if (IsKeyPressed(g.binds.keys[BIND_TOGGLE_DEBUG])) {
                    g.settings.show_debug = !g.settings.show_debug;
                }
                if ((IsKeyPressed(g.binds.keys[BIND_TOGGLE_HELP]) ||
                     IsKeyPressed(g.binds.keys[BIND_TOGGLE_DEBUG])) &&
                    !settings_save(&g.settings, g.settings_path))
                    set_toast(&g, "Could not save your HUD preferences.", 3);
            }

            if (gameplay_input || g.server) {
                /* The dedicated server keeps the world, the network and the
                 * autosave running with no input: its hidden window receives no
                 * events, so the input paths below simply never fire. */
                /* DisableCursor() warps the mouse to the window center, which makes
                 * GetMouseDelta() spike for a couple of frames. Ignore input until it settles. */
                bool accept_input = !g.server && (g.input_guard == 0);
                if (g.settings.guided_tips && g.toast_timer <= 0) g.tip_time += dt;
                if (g.input_guard > 0) g.input_guard--;
                if (accept_input && IsKeyPressed(g.binds.keys[BIND_DODGE]) && g.work.dodge_cd <= 0) {
                    float impulse = combat_dodge_impulse(&g.survival);
                    player_dodge(&g.player, impulse);
                    if (impulse > 0) {
                        g.work.dodge_cd = combat_dodge_cooldown();
                        g.survival.immune = fmaxf(g.survival.immune, .4f);
                    }
                }
                player_update_settings(&g.player, &g.world, dt, accept_input, &g.settings, &g.binds);
                g.work.volume = g.settings.volume_master * .01f;
                g.work.music = g.settings.volume_music * .01f;
                audio_set_volumes(&g.audio, g.work.volume, g.work.music);
                ui_apply_theme(g.settings.high_contrast, g.settings.colour_blind);
                crash_describe(g.session.name, g.session.seed);
                audio_set_duck(&g.audio, g.state != STATE_PLAYING);
                audio_update(&g.audio, dt, audio_track_for(critters_boss(&g.critters, g.player.pos, 40) != NULL,
                                                           g.work.daylight < .3f, g.player.pos.y < 0));
                Coord origin = g.world.origin;
                net_tick(&g, dt);
                workshop_tick(&g.work, &g.sky, dt, accept_input);
                /* A submitted chat line: a command runs it, plain text is chat. */
                if (g.work.chat_submitted) {
                    g.work.chat_submitted = false;
                    lan_chat(&g, g.work.last_chat);
                }
                if (opt.say_text && !g.said && frame >= 150) { /* testing: a scripted line */
                    g.said = true;
                    snprintf(g.work.last_chat, sizeof g.work.last_chat, "%.95s", opt.say_text);
                    lan_chat(&g, g.work.last_chat);
                }
                if (!coord_equal(origin, g.world.origin)) {
                    g.last_pos_for_stats = g.player.pos;
                    g.sky.realm = g.world.classic ? SURFACE : realm_at(g.world.origin.y * 16);
                    memset(g.weather.active, 0, sizeof g.weather.active);
                }
                if (g.work.panel) EnableCursor();
                if (opt.spin_dps != 0.0f) g.player.yaw += opt.spin_dps * DEG2RAD * dt;
                shift_origin(&g);
                stream_world(&g, dt);
                g.sky.origin = g.world.origin;

                /* Distance traveled for the pause statistics. */
                float dxs = g.player.pos.x - g.last_pos_for_stats.x;
                float dzs = g.player.pos.z - g.last_pos_for_stats.z;
                float walked = sqrtf(dxs * dxs + dzs * dzs);
                g.traveled_blocks += walked;
                g.walk_remainder += walked;
                if (g.walk_remainder >= 1) { /* whole blocks walked */
                    progress_add(&g.session.progress, STAT_DISTANCE, (uint64_t)g.walk_remainder);
                    g.walk_remainder -= floorf(g.walk_remainder);
                }
                g.last_pos_for_stats = g.player.pos;
                simulate(&g, dt);
                sky_update(&g.sky, dt, g.player.pos.x, g.player.pos.z, g.settings.clouds);
                environment_tick(&g, dt, accept_input);

                char writer_err[512];
                int status = save_finish(&g.writer, false, writer_err, sizeof writer_err);
                if (status < 0) set_toast(&g, writer_err, 4.5f);
                if (status > 0) {
                    g.autosave_count++;
                    if (getenv("WILDLANDS_DEBUG"))
                        fprintf(stderr, "WildLands: autosaved '%s' (#%d)\n", g.session.file,
                                g.autosave_count);
                }
                if (g.world.region_error) set_toast(&g, "Region read failed. Saving suspended.", 4.5f);
                if (g.persistent && !g.writer && g.settings.autosave_seconds > 0) {
                    g.autosave_timer += (double)dt;
                    if (g.autosave_timer >= (double)g.settings.autosave_seconds) {
                        g.autosave_timer = 0.0;
                        char aerr[512];
                        if (!save_game(&g, aerr, sizeof aerr, true)) {
                            char msg[MAX_TOAST];
                            snprintf(msg, sizeof(msg), "Autosave failed: %.120s", aerr);
                            set_toast(&g, msg, 4.5f);
                        }
                    }
                }
            }

            Camera3D camera = player_camera_settings(&g.player, &g.settings);
            BeginDrawing();
            render_begin(w, h);
            ClearBackground(sky_color_horizon(&g.sky));
            sky_draw(&g.sky, camera, w, h);
            render_prepare(&g.world, &g.sky, &g.weather, camera, w, h);
            BeginMode3D(camera);
            world_render_opaque(&g.world);
            critters_render(&g.critters, camera, dt);
            drops_render(&g.drops, &g.assets, camera);
            render_projectiles(&g.projectiles);
            sky_draw_clouds(&g.sky);
            render_capture();
            world_render_water(&g.world);
            world_render_transparent(&g.world);
            workshop_scene(&g.work, &g.assets, camera);
            /* Status-effect motes: up to three per active effect, floating
             * around the player (pure positions from survival.c). */
            if (g.settings.particles && g.state == STATE_PLAYING)
                for (int fx = FX_HEAL + 1; fx < FX_COUNT; fx++) {
                    if (!survival_has(&g.survival, fx)) continue;
                    for (int i = 0; i < 3; i++) {
                        float at[4];
                        unsigned char rgb[3];
                        if (!effect_particle(fx, i, GetTime(), at, rgb)) break;
                        Color tint = { rgb[0], rgb[1], rgb[2], (unsigned char)at[3] };
                        DrawCube((Vector3){ g.player.pos.x + at[0], g.player.pos.y + at[1], g.player.pos.z + at[2] },
                                 .07f, .07f, .07f, tint);
                    }
                }
            if (gameplay_input) {
                if (g.settings.particles) weather_render(&g.weather);
                player_render_target(&g.player, &g.world);
            }
            /* The hand goes last so it is never hidden by blocks the player stands in. */
            if (g.state == STATE_PLAYING)
                viewmodel_draw(&g.view, camera, &g.assets.atlas, &g.assets.item_atlas, held(&g.work)->id,
                               g.work.eating > 0, dt);
            EndMode3D();
            render_end(&g.sky, g.survival.hurt);

            if (playing && !g.shot_mode) {
                if (g.work.panel) {
                    workshop_ui(&g.work, &g.assets);
                    if (!g.work.panel) {
                        DisableCursor();
                        g.input_guard = 3;
                    }
                } else if (!inventory_open) {
                    hud_draw(&g.player, &g.inv, &g.assets, &g.binds, g.tip_time, GetFPS(),
                             (playing && g.toast_timer > 0.0f) ? g.toast : NULL, &g.settings, &g.sky,
                             &g.weather, &g.world, &g.survival, &g.critters);
                    workshop_hud(&g.work);
                    if (g.settings.subtitles) { /* recent sounds as text */
                        char caption[64];
                        if (audio_caption(&g.audio, caption, sizeof caption, 1.5f))
                            ui_center(caption + 1, GetScreenWidth() * .5f, (float)GetScreenHeight() - 118,
                                      Clamp(GetScreenHeight() / 40, 13, 18), WHITE);
                    }
                }
                if (inventory_open) {
                    bool table_near = crafting_table_near(&g.world, g.player.pos);
                    inv_ui_draw(&g.inv_ui, &g.inv, &g.assets, w, h,
                                (float)g.settings.ui_scale, table_near, dt);
                }
            }

            MenuEvent ev;
            memset(&ev, 0, sizeof(ev));
            if (g.state == STATE_PAUSED && g.menu.screen == MENU_SCREEN_RULES) {
                ev = menu_draw_rules(&g.menu, dt, &g.survival.rules);
                if (ev.type == MENU_EVENT_RULES_DONE) {
                    g.menu.screen = MENU_SCREEN_MAIN;
                    g.session.survival = g.survival;
                    sky_set_day_length(&g.sky, g.survival.rules.day_length_min
                                                ? (float)g.survival.rules.day_length_min * 60.0f
                                                : (float)g.settings.day_length_min * 60.0f);
                    set_toast(&g, "World rules updated", 2.5f);
                }
            } else if (g.state == STATE_DEAD) {
                ev = menu_draw_death(&g.menu, dt, &g.survival, g.persistent);
            } else if (g.state == STATE_PAUSED) {
                if (g.menu.screen == MENU_SCREEN_SETTINGS) {
                    /* Settings overlay on top of the frozen pause menu. */
                    ev = menu_draw_settings(&g.menu, dt);
                } else {
                    const char *world_name = g.persistent ? g.session.name : NULL;
                    const char *status = (g.toast_timer > 0.0f) ? g.toast : NULL;
                    BiomeId biome = player_biome(&g);
                    PauseStats stats;
                    stats.play_seconds =
                        g.session.play_seconds + (uint64_t)(GetTime() - g.session_clock_start);
                    stats.edit_count = save_region_edits(g.world.regions) + (uint64_t)g.world.edit_count;
                    stats.distance = (uint64_t)g.traveled_blocks;
                    stats.chunk_count = g.world.chunk_count;
                    stats.autosaves = g.autosave_count;
                    stats.biome = biome_name(biome);
                    stats.weather = weather_name(&g.weather);
                    ev = menu_draw_pause_stats(&g.menu, dt, world_name, g.persistent, status, &stats,
                                               g.net && net_is_host(g.net));
                }
            }

            /* Take the photo-mode screenshot with the HUD hidden, then clear
             * the flag so the HUD returns on the next frame. */
            if (opt.shot_path && frame == shot_frame) {
                rlDrawRenderBatchActive();
                TakeScreenshot(opt.shot_path);
            }
            if (script.shot[0]) {
                rlDrawRenderBatchActive();
                TakeScreenshot(script.shot);
                script.shot[0] = 0;
            }
            if (g.shot_mode) {
                char path[1400];
                snprintf(path, sizeof(path), "%s/shot_%lld.png", g.shots_dir,
                         (long long)time(NULL));
                rlDrawRenderBatchActive();
                TakeScreenshot(path);
                char msg[MAX_TOAST];
                snprintf(msg, sizeof(msg), "Screenshot saved (%s)", SHOTS_DIR_NAME);
                set_toast(&g, FileExists(path) ? msg : "Screenshot failed. Check folder permissions.", 3.0f);
                g.shot_mode = false;
            }
            EndDrawing();

            /* A rebound pause key can also be Enter. Don't activate a button on entry. */
            if (g.state == STATE_PAUSED && !entering_pause) handle_pause_event(&g, &ev, &quit);
            if (g.state == STATE_DEAD) handle_death_event(&g, &ev);
        }

        frame++;
        if (opt.max_frames > 0 && frame >= opt.max_frames) break;
    }

    /* Make sure held inventory/crafting items are returned before the exit save. */
    workshop_shutdown();
    if (g.inv_ui.open) close_inventory_ui(&g);

    /* Closing the window mid-game saves progress too. */
    if ((g.state == STATE_PLAYING || g.state == STATE_PAUSED || g.state == STATE_DEAD) && g.persistent) {
        char save_err[512];
        if (!save_current_world(&g, save_err, sizeof(save_err))) {
            fprintf(stderr, "WildLands: save on exit failed: %s\n", save_err);
        }
    }

    EnableCursor();
    stop_world(&g);
    save_data_free(&g.session);
    render_close();
    sky_renderer_close();
    menu_shutdown(&g.menu);
    viewmodel_unload(&g.view);
    assets_unload(&g.assets);
    lan_close(&g);
    audio_shutdown(&g.audio);
    CloseWindow();
    if (script.failed) return 2; /* a script command was not understood */
    return 0;
}
