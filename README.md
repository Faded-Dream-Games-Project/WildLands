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
- **New worlds** use five climate and terrain fields to place 40 surface and
  sky biomes and seven underground biomes. Explore river valleys, floating
  islands, crystal hollows, volcanic terrain and frozen oceans.
- **Landmarks** include villages, farms, windmills, temples, shipwrecks,
  buried cities, geodes, mines, libraries, ruins and a boss arena.
- **Rifts** connect the surface, the Aether, the Hollow and the Beyond.
  Aim at the purple gate just north of spawn and press **G**. Each jump
  takes you to the next realm, then back to the surface. The realms occupy
  separate altitude bands in one world, so your builds share a save.
- **Sky and weather** follow the world clock. The sun rises in the east.
  Moon phases repeat every eight days. Look for stars, auroras, eclipses,
  lightning, rainbows, fog and biome-dependent storms.
- **Seasons** are optional. Switch them on when creating a world or press
  **F6** while playing. Each season lasts four in-game days. Watch for
  spring blooms, summer heat, autumn leaves, snow and frozen water.
- **Survival** (save version 7): twenty hearts and a hunger bar, stamina for
  sprinting and climbing, breath under water, and body temperature with
  wetness. Fall, fire, lava, drowning, freezing, overheating, suffocation,
  starvation, thirst, poison, thorns, lightning and creature damage each have
  their own death message. Active effects show floating coloured motes around
  you. Food takes time to eat, raw fish and potatoes can leave you hungry,
  and a **World Rules** screen in the pause menu sets the difficulty
  (peaceful to hardcore), hunger mode (relaxed, survival or brutal with
  thirst), keep inventory, mob griefing and the day length (Default follows
  the Settings value, or 2-60 minutes).
- **Death** buries what you carried in a **gravestone** where you fell
  (equipment first, then inventory; whatever does not fit still drops).
  Respawning tells you where your items rest, and the minimap marks the spot
  until you go back. Dig the gravestone or open it to take everything out.
- **Combat**: weapons have their own reach, cooldown, knockback and stun.
  Hits on a creature's head or while falling are critical. Bows and crossbows
  charge while you hold the use button; ember, frost, venom and voltaic arrows
  are made at the fletching table and burn, slow, poison or stun what they hit.
- **Beds** set your spawn point. Use one at night or in a storm to sleep
  until dawn and wake rested. Hardcore worlds end with the first death.
- **Water and lava** spread locally around the player. Rivers have currents.
  Water meeting lava forms obsidian. Waves refract the scene, and swimming
  below the surface adds haze and moving light patterns.
- **Graphics** include colored block light, voxel shadows, ambient occlusion,
  foliage movement and post-processing. The renderer merges matching faces
  and skips off-screen or occluded cubes. Pick a preset from Potato through
  Ultra in **Settings → Video** to adjust distance, particles and clouds.
- **1,533 block IDs** including air use 239 tiles. The renderer loads an array
  of block textures and keeps the atlas for inventory icons and drops.
- First-person controller with walking, sprinting, jumping, swimming, flying
  and optional view bobbing
- **Items, inventory and crafting (M4)**
  - **B** opens the [workshop](#workshop-and-building) with 1,795 items,
    a searchable recipe book, equipment and a saved build library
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
- **HUD**: hearts, hunger, stamina, air and body state above the hotbar,
  status effect icons with timers, floating damage numbers. F1 toggles the
  help text, F3 toggles the debug overlay
  (coordinates, biome, seed, chunks, facing, time, weather), always-visible
  clock with the current weather; F2 takes a HUD-free screenshot into
  `screenshots/`
- **Pause menu** with a statistics card (play time, blocks changed, distance
  traveled, chunks, biome, weather, autosaves), Resume, Settings, Save World,
  Save & Quit to Title, Quit to Desktop and Open Saves Folder
- **Creatures**: a data-driven roster (`src/creatures.def`) of 19 kinds — the
  snow and blossom critters, the Aether moth, farm animals (sheep, pig, cow,
  chicken, rabbit), the wildlife (deer of the forests and meadows, goats of
  the mountains, night foxes), a tameable wolf, horse and fox, the hostiles
  of the Hollow (stalker, cave crawler, bone archer), and the villagers and
  guards of the villages. Each kind has a rig, spawn rules
  (realm, biome group, day or night), herd sizes, population caps, drops, a
  breeding food and an optional taming food. Feed two adults to breed (a
  baby grows up over five minutes), feed a wolf or fox bones or a horse
  apples to tame it (it follows you, sits on command with an empty hand and
  is saved with the world); chickens lay eggs, a bucket on a cow fills with
  milk and shears on a sheep collect wool (both need a few minutes to
  refill); hostile creatures only spawn in the dark, so torches keep the
  night quiet. Hostile and provoked creatures chase and hurt the player on
  contact, passive ones flee. Placeholder rigs from `tools/gen_models.py`
- **Creature minds** (`entity.c`, `pathfind.c`): every creature runs a small
  mind on the fixed tick — hunger sends passive kinds grazing, day animals
  rest at night, herds keep together, wolves call to their pack when hurt,
  wounded fighters back off, and tame animals follow their owner. Passive
  kinds flee burning blocks and head for cover — then wait it out — in rain
  and snow. Movement uses A* over the voxel grid (step up one block, drop up
  to three, climb ladder and vine shafts) with a per-tick search budget, so
  a follower walks around a wall instead of pushing into it; creatures open
  doors, hostiles chop through wooden barriers when blocked, and bone
  archers keep their distance and shoot arrows aimed to drop onto the
  player
- **Villages and NPCs**: the generated villages (huts with market stalls, a
  watchtower) are lived in: a villager of the stall's trade (farmer, smith,
  weaver) strolls in front of the hut by day and walks home at night, and a
  guard patrols between the village centre and the watchtower. Talk to a
  villager to hear them out and open their trade; every trade earns standing
  with the villages (a tenth off at 20 or more), hurting a villager costs it
  (below zero nobody trades with you) and turns nearby guards on you. Every
  trade also has an errand on the table — bring a basket of their goods, or
  run a parcel over to a colleague — and the guard posts a daily bounty on
  one of the Hollow's kinds; accept at the stall or the guard's board, hand
  it over by talking, and collect crowns and standing (the journal lists
  what is running). At night a village near you may be raided by Hollow
  creatures that go for the villagers; guards fight them and the raiders
  leave at first light. NPCs, your standing and your errands are saved
  (save versions 9 and 13)
- **Animated models** (`rig.c`): creatures and the first-person hand are
  skinned glTF models (`.glb`) loaded at runtime with named animations,
  cross-faded state machines (idle/walk/run/attack/hit/die), attachment
  points for held items and distance impostors. A documented drop-in format
  lets artists replace the generated placeholders from Blender — see
  `assets/models/rigs/README.md`
- **Entity system** (`ecs.c`): creatures, dropped items and arrows are entities
  in a small component store (transform + physics body) simulated on a fixed
  20 Hz tick and drawn interpolated between ticks, so movement stays smooth at
  any frame rate. Each domain (critter minds, drop pickup, arrow hits) is a
  system that runs inside the tick
- **Progression** (`progress.c`): sixteen per-world statistics (blocks mined
  and placed, items crafted and picked up, creatures defeated, trades,
  damage taken, deaths, distance walked, animals tamed, nights slept, fish,
  crops, realms visited) feed a tree of eighteen advancements shown in the
  Journal (`J`) with progress counts and a statistics line; new ones are
  announced as they unlock. Eight recipes (steel, coke, bow, crossbow,
  saddle, lead, horse armour, shears) wait for an advancement before they
  can be crafted. Saved with the world (save version 10)
- **Enchanting and magic** (`enchant.c`): eleven enchantments in one table
  (endurance, power, efficiency, bane of the Hollow, protection, fortune,
  silk touch, fire aspect, knockback, looting, feather falling) live as bits
  on items. Using an Enchanting Altar with a tool, weapon or armour piece
  in hand opens three weighted offers that fit the item; each costs azurite
  (more when the item already carries some) or essence orbs shaken loose
  from defeated creatures, offers can be rerolled, and sneaking at the altar
  strips everything. The effects reach melee, arrows, mining speed, mined
  and creature drops, armour and fall damage. Three wands (ember, frost,
  storm) cast bolts of their element from a mana pool that refills on its
  own
- **Skills** (`skills.c`): seven skills — mining, building, combat, farming,
  exploration, trading and magic — grow from the statistics the game already
  saves (so every old save starts with its levels earned), on a curve from
  25 experience to 2025 for the top of ten. Each brings a perk at level 4 —
  Prospector mines faster, Scaffolder keeps one placement in ten, Brawler
  hits harder, Green Thumb grows crops faster, Strider moves faster, Haggler
  pays less, Attuned casts cheaper — and the miner, brawler and mage earn a
  second at 7 (Vein Sense, Slayer, Overcharge). The workshop's Skills tab
  shows the pips and perks
- **Bosses and elites** (`entity.c`): the Hollow Warden — twice a stalker's
  size with 240 hit points — sleeps in paved warden arenas that the Hollow
  generates in about a third of its 128-block cells, and wakes when the
  player steps onto its runic dais. It chases and slams the ground when
  close; from half health it fires three-arrow volleys and summons cave
  crawlers, and from a quarter it acts faster. The Aether Colossus — 300
  hit points on a crystal golem's frame — wakes the same way on the
  Aether's crystal daises: its slam reaches further and its second phase
  fires crystal shards, but it calls no minions. Either boss's bar sits at
  the top of the screen while it is awake nearby, the boss track plays,
  and each alone drops its trophy (a Warden Heart, a Colossus Core). One
  wild hostile in twelve is an elite: twice the health, half again the
  damage, a prefix in its name and guaranteed loot
- **Audio** (`audio.c`): thirty-four placeholder sound effects and three
  music loops generated by `tools/gen_audio.py` load at runtime from
  `assets/` (WAV). Sounds play with slight pitch jitter and, for events in
  the world, quieter with distance and panned to their side; the master and
  music sliders apply and everything ducks while paused. Footsteps, block
  break and place pick a variant per material (stone, wood, grass, sand,
  glass — mods can replace any of them); hits, critical hits, defeats,
  pickups, eating, hurt, panels opening, errors, bow shots, enchanting,
  advancements, raids, the Warden's roar, splashes and doors have sounds;
  the music cross-fades between a day theme, a night theme (also
  underground) and a boss theme. Without an audio device the game runs
  silently
- **Accessibility and localisation**: settings for high contrast, reduced
  motion (no view bobbing), colour-blind palettes (green accents become blue
  or yellow) and sound subtitles (the last sound and the side it came from
  appear as text); a minimap on `N` shows the relief and material of the
  terrain around you; fatal signals write a crash report next to the
  executable. Texts come from language files in `assets/lang` (`en`, `de`,
  `fr`; untranslated lines fall back to English, the default) chosen by a
  setting; sprint and flight can be set to tap-to-toggle or hold
- **Mods**: folders under `<game folder>/mods/` with a `manifest.txt` (id,
  name, version, `game_version`, `depends`) are found at start-up; mods for
  another game version or with missing dependencies are listed with the
  reason. The title screen's Mods list toggles mods with a click and saves
  the choice. Enabled mods act as resource packs (a file with an asset's
  relative path replaces it), and their data packs add blocks, items, recipes,
  loot, villager lines and event rules that fire on defeats and trades. See
  `docs/MODDING.md` and `examples/more_kind_words`.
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
| `G` | Travel while aiming at or standing in a rift |
| `F6` | Toggle seasons in a new-generation world |
| `I` | Open/close inventory and crafting |
| `E` | Next hotbar slot |
| `Left Mouse` | Break targeted block / attack with the held weapon |
| `Right Mouse` (hold) | Draw a bow or crossbow, release to shoot; raise a shield from the off hand |
| `Left Mouse` (shield raised) | Shield bash: knock the target back and stun it |
| `Right Mouse` | Place selected block / item; hold with food to eat |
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

### Workshop and building

Press **B** in a world. Pick a category or type part of a name in the search
box. The right panel shows the recipe, materials on hand, nearby station and
fuel. Click **Craft** or right-click an icon. A station must be within four
blocks horizontally and three vertically. Using a station directly filters
the catalog to its recipes. Select **All items** to clear the filter.

**F4** switches the current world between survival and creative. In creative,
**Take stack** puts a full stack in the selected hotbar slot and returns the
previous stack to the inventory. Use **Equipment** to discard a selected
stack when you need space. Middle click picks the block under the crosshair.

| Input | Action |
| --- | --- |
| Right click | Use an item, operate a block or place a block |
| Shift + right click | Build against an interactive block |
| V | Operate the targeted block first, or dismount |
| R / Shift + R | Rotate the targeted piece / change placement rotation |
| Q / F8 | Swap with off hand / cycle the four inventory rows |
| Z / X | Mark opposite corners of a box. The first block sets the replacement material to look for |
| Ctrl + C / Ctrl + V | Copy to the selected library slot / paste starting at the targeted face |
| Ctrl + Z / Ctrl + Y | Undo / redo the last creative build |
| M | In creative, cycle mirroring across X, Z and off, centred on the player |
| F7 | In creative, show a building grid with estimated light levels in red, orange and green |

Choose **Projects** or operate a structure block to select and rename one
of six blueprints. Each holds up to 2,048 cells. The creative wand also marks
corners with left and right clicks. **Fill** uses the held block. **Replace**
changes only the material marked with Z. Survival pastes spend inventory
materials and skip air. Blueprints exclude container contents. Empty local
containers before removing them.

### First machines

Place a lever, Rune Dust and a Rune Lamp next to each other on a flat
surface. Press V on the lever. Dust loses one level per block from a maximum
of 15. A repeater takes input from the rear and restores the level. AND, OR
and XOR read the two sides. NOT reads the rear. Comparators can read a
container behind them. Rotate directional parts with R. The simulation runs
eight times per second in loaded cells within 48 blocks on each axis.

- Place a hopper between two stacked containers to move items down. A
  powered hopper locks. Pipes move from back to front. Hold an item and
  use a filter to set its allowed type. Fluid pipes carry filled buckets
  and gas pipes carry fuel gas. The auto crafter reads slots 1–9 as a
  three-by-three pattern for the 15 grid recipes. Slot 10 holds output.
- Power conveyor belts with a windmill in the open or a water wheel next
  to water. Gears and shafts transmit the signal. Place carts on rails and
  boats on water. Use V to ride, Shift + V for cart cargo. Fuel carts take
  coal in slot one. Powered activators eject riders and detonate blast carts.
- Stand on a lift and use V to travel to the next lift directly above,
  or Shift + V to descend. The range is 32 blocks. Use a waystone to bind
  it and another to return. Shift + V changes the binding.

### Equipment, supplies and trade

- Click inventory items under **Equipment** to equip armour or fill the
  off hand. Shields reduce damage. Use an altar with azurite to enchant a
  tool or armour. Repair with crowns at a grindstone or Shift + V at an
  anvil. Use an anvil to rename an item. Use a book or sign to edit text.
- A pickaxe recovers raw metal ore for smelting. Coal, coke or gas fuels
  heated recipes. Use a hoe on grass or dirt, plant a crop, then use V at
  maturity. Irrigation and glass roofs help growth. Fertiliser ripens a
  crop immediately. Place a hive near flowers or crops for honey.
- Use bottles, herbs and catalysts at the brewing stand. Direct potions
  affect the player. Splash and lingering potions act around the aimed
  position. Use a rod on water to fish or a brush on sand, gravel and silt
  to uncover finds. Play recovered records on a jukebox.
- Use village stalls to trade with farmers, smiths and weavers. Offers
  rotate twice a day and prices respond to purchases and sales. A travelling
  merchant visits from 16:00 to 21:00. Use Shift + V at the stall to trade.
- Place two chests side by side for 54 slots. Linked chests share contents.
  The network terminal cycles through chests, barrels and crates. Storage
  and signs share a limit of 160 records per world. The text library holds
  128 entries of up to 95 printable ASCII characters each.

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
one top-level `.wlw` up to 96 MiB uncompressed. The portable region payload also has a 96 MiB expansion limit. The list shows up to 64 worlds.

### LAN multiplayer (early)

Copies of the game on one network can build in the same world. One player
opens their world; the others join it.

**In the game:** pause a world and click **Open to LAN** (it picks a free
port in 7777–7784 and the button becomes **Close LAN**). From the main menu,
**Join LAN Game** lists the worlds currently open on your network — click one
twice to connect — or type an `IP:port` address and press **Connect**.

```
wildlands --world NAME --host 7777     # open this saved world to the LAN
wildlands --join 192.168.1.20:7777     # join that host (port 7777 if omitted)
```

Open worlds announce themselves by UDP broadcast on port 31920, which is how
the join screen finds them (hosts on the same machine are found too). A
joining player connects first and then loads a **temporary copy of the host's
world** (same seed, seasons and clock, never saved on their side), so nothing
of theirs is overwritten; when the join fails the screen says why (no host
found, refused because the world is full, protocol mismatch). Everyone sees
the other players as smoothly blended block figures with name tags, every
block edit made by anyone appears on every screen, and the host relays chat:
press **T** to type a line, **Enter** to send it, **Esc** to cancel.

**The host owns the world's entities.** Creatures, item drops and arrows are
simulated only by the host and streamed to the clients ten times a second
(positions blend between updates); a client that attacks, shoots, feeds or
tries to pick something up sends a command, the host applies it and answers
(a strike reports whether the creature died; a pickup grants the item into
the requesting player's inventory). The host also owns inventories: joining
players are equipped by the host with the starter kit and every later change
syncs back, so the host always holds a current copy. Creatures can wound
remote players; the host checks contact damage against everyone and sends it
to the right client. Machines and containers are still per-player; trading
and progression count locally on whoever acted.

**Chat commands** (press T, type, Enter): `/help`, `/tp X Y Z` (anyone, moves
yourself), and host-only `/time`, `/weather`, `/give <item> [count]`,
`/kick <player>`, `/ban <player>`. A client's command travels to the host,
which checks permission (the host player always; operators named with
`--op NAME,NAME` on a server) and answers with the result.

**Dedicated server:** `wildlands --world NAME --server PORT [--op NAME,NAME]`
opens a saved world to the network without playing (a hidden window keeps
the simulation running; it needs a display session or Xvfb). Connections are
validated and rate-limited (40 messages per second), the protocol **and game
version** are checked at hello, banned addresses cannot reconnect, and
clients that send malformed or host-only frames are dropped. The join screen
reports refusals in plain words ("That world is full", "The host runs a
different WildLands version", ...).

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
let `make deps` fetch and build the bundled copy under `deps/raylib`). On Debian or
Ubuntu install `build-essential pkg-config libx11-dev libxcursor-dev libxrandr-dev
libxi-dev libxinerama-dev libgl1-mesa-dev zlib1g-dev libminizip-dev`; the UI tests
also need a display or `xvfb`. World
bundles use classic MiniZip. Install `libminizip-dev` and `pkg-config` on Debian
or use the automatic fallback, which needs zlib headers, curl, sha256sum and
tar to fetch and verify the MiniZip sources from zlib 1.3.1.

```sh
make deps     # optional first time: fetch + build raylib 6.2 into deps/raylib
make          # compile build/bin/wildlands and sync build/bin/assets
make run      # launch the game
make test     # storage, items, survival rules, combat, ZIP transfers, recovery, gameplay, streaming and simulation
make test-scale-large  # commit and stream 5,000,001 edits in a temporary world
make test-ui  # menus, settings, workshop, collision and input in hidden windows (requires a display)
make windows  # cross-compile build-win/bin/wildlands.exe with MinGW-w64 (see below)
```

**Windows builds** cross-compile from Linux with `make windows` (needs
`gcc-mingw-w64-x86-64`, `binutils-mingw-w64-x86-64` and `mingw-w64-x86-64-dev`;
the posix flavour of the compiler provides pthreads). It builds its own raylib
copy and zlib into `build-win/bin/wildlands.exe`, a static executable with the
usual `assets/` folder beside it, linking WinSock for LAN play. The same step
runs on CI and uploads the result as an artifact.

`make clean` removes build output while **keeping** `build/bin/saved_worlds/`;
`make distclean` removes `build/` entirely, including saved worlds.

`tools/ci.sh` runs the whole check as continuous integration does: it confirms the
generated assets match `tools/*.py`, builds, runs the test suite, the UI tests,
a screenshot regression against `tests/shots/` baselines and a scripted smoke
session that plays the real game through `tests/smoke.txt` (a display or Xvfb
is required; both visual steps are skipped without one). `tools/ci.sh sanitize`
repeats the build and tests under AddressSanitizer and UndefinedBehaviorSanitizer.
The same two jobs run on GitHub for every push and pull request
(`.github/workflows/ci.yml`). The build compiles with `-Wall -Wextra -Wshadow
-Wcast-qual -Wmissing-prototypes` and is expected to stay warning-free.

A damaged world can be salvaged from the command line: `wildlands --repair
NAME` reads what it can (skipping unreadable regions and reporting a bad
checksum) and writes the result as `<name> (repaired).wlw` without touching
the original or its backups.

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

Version 7 adds world rules, hunger, saturation, stamina, air, temperature,
wetness, status effects, the bed spawn and the death record. Version 6 saves
equipment, tool wear, enchantments, custom text, inventory metadata, storage,
waystone bindings, fishing skill, creative mode and blueprints. It stores the
seed, generator, season setting, sky clock, health,
inventory, view, player chunk and local offset, simulation clock, planet
and dimension in a checksummed manifest. Each
`p<planet>/d<dimension>/` directory holds immutable zlib-compressed regions
covering 4×4×4 chunks. Opening a world reads the index. Workers read the
edited cells for each cube when it streams in. Versions 1–6 upgrade on the
next save. The loader preserves their original terrain rules and remaps old
inventory IDs. **Create a new world for the expanded generator, rifts and
seasons.** Older executables cannot open a version 6 save.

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
--host PORT         open the world to other players on the network
--join IP:PORT      join another player's world (see LAN multiplayer above)
--help              show help
```

Without `--menu`/`--world`/`--load`, passing any of `--seed`, `--pos`,
`--realm`, `--seasons`, `--time`, `--weather`, `--look`, `--fly`, `--spin`,
`--start-paused` or `--edit` starts a temporary
**unsaved** world directly (handy for testing; it is never written to
`saved_worlds/`).

Testing / development options:

```
--menu-screen NAME  main, worlds, new, settings, news, credits or import
--settings-tab N    0 video, 1 controls, 2 gameplay
--start-inventory   open inventory on startup
--frames N          run N frames then exit
--screenshot PATH   save a screenshot while running
--realm NAME        surface, aether, hollow or beyond
--seasons           enable seasonal terrain
--time DAYS         set elapsed days (0 sunrise, .25 noon, .75 midnight)
--weather NAME      set weather, e.g. Thunderstorm, Fog or Blizzard
--pos X,Y,Z         override initial player position
--look YAW,PITCH    override initial view in degrees
--fly               start in flying mode
--start-paused      start with the pause menu open
--spin DEG_PER_SEC  continuously rotate the view
--edit X,Y,Z,ID     apply a block edit after starting (for testing saves)
--difficulty NAME   peaceful, easy, normal, hard or hardcore for a new world
--die TYPE          testing: die on the first frame (fall, lava, mob, ...)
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
  build_blocks.def  material families, models, workstation and device IDs
  gear.def          tools, armour, consumables, pigments and supplies
  building.c        placement, templates, mirror edits and undo
  machines.c        signal updates, automation, farming and transport
  recipes.c         recipe book, fuel, station costs and trade offers
  workshop.c/.h     in-world interactions and controls
  workshop_ui.c     catalog, projects, equipment and station panels
  workshop_data.h   per-world equipment, labels, storage and templates
  inv_ui.c/.h       inventory/crafting screen and item interactions
  ecs.c/.h          entity store: transform/body components, fixed 20 Hz tick,
                    physics for creatures, items and projectiles, interpolation
  drops.c/.h        dropped items (stacks on entity bodies, magnet pickup, billboards)
  chunk_blocks.h    palette-compressed chunk block storage
  noise.c/.h        hash / value noise / fBm helpers
  coords.h          64-bit block and chunk addressing
  world.c/.h        chunk map, edits, floating origin, streaming, ray casting
  terrain.c         classic generation and shared village placement
  ecology.c/.h      climate, caves, vegetation, minerals and realms
  landmarks.c       surface and underground structures
  sky.c/.h          camera-relative projection of the celestial sphere
  weather.c/.h      weather transitions and particles
  fluids.c/.h       flow queue, currents and water/lava interaction
  render.c/.h       block textures, shader uniforms and post-processing
  visibility.c/.h   frustum and connected-face visibility
  mesher.c/.h       light propagation, face emission and GPU upload
  horizon.c/.h      distant terrain grids and settlement silhouettes
  simulation.c/.h   settlement production, trade and catch-up
  player.c/.h       first-person controller, collision, block editing
  entity.c/.h       critters (spawning, minds: needs, herds, combat states, rig animation,
                    NPC schedules, guards, raids, the Hollow Warden boss, elites)
  npc_record.h      what is saved about a villager or guard
  progress.c/.h     statistics, the advancement tree (journal) and recipe unlocks
  enchant.c/.h      the enchantment table, item fit rules, altar offers and costs
  audio.c/.h        runtime sound effects with jitter and placement, music cross-fades
  i18n.c/.h         language files under assets/lang with English fallback
  crash.c/.h        crash report writer and fatal signal handlers
  mods.c/.h         mod discovery and manifests, asset resolution, data packs
  pathfind.c/.h     voxel A* navigation with walking rules, line checks and budgets
  rig.c/.h          glTF rig loading, clip playback with cross-fades, state
                    tables, attachment points and distance impostors
  creatures.c/.h    roster rules: spawn eligibility, weighted picks, drops, feeding
  creatures.def     the roster rows (one per creature kind)
  creature_record.h what is saved about a creature
  viewmodel.c/.h    first-person hand: equipped/held item, swing, place, eat
  survival.c/.h     survival rules: damage types, hunger, stamina, air, temperature, effects
  survival_env.c/.h samples the world into the survival environment
  combat.c/.h       weapon stats, critical hits, charged shots, arrows in flight
  hud_survival.c    hearts, hunger, stamina, effect icons and damage numbers
  hud.c/.h          crosshair, hotbar, toast, overlays
tests/
  storage.c         save format tests for v1 through v6 and corruption
  workshop.c        block states, signals, machines, trading, building and persistence
  workshop_ui.c     window input, transfers, collision and targeting
  scale.c           travel, chunk streaming, regional saves and simulation tests
  large_save.c      streaming stress test past the legacy edit ceiling
  items.c           item, inventory, crafting and drop-table tests
  survival.c        survival rules: damage, hunger, temperature, effects, respawn
  combat.c          weapon numbers, charging, dodging and projectile hit tests
  ecs.c             entity handles and generations, fixed tick, interpolation,
                    creature/item/projectile physics and floating-origin shifts
  creatures.c       roster integrity, habitats, spawn rules and caps, drops, feeding
  storage.c         (also) v7→v11 … v10→v11 migrations, NPC records, standing,
                    progression and the boss statistic
  progress.c        advancement tree order and requirements, realm bits, recipe gates
  enchant.c         table integrity, which items accept what, offers, costs
  audio.c           every sound file loads, silent without a device, volumes,
                    ducking, track choice and cross-fades
  i18n.c            language files and fallback, UI theme palettes, captions,
                    crash report contents
  mods.c            discovery, manifest validation, dependency checks, asset
                    override order, dialogue/loot/recipe data packs
  pathfind.c        A* routes around walls, step and drop rules, line of sight,
                    search radius and node budgets
  workshop.c        (also) villager schedules, guard and raider fights, talking,
                    trading and standing, the village spawner on generated terrain
  rig.c             rig loading, playback, state transitions, attachments,
                    LOD levels and rendering (needs a display; run by test-ui)
tools/
  gen_assets.py     regenerates the default procedural pixel-art assets
  gen_hud.py        regenerates the HUD icon sheet (hearts, hunger, effects)
  gen_models.py     regenerates the placeholder glTF rigs and distance cards
  gen_audio.py      regenerates the placeholder sound effects and music loops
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
make regen-assets
```

All of this art is **temporary placeholder content**. The final game will use
high-quality textures, rigged 3D models and hand-authored animations (with the
team's Dead-Arrival project as the quality bar) loaded at runtime from external
asset folders.

Every block texture is a separate 16x16 PNG under `assets/textures/blocks/`
(239 tiles) and every non-block item icon is a 16x16 PNG under
`assets/textures/items/` (82 icons). They are assembled into in-memory atlases
at startup, so textures can be replaced or added without touching the engine.
See [`assets/README.md`](assets/README.md) for the full asset guide.

## License

Licensed under the [MIT License](LICENSE). Copyright (c) 2026 Faded Dream Games Project.
