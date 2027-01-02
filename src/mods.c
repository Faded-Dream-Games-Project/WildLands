#include "mods.h"

#include <ctype.h>
#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "creatures.h"
#include "raylib.h"

static Mods *active;

const Mods *mods_active(void) { return active; }

/* Case-insensitive equality (portable). */
static bool ci_equal(const char *a, const char *b) {
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
        a++, b++;
    }
    return *a == *b;
}

static void trim(char *s) {
    size_t n = strlen(s);
    while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t')) s[--n] = 0;
    size_t start = 0;
    while (s[start] == ' ' || s[start] == '\t') start++;
    if (start) memmove(s, s + start, n - start + 1);
}

/* Reads "key = value" lines into a manifest. */
static bool read_manifest(const char *path, Mod *mod) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char *sep = strchr(line, '=');
        if (!sep) continue;
        *sep = 0;
        char *key = line, *value = sep + 1;
        trim(key);
        trim(value);
        if (!strcmp(key, "id")) snprintf(mod->id, sizeof mod->id, "%.31s", value);
        else if (!strcmp(key, "name")) snprintf(mod->name, sizeof mod->name, "%.63s", value);
        else if (!strcmp(key, "version")) snprintf(mod->version, sizeof mod->version, "%.15s", value);
        else if (!strcmp(key, "game_version")) snprintf(mod->game_version, sizeof mod->game_version, "%.15s", value);
        else if (!strcmp(key, "depends")) snprintf(mod->depends, sizeof mod->depends, "%.95s", value);
    }
    fclose(f);
    return mod->id[0] != 0;
}

/* "0.4.1" and "0.4" agree on the major.minor part. */
static bool version_matches(const char *mod_version, const char *game_version) {
    int a1 = 0, a2 = 0, b1 = 0, b2 = 0;
    if (sscanf(mod_version, "%d.%d", &a1, &a2) < 1) return false;
    sscanf(game_version, "%d.%d", &b1, &b2);
    return a1 == b1 && a2 == b2;
}

/* Is the id in the comma-separated list? (case-insensitive) */
bool mods_disabled(const char *list, const char *id) {
    while (list && *list) {
        const char *end = strchr(list, ',');
        size_t len = end ? (size_t)(end - list) : strlen(list);
        if (len == strlen(id)) {
            bool same = true;
            for (size_t i = 0; i < len; i++)
                if (tolower((unsigned char)list[i]) != tolower((unsigned char)id[i])) same = false;
            if (same) return true;
        }
        list = end ? end + 1 : NULL;
    }
    return false;
}

void mods_toggle(char *disabled, size_t size, const char *id) {
    char out[256] = "";
    size_t used = 0;
    bool present = false;
    const char *list = disabled;
    while (list && *list && used + 40 < sizeof out) {
        const char *end = strchr(list, ',');
        size_t len = end ? (size_t)(end - list) : strlen(list);
        char token[48];
        snprintf(token, sizeof token, "%.*s", (int)(len < 47 ? len : 47), list);
        if (ci_equal(token, id))
            present = true; /* toggled off: dropped from the list */
        else if (*token)
            used += (size_t)snprintf(out + used, sizeof out - used, "%s%s", used ? "," : "", token);
        list = end ? end + 1 : NULL;
    }
    if (!present && used + 40 < sizeof out)
        snprintf(out + used, sizeof out - used, "%s%s", used ? "," : "", id);
    snprintf(disabled, size, "%s", out);
}

int mods_scan(Mods *m, const char *exe_dir, const char *game_version, const char *disabled) {
    memset(m, 0, sizeof *m);
    active = m;
    if (!exe_dir || !*exe_dir) return 0;
    size_t n = strlen(exe_dir);
    const char *slash = n && exe_dir[n - 1] == '/' ? "" : "/";
    snprintf(m->base_root, sizeof m->base_root, "%.1300s%sassets", exe_dir, slash);
    char mods_dir[1500];
    snprintf(mods_dir, sizeof mods_dir, "%.1400s%smods", exe_dir, slash);
    DIR *root = opendir(mods_dir);
    if (!root) return 0;
    struct dirent *entry;
    while ((entry = readdir(root)) && m->count < MODS_MAX) {
        if (entry->d_name[0] == '.') continue;
        char dir[1500];
        snprintf(dir, sizeof dir, "%.1300s/%.100s", mods_dir, entry->d_name);
        if (!DirectoryExists(dir)) continue;
        Mod *mod = &m->items[m->count];
        snprintf(mod->path, sizeof mod->path, "%.1390s", dir);
        char manifest[1500];
        snprintf(manifest, sizeof manifest, "%.1400s/manifest.txt", dir);
        if (!read_manifest(manifest, mod)) {
            snprintf(mod->problem, sizeof mod->problem, "missing or invalid manifest");
            m->count++;
            continue;
        }
        if (*mod->game_version && !version_matches(mod->game_version, game_version)) {
            char made_for[16];
            snprintf(made_for, sizeof made_for, "%s", mod->game_version);
            snprintf(mod->problem, sizeof mod->problem, "made for game %s", made_for);
        }
        if (!mod->problem[0] && mods_disabled(disabled, mod->id))
            snprintf(mod->problem, sizeof mod->problem, "disabled");
        m->count++;
    }
    closedir(root);
    /* Dependencies refer to other mods' ids; a missing one disables the mod. */
    int enabled = 0;
    for (int i = 0; i < m->count; i++) {
        Mod *mod = &m->items[i];
        if (mod->problem[0]) continue;
        char depends[96];
        snprintf(depends, sizeof depends, "%s", mod->depends);
        char *token = strtok(depends, ",");
        while (token) {
            trim(token);
            bool found = false;
            for (int j = 0; j < m->count && !found; j++) found = j != i && !m->items[j].problem[0] && !strcmp(m->items[j].id, token);
            if (*token && !found) {
                char needed[48];
                snprintf(needed, sizeof needed, "%.47s", token);
                snprintf(mod->problem, sizeof mod->problem, "needs mod %.40s", needed);
                break;
            }
            token = strtok(NULL, ",");
        }
        if (!mod->problem[0]) enabled++;
    }
    return enabled;
}

bool mods_enabled(const Mod *mod) { return mod && !mod->problem[0]; }

bool mods_resolve(const Mods *m, const char *relative, char *out, size_t size) {
    char candidate[1500];
    for (int i = 0; m && i < m->count; i++) {
        if (!mods_enabled(&m->items[i])) continue;
        snprintf(candidate, sizeof candidate, "%.1300s/%s", m->items[i].path, relative);
        if (FileExists(candidate)) {
            snprintf(out, size, "%s", candidate);
            return true;
        }
    }
    if (!m) return false;
    snprintf(candidate, sizeof candidate, "%.1300s/%s", m->base_root, relative);
    if (!FileExists(candidate)) return false;
    snprintf(out, size, "%s", candidate);
    return true;
}

/* Item by name (case-insensitive), "#id", a mod item key, or a block key.
 * ITEM_NONE when unknown. Runs after the registration pass, so files can name
 * the mods' own blocks and items. */
static ItemId item_by_name(const char *name) {
    if (*name == '#') {
        int id = atoi(name + 1);
        int limit = ITEM_COUNT + (active ? active->item_count : 0);
        return id > 0 && id < limit ? (ItemId)id : ITEM_NONE;
    }
    for (int id = 1; id < ITEM_COUNT; id++)
        if (item_def(id).name && !!ci_equal(item_def(id).name, name)) return (ItemId)id;
    for (int i = 0; active && i < active->item_count; i++)
        if (ci_equal(active->mod_items[i].key, name)) return (ItemId)(ITEM_COUNT + i);
    int block = block_from_key(name); /* built-in and mod block keys */
    if (block > BLOCK_AIR && (block < BLOCK_COUNT || mods_block(block))) return (ItemId)block;
    return ITEM_NONE;
}

static int kind_by_name(const char *name) {
    for (int k = 0; k < CREATURE_KINDS; k++)
        if (!!ci_equal(creature_def(k)->name, name)) return k;
    return -1;
}

static int profession_by_name(const char *name) {
    static const char *jobs[] = { "farmer", "smith", "weaver" };
    if (isdigit((unsigned char)*name)) {
        int p = atoi(name);
        return p >= 0 && p < 3 ? p : -1;
    }
    for (int p = 0; p < 3; p++)
        if (!!ci_equal(jobs[p], name)) return p;
    return -1;
}

static int read_data_file(Mods *m, const Mod *mod, const char *file,
                          void (*line_fn)(Mods *, const Mod *, char *)) {
    char path[1500];
    snprintf(path, sizeof path, "%.1300s/data/%s", mod->path, file);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        trim(line);
        if (!*line || *line == '#') continue;
        line_fn(m, mod, line);
    }
    fclose(f);
    return 1;
}

static void dialogue_line(Mods *m, const Mod *mod, char *line) {
    (void)mod; /* only the content parsers need the mod's name */
    char *sep = strchr(line, '=');
    if (!sep) return;
    *sep = 0;
    char *job = line, *text = sep + 1;
    trim(job);
    trim(text);
    int p = profession_by_name(job);
    if (p < 0 || m->dialogue_count[p] >= MOD_DIALOGUE_LINES) return;
    snprintf(m->dialogue[p][m->dialogue_count[p]++], 96, "%.95s", text);
}

static void loot_line(Mods *m, const Mod *mod, char *line) {
    (void)mod; /* only the content parsers need the mod's name */
    char kind_name[64], item_name[64];
    int lo, hi;
    /* "Creature name | item name | min | max" or space separated words */
    char *bars[4];
    int n = 0;
    for (char *tok = strtok(line, "|"); tok && n < 4; tok = strtok(NULL, "|")) bars[n++] = tok;
    if (n == 4) {
        for (int i = 0; i < 4; i++) trim(bars[i]);
        snprintf(kind_name, sizeof kind_name, "%.63s", bars[0]);
        snprintf(item_name, sizeof item_name, "%.63s", bars[1]);
        lo = atoi(bars[2]), hi = atoi(bars[3]);
    } else if (sscanf(line, "%63s %63s %d %d", kind_name, item_name, &lo, &hi) != 4) {
        return;
    }
    int kind = kind_by_name(kind_name);
    ItemId item = item_by_name(item_name);
    if (kind < 0 || item == ITEM_NONE || m->loot_count >= MOD_LOOT_RULES) return;
    if (hi < lo) hi = lo;
    m->loot[m->loot_count++] = (LootRule){ kind, item, lo, hi };
}

static void mod_block_line(Mods *m, const Mod *mod, char *line) {
    /* "key | Label | base block key" — the new block inherits the base's
     * shape, tool and tile, and appends after the built-ins. */
    char *bars[3] = { 0 };
    int n = 0;
    for (char *tok = strtok(line, "|"); tok && n < 3; tok = strtok(NULL, "|")) bars[n++] = tok;
    if (n != 3 || m->block_count >= MOD_BLOCKS) return;
    for (int i = 0; i < 3; i++) trim(bars[i]);
    int base = block_from_key(bars[2]);
    if (base < 0 || !*bars[0] || !*bars[1]) return;
    ModBlock *b = &m->blocks[m->block_count++];
    snprintf(b->key, sizeof b->key, "%.31s", bars[0]);
    snprintf(b->label, sizeof b->label, "%.47s", bars[1]);
    b->base = base;
    snprintf(b->origin, sizeof b->origin, "%.31s", mod->name[0] ? mod->name : mod->id);
}

static void mod_item_line(Mods *m, const Mod *mod, char *line) {
    /* "key | Label | base item key | max stack (optional)" */
    char *bars[4] = { 0 };
    int n = 0;
    for (char *tok = strtok(line, "|"); tok && n < 4; tok = strtok(NULL, "|")) bars[n++] = tok;
    if (n < 3 || m->item_count >= MOD_ITEMS) return;
    for (int i = 0; i < n; i++) trim(bars[i]);
    ItemId base = item_by_name(bars[2]);
    if (base == ITEM_NONE || !*bars[0] || !*bars[1]) return;
    int stack = n == 4 ? atoi(bars[3]) : 64;
    if (stack < 1) stack = 1;
    if (stack > 64) stack = 64;
    ModItem *it = &m->mod_items[m->item_count++];
    snprintf(it->key, sizeof it->key, "%.31s", bars[0]);
    snprintf(it->label, sizeof it->label, "%.47s", bars[1]);
    it->base = base;
    it->stack = stack;
    snprintf(it->origin, sizeof it->origin, "%.31s", mod->name[0] ? mod->name : mod->id);
}

static void event_line(Mods *m, const Mod *mod, char *line) {
    (void)mod; /* only the content parsers need the mod's name */
    /* "event match | give item count | say text" — a tiny scripting API:
     * rules fire on defeats and trades, gifting items and showing a line. */
    char *bars[3] = { 0 };
    int n = 0;
    for (char *tok = strtok(line, "|"); tok && n < 3; tok = strtok(NULL, "|")) bars[n++] = tok;
    if (n < 2 || m->event_count >= MOD_EVENTS) return;
    for (int i = 0; i < n; i++) trim(bars[i]);
    ModEvent e;
    memset(&e, 0, sizeof e);
    char match[40];
    if (sscanf(bars[0], "%11s %39s", e.event, match) != 2) return;
    snprintf(e.match, sizeof e.match, "%.31s", match);
    char what[48];
    if (sscanf(bars[1], "give %47s %d", what, &e.count) < 1) return;
    e.item = item_by_name(what);
    if (e.item == ITEM_NONE) return;
    if (e.count < 1) e.count = 1;
    if (e.count > 64) e.count = 64;
    if (n == 3) snprintf(e.say, sizeof e.say, "%.79s", bars[2]);
    m->events[m->event_count++] = e;
}

static void recipe_line(Mods *m, const Mod *mod, char *line) {
    (void)mod; /* only the content parsers need the mod's name */
    /* name | w | h | output | count | ingredient,ingredient,... ('-' = empty) */
    char *bars[6];
    int n = 0;
    for (char *tok = strtok(line, "|"); tok && n < 6; tok = strtok(NULL, "|")) bars[n++] = tok;
    if (n != 6 || m->recipe_count >= MOD_RECIPES) return;
    for (int i = 0; i < 6; i++) trim(bars[i]);
    ModRecipe r;
    memset(&r, 0, sizeof r);
    int w = atoi(bars[1]), h = atoi(bars[2]), count = atoi(bars[4]);
    snprintf(r.name, sizeof r.name, "%.47s", bars[0]);
    r.output = item_by_name(bars[3]);
    if (w < 1 || w > 3 || h < 1 || h > 3 || r.output == ITEM_NONE || count < 1 || count > 64) return;
    r.w = (uint8_t)w, r.h = (uint8_t)h, r.count = (uint8_t)count;
    int cell = 0;
    for (char *tok = strtok(bars[5], ","); tok && cell < w * h; tok = strtok(NULL, ","), cell++) {
        trim(tok);
        r.pattern[cell] = (uint16_t)(!strcmp(tok, "-") || !*tok ? 0 : item_by_name(tok));
    }
    m->recipes[m->recipe_count++] = r;
}

int mods_load_data(Mods *m) {
    int files = 0;
    /* Registration first: the blocks and items of every enabled mod, so the
     * rule files below can name them (a recipe can output the mod's block). */
    for (int i = 0; i < m->count; i++) {
        if (!mods_enabled(&m->items[i])) continue;
        files += read_data_file(m, &m->items[i], "blocks.txt", mod_block_line);
        files += read_data_file(m, &m->items[i], "items.txt", mod_item_line);
    }
    for (int i = 0; i < m->count; i++) {
        if (!mods_enabled(&m->items[i])) continue;
        files += read_data_file(m, &m->items[i], "dialogue.txt", dialogue_line);
        files += read_data_file(m, &m->items[i], "loot.txt", loot_line);
        files += read_data_file(m, &m->items[i], "recipes.txt", recipe_line);
        files += read_data_file(m, &m->items[i], "events.txt", event_line);
    }
    return files;
}

const ModBlock *mods_block(int block) {
    const Mods *m = mods_active();
    int i = block - MOD_BLOCK_FIRST;
    if (!m || i < 0 || i >= m->block_count) return NULL;
    return &m->blocks[i];
}

const ModItem *mods_item(ItemId id) {
    const Mods *m = mods_active();
    int i = (int)id - ITEM_COUNT;
    if (!m || i < 0 || i >= m->item_count) return NULL;
    return &m->mod_items[i];
}

bool mods_event(const char *event, const char *match, ItemId *item, int *count, char *say, size_t say_size) {
    const Mods *m = mods_active();
    if (!m) return false;
    for (int i = 0; i < m->event_count; i++) {
        const ModEvent *e = &m->events[i];
        if (!ci_equal(e->event, event)) continue;
        if (strcmp(e->match, "*") && !ci_equal(e->match, match)) continue;
        if (item) *item = (ItemId)e->item;
        if (count) *count = e->count;
        if (say) snprintf(say, say_size, "%s", e->say);
        return true;
    }
    return false;
}

const char *mods_asset_under(const char *root, const char *fmt, ...) {
    static char out[1500];
    char relative[1400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(relative, sizeof relative, fmt, ap);
    va_end(ap);
    if (mods_resolve(mods_active(), relative, out, sizeof out)) return out;
    /* No enabled mod has it: the game's own file under its assets folder. */
    snprintf(out, sizeof out, "%.700s/%.700s", root && *root ? root : ".", relative);
    return out;
}
