#ifndef WILDLANDS_I18N_H
#define WILDLANDS_I18N_H

#include <stdbool.h>
#include <stddef.h>

/*
 * Localisation: language files under assets/lang/<name>.txt hold
 * `English text = translation` lines (UTF-8). Texts without a translation
 * fall back to the English key itself, so a partial file is fine. Loaded at
 * runtime; nothing is compiled in.
 */

#define I18N_MAX 16
#define I18N_ENTRIES 512

/* Scans <root>/lang for *.txt files (sorted). Returns how many there are. */
int i18n_scan(const char *root);
/* Names of the found files without extension, in order. */
const char *i18n_name(int index);
/* Loads the file number `index` (0 = the first, normally English). */
bool i18n_load(int index);
/* How many translations the current file holds. */
int i18n_count(void);
/* The translation of `text`, or `text` itself. */
const char *i18n_text(const char *text);
#define T(text) i18n_text(text)

#endif
