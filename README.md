# WildLands

**WildLands** is a voxel sandbox game written in pure **C99** on top of **Raylib**.
Explore procedurally generated worlds, build with textured blocks, meet wandering
creatures, and survive.

> Status: early prototype. Raylib is the current renderer/platform layer; a move
> to the in-house **Nocturne** framework and **LAN multiplayer** are planned.
> See [`roadmap.md`](roadmap.md) for the full long-term plan.

## Features (current prototype)

- **Main menu** with a live 3D procedural world backdrop: Play saved worlds,
  create a new world (name + optional seed), open Settings, or quit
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
  - persistent player state (position, view direction, flying, selected hotbar slot)
  - persistent block edits relative to the procedurally generated terrain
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
- **Caves** carved by interleaved noise (tunnels + deep caverns, occasional
  surface openings) and **ores by depth** (coal, copper, iron, gold,
  gemstone, ember, plus deep granite veins)
- **Structures**: villages with torch-lit plank huts and a watchtower,
  scattered mossy ruins, standalone watchtowers on hills
- **Day/night cycle** with a full sky palette (dawn/noon/dusk/night), sun,
  moon with phases on an 8-day cycle, stars at night and a scrolling cloud
  layer; configurable day length
- **Dynamic weather**: rolling clear/rain/snow states with rain streaks and
  snow flakes rendered around the player, biased by biome (deserts stay dry,
  cold biomes get snow), plus a weather readout in the HUD
- **Smooth lighting**: per-vertex ambient occlusion baked into chunk meshes;
  torches light their surroundings
- Procedurally generated chunked voxel world with a configurable seed; spawn
  selection avoids beaches, high peaks and nearby tree canopies
- Textured 3D blocks (34 types) rendered through chunk meshes with a
  runtime-built 7x7 texture atlas
- First-person controller with walking, sprinting, jumping, swimming, flying
  and optional view bobbing
- Block breaking and placing with a 9-slot hotbar and block highlight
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
- Streamed chunk loading/unloading around the player at the configured
  render distance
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
| `E` | Next hotbar slot |
| `Left Mouse` | Break targeted block |
| `Right Mouse` | Place selected block |
| `1` - `9` / mouse wheel | Select hotbar block |
| `F1` | Toggle the help text |
| `F3` | Toggle the debug overlay |
| `F2` | Screenshot (HUD hidden) into `screenshots/` |
| `Esc` | Pause / resume (release/capture mouse) |

All movement keys (and most others) can be rebound in Settings → Controls.
Gamepads work out of the box: left stick moves, right stick looks, A jumps,
left stick click + triggers fly/descend.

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

## Building

Requirements: a C99 compiler (`gcc` or `clang`), GNU Make, and Raylib 6.2+ (or
let `make deps` fetch and build the bundled copy under `deps/raylib`).

```sh
make deps     # optional first time: fetch + build raylib 6.2 into deps/raylib
make          # compile build/bin/wildlands and sync build/bin/assets
make run      # launch the game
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
- each world is one `<World_Name>.wlw` file; duplicate names get `_2`, `_3`, ...

Settings and key bindings live in `<exe folder>/config/` as human-readable
text (`settings.cfg`, `keys.cfg`), written atomically and safe to hand-edit.
The `WILDLANDS_CONFIG` environment variable points the game at a different
settings path.

The game resolves its executable folder the same way it finds `assets/` (for
example via `/proc/self/exe` on Linux, `_NSGetExecutablePath` on macOS,
`GetModuleFileNameA` on Windows), so a copied or moved `build/bin/` keeps its
saves beside the executable. You can move or copy `build/bin/` anywhere and it
still works.

World files are binary, little-endian and versioned (`WLDW` magic + version
number). They store world name, seed, timestamps, play time, player position,
view angles, flying flag, hotbar slot and the list of player block edits
relative to the procedural generator. Saves are written to a temporary file and
renamed into place so a crash during saving cannot corrupt the previous save.
Files with a bad magic, unsupported version, invalid length or truncation are
ignored in the world list and rejected on load with an error message.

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
--menu-screen NAME  open the menu on 'main', 'worlds' or 'new' (implies --menu)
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
  menu.c/.h         main menu, saved worlds list, new world form, pause overlay
  blocks.c/.h       block definitions, face-to-tile mapping, hotbar
  noise.c/.h        hash / value noise / fBm helpers
  world.c/.h        chunks, world generation, edits, meshing, streaming, ray casting
  player.c/.h       first-person controller, collision, block editing
  entity.c/.h       critters (spawning, wandering AI, textured box rendering)
  hud.c/.h          crosshair, hotbar, toast, overlays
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

Every block texture is a separate 16x16 PNG under `assets/textures/blocks/` and
is assembled into the in-memory atlas at startup, so textures can be replaced or
added without touching the engine. See [`assets/README.md`](assets/README.md) for
the full asset guide.

## License

Licensed under the [MIT License](LICENSE). Copyright (c) 2026 Faded Dream Games Project.
