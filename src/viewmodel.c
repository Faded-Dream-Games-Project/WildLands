#include "viewmodel.h"
#include "mods.h"

#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "blocks.h"
#include "raymath.h"
#include "rlgl.h"

static const RigStateDef HAND_STATES[] = {
    { "idle", true, 1, -1, .15f },  /* VHS_IDLE */
    { "swing", false, 1, VHS_IDLE, .05f },
    { "place", false, 1, VHS_IDLE, .05f },
    { "eat", true, 1, -1, .1f },
    { "equip", false, 1, VHS_IDLE, .1f },
    { NULL, false, 1, -1, 0 },
};

void viewmodel_init(ViewModel *vm, const char *assets_root) {
    memset(vm, 0, sizeof *vm);
    vm->pending = -1;
    char path[1200];
    snprintf(path, sizeof path, "%s", mods_asset_under(assets_root, "models/rigs/hand.glb"));
    vm->loaded = rig_load(&vm->rig, path, HAND_STATES);
    rig_player_init(&vm->player, VHS_IDLE);
}

void viewmodel_unload(ViewModel *vm) {
    if (vm->loaded) rig_unload(&vm->rig);
    if (vm->block_ready) {
        UnloadMesh(vm->block_mesh);
        UnloadMaterial(vm->block_material);
    }
    memset(vm, 0, sizeof *vm);
    vm->pending = -1;
}

void viewmodel_reset(ViewModel *vm) {
    vm->shown = false;
    vm->held = ITEM_NONE;
    vm->pending = -1;
    rig_player_init(&vm->player, VHS_IDLE);
}

void viewmodel_request(ViewModel *vm, int state) {
    vm->pending = state;
}

/* Face corners (CCW from outside) and normals of a unit cube centred on the
 * origin; every face maps the whole tile. */
static const float CUBE_FACES[6][4][3] = {
    { { .5f, -.5f, .5f }, { .5f, -.5f, -.5f }, { .5f, .5f, -.5f }, { .5f, .5f, .5f } },
    { { -.5f, -.5f, -.5f }, { -.5f, -.5f, .5f }, { -.5f, .5f, .5f }, { -.5f, .5f, -.5f } },
    { { -.5f, .5f, .5f }, { .5f, .5f, .5f }, { .5f, .5f, -.5f }, { -.5f, .5f, -.5f } },
    { { -.5f, -.5f, -.5f }, { .5f, -.5f, -.5f }, { .5f, -.5f, .5f }, { -.5f, -.5f, .5f } },
    { { .5f, -.5f, -.5f }, { -.5f, -.5f, -.5f }, { -.5f, .5f, -.5f }, { .5f, .5f, -.5f } },
    { { -.5f, -.5f, .5f }, { .5f, -.5f, .5f }, { .5f, .5f, .5f }, { -.5f, .5f, .5f } },
};
static const float CUBE_NORMALS[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, -1 }, { 0, 0, 1 } };
static const float CUBE_UV[4][2] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } };

/* Builds (once) and textures the held-block cube for an atlas tile. */
static void prepare_block_cube(ViewModel *vm, const Texture2D *atlas, int tile) {
    if (!vm->block_ready) {
        Mesh *m = &vm->block_mesh;
        memset(m, 0, sizeof *m);
        m->vertexCount = 24;
        m->triangleCount = 12;
        m->vertices = RL_MALLOC(24 * 3 * sizeof(float));
        m->normals = RL_MALLOC(24 * 3 * sizeof(float));
        m->texcoords = RL_MALLOC(24 * 2 * sizeof(float));
        m->indices = RL_MALLOC(36 * sizeof(unsigned short));
        for (int f = 0; f < 6; f++) {
            for (int k = 0; k < 4; k++) {
                int v = f * 4 + k;
                for (int c = 0; c < 3; c++) {
                    m->vertices[v * 3 + c] = CUBE_FACES[f][k][c];
                    m->normals[v * 3 + c] = CUBE_NORMALS[f][c];
                }
            }
            int b = f * 4, i = f * 6;
            unsigned short idx[6] = { b, b + 1, b + 2, b, b + 2, b + 3 };
            memcpy(m->indices + i, idx, sizeof idx);
        }
        UploadMesh(m, false);
        vm->block_material = LoadMaterialDefault();
        vm->block_material.maps[MATERIAL_MAP_DIFFUSE].texture = *atlas;
        vm->block_ready = true;
        vm->block_tile = -1;
    }
    if (vm->block_tile == tile) return;
    Mesh *m = &vm->block_mesh;
    float tw = (float)atlas->width / ATLAS_COLS, th = (float)atlas->height / ATLAS_ROWS;
    Rectangle r = { (float)(tile % ATLAS_COLS) * tw, (float)(tile / ATLAS_COLS) * th, tw, th };
    for (int v = 0; v < 24; v++) {
        m->texcoords[v * 2] = r.x + CUBE_UV[v % 4][0] * r.width;
        m->texcoords[v * 2 + 1] = r.y + CUBE_UV[v % 4][1] * r.height;
    }
    UpdateMeshBuffer(*m, SHADER_LOC_VERTEX_TEXCOORD01, m->texcoords, 24 * 2 * sizeof(float), 0);
    vm->block_tile = tile;
}

static void draw_held(ViewModel *vm, Camera3D camera, const Texture2D *block_atlas, const Texture2D *item_atlas,
                      ItemId held, Matrix view) {
    if (held == ITEM_NONE || (!block_atlas && !item_atlas)) return;
    Vector3 local;
    Quaternion rot;
    if (!rig_attachment(&vm->rig, "attach_hand", &local, &rot)) local = (Vector3){ .34f, -.1f, -.75f };
    /* Offset a little past the hand along the view so it reads as held. */
    local.y += .02f;
    Vector3 pos = Vector3Transform(local, view);
    if (item_is_block(held) && block_atlas && block_atlas->id) {
        prepare_block_cube(vm, block_atlas, block_face_tile((int)item_block(held), FACE_PZ));
        Matrix t = MatrixMultiply(MatrixTranslate(pos.x, pos.y, pos.z), MatrixRotateY(.6f));
        DrawMesh(vm->block_mesh, vm->block_material, MatrixMultiply(t, MatrixScale(.13f, .13f, .13f)));
    } else if (item_atlas && item_atlas->id) {
        int icon = item_icon(held);
        if (icon <= 0) return;
        float tw = (float)item_atlas->width / ITEM_ATLAS_COLS, th = (float)item_atlas->height / ITEM_ATLAS_ROWS;
        Rectangle src = { (float)((icon - 1) % ITEM_ATLAS_COLS) * tw, (float)((icon - 1) / ITEM_ATLAS_COLS) * th, tw, th };
        DrawBillboardRec(camera, *item_atlas, src, pos, (Vector2){ .22f, .22f }, WHITE);
    }
}

void viewmodel_draw(ViewModel *vm, Camera3D camera, const Texture2D *block_atlas, const Texture2D *item_atlas,
                    ItemId held, bool eating, float dt) {
    if (!vm->loaded) return;
    /* State changes: eating loops, a new item is raised, then one-shots. */
    if (eating)
        rig_player_set(&vm->player, &vm->rig, VHS_EAT);
    else if (vm->player.state == VHS_EAT)
        rig_player_set(&vm->player, &vm->rig, VHS_IDLE);
    if (held != vm->held && vm->shown)
        rig_player_set(&vm->player, &vm->rig, VHS_EQUIP);
    vm->held = held;
    vm->shown = true;
    if (vm->pending >= 0) {
        rig_player_set(&vm->player, &vm->rig, vm->pending);
        vm->pending = -1;
    }
    rig_player_update(&vm->player, &vm->rig, dt, 0);
    rig_apply(&vm->rig, &vm->player);

    /* The hand lives in camera space; draw it last without depth testing so
     * nearby blocks never cut it away. */
    Matrix view = MatrixInvert(GetCameraMatrix(camera));
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    Model model = vm->rig.model;
    for (int i = 0; i < model.meshCount; i++) DrawMesh(model.meshes[i], model.materials[model.meshMaterial[i]], view);
    draw_held(vm, camera, block_atlas, item_atlas, held, view);
    rlDrawRenderBatchActive();
    rlEnableDepthTest();
}
