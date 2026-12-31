#include "background_save.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

struct BackgroundSave {
    pthread_t thread;
    pthread_mutex_t lock;
    bool done;
    int result;
    char dir[1400], error[512];
    SaveData data;
};
static void *write_snapshot(void *arg) {
    BackgroundSave *job = arg;
    job->result = save_write(job->dir, &job->data, job->error, sizeof job->error);
    pthread_mutex_lock(&job->lock);
    job->done = true;
    pthread_mutex_unlock(&job->lock);
    return NULL;
}
BackgroundSave *save_begin(const char *dir, const SaveData *snapshot) {
    BackgroundSave *job = calloc(1, sizeof *job);
    if (!job) return NULL;
    if (strlen(dir) >= sizeof job->dir) {
        free(job);
        return NULL;
    }
    strcpy(job->dir, dir);
    job->data = *snapshot;
    size_t bytes = snapshot->edit_count * sizeof(BlockEdit);
    job->data.edits = bytes ? malloc(bytes) : NULL;
    if (bytes && !job->data.edits) {
        free(job);
        return NULL;
    }
    if (bytes) memcpy(job->data.edits, snapshot->edits, bytes);
    pthread_mutex_init(&job->lock, NULL);
    if (pthread_create(&job->thread, NULL, write_snapshot, job)) {
        pthread_mutex_destroy(&job->lock);
        free(job->data.edits);
        free(job);
        return NULL;
    }
    return job;
}
int save_finish(BackgroundSave **handle, bool wait, char *error, size_t size) {
    BackgroundSave *job = *handle;
    if (!job) return 0;
    pthread_mutex_lock(&job->lock);
    bool done = job->done;
    pthread_mutex_unlock(&job->lock);
    if (!wait && !done) return 0;
    pthread_join(job->thread, NULL);
    pthread_mutex_destroy(&job->lock);
    int status = job->result ? -1 : 1;
    if (status < 0 && error && size) snprintf(error, size, "%s", job->error);
    free(job->data.edits);
    free(job);
    *handle = NULL;
    return status;
}
