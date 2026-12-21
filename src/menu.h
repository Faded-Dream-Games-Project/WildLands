#ifndef WILDLANDS_MENU_H
#define WILDLANDS_MENU_H

#include <stdbool.h>
#include <stdint.h>

#include "save.h"

typedef enum MenuScreen {
    MENU_SCREEN_MAIN = 0,
    MENU_SCREEN_WORLDS,
    MENU_SCREEN_NEW_WORLD
} MenuScreen;

typedef enum MenuEventType {
    MENU_EVENT_NONE = 0,
    MENU_EVENT_SHOW_WORLDS,
    MENU_EVENT_SHOW_NEW_WORLD,
    MENU_EVENT_SHOW_MAIN,
    MENU_EVENT_LOAD_WORLD,
    MENU_EVENT_DELETE_WORLD,
    MENU_EVENT_CREATE_WORLD,
    MENU_EVENT_QUIT,
    MENU_EVENT_RESUME,
    MENU_EVENT_SAVE,
    MENU_EVENT_SAVE_QUIT_TITLE,
    MENU_EVENT_QUIT_DESKTOP
} MenuEventType;

typedef struct MenuEvent {
    MenuEventType type;
    char file[SAVE_FILE_MAX];
    char name[SAVE_NAME_MAX];
    uint32_t seed;          /* 0 = pick a random seed */
} MenuEvent;

typedef struct Menu {
    MenuScreen screen;
    int main_selected;
    int world_selected;
    int world_scroll;
    int delete_confirm;     /* index awaiting delete confirmation, or -1 */
    int new_focus;          /* 0 = name field, 1 = seed field */
    char new_name[SAVE_NAME_MAX];
    char new_seed[16];
    int pause_selected;
    float time;
    char error[192];
    float error_timer;
    int last_click_index;
    double last_click_time;
} Menu;

void menu_init(Menu *m);
void menu_worlds_changed(Menu *m, int save_count);
void menu_open_new_world(Menu *m);
void menu_set_error(Menu *m, const char *msg);

/* Draws the dark overlay + current menu screen; call after rendering the 3D backdrop. */
MenuEvent menu_draw_screen(Menu *m, float dt, const SaveInfo *saves, int save_count);

/* Draws the pause overlay over the frozen game. Esc/Resume toggling is handled by main.
 * can_save is false for temporary (unsaved) test worlds. status, when non-null, is a
 * short confirmation message (e.g. "World saved") shown at the bottom of the panel. */
MenuEvent menu_draw_pause(Menu *m, float dt, const char *world_name, bool can_save, const char *status);

#endif
