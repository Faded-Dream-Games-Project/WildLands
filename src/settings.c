#include "settings.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "rlgl.h"

#ifdef _WIN32
    #include <direct.h>
#endif

/* Ensure the parent directory of a settings file exists (single level). */
static bool ensure_parent_dir(const char *path) {
    char buf[1300];
    if (snprintf(buf, sizeof(buf), "%s", path) >= (int)sizeof(buf)) return false;
    char *slash = strrchr(buf, '/');
    if (!slash) return true;   /* no directory part: current directory */
    *slash = '\0';
    if (buf[0] == '\0') return true;
    if (DirectoryExists(buf)) return true;
#ifdef _WIN32
    return _mkdir(buf) == 0 || errno == EEXIST;
#else
    return mkdir(buf, 0755) == 0 || errno == EEXIST;
#endif
}

/* ------------------------------------------------------------------------- */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------- */

static int clamp_int(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float clamp_float(float v, float lo, float hi) {
    if (!isfinite(v)) return lo;
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* Atomic write: dump to "<path>.tmp" then rename over the target. */
static bool write_file_atomic(const char *path, const char *content) {
    if (!ensure_parent_dir(path)) return false;
    char tmp[1300];
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) return false;
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    size_t len = strlen(content);
    if (fwrite(content, 1, len, f) != len) {
        fclose(f);
        remove(tmp);
        return false;
    }
    if (fclose(f) != 0 || rename(tmp, path) != 0) {
        remove(tmp);
        return false;
    }
    return true;
}

/* ------------------------------------------------------------------------- */
/* Game settings                                                             */
/* ------------------------------------------------------------------------- */

void settings_defaults(Settings *s) {
    memset(s, 0, sizeof(*s));
    s->render_distance = SETTINGS_RENDER_DEFAULT;
    s->fov = SETTINGS_FOV_DEFAULT;
    s->vsync = true;
    s->fps_limit = 0;
    s->ui_scale = 100;

    s->mouse_sensitivity = SETTINGS_SENS_DEFAULT;
    s->invert_y = false;
    s->smooth_camera = true;
    s->gamepad_deadzone = 0.18f;
    s->gamepad_enabled = true;

    s->volume_master = SETTINGS_VOLUME_DEFAULT;
    s->volume_music = 70;

    s->clouds = true;
    s->particles = true;
    s->view_bobbing = true;
    s->day_length_min = SETTINGS_DAY_DEFAULT;
    s->autosave_seconds = 45;
    s->high_contrast = false;
    s->reduce_motion = false;
    s->subtitles = false;
    s->colour_blind = 0;
    s->language = 1; /* English: i18n_scan sorts the files, so de=0, en=1, fr=2 */

    s->guided_tips = true;
    s->sprint_toggle = false;
    s->fly_toggle = true;
    s->show_help = false;
    s->show_debug = false;
}

void settings_path(const char *exe_dir, char *out, size_t out_size) {
    const char *env = getenv("WILDLANDS_CONFIG");
    if (env && env[0]) {
        snprintf(out, out_size, "%s", env);
        return;
    }
    snprintf(out, out_size, "%s/%s/%s", exe_dir, SETTINGS_DIR_NAME, SETTINGS_FILE_NAME);
}

bool settings_load(Settings *s, const char *path) {
    settings_defaults(s);
    FILE *f = fopen(path, "rb");
    if (!f) return false;   /* no file yet: keep defaults */

    char line[256];
    char key[64];
    char value[192];
    while (fgets(line, sizeof(line), f)) {
        /* "key = value" lines, '#' comments; tolerate whitespace. */
        char *hash = strchr(line, '#');
        if (hash) *hash = '\0';
        char *eq = strchr(line, '=');
        if (!eq) continue;
        size_t klen = (size_t)(eq - line);
        if (klen >= sizeof(key)) continue;
        memcpy(key, line, klen);
        key[klen] = '\0';
        snprintf(value, sizeof(value), "%s", eq + 1);
        char *p = key;
        while (*p == ' ' || *p == '\t') p++;
        char *e = p + strlen(p);
        while (e > p && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = '\0';
        char *v = value;
        while (*v == ' ' || *v == '\t') v++;
        e = v + strlen(v);
        while (e > v && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = '\0';

        if (strcmp(p, "render_distance") == 0) s->render_distance = clamp_int(atoi(v), SETTINGS_RENDER_MIN, SETTINGS_RENDER_MAX);
        else if (strcmp(p, "fov") == 0) s->fov = clamp_float((float)atof(v), SETTINGS_FOV_MIN, SETTINGS_FOV_MAX);
        else if (strcmp(p, "vsync") == 0) s->vsync = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "fps_limit") == 0)
            s->fps_limit = clamp_int(atoi(v), 0, 480);
        else if (strcmp(p, "ui_scale") == 0) s->ui_scale = clamp_int(atoi(v), 75, 150);
        else if (strcmp(p, "mouse_sensitivity") == 0) s->mouse_sensitivity = clamp_float((float)atof(v), SETTINGS_SENS_MIN, SETTINGS_SENS_MAX);
        else if (strcmp(p, "invert_y") == 0) s->invert_y = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "smooth_camera") == 0) s->smooth_camera = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "gamepad_deadzone") == 0) s->gamepad_deadzone = clamp_float((float)atof(v), 0.05f, 0.40f);
        else if (strcmp(p, "gamepad_enabled") == 0) s->gamepad_enabled = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "volume_master") == 0) s->volume_master = clamp_int(atoi(v), SETTINGS_VOLUME_MIN, SETTINGS_VOLUME_MAX);
        else if (strcmp(p, "volume_music") == 0) s->volume_music = clamp_int(atoi(v), SETTINGS_VOLUME_MIN, SETTINGS_VOLUME_MAX);
        else if (strcmp(p, "clouds") == 0) s->clouds = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "particles") == 0) s->particles = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "view_bobbing") == 0) s->view_bobbing = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "day_length_min") == 0) s->day_length_min = clamp_int(atoi(v), SETTINGS_DAY_MIN, SETTINGS_DAY_MAX);
        else if (strcmp(p, "autosave_seconds") == 0)
            s->autosave_seconds = clamp_int(atoi(v), 0, 600);
        else if (strcmp(p, "guided_tips") == 0)
            s->guided_tips = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "sprint_toggle") == 0)
            s->sprint_toggle = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "fly_toggle") == 0) s->fly_toggle = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "show_help") == 0) s->show_help = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "show_debug") == 0) s->show_debug = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "disabled_mods") == 0) snprintf(s->disabled_mods, sizeof s->disabled_mods, "%.255s", v);
        else if (strcmp(p, "high_contrast") == 0) s->high_contrast = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "reduce_motion") == 0) s->reduce_motion = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "subtitles") == 0) s->subtitles = (strcmp(v, "true") == 0 || strcmp(v, "1") == 0);
        else if (strcmp(p, "colour_blind") == 0) s->colour_blind = clamp_int(atoi(v), 0, 2);
        else if (strcmp(p, "language") == 0) s->language = clamp_int(atoi(v), 0, 63);
    }
    fclose(f);
    return true;
}

bool settings_save(const Settings *s, const char *path) {
    char buf[1600];
    int n = snprintf(
        buf, sizeof(buf),
        "# WildLands settings (generated; edit by hand if you like)\n"
        "render_distance = %d\n"
        "fov = %.1f\n"
        "vsync = %s\n"
        "fps_limit = %d\n"
        "ui_scale = %d\n"
        "mouse_sensitivity = %.3f\n"
        "invert_y = %s\n"
        "smooth_camera = %s\n"
        "gamepad_deadzone = %.2f\n"
        "gamepad_enabled = %s\n"
        "volume_master = %d\n"
        "volume_music = %d\n"
        "clouds = %s\n"
        "particles = %s\n"
        "view_bobbing = %s\n"
        "day_length_min = %d\n"
        "autosave_seconds = %d\n"
        "guided_tips = %s\n"
        "sprint_toggle = %s\n"
        "fly_toggle = %s\n"
        "show_help = %s\n"
        "show_debug = %s\n"
        "disabled_mods = %s\n"
        "high_contrast = %s\n"
        "reduce_motion = %s\n"
        "subtitles = %s\n"
        "colour_blind = %d\n"
        "language = %d\n",
        s->render_distance, s->fov, s->vsync ? "true" : "false", s->fps_limit, s->ui_scale,
        s->mouse_sensitivity, s->invert_y ? "true" : "false", s->smooth_camera ? "true" : "false",
        s->gamepad_deadzone, s->gamepad_enabled ? "true" : "false", s->volume_master, s->volume_music,
        s->clouds ? "true" : "false", s->particles ? "true" : "false", s->view_bobbing ? "true" : "false",
        s->day_length_min, s->autosave_seconds, s->guided_tips ? "true" : "false",
        s->sprint_toggle ? "true" : "false", s->fly_toggle ? "true" : "false",
        s->show_help ? "true" : "false", s->show_debug ? "true" : "false", s->disabled_mods,
        s->high_contrast ? "true" : "false",
        s->reduce_motion ? "true" : "false", s->subtitles ? "true" : "false", s->colour_blind, s->language);
    if (n <= 0 || (size_t)n >= sizeof(buf)) return false;
    return write_file_atomic(path, buf);
}

void settings_apply_window(const Settings *s) {
    if (s->vsync) {
        SetTargetFPS(0);          /* vsync paces frames */
    } else if (s->fps_limit > 0) {
        SetTargetFPS(s->fps_limit);
    } else {
        SetTargetFPS(1000);       /* effectively unlimited */
    }
}

/* ------------------------------------------------------------------------- */
/* Key bindings                                                              */
/* ------------------------------------------------------------------------- */

void keybinds_defaults(Keybinds *k) {
    memset(k, 0, sizeof(*k));
    k->keys[BIND_MOVE_FORWARD] = KEY_W;
    k->keys[BIND_MOVE_BACK] = KEY_S;
    k->keys[BIND_MOVE_LEFT] = KEY_A;
    k->keys[BIND_MOVE_RIGHT] = KEY_D;
    k->keys[BIND_JUMP] = KEY_SPACE;
    k->keys[BIND_SPRINT] = KEY_LEFT_SHIFT;
    k->keys[BIND_CROUCH_FLY_DOWN] = KEY_LEFT_CONTROL;
    k->keys[BIND_TOGGLE_FLY] = KEY_F;
    k->keys[BIND_SLOT_NEXT] = KEY_E;
    k->keys[BIND_PAUSE] = KEY_ESCAPE;
    k->keys[BIND_TOGGLE_HELP] = KEY_F1;
    k->keys[BIND_TOGGLE_DEBUG] = KEY_F3;
    k->keys[BIND_DODGE] = KEY_LEFT_ALT;
}

static const char *BIND_NAMES[BIND_COUNT] = {
    "move_forward", "move_back", "move_left", "move_right", "jump",
    "sprint", "crouch_fly_down", "toggle_fly", "next_slot", "pause",
    "toggle_help", "toggle_debug", "dodge"
};

static const char *BIND_LABELS[BIND_COUNT] = { "Move Forward",   "Move Back", "Move Left",   "Move Right",
                                               "Jump / Swim Up", "Sprint",    "Fly Down",    "Toggle Fly",
                                               "Next Slot",      "Pause",     "Toggle Help", "Toggle Debug",
                                               "Dodge" };

const char *keybinds_action_name(int action) {
    if (action < 0 || action >= BIND_COUNT) return "unknown";
    return BIND_NAMES[action];
}

const char *keybinds_action_label(int action) {
    if (action < 0 || action >= BIND_COUNT) return "Unknown";
    return BIND_LABELS[action];
}

/* Pretty key names for a handful of codes raylib's GetKeyName does not cover well. */
const char *keybinds_name(int key) {
    switch (key) {
    case KEY_SPACE: return "Space";
    case KEY_LEFT_SHIFT: return "Left Shift";
    case KEY_RIGHT_SHIFT: return "Right Shift";
    case KEY_LEFT_CONTROL: return "Left Ctrl";
    case KEY_RIGHT_CONTROL: return "Right Ctrl";
    case KEY_LEFT_ALT: return "Left Alt";
    case KEY_RIGHT_ALT: return "Right Alt";
    case KEY_ESCAPE: return "Esc";
    case KEY_ENTER: return "Enter";
    case KEY_KP_ENTER: return "Keypad Enter";
    case KEY_UP: return "Up";
    case KEY_DOWN: return "Down";
    case KEY_LEFT: return "Left";
    case KEY_RIGHT: return "Right";
    case KEY_TAB: return "Tab";
    case KEY_BACKSPACE: return "Backspace";
    case KEY_INSERT: return "Insert";
    case KEY_DELETE: return "Delete";
    case KEY_HOME: return "Home";
    case KEY_END: return "End";
    case KEY_PAGE_UP: return "Page Up";
    case KEY_PAGE_DOWN: return "Page Down";
    case KEY_KP_ADD: return "Keypad +";
    case KEY_KP_SUBTRACT: return "Keypad -";
    case KEY_NULL: return "(none)";
    default: {
        static char names[16][16];
        static unsigned next;
        char *buf = names[next++ % 16];
        if (key >= KEY_ZERO && key <= KEY_NINE) {
            snprintf(buf, 16, "%c", '0' + (key - KEY_ZERO));
        } else if (key >= KEY_A && key <= KEY_Z) {
            snprintf(buf, 16, "%c", 'A' + (key - KEY_A));
        } else if (key >= KEY_F1 && key <= KEY_F12) {
            snprintf(buf, 16, "F%d", key - KEY_F1 + 1);
        } else {
            snprintf(buf, 16, "Key %d", key);
        }
        return buf;
    }
    }
}

static void keybinds_path_for(const char *base, char *out, size_t out_size) {
    /* Reuse the settings path location: config/keys.cfg next to it. */
    const char *slash = strrchr(base, '/');
    if (slash && (size_t)(slash - base) + 1 < out_size - 16) {
        snprintf(out, out_size, "%.*s/keys.cfg", (int)(slash - base), base);
    } else {
        snprintf(out, out_size, "keys.cfg");
    }
}

bool keybinds_load(Keybinds *k, const char *settings_path_in) {
    keybinds_defaults(k);
    char path[1300];
    keybinds_path_for(settings_path_in, path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (!f) return false;

    char line[128];
    char key[48], value[48];
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        size_t klen = (size_t)(eq - line);
        if (klen >= sizeof(key)) continue;
        while (klen && (line[klen - 1] == ' ' || line[klen - 1] == '\t')) klen--;
        memcpy(key, line, klen);
        key[klen] = '\0';
        snprintf(value, sizeof(value), "%s", eq + 1);
        char *v = value;
        while (*v == ' ' || *v == '\t') v++;
        char *e = v + strlen(v);
        while (e > v && (e[-1] == '\r' || e[-1] == '\n' || e[-1] == ' ')) *--e = '\0';

        for (int a = 0; a < BIND_COUNT; a++) {
            if (strcmp(key, BIND_NAMES[a]) == 0) {
                int code = atoi(v);
                if (code > 0 && code < 512 && code != KEY_I && code != KEY_F2 &&
                    (code < KEY_ONE || code > KEY_NINE) && (code != KEY_ESCAPE || a == BIND_PAUSE))
                    k->keys[a] = code;
                break;
            }
        }
    }
    fclose(f);
    return true;
}

bool keybinds_save(const Keybinds *k, const char *settings_path_in) {
    char path[1300];
    keybinds_path_for(settings_path_in, path, sizeof(path));
    char buf[512];
    int n = 0;
    n += snprintf(buf + n, sizeof(buf) - (size_t)n, "# WildLands key bindings\n");
    for (int a = 0; a < BIND_COUNT; a++) {
        n += snprintf(buf + n, sizeof(buf) - (size_t)n, "%s = %d\n", BIND_NAMES[a], k->keys[a]);
    }
    if (n <= 0 || (size_t)n >= sizeof(buf)) return false;
    return write_file_atomic(path, buf);
}

int keybinds_find_conflict(const Keybinds *k, int key, int ignore_action) {
    for (int a = 0; a < BIND_COUNT; a++) {
        if (a == ignore_action) continue;
        if (k->keys[a] == key) return a;
    }
    return -1;
}
