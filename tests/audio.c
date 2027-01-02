/* Audio: every listed file exists and loads; without a device the module is
 * silent but still counts requests; volumes, ducking, track choice and the
 * cross-fade follow the rules. */
#include "audio.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : "assets";
    char path[1024];
    for (int i = 0; i < SFX_COUNT; i++) {
        snprintf(path, sizeof path, "%s/audio/%s.wav", root, SFX_FILES[i]);
        assert(FileExists(path));
        Wave w = LoadWave(path);
        assert(w.frameCount > 0 && w.sampleRate == 22050 && w.channels == 1 && w.sampleSize == 16);
        UnloadWave(w);
    }
    for (int i = 0; i < MUSIC_COUNT; i++) {
        snprintf(path, sizeof path, "%s/audio/%s.wav", root, MUSIC_FILES[i]);
        assert(FileExists(path));
        Wave w = LoadWave(path);
        assert(w.frameCount > 22050 * 2); /* loops are at least two seconds */
        UnloadWave(w);
    }
    /* Material variants of the block sounds: every file exists and parses. */
    for (int i = 0; i < SFX_COUNT; i++) {
        if (i != SFX_STEP && i != SFX_BREAK && i != SFX_PLACE) continue;
        for (int m = 0; m < MAT_COUNT; m++) {
            snprintf(path, sizeof path, "%s/audio/%s_%s.wav", root, SFX_FILES[i],
                     block_material_name((BlockMaterial)m));
            assert(FileExists(path));
            Wave w = LoadWave(path);
            assert(w.frameCount > 0 && w.sampleRate == 22050 && w.channels == 1 && w.sampleSize == 16);
            UnloadWave(w);
        }
    }
    /* Blocks sort into sound classes, and a variant follows the block. */
    assert(block_material(BLOCK_STONE) == MAT_STONE && block_material(BLOCK_LOG) == MAT_WOOD);
    assert(block_material(BLOCK_PLANKS) == MAT_WOOD && block_material(BLOCK_GRASS) == MAT_GRASS);
    assert(block_material(BLOCK_WOOL) == MAT_GRASS && block_material(BLOCK_SAND) == MAT_SAND);
    assert(block_material(BLOCK_GLASS) == MAT_GLASS && block_material(BLOCK_ICE) == MAT_GLASS);
    assert(block_material(BLOCK_AIR) == MAT_STONE);
    Audio sel;
    memset(&sel, 0, sizeof sel);
    sel.vloaded[SFX_BREAK][MAT_WOOD] = true;
    assert(audio_uses_variant(&sel, SFX_BREAK, BLOCK_LOG));
    assert(!audio_uses_variant(&sel, SFX_BREAK, BLOCK_STONE));
    assert(!audio_uses_variant(&sel, SFX_STEP, BLOCK_LOG));
    assert(!audio_uses_variant(NULL, SFX_BREAK, BLOCK_LOG));
    memset(&sel, 0, sizeof sel);
    audio_block(&sel, SFX_BREAK, .5f, BLOCK_STONE); /* no device: still counted */
    audio_block_at(&sel, SFX_PLACE, .5f, BLOCK_LOG, (Vector3){ 4, 0, 0 }, (Vector3){ 0 }, 1);
    audio_block(NULL, SFX_BREAK, .5f, BLOCK_STONE);
    assert(sel.played[SFX_BREAK] == 1 && sel.played[SFX_PLACE] == 1 && sel.last == SFX_PLACE);

    Audio a;
    audio_init(&a, root);
    assert(a.master == 1 && a.duck == 1 && a.current == MUSIC_DAY);
    for (int i = 0; i < SFX_COUNT; i++) {
        audio_play(&a, (SfxId)i, .8f);
        assert(a.played[i] == 1);
    }
    audio_play(&a, (SfxId)SFX_COUNT, 1);
    audio_play(&a, (SfxId)-1, 1);
    audio_play(NULL, SFX_STEP, 1);
    audio_play(&a, SFX_STEP, 0); /* silent requests still count */
    assert(a.played[SFX_STEP] == 2 && a.played[SFX_HIT] == 1);
    printf("audio device %s\n", a.ready ? "ready" : "absent (silent)");
    if (a.ready)
        for (int i = 0; i < SFX_COUNT; i++) assert(a.loaded[i]);
    audio_play_at(&a, SFX_HIT, 1, (Vector3){ 10, 0, 0 }, (Vector3){ 0, 0, 0 }, 1);
    assert(a.played[SFX_HIT] == 2);
    audio_set_volumes(&a, 2, -1);
    assert(a.master == 1 && a.music_volume == 0);
    audio_set_volumes(&a, .5f, .25f);
    assert(a.master == .5f && a.music_volume == .25f);
    audio_set_duck(&a, true);
    assert(a.duck < 1);
    audio_set_duck(&a, false);
    assert(a.duck == 1);
    assert(audio_track_for(true, false, false) == MUSIC_BOSS && audio_track_for(true, true, true) == MUSIC_BOSS);
    assert(audio_track_for(false, true, false) == MUSIC_NIGHT && audio_track_for(false, false, true) == MUSIC_NIGHT);
    assert(audio_track_for(false, false, false) == MUSIC_DAY);
    /* Switching fades the old track out (two seconds) before the new one. */
    audio_update(&a, 1, MUSIC_DAY);
    audio_update(&a, 1, MUSIC_DAY);
    assert(a.fade == 1);
    audio_update(&a, 1, MUSIC_BOSS);
    assert(a.current == MUSIC_DAY && a.fade == .5f);
    audio_update(&a, 1, MUSIC_BOSS);
    assert(a.current == MUSIC_BOSS && a.fade == 0);
    audio_update(&a, 1, MUSIC_BOSS);
    audio_update(&a, 1, MUSIC_BOSS);
    assert(a.fade == 1);
    audio_shutdown(&a);
    assert(!a.ready && a.played[0] == 0);
    puts("Audio tests passed");
    return 0;
}
