#ifndef WILDLANDS_VIEWMODEL_H
#define WILDLANDS_VIEWMODEL_H

#include <stdbool.h>

#include "items.h"
#include "raylib.h"
#include "rig.h"

/*
 * First-person hand: a rigged arm (assets/models/rigs/hand.glb) drawn in
 * front of the camera with the selected item held at its "attach_hand"
 * bone. Swings, placements, eating and equipping are animations of the
 * same rig; the item itself is drawn as a block cube or an icon billboard.
 */

typedef enum ViewHandState {
    VHS_IDLE = 0,
    VHS_SWING,  /* melee swing or a block breaking blow */
    VHS_PLACE,  /* placing a block or using a machine */
    VHS_EAT,    /* loops while a meal is in progress */
    VHS_EQUIP   /* a new item is raised into view */
} ViewHandState;

typedef struct ViewModel {
    Rig rig;
    RigPlayer player;
    Mesh block_mesh;        /* unit cube whose texture coordinates follow the held block */
    Material block_material;
    bool block_ready;       /* mesh uploaded */
    int block_tile;         /* atlas tile currently on the cube, or -1 */
    bool loaded;
    ItemId held;    /* item shown on the last frame (ITEM_NONE: nothing) */
    bool shown;     /* false until the first frame, so the first item is not "equipped" */
    int pending;    /* ViewHandState requested by the game, or -1 */
} ViewModel;

/* Loads the hand rig from the assets folder. Missing file: nothing is drawn. */
void viewmodel_init(ViewModel *vm, const char *assets_root);
void viewmodel_unload(ViewModel *vm);
/* Forgets the shown item (world change) so the next item is equipped. */
void viewmodel_reset(ViewModel *vm);
/* Asks for a one-shot animation on the next frame. */
void viewmodel_request(ViewModel *vm, int state);

/* Advances the hand by dt and draws it in camera space. */
void viewmodel_draw(ViewModel *vm, Camera3D camera, const Texture2D *block_atlas, const Texture2D *item_atlas,
                    ItemId held, bool eating, float dt);

#endif
