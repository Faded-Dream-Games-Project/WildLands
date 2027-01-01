# WildLands runtime assets

Everything in this folder is **loaded from disk at runtime**. Nothing here is
compiled into `wildlands`. When the game starts it resolves the folder of its own
executable and looks for `assets/` right next to it:

```
build/bin/
├── wildlands
└── assets/      <-- this folder (copied by `make`)
```

`make` copies `assets/` to `build/bin/assets/` whenever these files change. You
can edit or replace any file here and rebuild, or edit `build/bin/assets/`
directly while testing. Set `WILDLANDS_ASSETS=/path/to/assets` to load a custom
folder during development.

## Folder layout

```
assets/
├── models/
│   ├── blocks/     data files for block models (optional overrides)
│   └── rigs/       animated glTF binary models: critters and the first-person hand
├── shaders/         GLSL 330 sky, voxel and post-processing shaders
└── textures/
    ├── blocks/      239 16x16 PNG tiles, packed into a 16x16 atlas at startup
    ├── items/       82 16x16 PNG icons, packed into a 10x9 atlas at startup
    ├── entities/    32x16 PNG critter textures and 32x32 distance cards
    └── ui/          icon.png (64x64 window icon, optional)
```

### `textures/blocks/` (16x16 PNG)

The game loads each file by name and builds the block atlas in memory at
startup. The 16 by 16 atlas uses 239 slots. The original 104 slots are
listed below. [The workshop tile list](../src/workshop_tiles.def) gives the
remaining slots in load order. All 239 files are required.

| Atlas slot | File | Used by |
| --- | --- | --- |
| 0 | `grass_top.png` | Grass |
| 1 | `grass_side.png` | Grass |
| 2 | `dirt.png` | Grass, Dirt |
| 3 | `stone.png` | Stone |
| 4 | `cobblestone.png` | Cobblestone |
| 5 | `sand.png` | Sand |
| 6 | `log_side.png` | Log |
| 7 | `log_top.png` | Log |
| 8 | `leaves.png` | Leaves |
| 9 | `planks.png` | Planks |
| 10 | `snow.png` | Snow |
| 11 | `stone_bricks.png` | Stone Bricks |
| 12 | `gravel.png` | Gravel |
| 13 | `bedrock.png` | Bedrock |
| 14 | `water.png` | Water |
| 15 | `granite.png` | Granite |
| 16 | `sandstone.png` | Sandstone |
| 17 | `cactus_side.png` | Cactus |
| 18 | `cactus_top.png` | Cactus |
| 19 | `coal_ore.png` | Coal Ore |
| 20 | `iron_ore.png` | Iron Ore |
| 21 | `gold_ore.png` | Gold Ore |
| 22 | `gem_ore.png` | Gemstone Ore |
| 23 | `birch_log_side.png` | Birch Log |
| 24 | `birch_log_top.png` | Birch Log |
| 25 | `birch_leaves.png` | Birch Leaves |
| 26 | `red_sand.png` | Red Sand |
| 27 | `terracotta.png` | Terracotta |
| 28 | `mud.png` | Mud |
| 29 | `clay.png` | Clay |
| 30 | `moss.png` | Moss |
| 31 | `flower.png` | Flower |
| 32 | `tall_grass.png` | Tall Grass |
| 33 | `reed.png` | Reed |
| 34 | `copper_ore.png` | Copper Ore |
| 35 | `ember_ore.png` | Ember Ore |
| 36 | `torch.png` | Torch |
| 37 | `mossy_cobblestone.png` | Mossy Cobblestone |
| 38 | `cracked_stone_bricks.png` | Cracked Stone Bricks |
| 39 | `chiseled_stone_bricks.png` | Chiseled Stone Bricks |
| 40 | `bricks.png` | Bricks |
| 41 | `glass.png` | Glass |
| 42 | `spruce_log_side.png` | Spruce Log |
| 43 | `spruce_log_top.png` | Spruce Log |
| 44 | `spruce_leaves.png` | Spruce Leaves |
| 45 | `spruce_planks.png` | Spruce Planks |
| 46 | `jungle_log_side.png` | Jungle Log |
| 47 | `jungle_log_top.png` | Jungle Log |
| 48 | `jungle_leaves.png` | Jungle Leaves |
| 49 | `jungle_planks.png` | Jungle Planks |
| 50 | `acacia_log_side.png` | Acacia Log |
| 51 | `acacia_log_top.png` | Acacia Log |
| 52 | `acacia_leaves.png` | Acacia Leaves |
| 53 | `acacia_planks.png` | Acacia Planks |
| 54 | `birch_planks.png` | Birch Planks |
| 55 | `tin_ore.png` | Tin Ore |
| 56 | `silver_ore.png` | Silver Ore |
| 57 | `azurite_ore.png` | Azurite Ore |
| 58 | `verdite_ore.png` | Verdite Ore |
| 59 | `starstone_ore.png` | Starstone Ore |
| 60 | `dead_bush.png` | Dead Bush |
| 61 | `fern.png` | Fern |
| 62 | `red_mushroom.png` | Red Mushroom |
| 63 | `brown_mushroom.png` | Brown Mushroom |
| 64 | `yellow_flower.png` | Yellow Flower |
| 65 | `blue_flower.png` | Blue Flower |
| 66 | `crafting_table_top.png` | Crafting Table |
| 67 | `crafting_table_side.png` | Crafting Table |
| 68 | `crafting_table_front.png` | Crafting Table |
| 69 | `wool.png` | Wool |
| 70 | `lava.png` | Lava |
| 71 | `basalt.png` | Basalt |
| 72 | `obsidian.png` | Obsidian |
| 73 | `ice.png` | Ice |
| 74 | `quartz.png` | Quartz |
| 75 | `platinum_ore.png` | Platinum Ore |
| 76 | `voltaic_ore.png` | Voltaic Ore |
| 77 | `voidsteel_ore.png` | Voidsteel Ore |
| 78 | `amethyst.png` | Amethyst |
| 79 | `salt.png` | Salt |
| 80 | `silt.png` | Silt |
| 81 | `bone.png` | Fossil Bone |
| 82 | `dripstone.png` | Dripstone |
| 83 | `mushroom_cap.png` | Mushroom Cap |
| 84 | `autumn_leaves.png` | Autumn Leaves |
| 85 | `blossom.png` | Cherry Blossom |
| 86 | `dark_leaves.png` | Dark Leaves |
| 87 | `fruit_leaves.png` | Fruit Leaves |
| 88 | `sky_leaves.png` | Nimbus Leaves |
| 89 | `echo_branch.png` | Echo Branch |
| 90 | `ash.png` | Ash |
| 91 | `rift.png` | Rift |
| 92 | `lantern.png` | Lantern |
| 93 | `bookshelf.png` | Bookshelf |
| 94 | `sunflower.png` | Sunflower |
| 95 | `kelp.png` | Kelp |
| 96 | `coral.png` | Coral |
| 97 | `lily.png` | Lily Pad |
| 98 | `berry.png` | Berry Bush |
| 99 | `vine.png` | Vines |
| 100 | `bamboo.png` | Bamboo |
| 101 | `spore.png` | Spore Bloom |
| 102 | `sky_bell.png` | Sky Bell |
| 103 | `wheat.png` | Wheat |

The voxel shader reads one layer per tile from a texture array. It can also
sample the atlas directly. Keep the shader files with the textures when
copying or overriding the assets directory.

Tiles are sampled with nearest-neighbour filtering for crisp pixel art. Images
with a different size are resized to 16x16 at load time. Flora and torch tiles
use a transparent background (RGBA alpha 0); they are rendered as alpha-cutout
cross models, so their transparent pixels are discarded instead of becoming
solid cube faces.

### `textures/items/` (16x16 PNG)

Non-block items use a 10 by 9 atlas with 82 icons. The first 12 are
listed below. [The workshop icon list](../src/workshop_icons.def) defines
the additional files. Equipment tiers and dyes use colour tints. Block
icons use the model boxes, top and side tiles of the placed blocks.

| Icon slot | File | Item |
| --- | --- | --- |
| 1 | `stick.png` | Stick |
| 2 | `coal.png` | Coal |
| 3 | `copper_ingot.png` | Copper Ingot |
| 4 | `iron_ingot.png` | Iron Ingot |
| 5 | `gold_ingot.png` | Gold Ingot |
| 6 | `tin_ingot.png` | Tin Ingot |
| 7 | `silver_ingot.png` | Silver Ingot |
| 8 | `azurite.png` | Azurite |
| 9 | `verdite_shard.png` | Verdite Shard |
| 10 | `starstone_shard.png` | Starstone Shard |
| 11 | `ember_shard.png` | Ember Shard |
| 12 | `plant_fiber.png` | Plant Fiber |

### `textures/entities/` (32x16 PNG)

Each critter texture is a horizontal pair of 16x16 tiles:

- **Left half (x 0-15):** body / skin texture, applied to every face of the body
  and to the non-front faces of the head.
- **Right half (x 16-31):** face texture, applied to the front of the head.

Files: `critter_white.png`, `critter_pink.png`.

### `models/rigs/` (glTF binary)

Animated placeholder models with a skeleton and named animations, loaded at
runtime: `critter_white.glb`, `critter_pink.glb` and `hand.glb`. The drop-in
format (units, orientation, joint names, animation names, export settings)
is documented in [`models/rigs/README.md`](models/rigs/README.md). The game
falls back to the older box meshes for critters when these files are missing.

### `textures/entities/`

Besides the 32x16 critter textures this folder holds the distance cards
`critter_white_card.png` and `critter_pink_card.png`: flat sprites drawn
instead of the animated model when a creature is more than 44 blocks away.

### `textures/ui/`

- `icon.png` - window icon (64x64 RGBA PNG). Optional; skipped if missing.

## Regenerating the default art

The shipped textures are original procedural pixel art produced by
`tools/gen_assets.py` and `tools/gen_workshop.py` with the Python standard
library; `tools/gen_models.py` writes the placeholder glTF rigs and their
distance cards. To regenerate everything, run

```sh
make regen-assets
```

Regeneration writes 239 block tiles, 82 item icons, the critter and UI
images and two workshop lists under `src/`. A normal build copies the
shipped assets and requires no Python installation.
