/* Localisation, UI theme, sound captions and crash reports. */
#include "i18n.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "crash.h"
#include "ui.h"

static char *slurp(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    static char text[4096];
    size_t n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[n] = 0;
    return text;
}

int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : "assets";
    /* Language files are found and sorted; texts fall back to English. */
    assert(i18n_scan(root) == 3 && !strcmp(i18n_name(0), "de") && !strcmp(i18n_name(1), "en") && !strcmp(i18n_name(2), "fr"));
    assert(i18n_load(0) && i18n_count() == 39);
    assert(!strcmp(T("Play"), "Spielen") && !strcmp(T("Done"), "Fertig") && !strcmp(T("Credits"), "Credits"));
    /* Keys keep their spaces: multi-word strings translate too. */
    assert(!strcmp(T("B opens the workshop     /     F4 changes mode"),
                   "B öffnet die Werkbank     /     F4 wechselt den Modus"));
    assert(!strcmp(T("Mods"), "Mods") && !strcmp(T("Back"), "Zurück"));
    assert(!strcmp(T("Tap-to-Fly"), "Tippen zum Fliegen"));
    assert(i18n_load(2) && !strcmp(T("Journal"), "Journal") && !strcmp(T("Resume"), "Reprendre"));
    assert(!strcmp(T("No mods found"), "Aucun mod trouvé"));
    assert(i18n_load(1) && !strcmp(T("Play"), "Play"));
    assert(!i18n_load(5) && i18n_count() == 0 && !strcmp(T("Play"), "Play"));
    assert(i18n_scan("/nonexistent") == 0 && i18n_name(0)[0] == 0 && !i18n_load(0));
    assert(i18n_scan(root) == 3);
    /* Theme: colour-blind palettes move green to blue or yellow; high
     * contrast darkens panels and brightens secondary text. */
    ui_apply_theme(false, 0);
    Color green = ui_theme.mint;
    assert(green.g > green.b);
    ui_apply_theme(false, 1);
    assert(ui_theme.mint.b > ui_theme.mint.g);
    ui_apply_theme(false, 2);
    assert(ui_theme.mint.r == 255 && ui_theme.mint.g > 200);
    ui_apply_theme(true, 0);
    assert(ui_theme.panel.r < 19 && ui_theme.soft.r > 198 && ui_theme.mint.g == green.g);
    ui_apply_theme(false, 0);
    /* Captions name the last sound and the side it came from. */
    Audio a;
    memset(&a, 0, sizeof a);
    char caption[64];
    a.last = SFX_HIT, a.last_age = .5f, a.last_side = -.8f;
    assert(audio_caption(&a, caption, sizeof caption, 1.5f) && !strcmp(caption, "\x01 Hit (left)"));
    a.last_side = .9f;
    assert(audio_caption(&a, caption, sizeof caption, 1.5f) && !strcmp(caption, "\x01 Hit (right)"));
    a.last_side = 0;
    assert(audio_caption(&a, caption, sizeof caption, 1.5f) && !strcmp(caption, "\x01 Hit"));
    a.last_age = 2;
    assert(!audio_caption(&a, caption, sizeof caption, 1.5f));
    assert(!strcmp(sfx_name(SFX_PICKUP), "Pickup") && !strcmp(sfx_name((SfxId)99), ""));
    /* Crash reports carry the signal, version, world and seed. */
    const char *report = "/tmp/wildlands_crash_test.txt";
    remove(report);
    assert(crash_write_report(report, "SIGSEGV", "0.4.0", "My World", 42));
    char *text = slurp(report);
    assert(text && strstr(text, "signal: SIGSEGV") && strstr(text, "version: 0.4.0") && strstr(text, "world: My World") &&
           strstr(text, "seed: 42"));
    assert(!crash_write_report("/nonexistent/dir/report.txt", "SIGSEGV", "0", NULL, 0));
    assert(crash_write_report(report, "SIGABRT", "0.4.0", NULL, 0) && strstr(slurp(report), "world: (none)"));
    remove(report);
    puts("Localisation and accessibility tests passed");
    return 0;
}
