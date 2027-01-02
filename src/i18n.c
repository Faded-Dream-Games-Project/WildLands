#include "i18n.h"
#include "mods.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "raylib.h"

typedef struct Entry {
    char *english;
    char *translated;
} Entry;

static char names[I18N_MAX][32];
static char root_path[1400];
static int name_count;
static Entry entries[I18N_ENTRIES];
static int entry_count;

static int compare_names(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

static char *dup_str(const char *s) {
    size_t n = strlen(s) + 1;
    char *copy = malloc(n);
    if (copy) memcpy(copy, s, n);
    return copy;
}

int i18n_scan(const char *root) {
    name_count = 0;
    if (!root) return 0;
    snprintf(root_path, sizeof root_path, "%.1300s", root);
    char pattern[1400];
    snprintf(pattern, sizeof pattern, "%s/lang", root);
    FilePathList files = LoadDirectoryFiles(pattern);
    char found[I18N_MAX][32];
    for (unsigned i = 0; i < files.count && name_count < I18N_MAX; i++) {
        const char *base = GetFileNameWithoutExt(files.paths[i]);
        if (!strstr(files.paths[i], ".txt")) continue;
        snprintf(found[name_count], sizeof found[name_count], "%.31s", base);
        name_count++;
    }
    UnloadDirectoryFiles(files);
    /* Sort so the language setting is stable across machines. */
    qsort(found, (size_t)name_count, sizeof found[0], compare_names);
    for (int i = 0; i < name_count; i++) snprintf(names[i], sizeof names[i], "%s", found[i]);
    return name_count;
}

const char *i18n_name(int index) { return index >= 0 && index < name_count ? names[index] : ""; }

bool i18n_load(int index) {
    for (int i = 0; i < entry_count; i++) {
        free(entries[i].english);
        free(entries[i].translated);
    }
    entry_count = 0;
    if (index < 0 || index >= name_count) return false;
    char path[1500];
    snprintf(path, sizeof path, "%s", mods_asset_under(root_path, "lang/%s.txt", names[index]));
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char line[512];
    while (entry_count < I18N_ENTRIES && fgets(line, sizeof line, f)) {
        char *sep = strstr(line, " = ");
        if (!sep) continue;
        *sep = 0;
        char *value = sep + 3;
        value[strcspn(value, "\r\n")] = 0;
        /* The key is the full English text (it may contain spaces); only the
         * whitespace before the separator goes. */
        char *key_end = sep;
        while (key_end > line && (key_end[-1] == ' ' || key_end[-1] == '\t')) key_end--;
        *key_end = 0;
        char *key = line + strspn(line, " \t");
        if (!*key || !*value || *key == '#') continue;
        char *english = dup_str(key), *translated = dup_str(value);
        if (!english || !translated) {
            free(english);
            free(translated);
            break;
        }
        entries[entry_count].english = english;
        entries[entry_count].translated = translated;
        entry_count++;
    }
    fclose(f);
    return true;
}

int i18n_count(void) { return entry_count; }

const char *i18n_text(const char *text) {
    if (!text) return "";
    for (int i = 0; i < entry_count; i++)
        if (!strcmp(entries[i].english, text)) return entries[i].translated;
    return text;
}
