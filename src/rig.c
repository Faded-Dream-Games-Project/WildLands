#include "rig.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "raymath.h"

bool rig_load(Rig *rig, const char *path, const RigStateDef *states) {
    memset(rig, 0, sizeof *rig);
    rig->model = LoadModel(path);
    if (rig->model.meshCount <= 0) {
        UnloadModel(rig->model);
        memset(rig, 0, sizeof *rig);
        return false;
    }
    rig->anims = LoadModelAnimations(path, &rig->anim_count);
    if (!rig->anims) rig->anim_count = 0;
    for (int i = 0; i < rig->anim_count && i < RIG_MAX_CLIPS; i++) {
        RigClip *c = &rig->clips[i];
        snprintf(c->name, sizeof c->name, "%s", rig->anims[i].name);
        c->frames = rig->anims[i].keyframeCount;
        rig->clip_count = i + 1;
    }
    rig->state_count = 0;
    for (; states && states[rig->state_count].clip && rig->state_count < RIG_MAX_STATES; rig->state_count++) {
        rig->states[rig->state_count] = states[rig->state_count];
        rig->state_clip[rig->state_count] = rig_clip_index(rig, states[rig->state_count].clip);
    }
    /* A state whose clip is missing in this file plays the first clip instead,
     * so a model with fewer animations still reacts to every state. */
    for (int i = 0; i < rig->state_count; i++)
        if (rig->state_clip[i] < 0) rig->state_clip[i] = rig->clip_count > 0 ? 0 : -1;
    rig->mid_distance = 18;
    rig->far_distance = 44;
    rig->card_height = .9f;
    rig->loaded = true;
    return true;
}

void rig_set_card(Rig *rig, const char *path, float height) {
    if (!rig || !path || !FileExists(path)) return;
    rig->card = LoadTexture(path);
    SetTextureFilter(rig->card, TEXTURE_FILTER_POINT);
    rig->card_height = height;
}

void rig_unload(Rig *rig) {
    if (!rig) return;
    if (rig->anims) UnloadModelAnimations(rig->anims, rig->anim_count);
    if (rig->model.meshCount > 0) UnloadModel(rig->model);
    if (rig->card.id) UnloadTexture(rig->card);
    memset(rig, 0, sizeof *rig);
}

int rig_clip_index(const Rig *rig, const char *name) {
    if (!name) return -1;
    for (int i = 0; i < rig->clip_count; i++)
        if (!strcmp(rig->clips[i].name, name)) return i;
    return -1;
}

float rig_clip_length(const Rig *rig, int clip) {
    if (clip < 0 || clip >= rig->clip_count) return 0;
    return (float)(rig->clips[clip].frames - 1) / RIG_FRAMERATE;
}

void rig_player_init(RigPlayer *p, int state) {
    memset(p, 0, sizeof *p);
    p->state = state;
    p->clip = -1;
    p->fade_clip = -1;
}

void rig_player_set(RigPlayer *p, const Rig *rig, int state) {
    if (!rig || state < 0 || state >= rig->state_count) return;
    const RigStateDef *def = &rig->states[state];
    if (state == p->state && p->clip >= 0 && (def->loop || !p->finished)) return;
    int clip = rig->state_clip[state];
    if (clip < 0) return;
    if (p->clip >= 0 && def->fade > 0) {
        p->fade_clip = p->clip;
        p->fade_time = p->time;
        p->fade_elapsed = 0;
        p->fade_length = def->fade;
    } else {
        p->fade_clip = -1;
    }
    p->clip = clip;
    p->time = 0;
    p->finished = false;
    p->state = state;
}

void rig_player_update(RigPlayer *p, const Rig *rig, float dt, float min_step) {
    if (p->clip < 0 || p->state >= rig->state_count) return;
    if (min_step > 0) {
        p->carry += dt;
        if (p->carry < min_step) return;
        dt = p->carry;
        p->carry = 0;
    }
    const RigStateDef *def = &rig->states[p->state];
    float length = rig_clip_length(rig, p->clip);
    p->time += dt * def->speed;
    if (length > 0) {
        if (def->loop)
            p->time = fmodf(p->time, length);
        else if (p->time >= length) {
            p->time = length;
            p->finished = true;
        }
    }
    if (p->fade_clip >= 0) {
        p->fade_time += dt;
        p->fade_elapsed += dt;
        if (p->fade_elapsed >= p->fade_length) p->fade_clip = -1;
    }
    if (p->finished && def->next >= 0 && def->next != p->state) {
        int next = def->next;
        p->state = -1; /* force the transition even if the next state loops */
        rig_player_set(p, rig, next);
    }
}

void rig_apply(const Rig *rig, const RigPlayer *p) {
    if (!rig->loaded || p->clip < 0 || p->clip >= rig->anim_count) return;
    if (p->fade_clip >= 0 && p->fade_clip < rig->anim_count && p->fade_length > 0) {
        float k = p->fade_elapsed / p->fade_length;
        k = k < 0 ? 0 : k > 1 ? 1 : k;
        UpdateModelAnimationEx(rig->model, rig->anims[p->fade_clip], p->fade_time * RIG_FRAMERATE, rig->anims[p->clip],
                               p->time * RIG_FRAMERATE, k);
    } else {
        UpdateModelAnimation(rig->model, rig->anims[p->clip], p->time * RIG_FRAMERATE);
    }
}

RigLod rig_lod(const Rig *rig, float distance) {
    if (rig->card.id && distance > rig->far_distance) return RIG_FAR;
    return distance > rig->mid_distance ? RIG_MID : RIG_NEAR;
}

void rig_draw(const Rig *rig, const RigPlayer *p, Camera3D camera, Vector3 pos, float yaw, float scale, Color tint) {
    if (!rig->loaded) return;
    float distance = Vector3Distance(camera.position, pos);
    if (rig_lod(rig, distance) == RIG_FAR) {
        Vector3 center = { pos.x, pos.y + rig->card_height * .5f, pos.z };
        Rectangle src = { 0, 0, (float)rig->card.width, (float)rig->card.height };
        float width = rig->card_height * (float)rig->card.width / (float)rig->card.height;
        DrawBillboardRec(camera, rig->card, src, center, (Vector2){ width, rig->card_height }, tint);
        return;
    }
    rig_apply(rig, p);
    Matrix transform = MatrixMultiply(MatrixTranslate(pos.x, pos.y, pos.z),
                                      MatrixMultiply(MatrixRotateY(yaw), MatrixScale(scale, scale, scale)));
    Model model = rig->model;
    for (int i = 0; i < model.meshCount; i++) {
        Material mat = model.materials[model.meshMaterial[i]];
        Color diffuse = mat.maps[MATERIAL_MAP_DIFFUSE].color;
        mat.maps[MATERIAL_MAP_DIFFUSE].color = (Color){ (unsigned char)(diffuse.r * tint.r / 255),
                                                        (unsigned char)(diffuse.g * tint.g / 255),
                                                        (unsigned char)(diffuse.b * tint.b / 255), diffuse.a };
        DrawMesh(model.meshes[i], mat, transform);
        model.materials[model.meshMaterial[i]].maps[MATERIAL_MAP_DIFFUSE].color = diffuse;
    }
}

bool rig_attachment(const Rig *rig, const char *bone, Vector3 *pos, Quaternion *rot) {
    if (!rig->loaded || !rig->model.skeleton.bones || !rig->model.currentPose) return false;
    int index = -1;
    for (unsigned i = 0; i < rig->model.skeleton.boneCount; i++)
        if (!strcmp(rig->model.skeleton.bones[i].name, bone)) {
            index = (int)i;
            break;
        }
    if (index < 0) return false;
    /* raylib keeps currentPose in model space (parent transforms applied). */
    const Transform *pose = &rig->model.currentPose[index];
    *pos = pose->translation;
    if (rot) *rot = pose->rotation;
    return true;
}
