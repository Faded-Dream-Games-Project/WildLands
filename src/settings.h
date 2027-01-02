#ifndef WILDLANDS_SETTINGS_H
#define WILDLANDS_SETTINGS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "raylib.h"

#define SETTINGS_DIR_NAME "config"
#define SETTINGS_FILE_NAME "settings.cfg"

/* How far chunks are generated around the player, in chunks. */
#define SETTINGS_RENDER_MIN 2
#define SETTINGS_RENDER_MAX 10
#define SETTINGS_RENDER_DEFAULT 5

#define SETTINGS_FOV_MIN 40.0f
#define SETTINGS_FOV_MAX 110.0f
#define SETTINGS_FOV_DEFAULT 75.0f

/* Mouse sensitivity is stored as a multiplier of the base 1.0 (0.2..3.0). */
#define SETTINGS_SENS_MIN 0.2f
#define SETTINGS_SENS_MAX 3.0f
#define SETTINGS_SENS_DEFAULT 1.0f

#define SETTINGS_VOLUME_MIN 0
#define SETTINGS_VOLUME_MAX 100
#define SETTINGS_VOLUME_DEFAULT 100

/* Time-of-day length in real minutes for a full cycle. */
#define SETTINGS_DAY_MIN 2
#define SETTINGS_DAY_MAX 60
#define SETTINGS_DAY_DEFAULT 10

typedef struct Settings {
    /* Video */
    int render_distance;      /* chunks, 2..8 */
    float fov;                /* degrees 40..110 */
    bool vsync;
    int fps_limit;            /* 30..480, 0 = unlimited */
    int ui_scale;             /* 75..150 (% of base HUD size) */

    /* Controls */
    float mouse_sensitivity;  /* 0.2..3.0 multiplier */
    bool invert_y;
    bool smooth_camera;
    float gamepad_deadzone;   /* 0.05..0.40 analog stick dead-zone */
    bool gamepad_enabled;     /* look/move with a connected gamepad */

    /* Audio (placeholder sliders until the audio system lands; they persist) */
    int volume_master;
    int volume_music;

    /* Gameplay */
    bool clouds;              /* cloud layer rendered in the sky */
    bool particles;           /* ambient weather/foliage particles */
    bool view_bobbing;
    int day_length_min;       /* minutes per full day/night cycle */
    int autosave_seconds;     /* 15..600; 0 disables autosave */

    /* Debug conveniences (also F1/F3 toggles, persisted) */
    bool guided_tips;
    bool sprint_toggle;    /* tap locks sprinting on instead of holding */
    bool fly_toggle;       /* tap toggles flight (hold-to-fly when off) */
    bool show_help;
    bool show_debug;
    char disabled_mods[256]; /* comma-separated mod ids the player switched off */

    /* Accessibility (item 12) */
    bool high_contrast;   /* brighter text, darker panels */
    bool reduce_motion;   /* no view bobbing or camera sway */
    bool subtitles;       /* recent sounds as text */
    int colour_blind;     /* 0 none, 1 deuteranopia-safe, 2 protanopia-safe palette */
    int language;         /* index into the language files under assets/lang */
} Settings;

void settings_defaults(Settings *s);

/* Resolves <exe_dir>/config/settings.cfg. */
void settings_path(const char *exe_dir, char *out, size_t out_size);

/* Loads settings from the file, keeping defaults for missing keys.
 * Returns false only when the file exists but could not be opened. */
bool settings_load(Settings *s, const char *path);

/* Human-readable text format, written atomically (.tmp + rename). */
bool settings_save(const Settings *s, const char *path);

/* Applies window-level settings (VSync, FPS limit). */
void settings_apply_window(const Settings *s);

/* Key bindings, separate from the toggle settings above. */
typedef enum BindAction {
    BIND_MOVE_FORWARD = 0,
    BIND_MOVE_BACK,
    BIND_MOVE_LEFT,
    BIND_MOVE_RIGHT,
    BIND_JUMP,
    BIND_SPRINT,
    BIND_CROUCH_FLY_DOWN,   /* Ctrl: descend while flying */
    BIND_TOGGLE_FLY,
    BIND_SLOT_NEXT,          /* wheel/select is mouse-bound; this is the key fallback */
    BIND_PAUSE,
    BIND_TOGGLE_HELP,
    BIND_TOGGLE_DEBUG,
    BIND_DODGE,              /* quick dash with a moment of immunity */
    BIND_COUNT
} BindAction;

typedef struct Keybinds {
    int keys[BIND_COUNT];
    bool invert_next[BIND_COUNT];  /* helper state for rebinding UI */
} Keybinds;

void keybinds_defaults(Keybinds *k);
bool keybinds_load(Keybinds *k, const char *path);
bool keybinds_save(const Keybinds *k, const char *path);

/* Text like "W", "Left Shift", "F1" (static or caller buffer). */
const char *keybinds_name(int key);
int keybinds_find_conflict(const Keybinds *k, int key, int ignore_action);

/* Settings-UI labels ("Move Forward", ...). */
const char *keybinds_action_label(int action);
const char *keybinds_action_name(int action);

#endif
