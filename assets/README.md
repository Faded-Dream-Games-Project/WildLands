# Wildlands runtime assets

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
└── textures/
    ├── blocks/      16x16 PNG tiles, packed into a 4x4 atlas at startup
    ├── entities/    32x16 PNG critter textures
    └── ui/          icon.png (64x64 window icon, optional)
```

### `textures/blocks/` (16x16 PNG)

The game loads each file by name and builds the texture atlas in memory at
startup (tile order below, 4 columns x 4 rows). All files must exist.

| Atlas slot | File | Used by |
| --- | --- | --- |
| 0 | `grass_top.png` | Grass (top) |
| 1 | `grass_side.png` | Grass (sides) |
| 2 | `dirt.png` | Dirt, grass bottom |
| 3 | `stone.png` | Stone |
| 4 | `cobblestone.png` | Cobblestone |
| 5 | `sand.png` | Sand |
| 6 | `log_side.png` | Log (sides) |
| 7 | `log_top.png` | Log (top/bottom) |
| 8 | `leaves.png` | Leaves |
| 9 | `planks.png` | Planks |
| 10 | `snow.png` | Snow |
| 11 | `stone_bricks.png` | Stone Bricks |
| 12 | `gravel.png` | Gravel |
| 13 | `bedrock.png` | Bedrock |
| 14 | `water.png` | Water (semi-transparent alpha is supported) |
| 15 | *(unused)* | reserved |

Tiles are sampled with nearest-neighbour filtering for crisp pixel art. Images
with a different size are resized to 16x16 at load time.

### `textures/entities/` (32x16 PNG)

Each critter texture is a horizontal pair of 16x16 tiles:

- **Left half (x 0-15):** body / skin texture, applied to every face of the body
  and to the non-front faces of the head.
- **Right half (x 16-31):** face texture, applied to the front of the head.

Files: `critter_white.png`, `critter_pink.png`.

### `textures/ui/`

- `icon.png` - window icon (64x64 RGBA PNG). Optional; skipped if missing.

## Regenerating the default art

The shipped textures are original procedural pixel art produced by
`tools/gen_assets.py` using only the Python standard library:

```sh
python3 tools/gen_assets.py
```

The script is a development utility only; building or running the game never
runs it and never embeds its output.
