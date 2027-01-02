#ifndef WILDLANDS_MENU_H
#define WILDLANDS_MENU_H

#include <stdbool.h>
#include <stdint.h>

#include "net.h" /* NetGame for the join screen's LAN discovery list */
#include "save.h"
#include "settings.h"
#include "survival.h"
#define SAVE_LIST_MAX 64

typedef enum MenuScreen {
    MENU_SCREEN_MAIN = 0,
    MENU_SCREEN_WORLDS,
    MENU_SCREEN_NEW_WORLD,
    MENU_SCREEN_SETTINGS,
    MENU_SCREEN_NEWS,
    MENU_SCREEN_CREDITS,
    MENU_SCREEN_IMPORT,
    MENU_SCREEN_JOIN, /* join a LAN game */
    MENU_SCREEN_MODS,  /* the mod list, toggled and rescanned in place */
    MENU_SCREEN_RULES /* world rules, opened from the pause menu */
} MenuScreen;

typedef enum MenuEventType {
    MENU_EVENT_NONE = 0,
    MENU_EVENT_SHOW_WORLDS,
    MENU_EVENT_SHOW_NEW_WORLD,
    MENU_EVENT_SHOW_MAIN,
    MENU_EVENT_LOAD_WORLD,
    MENU_EVENT_DELETE_WORLD,
    MENU_EVENT_CREATE_WORLD,
    MENU_EVENT_RENAME_WORLD,
    MENU_EVENT_COPY_SEED,
    MENU_EVENT_IMPORT,
    MENU_EVENT_EXPORT,
    MENU_EVENT_OPEN_EXPORTS,
    MENU_EVENT_QUIT,
    MENU_EVENT_RESUME,
    MENU_EVENT_SAVE,
    MENU_EVENT_SAVE_QUIT_TITLE,
    MENU_EVENT_QUIT_DESKTOP,
    MENU_EVENT_OPEN_SETTINGS,    /* from main menu or pause */
    MENU_EVENT_OPEN_MODS,        /* the mod list screen */
    MENU_EVENT_MODS_CHANGED,     /* a mod was toggled: rescan and save the list */
    MENU_EVENT_OPEN_MODS_FOLDER, /* open the mods directory in the file browser */
    MENU_EVENT_SETTINGS_CHANGED, /* a setting with live effect changed */
    MENU_EVENT_SETTINGS_SAVED,
    MENU_EVENT_OPEN_SAVES_FOLDER, /* pause menu: open the saves folder */
    MENU_EVENT_OPEN_RULES,        /* pause menu: world difficulty and rules */
    MENU_EVENT_RULES_DONE,        /* world rules screen closed */
    MENU_EVENT_RESPAWN,           /* death screen: respawn at the bed if one is bound */
    MENU_EVENT_RESPAWN_WORLD,     /* death screen: respawn at the world spawn */
    MENU_EVENT_JOIN_GAME,         /* join screen: name holds "ip:port" */
    MENU_EVENT_OPEN_LAN           /* pause menu: open (or close) the world to the LAN */
} MenuEventType;

typedef struct MenuEvent {
    MenuEventType type;
    char file[SAVE_FILE_MAX];
    char name[SAVE_NAME_MAX];
    char player[NET_NAME_MAX]; /* JOIN_GAME: the joining player's name */
    bool seasons;
    int difficulty;         /* Difficulty for a new world */
    uint32_t seed;          /* 0 = pick a random seed */
} MenuEvent;

typedef struct Menu {
    MenuScreen screen;
    Texture2D title;
    char import_path[1400];
    bool has_drawn;
    int main_selected;
    int dragging;
    bool reset_confirm;
    bool back_to_worlds;
    int world_selected;
    int world_scroll;
    int delete_confirm;     /* index awaiting delete confirmation, or -1 */
    int new_focus;          /* 0 = name field, 1 = seed field */
    char new_name[SAVE_NAME_MAX];
    char new_seed[16];
    bool new_seasons;
    int new_difficulty;     /* Difficulty selected on the new world screen */
    int death_selected;     /* highlighted button on the death screen */
    bool death_confirm;     /* hardcore: the delete button needs a second click */
    int rules_selected;     /* highlighted row on the world rules screen */
    int pause_selected;
    /* Join-LAN screen: discovery list, selection, manual address. */
    int join_selected;
    char join_manual[64];   /* "ip:port" typed by hand */
    char join_name[NET_NAME_MAX]; /* the name other players see */
    bool join_manual_focus;
    NetGame join_games[NET_JOIN_MAX];
    int join_count;
    bool lan_open; /* pause menu: the world is already open to the LAN */
    float time;
    char error[192];
    float error_timer;
    int last_click_index;
    double last_click_time;

    /* Settings screen */
    Settings settings_view;         /* working copy while the screen is open */
    int mods_selected;              /* highlighted mod on the mods screen */
    int mods_scroll;                /* first visible mod row on that screen */
    Keybinds binds_view;
    int settings_tab;               /* 0 video, 1 controls, 2 gameplay */
    int settings_row;              /* selected row within the tab */
    int settings_captured;          /* bind action awaiting a key, or -1 */
    int sort_mode;                  /* 0 recent, 1 name */
    int rename_index;               /* world index being renamed, or -1 */

    char rename_buf[SAVE_NAME_MAX];
    bool settings_from_pause;       /* true when opened from the pause menu */

    /* World thumbnail cache: textures loaded from <saves>/thumbs/<file>.png. */
    char thumbs_dir[1300];
    char thumb_files[16][SAVE_FILE_MAX];
    Texture2D thumb_tex[16];
    int thumb_count;
} Menu;

void menu_init(Menu *m, const char *assets_root);
void menu_shutdown(Menu *m);
void menu_worlds_changed(Menu *m, int save_count);
void menu_open_new_world(Menu *m);
void menu_open_settings(Menu *m, const Settings *current, const Keybinds *binds, bool from_pause);
/* Opens the mod list. The screen reads the game's mod registry through
 * mods_active(); the caller rescans on MENU_EVENT_MODS_CHANGED. */
void menu_open_mods(Menu *m, const Settings *current);
void menu_set_error(Menu *m, const char *msg);

/* Draws the dark overlay + current menu screen; call after rendering the 3D backdrop. */
MenuEvent menu_draw_screen(Menu *m, float dt, const SaveInfo *saves, int save_count);

/* Settings screen (works inside both the title menu and the pause overlay). */
MenuEvent menu_draw_settings(Menu *m, float dt);

/* True while the settings screen is capturing a key for rebinding. */
bool menu_capturing_key(const Menu *m);

/* Statistics card shown in the pause panel. */
typedef struct PauseStats {
    uint64_t play_seconds;
    uint64_t edit_count;
    uint64_t distance;         /* blocks traveled this session */
    int chunk_count;
    int autosaves;
    const char *biome;
    const char *weather;
} PauseStats;

/* Draws the pause overlay over the frozen game. Esc/Resume toggling is handled by main.
 * can_save is false for temporary (unsaved) test worlds. status, when non-null, is a
 * short confirmation message (e.g. "World saved") shown at the bottom of the panel.
 * stats, when non-null, adds the statistics card to the panel. */
MenuEvent menu_draw_pause_stats(Menu *m, float dt, const char *world_name, bool can_save,
                                const char *status, const PauseStats *stats, bool lan_open);
MenuEvent menu_draw_pause(Menu *m, float dt, const char *world_name, bool can_save, const char *status,
                         bool lan_open);

/* Death screen: cause, death record and respawn choices. Hardcore worlds offer
 * no respawn; persistent worlds can be deleted from here. */
MenuEvent menu_draw_death(Menu *m, float dt, const Survival *sv, bool persistent);

/* World rules (difficulty, hunger mode, keep inventory, mob griefing). The
 * rules are edited in place; the game saves them when the screen closes. */
MenuEvent menu_draw_rules(Menu *m, float dt, WorldRules *rules);
/* Applies one click on the world rules screen: 0 difficulty, 1 hunger mode,
 * 2 keep inventory, 3 mob griefing. */
void menu_rules_edit(WorldRules *rules, int row);

#endif
