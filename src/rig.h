#ifndef WILDLANDS_RIG_H
#define WILDLANDS_RIG_H

#include <stdbool.h>

#include "raylib.h"

/*
 * Rigged models: glTF binary (.glb) files with a skeleton and named
 * animations, loaded at runtime through raylib. A Rig is the shared asset
 * (mesh, skeleton, animation clips, the game's state table and the distance
 * impostor); a RigPlayer is the per-entity playback state. See
 * assets/models/rigs/README.md for the drop-in format.
 */

#define RIG_MAX_CLIPS 16
#define RIG_MAX_STATES 12
#define RIG_FRAMERATE 60.0f /* raylib resamples glTF animations at 60 Hz */

/* How a model is drawn at a given distance. */
typedef enum RigLod { RIG_NEAR = 0, RIG_MID, RIG_FAR } RigLod;

/* One named animation of the model file. */
typedef struct RigClip {
    char name[32];
    int frames;   /* resampled key frames (length in seconds = (frames - 1) / 60) */
} RigClip;

/* State table entry: which clip plays in a state and what follows it. The
 * table belongs to the game; rigs resolve clip names when they load. */
typedef struct RigStateDef {
    const char *clip; /* animation name; NULL ends the table */
    bool loop;        /* looping clips restart; others hold their last frame */
    float speed;      /* playback multiplier (1 = as authored) */
    int next;         /* state entered when a non-looping clip ends, or -1 to stay */
    float fade;       /* cross-fade seconds when entering this state */
} RigStateDef;

typedef struct Rig {
    Model model;
    ModelAnimation *anims;
    int anim_count;
    RigClip clips[RIG_MAX_CLIPS];
    int clip_count;
    RigStateDef states[RIG_MAX_STATES]; /* copied from the game's table */
    int state_clip[RIG_MAX_STATES];      /* clip index per state, -1 when missing */
    int state_count;
    Texture2D card;       /* impostor sprite for RIG_FAR (id 0: none) */
    float card_height;    /* world height of the card in blocks */
    float mid_distance;   /* beyond this the pose is refreshed at a lower rate */
    float far_distance;   /* beyond this the card is drawn instead of the model */
    bool loaded;
} Rig;

/* Per-entity playback state. */
typedef struct RigPlayer {
    int state;
    int clip;       /* clip currently playing */
    float time;     /* playback position in seconds */
    int fade_clip;      /* clip fading out, or -1 */
    float fade_time;    /* playback position of the fading clip */
    float fade_elapsed; /* seconds of the cross-fade so far */
    float fade_length;  /* cross-fade length in seconds */
    bool finished;  /* a non-looping clip reached its end */
    float carry;    /* leftover seconds when the pose is refreshed less often */
} RigPlayer;

/* Loads a .glb and resolves the state table. Missing clips leave their state
 * mapped to the first state's clip. Returns false when the file cannot be
 * loaded; the rig is then safe to draw (it draws nothing). */
bool rig_load(Rig *rig, const char *path, const RigStateDef *states);
/* Loads the impostor sprite for the far distance level. Optional. */
void rig_set_card(Rig *rig, const char *path, float height);
void rig_unload(Rig *rig);

int rig_clip_index(const Rig *rig, const char *name);
/* Length of a clip in seconds (0 for bad indices). */
float rig_clip_length(const Rig *rig, int clip);

void rig_player_init(RigPlayer *p, int state);
/* Enters a state with the table's cross-fade. Re-entering the current state
 * of a looping clip does nothing; re-entering a finished clip restarts it. */
void rig_player_set(RigPlayer *p, const Rig *rig, int state);
/* Advances playback by dt seconds and returns to the next state when a
 * non-looping clip ends. `min_step` of 0 refreshes the pose every call; a
 * positive value batches small frames (used beyond mid_distance). */
void rig_player_update(RigPlayer *p, const Rig *rig, float dt, float min_step);
/* Writes the player's pose (including an active cross-fade) into the model. */
void rig_apply(const Rig *rig, const RigPlayer *p);

RigLod rig_lod(const Rig *rig, float distance);
/* Draws the model at pos with yaw (radians) and the given tint, or the
 * impostor card beyond the far distance. */
void rig_draw(const Rig *rig, const RigPlayer *p, Camera3D camera, Vector3 pos, float yaw, float scale,
              Color tint);
/* Position and rotation of a named bone (e.g. "attach_hand") in the model's
 * local space, for the pose last written by rig_apply(). */
bool rig_attachment(const Rig *rig, const char *bone, Vector3 *pos, Quaternion *rot);

#endif
