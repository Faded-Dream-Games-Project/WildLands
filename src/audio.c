#include "audio.h"
#include "mods.h"

#include <math.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "raymath.h"

const char *const SFX_FILES[SFX_COUNT] = { "step",   "break",  "place",   "hit",     "crit",    "defeat", "pickup",
                                           "eat",    "hurt",   "click",   "open",    "error",   "bow",    "enchant",
                                           "advance", "raid",  "roar",    "splash",  "door" };
const char *const MUSIC_FILES[MUSIC_COUNT] = { "music_day", "music_night", "music_boss" };

static float jitter(Audio *a) {
    a->rng = a->rng * 1103515245u + 12345u;
    return 1 + ((int)(a->rng >> 16) % 13 - 6) / 100.f; /* -6% .. +6% */
}

void audio_init(Audio *a, const char *root) {
    memset(a, 0, sizeof *a);
    a->rng = 0x2545f491u;
    a->master = 1;
    a->music_volume = .5f;
    a->duck = 1;
    a->fade = 0;
    if (!root || !*root) return;
    InitAudioDevice();
    a->ready = IsAudioDeviceReady();
    if (!a->ready) return; /* silent until a device answers: nothing to load into */
    for (int i = 0; i < SFX_COUNT; i++) {
        char path[1400];
        snprintf(path, sizeof path, "%s", mods_asset_under(root, "audio/%s.wav", SFX_FILES[i]));
        if (!FileExists(path)) continue;
        a->sfx[i] = LoadSound(path);
        a->loaded[i] = a->sfx[i].frameCount > 0;
    }
    /* Material variants are optional: the plain sound plays without them. */
    for (int i = 0; i < SFX_COUNT; i++)
        for (int m = 0; m < MAT_COUNT; m++) {
            char path[1400];
            snprintf(path, sizeof path, "%s", mods_asset_under(root, "audio/%s_%s.wav", SFX_FILES[i],
                                                                block_material_name((BlockMaterial)m)));
            if (!FileExists(path)) continue;
            a->vsfx[i][m] = LoadSound(path);
            a->vloaded[i][m] = a->vsfx[i][m].frameCount > 0;
        }
    for (int i = 0; i < MUSIC_COUNT; i++) {
        char path[1400];
        snprintf(path, sizeof path, "%s", mods_asset_under(root, "audio/%s.wav", MUSIC_FILES[i]));
        if (!FileExists(path)) continue;
        a->music[i] = LoadMusicStream(path);
        a->music_loaded[i] = a->music[i].frameCount > 0;
        if (a->music_loaded[i]) {
            a->music[i].looping = true;
            PlayMusicStream(a->music[i]);
            SetMusicVolume(a->music[i], 0);
        }
    }
}

void audio_shutdown(Audio *a) {
    for (int i = 0; i < SFX_COUNT; i++) {
        if (a->loaded[i]) UnloadSound(a->sfx[i]);
        for (int m = 0; m < MAT_COUNT; m++)
            if (a->vloaded[i][m]) UnloadSound(a->vsfx[i][m]);
    }
    for (int i = 0; i < MUSIC_COUNT; i++)
        if (a->music_loaded[i]) UnloadMusicStream(a->music[i]);
    memset(a, 0, sizeof *a);
}

void audio_set_volumes(Audio *a, float master, float music) {
    a->master = master < 0 ? 0 : master > 1 ? 1 : master;
    a->music_volume = music < 0 ? 0 : music > 1 ? 1 : music;
}

void audio_set_duck(Audio *a, bool paused) { a->duck = paused ? .35f : 1; }

const char *sfx_name(SfxId id) {
    static char text[32];
    if ((int)id < 0 || id >= SFX_COUNT) return "";
    /* "step" -> "Step", "music" names are not used here */
    snprintf(text, sizeof text, "%s", SFX_FILES[id]);
    text[0] = (char)toupper((unsigned char)text[0]);
    return text;
}

bool audio_caption(const Audio *a, char *buf, size_t size, float within) {
    if (!a || a->last_age > within || a->last < 0 || a->last >= SFX_COUNT) return false;
    if (a->last_side < -.35f) snprintf(buf, size, "\x01 %s (left)", sfx_name(a->last));
    else if (a->last_side > .35f) snprintf(buf, size, "\x01 %s (right)", sfx_name(a->last));
    else snprintf(buf, size, "\x01 %s", sfx_name(a->last));
    return true;
}

/* One playback path for every public play function: counts the request,
 * picks a material variant when asked to, applies distance, panning, pitch
 * jitter and the ducked master volume, then plays. */
static void play_sfx(Audio *a, SfxId id, float volume, BlockId block, bool by_material, Vector3 d,
                     float listener_right_x, bool spatial) {
    if ((int)id < 0 || id >= SFX_COUNT) return;
    a->played[id]++;
    a->last = id;
    a->last_age = 0;
    if (spatial) {
        float distance = Vector3Length(d);
        volume *= 1 / (1 + distance / 8); /* full volume at the listener, a third at 16 blocks */
        a->last_side = distance > .01f
                           ? fmaxf(-1, fminf(1, (d.x * listener_right_x - d.z * listener_right_x) / distance))
                           : 0;
    }
    if (!a->ready || !(volume > 0)) return;
    Sound *s = NULL;
    if (by_material && a->vloaded[id][block_material(block)]) s = &a->vsfx[id][block_material(block)];
    if (!s && a->loaded[id]) s = &a->sfx[id];
    if (!s) return;
    if (spatial) {
        float distance = Vector3Length(d);
        float side = distance > .01f ? (d.x * listener_right_x + d.z * -listener_right_x) / distance : 0;
        SetSoundPan(*s, .5f + .4f * fmaxf(-1, fminf(1, side)));
    }
    SetSoundPitch(*s, jitter(a));
    SetSoundVolume(*s, volume * a->master * a->duck);
    PlaySound(*s);
}

void audio_play(Audio *a, SfxId id, float volume) {
    if (!a) return;
    play_sfx(a, id, volume, BLOCK_AIR, false, (Vector3){ 0 }, 0, false);
}

void audio_play_at(Audio *a, SfxId id, float volume, Vector3 at, Vector3 listener, float listener_right_x) {
    if (!a) return;
    play_sfx(a, id, volume, BLOCK_AIR, false, Vector3Subtract(at, listener), listener_right_x, true);
}

void audio_block(Audio *a, SfxId id, float volume, BlockId block) {
    if (!a) return;
    play_sfx(a, id, volume, block, true, (Vector3){ 0 }, 0, false);
}

void audio_block_at(Audio *a, SfxId id, float volume, BlockId block, Vector3 at, Vector3 listener,
                    float listener_right_x) {
    if (!a) return;
    play_sfx(a, id, volume, block, true, Vector3Subtract(at, listener), listener_right_x, true);
}

bool audio_uses_variant(const Audio *a, SfxId id, BlockId block) {
    return a && (int)id >= 0 && id < SFX_COUNT && a->vloaded[id][block_material(block)];
}

MusicTrack audio_track_for(bool boss, bool night, bool underground) {
    if (boss) return MUSIC_BOSS;
    if (night || underground) return MUSIC_NIGHT;
    return MUSIC_DAY;
}

void audio_update(Audio *a, float dt, MusicTrack want) {
    if (!a) return;
    a->last_age += dt;
    if (want != a->current) {
        a->fade = fmaxf(0, a->fade - dt * .5f); /* fade the old track out first */
        if (a->fade <= 0) a->current = want;
    } else if (a->fade < 1) {
        a->fade = fminf(1, a->fade + dt * .5f);
    }
    a->fade = fmaxf(0, a->fade);
    for (int i = 0; i < MUSIC_COUNT; i++) {
        if (!a->music_loaded[i]) continue;
        UpdateMusicStream(a->music[i]);
        float level = i == (int)a->current ? a->fade : 0;
        SetMusicVolume(a->music[i], level * a->music_volume * a->master * a->duck);
    }
}
