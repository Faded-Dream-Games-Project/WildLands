#include "crash.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static char report_path[1500];
static char world_name[64];
static uint32_t world_seed;
static const char *game_version = "";

bool crash_write_report(const char *path, const char *signal, const char *version, const char *world, uint32_t seed) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    char when[32] = "unknown time";
    if (tm) strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", tm);
    fprintf(f, "WildLands crash report\n");
    fprintf(f, "version: %s\n", version ? version : "?");
    fprintf(f, "signal: %s\n", signal ? signal : "?");
    fprintf(f, "time: %s\n", when);
    fprintf(f, "world: %s\n", world && *world ? world : "(none)");
    fprintf(f, "seed: %u\n", seed);
    fprintf(f, "mods: none (no mod loader yet)\n");
    fclose(f);
    return true;
}

static void handler(int sig) {
#ifdef SIGBUS
    #define CRASH_SIGBUS_NAME(sig) ((sig) == SIGBUS ? "SIGBUS" : "unknown")
#else
    #define CRASH_SIGBUS_NAME(sig) "unknown" /* MinGW's signal.h has no SIGBUS */
#endif
    const char *name = sig == SIGSEGV ? "SIGSEGV" : sig == SIGABRT ? "SIGABRT" : sig == SIGFPE ? "SIGFPE"
                    : sig == SIGILL  ? "SIGILL"  : CRASH_SIGBUS_NAME(sig);
    if (report_path[0]) crash_write_report(report_path, name, game_version, world_name, world_seed);
    signal(sig, SIG_DFL);
    raise(sig);
}

void crash_describe(const char *world, uint32_t seed) {
    snprintf(world_name, sizeof world_name, "%.63s", world ? world : "");
    world_seed = seed;
}

void crash_install(const char *path, const char *version) {
    /* Under a sanitizer (or a debugger), keep the tool's own handler: it
     * prints a full stack trace where the report file cannot. */
    if (getenv("WILDLANDS_NO_CRASH_HANDLER")) return;
    snprintf(report_path, sizeof report_path, "%.1490s", path ? path : "");
    game_version = version ? version : "";
    const int signals[] = { SIGSEGV, SIGABRT, SIGFPE, SIGILL
#ifdef SIGBUS
                            , SIGBUS
#endif
    };
    for (size_t i = 0; i < sizeof signals / sizeof *signals; i++) signal(signals[i], handler);
}
