#ifndef WILDLANDS_AUDIO_H
#define WILDLANDS_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "raylib.h"

#include "blocks.h" /* BlockId and the sound material classes */

/*
 * Runtime audio: placeholder sounds and music loops loaded from
 * assets/audio at start-up (never compiled in). Sounds play with a little
 * pitch jitter, optionally placed in the world; music cross-fades between
 * the day, night and boss tracks. Without an audio device everything is a
 * silent no-op that still counts what was asked for.
 */

typedef enum SfxId {
    SFX_STEP = 0,
    SFX_BREAK,
    SFX_PLACE,
    SFX_HIT,
    SFX_CRIT,
    SFX_DEFEAT,
    SFX_PICKUP,
    SFX_EAT,
    SFX_HURT,
    SFX_CLICK,
    SFX_OPEN,
    SFX_ERROR,
    SFX_BOW,
    SFX_ENCHANT,
    SFX_ADVANCE,
    SFX_RAID,
    SFX_ROAR,
    SFX_SPLASH,
    SFX_DOOR,
    SFX_COUNT
} SfxId;

typedef enum MusicTrack { MUSIC_DAY = 0, MUSIC_NIGHT, MUSIC_BOSS, MUSIC_COUNT } MusicTrack;

typedef struct Audio {
    bool ready;              /* an audio device answered */
    Sound sfx[SFX_COUNT];
    bool loaded[SFX_COUNT];
    /* Per-material variants of step, break and place ("audio/<sfx>_<material>
     * .wav", e.g. break_wood.wav); a variant plays instead of the plain sound
     * when the block's material has one. */
    Sound vsfx[SFX_COUNT][MAT_COUNT];
    bool vloaded[SFX_COUNT][MAT_COUNT];
    Music music[MUSIC_COUNT];
    bool music_loaded[MUSIC_COUNT];
    MusicTrack current;      /* the track being faded in */
    float fade;              /* 0 = current track silent .. 1 = full */
    float duck;              /* 1 normally, lower while paused */
    float master, music_volume;
    uint32_t rng;
    int played[SFX_COUNT];   /* requests per sound (tests, captions) */
    SfxId last;              /* the most recent sound (captions) */
    float last_age;          /* seconds since it played */
    float last_side;         /* -1 left .. 1 right */
} Audio;

/* File names of the sounds and tracks, in enum order. */
extern const char *const SFX_FILES[SFX_COUNT];
extern const char *const MUSIC_FILES[MUSIC_COUNT];

/* Loads every file under <root>/audio. Safe to call without a device. */
void audio_init(Audio *a, const char *root);
void audio_shutdown(Audio *a);
void audio_set_volumes(Audio *a, float master, float music);
/* Lowers everything (pause screens). */
void audio_set_duck(Audio *a, bool paused);
/* Plays a sound at `volume` (0..1) with pitch jitter. */
void audio_play(Audio *a, SfxId id, float volume);
/* Plays a sound placed in the world: quieter with distance from the
 * listener and panned to the side it is on. */
void audio_play_at(Audio *a, SfxId id, float volume, Vector3 at, Vector3 listener, float listener_right_x);
/* The same, but the block picks a material variant when one is loaded
 * (footsteps, breaking and placing). */
void audio_block(Audio *a, SfxId id, float volume, BlockId block);
void audio_block_at(Audio *a, SfxId id, float volume, BlockId block, Vector3 at, Vector3 listener,
                    float listener_right_x);
/* True when this sound has a loaded variant for the block's material. */
bool audio_uses_variant(const Audio *a, SfxId id, BlockId block);
/* English names of the sounds, in enum order (captions). */
const char *sfx_name(SfxId id);
/* Writes "Name" or "Name (left)" for the last sound when it is younger than
 * `within` seconds. Returns false when nothing recent was played. */
bool audio_caption(const Audio *a, char *buf, size_t size, float within);
/* Chooses the music track for the situation. */
MusicTrack audio_track_for(bool boss, bool night, bool underground);
/* Switches the track (cross-fades) and advances playback. */
void audio_update(Audio *a, float dt, MusicTrack want);
#endif
