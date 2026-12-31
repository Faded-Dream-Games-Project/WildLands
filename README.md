# WildLands

**WildLands** is a voxel sandbox game written in pure **C99** on top of **Raylib**.
Explore procedurally generated worlds, build with textured blocks, meet wandering
creatures, and survive.

> Status: early prototype. Raylib is the current renderer/platform layer; a move
> to the in-house **Nocturne** framework and **LAN multiplayer** are planned.
> See [`roadmap.md`](roadmap.md) for the full long-term plan.

## Features (current prototype)

- **Main menu** with a live 3D procedural world backdrop: Play saved worlds,
  create a new world (name + optional seed), open Settings, read What's New,
  see Credits or quit. The pixel title uses the stencil in `assets/ui/title.txt`.
- **Guided Tips** walk through movement, collecting blocks, building, crafting
  and shelter in the first 45 seconds of play. Toggle them in Settings → Gameplay.
  Volume settings persist for the planned audio system.
- **Settings screen** (main menu and pause menu) with Video / Controls /
  Gameplay tabs: render distance, FOV, VSync, frame limit, UI scale, clouds,
  mouse sensitivity, invert Y, volumes, view bobbing, day length, autosave
  interval, debug/help toggles, gamepad enable + analog dead-zone — applied
  live and saved to `config/settings.cfg` next to the executable
- **Key rebinding**: 12 actions, click-to-rebind with conflict detection,
  persisted to `config/keys.cfg`
- **Gamepad support**: analog look and movement with a configurable
  dead-zone, buttons for jump, descend, fly and hotbar cycling
- **Saved worlds** stored in a separate `saved_worlds/` folder next to the
  executable (not inside `assets/`):
  - persistent world metadata (name, seed, created/last played, play time)
  - persistent player state (position, view direction, flying, selected hotbar
    slot, 36-slot inventory)
  - persistent block edits relative to the procedurally generated terrain,
    grouped in compressed region files that record just the changed blocks
    and their states
  - automatic save on window close, "Save World" and "Save & Quit to Title" in
    the pause menu, and a configurable autosave while playing
  - atomic writes with a two-generation backup rotation (`.bak`/`.bak2`) and
    automatic recovery of interrupted `.tmp` saves at startup
  - unique file names, delete with confirmation, inline rename, sort by
    recent/name, seed copy to the OS clipboard, a "Continue" tag on the newest
    world, and a **world thumbnail** (snapshot of your last view) in the list
- **12 biomes from climate maps** (temperature, humidity, height): plains,
  meadow, forest, jungle, swamp, savanna, desert (sandstone, cacti,
  terracotta strata), taiga (tiered spruces), snowy plains, mountains,
  beaches and oceans — with per-biome surface blocks and flora
- **Rivers** carved through the terrain and **ravines** cracking it open
- **Caves** carved by interleaved noise (tunnels + deep caverns, roofed safely
  below the surface) and **ores by depth** (coal, copper, tin, iron, silver,
  gold, gemstone/azurite, verdite, starstone, ember, plus deep granite veins)
- **Structures**: villages with torch-lit plank huts, a watchtower and a
  crafting table, scattered mossy/cracked ruins, standalone watchtowers on hills
- **Day/night cycle** with a full sky palette (dawn/noon/dusk/night), sun,
  moon with phases on an 8-day cycle, stars at night and a drifting 3D
  world-space cloud layer; configurable day length
- **Dynamic weather**: rolling clear/rain/snow states with rain streaks and
  snow flakes rendered around the player, biased by biome (deserts stay dry,
  cold biomes get snow), plus a weather readout in the HUD
- **Smooth lighting**: per-vertex ambient occlusion baked into chunk meshes;
  torches light their surroundings
- Procedurally generated chunked voxel world with a configurable seed; spawn
  selection avoids beaches, high peaks and nearby tree canopies
- Textured 3D blocks (62 types) rendered through chunk meshes with a
  runtime-built 12x12 block atlas and 4x4 item icon atlas; includes wood
  variants, stone-brick families, glass, wool, ore blocks and flora. Flora
  and torches are non-solid alpha-cutout cross models that can be targeted,
  broken and built over/replaced like other blocks
- First-person controller with walking, sprinting, jumping, swimming, flying
  and optional view bobbing
- **Items, inventory and crafting (M4 first pass)**:
  - separate item roster (blocks double as placeable items; non-block items
    such as sticks, ingots, shards, coal and plant fiber have their own icons)
  - 36-slot inventory (9 hotbar + 27 storage) with stack limits, a 2x2
    crafting grid (3x3 when a Crafting Table is within ~4.5 blocks) and 15
    starter recipes
  - inventory screen (`I`) with click to pick/place/swap, right-click to
    split/place one, shift-click transfer, craft output click and tooltips;
    closing returns held/crafting items or drops overflow
  - breaking blocks spawns dropped item entities that arc, bounce, magnet
    toward the player and are picked up into the inventory; placing consumes
    the selected stack; new worlds start with 16 planks and 4 torches
  - block breaking/placing with the selected hotbar stack and block highlight
- **HUD**: F1 toggles the help text, F3 toggles the debug overlay
  (coordinates, biome, seed, chunks, facing, time, weather), always-visible
  clock with the current weather; F2 takes a HUD-free screenshot into
  `screenshots/`
- **Pause menu** with a statistics card (play time, blocks changed, distance
  traveled, chunks, biome, weather, autosaves), Resume, Settings, Save World,
  Save & Quit to Title, Quit to Desktop and Open Saves Folder
- Wandering, textured 3D creatures ("critters") — temporary placeholder art
- **External runtime assets**: textures live in `assets/` and are loaded from disk
  next to the executable at startup. Nothing in `assets/` is compiled into the
  game, which keeps the door open for a future mod loader
- 16×16×16 chunks, 64-bit block coordinates and camera-relative rendering.
  Workers generate terrain, propagate light and build meshes. Seven terrain
  rings show distant mountains and settlement buildings up to 4,096 blocks away.
- A simulation clock advances local settlements, harvests and deliveries.
  Distant sites update by the minute and catch up when revisited.
- First-run welcome toast with the basic controls

## Controls

### In game

| Input | Action |
| --- | --- |
| `W` `A` `S` `D` | Move |
| Mouse | Look around |
| `Space` | Jump / swim up / fly up |
| `Shift` | Sprint (fly faster) |
| `Left Ctrl` | Fly down (while flying) |
| `F` | Toggle flying |
| `I` | Open/close inventory and crafting |
| `E` | Next hotbar slot |
| `Left Mouse` | Break targeted block |
| `Right Mouse` | Place selected block / item |
| `1` - `9` / mouse wheel | Select hotbar slot |
| `F1` | Toggle the help text |
| `F3` | Toggle the debug overlay |
| `F2` | Screenshot (HUD hidden) into `screenshots/` |
| `Esc` | Pause / resume (release/capture mouse) |

In the inventory screen:

| Input | Action |
| --- | --- |
| `Left Mouse` | Pick up / place / swap a whole stack, or take a crafting result |
| `Right Mouse` | Split a stack in half / place one item, or take one result |
| `Shift` + `Left Mouse` | Transfer a stack between hotbar and storage, or craft output into storage |
| `Esc` / `I` | Close the inventory |
| `2x2` grid | Always available |
| `3x3` grid | Unlocked while a Crafting Table is within ~4.5 blocks |

All movement keys (and most others) can be rebound in Settings → Controls.
Gamepads work out of the box: left stick moves, right stick looks, A jumps,
X toggles flight, Y cycles slots, LB sprints and LT descends (Xbox layout).

### Menus

| Input | Action |
| --- | --- |
| Mouse / `Up` `Down` / `W` `S` | Move selection |
| `Left Mouse` / `Enter` | Activate selected button |
| `Esc` | Back / resume |
| Double-click a world row | Load that world |
| `Delete` | Delete selected world (press again to confirm) |
| `N` (Saved Worlds) | Create a new world |
| `R` (Saved Worlds) | Cycle sort order (recent / name) |
| `C` (Saved Worlds) | Copy the selected world's seed |
| `Tab` (Create New World / Settings) | Switch fields / tabs |

### Sharing worlds

In **Play → Saved Worlds**, select a world and click **Export ZIP**. **Open
Exports** opens the `exports/` folder inside your saves directory. Each ZIP
contains one `world.wlw` with the world seed, edits, player state and inventory.
Backups and thumbnails stay local.

Drop the ZIP into Saved Worlds, or choose **Import ZIP** and paste its path.
Click **Import** to confirm. WildLands checks the ZIP and parses the save before
adding a new file. A duplicate receives a new filename. The importer accepts
one top-level `.wlw` up to 96 MiB uncompressed. The portable v4 edit payload also has a 96 MiB expansion limit. The list shows up to 64 worlds.

### Display and startup options

- Use `--window 1024x600` to set the initial size. The minimum is 800×500.
  Menus fit the window automatically, including when UI Scale is set to 150%.
- `--safe-mode` starts at 960×540 with multisampling and HiDPI disabled.
- On Linux, `--gpu integrated` and `--gpu discrete` request the default and
  secondary GPUs through Mesa's DRI_PRIME. Results depend on the driver.
  `--gpu software` requests Mesa software rendering. If window creation fails,
  the Linux build retries once in safe mode with software rendering.
- On a read-only installation, choose a writable directory with `--saves DIR`.
  Set `WILDLANDS_CONFIG` to a writable settings file path for persistent preferences.

## Building

Building requires a C99 compiler, GNU Make, pthreads, zlib headers and Raylib 6.2+ (or
let `make deps` fetch and build the bundled copy under `deps/raylib`). World
bundles use classic MiniZip. Install `libminizip-dev` and `pkg-config` on Debian
or use the automatic fallback, which needs zlib headers, curl, sha256sum and
tar to fetch and verify the MiniZip sources from zlib 1.3.1.

```sh
make deps     # optional first time: fetch + build raylib 6.2 into deps/raylib
make          # compile build/bin/wildlands and sync build/bin/assets
make run      # launch the game
make test     # storage, ZIP transfers, recovery, gameplay, streaming and simulation
make test-scale-large  # commit and stream 5,000,001 edits in a temporary world
make test-ui  # menu input and settings tests in a hidden raylib window (requires a display)
```

`make clean` removes build output while **keeping** `build/bin/saved_worlds/`;
`make distclean` removes `build/` entirely, including saved worlds.

The build produces a runtime folder like this:

```
build/bin/
├── wildlands          # the executable
├── assets/            # copied from assets/ at build time, loaded at runtime
│   ├── textures/
│   │   ├── blocks/*.png
│   │   ├── items/*.png
│   │   ├── entities/*.png
│   │   └── ui/icon.png
│   └── README.md
├── config/            # created at runtime: settings.cfg + keys.cfg
└── saved_worlds/      # created at runtime: *.wlw world saves
```

### Where worlds and settings are saved

World saves live in a **separate folder next to the executable**, never inside
`assets/`:

- default: `<folder containing the executable>/saved_worlds/`
  (for a local build: `build/bin/saved_worlds/`)
- override with the `WILDLANDS_SAVES` environment variable or `--saves DIR`
- each world has a `<World_Name>.wlw` manifest and, once edited, a matching
  `<World_Name>.wlw.regions/` directory. Duplicate names get `_2`, `_3`, ...

**To move a world, use Export ZIP or copy both the manifest and its region
directory.** Keep the same base name. The two backup manifests share region
files with the current save. To restore a backup, close the game and copy
the backup over the manifest while preserving the region directory.

Settings and key bindings live in `<exe folder>/config/` as human-readable
text (`settings.cfg`, `keys.cfg`), written atomically and safe to hand-edit.
The `WILDLANDS_CONFIG` environment variable points the game at a different
settings path.

The game resolves its executable folder the same way it finds `assets/` (for
example via `/proc/self/exe` on Linux, `_NSGetExecutablePath` on macOS,
`GetModuleFileNameA` on Windows), so a copied or moved `build/bin/` keeps its
saves beside the executable. You can move or copy `build/bin/` anywhere and it
still works.

Version 4 stores the seed, inventory, view, player chunk and local offset,
simulation clock, planet and dimension in a checksummed manifest. Each
`p<planet>/d<dimension>/` directory holds immutable zlib-compressed regions
covering 4×4×4 chunks. Opening a world reads the index. Workers read the
edited cells for each cube when it streams in. Versions 1–3 upgrade on the
next save and keep the original elevation rules. New worlds also generate
continental uplifts, ocean basins and deep rock layers.

Autosaves copy the current session's changes for a background writer.
The writer flushes region data before publishing a checksummed `.wlw.tmp`
journal by atomic rename. Startup validates interrupted writes, including
the referenced regions, before recovery. Manual saves and world changes
wait for a pending writer. If a streamed region is unreadable, saving stops
to protect the original data.

The debug HUD shows absolute coordinates and resident chunk memory. The
chunk cache reserves up to 192 MiB for block storage and meshes. The worker
queue is separate and limited to twelve jobs. Ordinary frames allow 3 ms for
streaming work between jobs. Entering a world preloads a 5×5×5 neighborhood
before gameplay begins.

> `make clean` keeps `saved_worlds/`, but deleting `build/` by hand (or running
> `make distclean`) also deletes worlds stored there. Back up
> `build/bin/saved_worlds/` before wiping the build folder.

### How assets are found

The game resolves the folder containing its own executable and loads everything
from `<exe_dir>/assets`. For development, set
`WILDLANDS_ASSETS=/path/to/assets` to override the location (when set, it is
authoritative and missing files are reported with the exact expected path).

No asset data is embedded in the executable.

### Command line flags

Normal use:

```
--menu              start at the main menu (default)
--world NAME        create a new saved world directly and start playing
--load FILE         start playing a saved world from the saves folder
--seed N            world seed (with --world, the menu backdrop, or a test world)
--saves DIR         override the world saves folder
--help              show help
```

Without `--menu`/`--world`/`--load`, passing any of `--seed`, `--pos`,
`--look`, `--fly`, `--spin`, `--start-paused` or `--edit` starts a temporary
**unsaved** world directly (handy for testing; it is never written to
`saved_worlds/`).

Testing / development options:

```
--menu-screen NAME  main, worlds, new, settings, news, credits or import
--settings-tab N    0 video, 1 controls, 2 gameplay
--start-inventory   open inventory on startup
--frames N          run N frames then exit
--screenshot PATH   save a screenshot while running
--pos X,Y,Z         override initial player position
--look YAW,PITCH    override initial view in degrees
--fly               start in flying mode
--start-paused      start with the pause menu open
--spin DEG_PER_SEC  continuously rotate the view
--edit X,Y,Z,ID     apply a block edit after starting (for testing saves)
```

Set `WILDLANDS_DEBUG=1` to print seed, asset path, saves folder, spawn point,
chunk count and save/load/autosave events to stderr.

The project is named **WildLands** (capital L); the executable file is named
`wildlands` in lowercase, following Linux naming conventions.

## Project layout

```
assets/             runtime assets (NOT compiled into the game)
  textures/
    blocks/         16x16 block tiles packed into an atlas at runtime
    entities/       32x16 critter textures (left: body skin, right: face)
    ui/             window icon
src/
  main.c            entry point, CLI flags, game states, save/session flow, main loop
  assets.c/.h       executable-relative asset discovery + loading
  save.c/.h         world save format: metadata, block edits, list/read/write/delete
  background_save.c/.h  autosave worker and immutable snapshots
  bundle.c/.h       ZIP world transfers
  ui.c/.h           title renderer, buttons, panels and slots
  menu.c/.h         main menu, saved worlds list, new world form, pause overlay
  blocks.c/.h       block definitions, face-to-tile mapping
  items.c/.h        item roster, stack rules, icons, block drop table
  inventory.c/.h    stack operations and 36-slot inventory logic
  crafting.c/.h     recipe definitions and 2x2/3x3 recipe matching
  inv_ui.c/.h       inventory/crafting screen and item interactions
  drops.c/.h        dropped item entities (physics, magnet pickup, billboards)
  chunk_blocks.h    palette-compressed chunk block storage
  noise.c/.h        hash / value noise / fBm helpers
  coords.h          64-bit block and chunk addressing
  world.c/.h        chunk map, edits, floating origin, streaming, ray casting
  terrain.c         deterministic terrain, caves, vegetation and structures
  mesher.c/.h       light propagation, face emission and GPU upload
  horizon.c/.h      distant terrain grids and settlement silhouettes
  simulation.c/.h   settlement production, trade and catch-up
  player.c/.h       first-person controller, collision, block editing
  entity.c/.h       critters (spawning, wandering AI, textured box rendering)
  hud.c/.h          crosshair, hotbar, toast, overlays
tests/
  storage.c         save format tests for v1 through v4 and corruption
  scale.c           travel, chunk streaming, regional saves and simulation tests
  large_save.c      streaming stress test past the legacy edit ceiling
  items.c           item, inventory, crafting and drop-table tests
tools/
  gen_assets.py     regenerates the default procedural pixel-art assets
roadmap.md          the full long-term plan for WildLands
```

## Roadmap

The short version: WildLands is planned as a full voxel sandbox with biomes,
caves, structures, weather, hundreds of blocks and items, crafting, food and
farming, survival mechanics, a large creature roster with real rigged 3D models
and animations, enchanting and magic, bosses, NPCs and villages, a mod loader,
LAN multiplayer, an original soundtrack, and a move from Raylib to the in-house
**Nocturne** framework.

The complete, much longer list — including enchanting, biomes, creatures,
models and animation, modding, networking and engine plans — lives in
[`roadmap.md`](roadmap.md).

## Assets and modding

The default textures in `assets/` are original procedural pixel art generated by
`tools/gen_assets.py` (Python standard library only):

```sh
python3 tools/gen_assets.py
```

All of this art is **temporary placeholder content**. The final game will use
high-quality textures, rigged 3D models and hand-authored animations (with the
team's Dead-Arrival project as the quality bar) loaded at runtime from external
asset folders.

Every block texture is a separate 16x16 PNG under `assets/textures/blocks/`
(70 tiles) and every non-block item icon is a 16x16 PNG under
`assets/textures/items/` (12 icons). They are assembled into in-memory atlases
at startup, so textures can be replaced or added without touching the engine.
See [`assets/README.md`](assets/README.md) for the full asset guide.

## License

Licensed under the [MIT License](LICENSE). Copyright (c) 2026 Faded Dream Games Project.
