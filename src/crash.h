#ifndef WILDLANDS_CRASH_H
#define WILDLANDS_CRASH_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Crash reports: fatal signals are caught once, a report (time, signal,
 * version, world name and seed) is written next to the saves, and the
 * signal is re-raised with the default handler.
 */

/* Writes a report for `signal` to `path`. Returns true when the file was
 * written. Pure writer: used by the handler and by tests. */
bool crash_write_report(const char *path, const char *signal, const char *version, const char *world, uint32_t seed);
/* Installs the handlers; later arguments describe the current world. */
void crash_install(const char *path, const char *version);
void crash_describe(const char *world, uint32_t seed);
#endif
