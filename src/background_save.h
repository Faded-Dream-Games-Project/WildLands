#ifndef WILDLANDS_BACKGROUND_SAVE_H
#define WILDLANDS_BACKGROUND_SAVE_H
#include "save.h"
typedef struct BackgroundSave BackgroundSave;
/* Region index is immutable and borrowed until the writer has joined. */
BackgroundSave *save_begin(const char *dir, const SaveData *snapshot);
/* 0 while running, 1 committed, -1 failed. Releases the handle on completion. */
int save_finish(BackgroundSave **handle, bool wait, char *error, size_t size);
#endif
