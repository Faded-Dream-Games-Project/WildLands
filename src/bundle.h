#ifndef WILDLANDS_BUNDLE_H
#define WILDLANDS_BUNDLE_H

#include "save.h"

/* Each bundle holds one complete world, including inventory and player state.
 * Export returns its ZIP basename, import returns the new save basename. */
bool bundle_export(const char *dir, const char *file, char *name, size_t cap, char *err, size_t size);
bool bundle_import(const char *dir, const char *path, char *file, size_t cap, char *err, size_t size);

#endif
