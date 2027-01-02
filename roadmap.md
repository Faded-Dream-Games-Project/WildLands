# WildLands Roadmap

This is the long-term plan for **WildLands** — a voxel sandbox where you can
explore, build, craft, fight, tame, enchant and survive in a living procedural
world. It is intentionally ambitious: the finished game should feel like a
complete world of its own, not a demo. The list below is long, and it is still
not everything ("too many to list").

**Status legend:** `[x]` done · `[ ]` planned · `[~]` next up / in progress

Guiding principles:

- Pure **C99** and minimal dependencies. Raylib is the current rendering and
  platform layer; the game is moving to the in-house **Nocturne** framework.
- **Runtime assets only.** Textures, models, sounds, music and data files are
  loaded from external folders next to the executable and are never compiled
  into the binary. This keeps resource packs and mods first-class.
- **Moddable by design:** data-driven content plus a real mod loader.
- **Save-safe:** worlds live in a separate `saved_worlds/` folder next to the
  executable, and save formats are versioned so worlds can survive upgrades.
- **Quality bar:** all current art (procedural pixel textures and box critters)
  is temporary placeholder content. Real high-quality textures, rigged 3D
  models and animations will replace it — the target quality is the detailed,
  animated creatures of the team's reference project **Dead-Arrival** (walking,
  attacking, interacting with and breaking world objects). Placeholder content
  stays in the game until those replacements are ready.

---

## 1. Milestones at a glance

| Milestone | Theme | Status |
| --- | --- | --- |
| **M0** | Playable voxel prototype (terrain, blocks, critters, runtime assets) | `[x]` Done |
| **M1** | Main menu, saved worlds, pause/save flow, project roadmap | `[x]` Done |
| **M2** | Options, input rebinding, world management polish, HUD/UX | `[x]` Done |
| **M3** | World variety: biomes, caves, structures, weather, lighting | `[x]` Environment and rendering pass complete |
| **M3.5** | Large worlds, streaming, regional saves and simulation | `[x]` Scale foundation complete |
| **M4** | Blocks, items, inventory, crafting, building & redstone-like systems | `[x]` Workshop, building tools and Rune systems |
| **M5** | Survival, farming, food, health, combat, progression | `[~]` Survival core, combat and progression done; open ends listed in section 6 |
| **M6** | Living world: creature roster, AI, NPCs, real models & animations | `[~]` Creatures, AI, villagers and bosses done; open ends listed in sections 3 and 7 |
| **M7** | Enchanting, magic, skills, bosses & dungeons | `[~]` Enchanting, wands and a boss done; skills and dungeons open, see section 8 |
| **M8** | Mod loader, data packs, resource packs, scripting API | `[~]` Loader, data packs and resource packs done; scripting API open, see section 10 |
| **M9** | LAN multiplayer and dedicated server | `[~]` |
| **M10** | Nocturne engine migration with full feature parity | `[ ]` |
| **M11** | Audio, accessibility, localisation, release builds for Linux/Windows/macOS | `[~]` Audio, accessibility and localisation done; Linux and Windows builds built (Windows cross-compiles); CI runs on GitHub; macOS builds and packaging open |

The order overlaps: art replacement, audio, UI polish and bug fixing run
alongside every milestone.

---

## 2. Foundation (M0–M2)

### Already in the prototype

- [x] Chunked voxel world with procedural terrain (hills, beaches, water, snow
      caps, trees) and configurable seed
- [x] Block breaking/placing, raycast highlight, 9-slot hotbar, first-person
      movement (walk, sprint, jump, swim, fly)
- [x] Wandering critters with simple wander AI
- [x] Runtime asset pipeline: block atlas assembled at startup from individual
      PNG files, entity textures, window icon; strict error screen when assets
      are missing
- [x] Main menu with a live 3D procedural world backdrop
- [x] Saved Worlds screen: list with seed, edit count, play time and last
      played date; play, create, delete (with confirmation)
- [x] Create New World screen: name, optional seed (blank or 0 = random),
      automatic unique save names
- [x] World saves stored in `<exe_dir>/saved_worlds/*.wlw` (override with
      `WILDLANDS_SAVES` or `--saves DIR`), created automatically at runtime
- [x] Persistent player state: position, view direction, flying mode, hotbar
      slot, 36-slot inventory, play time, created/last-played timestamps
- [x] Persistent block edits: world saves store player edits relative to the
      procedural generator and re-apply them whenever chunks load. Version 4
      stores compressed, indexed region data and reads versions 1–3.
- [x] Save on pause ("Save World"), save and quit to title, save and quit to
      desktop, automatic save on window close, periodic autosave, atomic file
      writes (`.tmp` + rename), corrupt-file rejection
- [x] `make clean` keeps `build/bin/saved_worlds/`; `make distclean` wipes it
- [x] Strict depth-buffer clear fix for the 3D world behind 2D sky and menus
- [x] Mouse-capture guard so the camera does not jump when gameplay starts or
      resumes

### Options, input and polish (M2) — done

- [x] Settings screen with three tabs (Video / Controls / Gameplay): render
      distance, FOV, VSync, frame-rate limit, UI scale, clouds; mouse
      sensitivity, invert Y, smooth camera; volumes, weather particles, view
      bobbing, day length, autosave interval, debug overlay and help toggles
- [x] Settings persist in `<exe_dir>/config/settings.cfg` as human-readable
      text (atomic writes, written on first run so players can hand-edit)
- [x] Full key rebinding (12 actions) with click-to-rebind UI, conflict
      detection and `config/keys.cfg` persistence
- [x] Settings apply live (render distance re-streams chunks, FOV/sensitivity
      take effect immediately) and are reachable from both the main menu and
      the pause menu
- [x] HUD: F1 toggles help text, F3 toggles the debug overlay (coordinates,
      block/chunk position, biome, seed, chunk count, facing, time, weather)
- [x] HUD clock (in-game time of day + current weather) and UI-scale-aware
      hotbar rendering
- [x] World management: sort by recent/name, inline world rename, "Copy Seed"
      button (to OS clipboard), "Continue" tag on the most recently played world
- [x] World thumbnails: a snapshot of the current view is captured on every
      save and shown in the world list (saved_worlds/thumbs/)
- [x] Gamepad support: analog look/move with a configurable dead-zone, jump/
      descend/fly/hotbar buttons, enable toggle in Settings → Controls
- [x] Safer worlds: two-generation backup rotation (.bak/.bak2) written with
      every save, plus automatic recovery of interrupted `.tmp` writes at startup
- [x] Pause menu extras: statistics card (play time, blocks changed, distance
      traveled, chunks, biome, weather, autosaves) and "Open Saves Folder"
- [x] First-run welcome toast with the basic controls
- [x] Screenshot mode: F2 hides the HUD for one frame and saves a photo to
      `screenshots/`
- [x] Import and export a single world in a ZIP from Saved Worlds
- [x] Pixel-art title and controls, What's New, project links and credits
- [x] Optional guided tips for movement, building, crafting and shelter
- [x] Scaled menus, HiDPI, safe mode, Linux Mesa GPU selection and software
      OpenGL fallback, plus save-folder permission warnings

---

## 3. World generation and environments (M3)

### Exploring the expanded worlds

Create a world to use the new generator. Aim at the rift north of spawn and
press **G** to cycle through the Aether, the Hollow, the Beyond and the
surface. Their altitude offsets are +4,096, −4,096, +8,192 and 0 blocks.
The arena is part of world generation. Boss encounters and progression
belong to later milestones.

The new world screen and **F6** switch seasons on or off. Each season lasts
four in-game days. Save v5 preserves this setting, the clock and health.
Worlds imported from v1–v4 retain the classic generator.

### Terrain, biomes and landmarks

- [x] Biome climate maps with continentalness/erosion/weirdness axes, smooth
      biome edge transitions, and the full biome roster (savanna, jungle,
      badlands, swamp, rivers, coral reefs, mushroom islands, sky islands, …)
- [x] Biomes: plains, meadow, sunflower fields, forest, birch/autumn forest,
      dark forest, jungle, bamboo jungle, savanna, shrubland, desert, badlands
      (mesa), beach, stony shore, river, ocean (cold/temperate/warm/frozen),
      deep sea, coral reefs, swamp, mangrove swamp, taiga, snowy taiga, snowy
      plains, ice spikes, tundra, alpine peaks, snowy slopes, rocky mountains,
      highlands, volcanic wastes, basalt deltas, crystal fields, mushroom
      islands, enchanted groves, corrupted lands, floating sky islands
- [x] Multi-noise terrain with overhangs, cliffs, plateaus, mesas, spires,
      arches, sinkholes, dunes, deltas and waterfalls
- [x] Rivers and lakes carved by noise into the terrain, with flowing water
- [x] Flora per biome: trees (oak, birch, spruce, pine, acacia, dark oak,
      jungle, palm, willow, baobab, giant mushrooms, flowering and fruit trees),
      tall grass, flowers, ferns, dead bushes, cacti, sugar cane, kelp, coral,
      lily pads, berry bushes, vines, moss
- [x] Ore and mineral distribution: coal, iron, copper, tin, gold, redstone-like
      "ember", lapis-like "azurite", emerald-like "verdite", diamond-like
      "starstone", quartz, silver, platinum, uranium-like "voltaic", netherite-like
      "voidsteel", plus gems, crystals, clay, silt and salt
- [x] Caves and underground: 3D-noise cave systems, ravines, spaghetti and
      noodle caves, cheese caverns, giant drill-like worm tunnels, underground
      rivers and lakes, aquifers, dripstone/stalagmites, crystal geodes,
      amethyst-like geode chambers, mushroom caves, root caverns, lava lakes,
      underground forests, fossils and bone piles
- [x] Underground biomes: lush caves, dripstone caves, deep dark, crystal
      hollows, frozen caverns, magma chambers, forgotten catacombs
- [x] Structures: villages (multiple biome styles), pillager-like raider
      outposts, watchtowers, farms, windmills, campsites, tents, shipwrecks,
      ocean monuments, ruins (desert/taiga/jungle), temples and pyramids,
      witch-like huts, igloos, cabins, mineshafts, strongholds, dungeons,
      underground cities, ancient libraries, bridges, wells, shrines, portals,
      meteor craters, obelisks, giant trees, stone circles, abandoned labs,
      hidden bunkers
- [x] Sky dimension / "The Aether": floating islands, cloud seas, sky temples,
      unique flora and fauna
- [x] Deep dimension / "The Hollow": dark cavern world, lava oceans, obsidian
      towers, unique ores, dangerous creatures
- [x] Distant lands / "The Beyond": surreal end-game dimension with chorus-like
      forests, floating islands and a final boss arena
- [x] World boundaries/limits and far-lands handling (wrap or infinite with
      practical limits)

### Weather, time and atmosphere

- [x] Day/night cycle, sun, moon phases, stars, auroras, eclipses
- [x] Dynamic weather: clear, overcast, rain, heavy rain, thunderstorms with
      lightning, snow, blizzards, sandstorms, fog, wind gusts, rainbows
- [x] Seasonal cycles (optional world setting): spring growth, summer heat,
      autumn colors/leaf fall, winter snow cover and frozen water
- [x] Clouds (volumetric-style layers or stylised skyboxes), moving shadows
- [x] Temperature/humidity per biome feeding survival mechanics
- [x] Ambient particles: pollen, fireflies, falling leaves, snowflakes, ash,
      embers, spore blossoms, dust, water splashes, bubbles
- [x] Dynamic lighting: smooth block light, sky light propagation, coloured
      light sources, flickering torches/lanterns, emissive blocks, shadow maps
      or voxel-traced shadows, ambient occlusion
- [x] Water: improved transparency, refraction/wave shader, underwater fog and
      caustics, flowing currents, waterfall animations, swimming physics
- [x] Lava and other fluids with flow, damage and light

### Rendering and performance

- [x] Frustum culling, chunk sectioning (sub-chunk culling), greedy meshing on
      flat areas, face merging, texture arrays or bindless atlas support
- [x] Level-of-detail terrain and far-view silhouette rendering
- [x] Multi-threaded chunk generation, lighting and meshing with a job system
- [x] Occlusion culling and visibility graphs for caves and dense builds
- [x] Shader pipeline: wind sway for foliage, water, sky, weather, post
      processing (vignette, colour grading, underwater wobble, hurt flash)
- [x] Render-distance and performance presets (potato → ultra)

---

## 3.5. Scale foundation (M3.5)

### Coordinates and chunks

- [x] Store 16×16×16 cubes in a growable hash map keyed on three axes.
- [x] Use signed 64-bit coordinates. Nearby entities share a chunk origin
      and carry local offsets. Rendering, physics and targeting rebase together.
- [x] Use 16-bit block IDs, per-cube palettes and optional 16-bit state.
- [x] Test generation, edits, aiming and reloads at large positive and
      negative coordinates, below ground and high above the surface.

### Streaming and rendering

- [x] Workers generate cubes, propagate local light and build meshes from
      immutable snapshots. The graphics thread uploads current results.
- [x] Prioritize distance, gaze and speed. Skip uniform air and buried rock.
- [x] Draw mountains and village silhouettes in seven rings out to 4,096
      blocks. Full city generation belongs to the later settlement work.
- [x] Evict distant cubes under a 192 MiB resident cache limit, cap jobs
      in flight and give streaming a 3 ms budget per gameplay frame.
- [x] Render distance setting from 2 to 10 chunks (160 blocks) with five
      performance presets; distant silhouettes reach far beyond it.

### Storage

- [x] Store edited cubes in compressed regions by planet and dimension.
- [x] Save in the background with an atomic journal, checksums and two
      rotating backups. Include region contents in portable ZIP exports.
- [x] Migrate v1–v4 worlds to v5 on save. Test a world with 5,000,001 edits.

### Simulation

- [x] Run detailed entity physics near the player. Update distant village
      stocks, farm yields, caravan deliveries and faction totals by the minute.
- [x] Derive catch-up from the saved simulation clock, including offline
      time, when a settlement enters the active area.

Run `make test` for regression coverage and `make test-scale-large` for the
large-save test. The save layout and backup steps are in `README.md`.

---

## 4. Blocks, building and mechanisms (M4)

### First M4 pass — blocks, items, inventory and crafting (landed)

- [x] Block roster expanded to 62 types / 70 tiles on a 12x12 runtime atlas:
      stone-brick families (mossy/cracked/chiseled), bricks, glass, wool,
      spruce/jungle/acacia logs+leaves+planks, birch planks, tin/silver/
      azurite/verdite/starstone ores, dead bush, fern, red/brown mushrooms,
      yellow/blue flowers and the crafting table
- [x] New blocks wired into world generation: extra ore veins by depth, wood
      variants on their trees, expanded per-biome flora, village crafting
      table, and mossy/cracked blocks in ruins
- [x] Separate item system: block items reuse block IDs 1..61 as placeable
      items; non-block items (stick, coal, copper/iron/gold/tin/silver
      ingots, azurite, verdite/starstone/ember shards, plant fiber) live at
      IDs 96+ with their own 16x16 icons on a 4x4 runtime atlas, stack sizes
      and tooltips
- [x] Block drop table: grass drops dirt, ores drop ingots/shards/coal,
      tall grass/ferns/reeds drop plant fiber, dead bushes drop sticks, most
      blocks drop themselves; flora has no collision and breaks instantly
- [x] Dropped item entities: breaking a block spawns a small spinning item
      billboard with physics, block collision, a short pickup delay and a
      magnetic pull into the inventory
- [x] 36-slot inventory (9 hotbar + 27 storage) with stack merging/splitting,
      shift-click transfer between hotbar and storage, swapping, overflow
      handling and save persistence
- [x] Inventory/crafting screen (`I`): modal mouse-driven screen with a 2x2
      crafting grid (3x3 when a Crafting Table is within ~4.5 blocks), output
      slot, tooltips, held-stack cursor, right-click split/place-one and
      closing spills held/crafting leftovers as item drops
- [x] 15 starter crafting recipes: all five logs → planks, sticks, torches,
      crafting table, stone bricks, sandstone, mossy cobblestone, wool, glass
      and bricks, with tag ingredients (any planks / any log) and shaped
      matching that ignores empty grid borders
- [x] Save format v3: chunk-grouped palette-compressed edit records (only
      modified chunks stored) plus inventory and selected hotbar slot; v1/v2
      saves remain readable and upgrade on next save
- [x] New worlds start with a small kit (16 planks, 4 torches); old v1/v2
      saves load with an empty inventory and can gather by hand
- [x] Pure-C regression tests for storage (v1/v2 compatibility, v3 record
      grouping, inventory persistence, corrupt/truncated rejection) and for
      items/inventory/crafting/drops (`make test`)
- [x] Non-full block pass: flora and torches render as alpha-cutout cross
      models on a dedicated cutout mesh/material (no hard transparent cube
      faces), are targetable and breakable, can be replaced when placing, and
      use shape-aware selection outlines instead of a full-block wireframe

### Workshop and block library

The [workshop guide](README.md#workshop-and-building) covers controls, recipes,
signals and limits. Save v6 carries equipment, containers, text and six
2,048-cell templates per world. The catalog has 1,532 placeable blocks and
263 other items. The first-pass counts above describe the earlier build.

- [x] Expanded material families across the block library
      (stone, cobble, bricks, mossy/cracked/chiseled variants, planks, logs,
      stripped logs, leaves, sands, sandstones, terracotta, concrete, glass,
      wool, metals, crystals, organic blocks)
- [x] Shapes: slabs, stairs, walls, fences, fence gates, doors, trapdoors,
      pressure plates, buttons, levers, ladders, vines, chains, panes, bars,
      pillars, beams, arches, pillars, lanterns, torches, candles, campfires
- [x] Decorative: carpets, banners, paintings, flower pots, candles, bookshelves,
      chiseled/engraved blocks, runes, statues, furniture (tables, chairs,
      shelves, beds), windows and frames
- [x] Coloured families: 16+ dye colours for wool, concrete, glass, terracotta,
      candles, beds and banners
- [x] Special blocks: crafting tables, furnaces, smokers, chests, barrels,
      crates, anvils, grindstones, enchanting altar, brewing stand, cauldron,
      beehives, note blocks, jukebox, beacons, spawners, waystones, portals
- [x] Block states: rotation/facing, axis, half, open/closed, powered, waterlogged
- [x] Transparent and emissive rendering passes, cross-shaped plants, custom
      block models defined in external data files
- [x] Block tags and tool classes (mineable with pickaxe/axe/shovel/hoe/shears)

### Building tools and mechanisms

- [x] Redstone-like **Rune** circuitry: rune dust, repeaters, comparators,
      pistons (normal/sticky), observers, dispensers, droppers, hoppers, lamps,
      note blocks, daylight sensors, tripwires, target blocks, sculk-like
      vibration sensors, logic gates, clocks, counters, memory cells
- [x] Mechanical systems: gears, shafts, water wheels, windmills, belts, minecart
      rails (normal, powered, detector, activator), minecarts (chest, furnace,
      hopper, TNT-like), boats and rafts
- [x] Doors and gates with redstone control, drawbridges, elevators
- [x] Copy/paste building tools (survival-friendly "blueprints" + creative
      wand), symmetry/mirror mode, fill/replace commands, undo/redo in creative
- [x] Structure blocks / templates and saved build library
- [x] Lighting overlay helper and building grid in creative mode

---

## 5. Items, crafting, inventory and economy (M4–M5)

The shared features below have playable workshop implementations.
The grid handles 15 shaped recipes. The catalog handles station recipes.
The current mounts use the existing critter models and merchants operate
from stalls. Section 6 covers the separate survival progression work.

- [x] Proper item system separate from blocks (icons, stack size, rarity,
      durability, tooltips, item models)
- [x] Inventory screen with drag/drop, split stacks, shift-click transfer, hotbar
      rows, armour slots, off-hand slot
- [x] Containers: chests (double chests), ender-like linked chests, barrels,
      shulker-like bundles, backpacks, crates, safes, item frames
- [x] Crafting: 2×2 and 3×3 grids, recipe book with search and categories,
      crafting table, stonecutter, smithing table, loom, cartography table,
      fletching table, grindstone, cooking pot, campfire cooking
- [x] Tools & weapons: pickaxes, axes, shovels, hoes, swords, daggers, spears,
      hammers, bows, crossbows, shields, fishing rods, shears, flint & steel,
      buckets, spyglass, compass, clock, map, leads, saddles, horse armour
- [x] Tool tiers: wood, stone, copper, iron, steel, gold, starstone, voidsteel,
      crystal and special unique tools; enchantment slots and repair
- [x] Furnaces and smelting: fuel, recipes, blast furnace, smoker, coke oven,
      kiln, glassblowing, alloying
- [x] Food and farming: crops (wheat, carrots, potatoes, beetroot, corn, rice,
      pumpkins, melons, berries, grapes, tomatoes, cocoa, tea, coffee), farming
      tools, irrigation, fertiliser, greenhouses, orchards, beekeeping, honey
- [x] Cooking: recipes, stews, pies, bread, roasted food, buffs, feasts
- [x] Brewing/alchemy: brewing stand, bottles, herbs, potions (healing, speed,
      strength, invisibility, water breathing, fire resistance, night vision,
      leaping, regeneration, poison, weakness, slowness), splash/lingering
      variants, antidotes
- [x] Economy and trading: coins, villagers with professions and trade cycles,
      market stalls, travelling merchant, supply/demand, repair costs
- [x] Item transport: hoppers, chutes, conveyors, pipes (fluid/gas/item),
      filters, auto-crafting, storage network (optional advanced system)
- [x] Item enchantment/anvil rename, item frames, custom named items, written
      books and signs with editable text
- [x] Dyes, paints, decorative patterns, banner crafting, fireworks/rockets
- [x] Fishing: loot tables, fish species, treasure, fishing skill
- [x] Music discs and collectibles, archaeology (brushing dig sites), fossils

---

## 6. Survival and progression (M5)

- [x] Health, hearts, damage types, damage indicators, regeneration, death
      screen with cause of death and respawn options (save v7)
- [x] Hunger and saturation, eating times, food buffs/debuffs, starvation
- [x] Stamina for sprinting, heavy attacks and climbing; restful sleep
- [x] Temperature and wetness: cold/hot biomes, campfires, clothing/armour
      insulation, cooling items, deserts at noon, blizzards at night
- [~] Oxygen/drowning, water breathing, underwater pressure/visibility,
      swimming and diving equipment (drowning and water breathing are in)
- [x] Fall damage, fire/lava damage, freezing, lightning, cactus, thorns,
      suffocation, poison, status effects with particles and icons
      (every damage type, effect icons and three floating motes per active
      effect, each effect with its own tint)
- [ ] Armour sets with protection values, toughness, set bonuses, shields
- [x] Difficulty modes: peaceful, easy, normal, hard, hardcore; per-world
      settings; custom rules (keep inventory, mob griefing, day length)
      (day length: Default follows the global setting, or 2-60 minutes per
      world, saved with the world and applied on load)
- [~] Sleeping in beds to skip night/set spawn, phantoms/insomnia-like night
      events, dreams/nightmares (beds set spawn and skip the night)
- [x] Hunger/thirst optional per world ("relaxed", "survival", "brutal")
- [x] Combat: melee timing/cooldowns, critical hits, blocking, shield bash,
      knockback, dodging, bows/crossbows with charge, arrows with status tips,
      weapon enchantments on hit, critical weak points on creatures
      (the power enchantment is the only one until the enchanting rework)
- [ ] Stealth, sneaking, crouching, sprint-jumping, ledge safety, climbing
      ladders/vines, sweeping edge-like cleave
- [~] Progression: advancement tree, quests/objectives, journal, statistics,
      achievements, unlockable recipes, rare relics (sixteen saved statistics
      feed a tree of eighteen advancements with a Journal panel (`J`) and
      unlock announcements; eight recipes wait for an advancement; quests,
      objectives and relics as rewards are open)
- [x] Respawning, spawn points, death waypoints, gravestones and item recovery
      (optional rule) (respawn at bed or world spawn, the keep-inventory rule,
      a gravestone container buried where the player fell holding equipment
      first then inventory, a respawn message and a minimap waypoint for the
      session; keep-inventory skips the grave)
- [ ] Difficulty scaling the longer you stay in an area / venture deeper;
      regional difficulty and world tiers
- [~] First-night experience: an early hostile mob plan, basic shelter tutorials,
      tool progression hooks (cave crawlers come up at night near new players,
      the hint bar teaches the first crafts, and the advancement tree leads
      from wood to stone to steel; a dedicated first-night script is open)

---

## 7. Creatures, NPCs and AI (M6)

### Creature roster

- [~] Passive wildlife: sheep, cows, pigs, chickens, rabbits, horses, donkeys,
      mules, llamas, goats, deer, boars, foxes, wolves, cats, bears, penguins,
      seals, frogs, turtles, birds, butterflies, bees, fireflies
      (data-driven roster with sheep, pig, cow, chicken, rabbit, horse, goat,
      deer, fox, wolf and two critters, all on generated rigs; goats roam the
      mountains, deer the forests and meadows, foxes the forests at night and
      tame with bones; the rest of the list is open)
- [ ] Aquatic life: fish schools, salmon, cod, pufferfish, tropical fish,
      dolphins, squid, glow squid, jellyfish, turtles, crabs, octopuses,
      whales (ambient), sharks, guardians
- [~] Farm animals with breeding, feeding, growth stages and products (milk,
      eggs, wool, honey, truffles) (feeding with the kind's food starts love
      mode, two adults produce a baby that grows over five minutes, chickens
      lay eggs, a bucket on a cow fills with milk, shears on a sheep collect
      wool and both refill over a few minutes; honey and truffles are open)
- [~] Tameable pets & mounts: wolves, cats, parrots, horses, donkeys, llamas,
      exotic pets, rideable mounts, flying mounts, pack animals (wolves and
      horses and foxes are tamed by feeding; pets follow, sit on command,
      regenerate and are saved; cats, birds and flying mounts are open)
- [~] Hostile creatures: zombies, husks, drowned, skeletons, stray archers,
      spiders, cave spiders, creepers, slimes, magma cubes, witches, pillagers,
      vindicators, evokers, phantoms, blazes, ghasts, guardians, silverfish,
      endermites, shulkers, hoglins, piglins, wither skeletons (three on the
      roster: Hollow stalker, cave crawler, bone archer; they chase and wound
      on contact and the bone archer shoots arrows from a distance; the rest
      of the list is open)
- [ ] Biome variants and regional variants with distinct visuals/behaviour
- [~] Bosses: multi-phase boss encounters with arena mechanics, unique drops
      and music (e.g. Hollow Warden, Aether Colossus, The Engine, Ancient
      Dragon, Corrupted King) (two live: the Hollow Warden wakes in generated
      warden arenas — three phases of chase and ground slam, arrow volleys
      and crawler summons, faster — and the Aether Colossus wakes on crystal
      daises in quartz courts, slamming wider and firing crystal shards but
      summoning nothing; both carry a health bar and a unique drop, and the
      boss track cross-fades in; The Engine, Ancient Dragon and Corrupted
      King, arena locks and per-boss music are open)
- [~] Mini-bosses and optional elite creatures with modifiers (armoured,
      enchanted, explosive, regenerating) (one wild hostile in twelve is an
      elite with double health, half again the damage and guaranteed loot;
      named modifiers such as armoured or explosive are open)
- [~] Neutral creatures that retaliate or defend territory (wolves, bears,
      golems, guardian spirits) (wolves and horses turn on whoever hurts them
      and calm down after twenty seconds; bears, golems and territory are open)
- [ ] Rare creatures and roaming world bosses; legendary creatures tied to
      exploration and summoning rituals
- [ ] Critters and atmosphere creatures: ambient birds, insects, small animals,
      cave dwellers, deep-sea leviathans

### NPCs and civilisations

- [~] Villagers with professions, schedules, inventories, homes, workstations,
      families, dialogue and trading (every hut with a market stall gets a
      villager of the stall's trade — farmer, smith or weaver — who strolls
      in front of the hut by day, walks home at night, greets the player by
      name and time of day and opens the market's trade panel; inventories,
      families and workplaces beyond the stall are open)
- [~] Guards, wandering traders, bards, innkeepers, blacksmiths, enchanters,
      quest givers (one guard per village patrols between the centre and the
      watchtower, fights hostile creatures and turns on players who hurt
      villagers, and posts a daily bounty on one of the Hollow's kinds that
      pays in crowns; smiths trade at their stalls; every trade offers an
      errand — bring goods, or run a parcel to a colleague — for crowns and
      standing, accepted at the stall and handed over by talking; wandering
      traders exist as the evening market visitor; bards, innkeepers and
      enchanters are open)
- [~] Village simulation: gathering, farming, cooking, building, defending
      against raids, breeding, reputation system (villagers keep a day/night
      schedule around their home and stall, guards defend the village against
      night raids, and a reputation system tracks trades and hurt villagers;
      gathering, farming, cooking, building and breeding are open)
- [~] Factions and reputation: friendly, neutral, hostile factions; quests,
      bounties, faction rewards and consequences (one reputation with all
      villages: trades raise it, hurt villagers lower it, errands and
      bounties pay it out twice over, trusted customers pay a tenth less,
      distrusted players are refused and guards turn on them; separate
      factions are open)
- [~] Raids and sieges on villages; player-built settlements can be attacked
      and defended (optional per-world rule) (once a night a village within
      reach has a 50% chance of a raid: two to four Hollow creatures that go
      for the nearest villager or guard, fight the guards and leave at first
      light; sieges and raids on player settlements are open)

### AI and behaviour

- [~] Layered AI: needs (hunger, rest, safety), schedules, goals, personality
      traits, group behaviour, flocking and herds (hunger sends passive kinds
      grazing, day animals rest at night, herds keep together and spread out,
      anger spreads through a pack, wounded fighters retreat; personality
      traits, flocking and fuller schedules are open)
- [~] Navigation: A* / flow-field pathfinding in 3D voxel worlds, ladders,
      doors, bridges, obstacle breaking, terrain-aware movement, jumping
      (A* over the voxel grid with walking rules — step up one block, drop up
      to three, two blocks of head room — a search radius and a per-tick
      expansion budget shared by all creatures; blocked bodies slide along
      walls; doors are opened and wooden barriers chopped; ladder and vine
      shafts are climbed step by step, up and down, and hold a body that
      walks into them; bridges, gap jumping and flow fields are open)
- [~] Combat AI: line-of-sight, ranged/melee state machines, strafing, kiting,
      flocking reinforcements, retreating, calling for help, targeting
      priorities (line of sight gates every fight, melee kinds close in and
      attack at contact range, bone archers keep their distance and shoot
      arrows aimed with the gravity drop, wounded fighters back off and
      return, hurt kin rally nearby pack members; strafing, kiting and
      targeting priorities are open)
- [~] Interaction AI: open doors, break wood barriers, climb, swim, ride,
      gather food, use tools, flee fire, seek shelter at night (creatures
      open doors in their way, hostiles chop axe-breakable blocks after three
      seconds of pushing, passive kinds graze, day animals settle down at
      night, passive kinds flee burning blocks and head for cover — and wait
      it out — when it rains or snows; ladder shafts are climbed; swimming,
      riding and tools are open)
- [~] Day/night spawning rules, light-level checks, biome-specific spawns,
      despawn/performance budgets, mob caps (rules per kind: realm, biome
      group, day or night, herd size, per-kind and per-temper caps, despawn
      beyond 48/64 blocks; hostiles only spawn in the dark — no glowing block
      within six blocks — so a torch field keeps the night quiet)
- [x] Persistence of creatures (or region-based respawn) across save/load
      (save v8 keeps tamed animals and passive wildlife within 64 blocks of
      the player; hostiles and everything farther away return by rule)
- [~] Taming, breeding, training, pet commands (sit, follow, stay, attack),
      genetics/variation (taming, breeding with growth, sit and follow
      commands; stay/attack commands and genetics are open)
- [ ] Ecosystem simulation: predator/prey balance, grass regrowth, pollination,
      fishing population, creature migration (optional)

### Real 3D models and animations (art replacement)

All current creatures are temporary textured boxes. The final game targets the
quality bar of **Dead-Arrival**: real high-detail 3D models, textures, rigs and
purpose-made animations (walking, running, idle, turning, attacking, blocking,
getting hit, dying, eating, working, climbing, swimming, opening doors and
breaking wooden barriers). The placeholder critters stay until then.

- [x] Define a runtime model/animation format (glTF/GLB loader, skeletal
      animation, blending, animation state machines, attachment points)
- [ ] Build an animation system: 1D/2D blend spaces, root motion, upper/lower
      body layering, event triggers (footstep sounds, hit frames, barks)
- [~] Replace placeholder critters first, then every creature family
      (white and pink critters use a generated skinned rig with idle/walk/
      run/attack/hit/die; the Aether moth and Hollow stalker still use
      placeholder boxes, and no artist-made model exists yet)
- [ ] Boss and NPC rigs with expressive animations and cutscene hooks
- [~] First-person hand/held-item view models with equip/use/eat/attack
      animations for every tool type (one generated arm rig with idle, swing,
      place, eat and equip; held blocks and items are drawn at its attachment
      point; per-tool animations are missing)
- [~] Level-of-detail models and impostors for distant creatures (three
      levels: full animation, 30 Hz animation at 18+ blocks, sprite card at
      44+ blocks; no reduced-polygon mesh level yet)
- [x] A documented art pipeline (Blender export conventions, scale, pivots,
      collision proxies, animation naming, texture/material standards) so
      modders and artists can add new creatures (assets/models/rigs/README.md)
- [ ] Temporary procedural art remains in place, clearly marked as placeholder,
      until real assets are integrated

---

## 8. Enchanting, magic and skills (M7)

- [~] Enchanting system: enchanting table/altar, XP-like "essence" orbs,
      levels, lapis-like catalyst, enchantment offers, reroll, disenchanting
      (the altar offers three weighted enchantments that fit the held item,
      azurite is the catalyst, offers reroll for one azurite and sneaking at
      the altar disenchants; defeated creatures shake loose essence orbs that
      the altar drinks in place of azurite; enchantment levels are open)
- [~] Equipment enchantments: efficiency, sharpness, smite-like ("bane of the
      hollow"), protection (all elemental variants), unbreaking, fortune, silk
      touch, fire aspect, knockback, looting, power, punch, flame, infinity,
      mending-like ("mend"), thorns, respiration, aqua affinity, depth strider,
      feather falling, frost walker, soul speed, swift sneak, loyalty, riptide,
      channeling, multishot, piercing, quick charge, curse enchantments
      (eleven in: endurance, power, efficiency, bane of the Hollow,
      protection, fortune, silk touch, fire aspect, knockback, looting and
      feather falling, with their effects on combat, mining, drops, armour and
      falls; the rest is open)
- [ ] Enchanted book trading, loot and fishing; anvil repair and combination;
      grindstone removal
- [~] Magic system: wands, staves, scepters, spell books, scrolls, runes,
      crystals, sigils, mana and cooldowns (three crafted wands — ember, frost,
      storm — cast bolts that burn, chill or stun from a self-refilling mana
      pool with a cast cooldown; an Attuned caster pays a fifth less mana and
      an Overcharged one hits a quarter harder; staves, books, scrolls and
      sigils are open)
- [~] Spell schools: elemental (fire/frost/lightning/earth/wind/water), arcane,
      nature/druid, shadow/necromancy, light/restoration, blood, technomancy
      (fire, frost and lightning bolts exist as wands; every other school is
      open)
- [ ] Spell crafting: combine runes/essences into custom spells (projectile,
      area, beam, summon, buff, utility), spell slots and quick-cast wheel
- [ ] Altars, ritual circles, infusions, alchemical transmutation, golem
      crafting, summoning rituals
- [ ] Magic blocks: arcane workbench, mana pool, ley-line nodes, crystal
      capacitors, teleporters/waystones, portals, rune stones, magic lamps
- [ ] Enchanted biomes, creatures and bosses; magical crops and ingredients
- [ ] Relics and artifacts with unique passive/active powers
- [ ] Curses, corruption and cleansing; risk/reward dark magic paths
- [~] Skill/talent tree earned through play: mining, building, combat, farming,
      exploration, survival, magic, taming, trading (seven skills — mining,
      building, combat, farming, exploration, trading and magic — grow from
      the statistics the game already saves, so older saves start with their
      levels earned; levels 1-10 on a square-root curve, shown with pips in
      the workshop's Skills tab; survival and taming skills are open)
- [~] Skill perks: faster mining, extra drops, better trades, taming bonuses,
      cheaper enchanting, double jumps, dash, etc. (each skill carries a perk
      at level 4 and the miner, brawler and mage one at 7: Prospector mines
      15% faster and Vein Sense doubles one find in five, Scaffolder keeps
      one placement in ten, Brawler and Slayer add melee damage, Green Thumb
      grows crops a third faster, Strider moves 15% faster, Haggler talks
      prices down a tenth, Attuned casts for a fifth less mana and Overcharge
      hits a quarter harder; enchantments cover the rest, and the dodge and
      stamina systems the dash-like moves; taming bonuses and perk trees are
      open)
- [ ] End-game progression: hidden bosses, legendary weapons, prestige/reset
      mechanics with cosmetic rewards, new-game+ style world modifiers

---

## 9. Multiplayer (M8–M9, LAN first)

- [~] **LAN multiplayer**: host from the menu ("Open to LAN") and join via
      automatic LAN discovery or manual IP/port (pause menu entry, join screen
      with UDP broadcast discovery and manual `IP:port`, or `--host PORT` /
      `--join IP:PORT` on the command line; joining still loads a temporary
      copy of the host's world rather than the host's save)
- [~] Authoritative server model with client prediction and reconciliation,
      lag compensation, interpolation, tick-based simulation (the host is
      authoritative for block edits, chat, creatures, drops, projectiles,
      combat and inventories, validates every frame and streams entity
      snapshots at 10 Hz; clients predict their own movement and blend
      remote creatures, drops, arrows and players between updates; no
      reconciliation, lag compensation or server-side inventory validation)
- [~] Replicated entities, creatures, physics, block edits, inventories, item
      drops and containers (creatures, drops, arrows, block edits, player
      positions and inventories are replicated with a host-owned simulation;
      physics itself runs only on the host, and containers and machines are
      still local)
- [~] Player synchronisation: nametags, skins, animations, held items, chat,
      emote wheel, ping display (interpolated positions, facing and nametags;
      chat with T; no skins, animations, held items, emotes or ping display)
- [ ] Shared world saves (the host's saved world, or dedicated save folder)
- [~] Permissions: host controls, whitelist/blacklist, operator commands
      (kick, ban, teleport, time/weather, gamemode, give) (the host player
      and `--op` operators run /tp /time /weather /give /kick /ban, answered
      with clear refusals; no whitelist or in-game promotion)
- [~] Chat and commands: `/help`, `/tp`, `/time`, `/weather`, `/gamemode`,
      `/seed`, `/save`, `/stop`, tab-completion, command blocks (later)
      (/help /tp /time /weather /give /kick /ban are in with permissions;
      /gamemode /seed /save /stop, tab-completion and command blocks open)
- [ ] Multiplayer-safe building: spawn protection, claim/protection system,
      lockable chests/doors, trust lists
- [~] Dedicated headless server executable, config file, admin console,
      automatic saves, scheduled restarts, server browser for LAN
      (`--world NAME --server PORT --op NAME,NAME` serves without playing
      over a hidden window, autosaves and answers commands; it still needs a
      display session, and there is no config file, admin console or
      scheduled restarts)
- [ ] Co-op features: shared waypoints, voice-chat-ready hooks (external),
      party markers, shared quests
- [ ] Later: online play via direct IP/port forwarding/relay, account-free
      identity with optional accounts, matchmaking, server list
- [~] Netcode hardening: packet validation, rate limits, anti-cheat basics,
      version handshake, protocol versioning, replay/desync diagnostics
      (every frame is length- and shape-validated, malformed or host-only
      frames drop the connection, clients are rate-limited to 40 messages
      per second, the protocol AND game version are checked at hello and
      mismatches refused, banned addresses cannot reconnect; no anti-cheat
      or diagnostics)
- [x] Tests: automated two-client integration test over loopback (tests/net.c:
      one host and two clients join, move, edit, chat, share peer lists, get
      refused when full and leave; tests/workshop.c checks that workshop edits
      travel to the host and back)

---

## 10. Modding, data packs and resource packs (M8)

- [x] **Mod loader** built around the already-external assets and save format
      (mods are found, validated and merged at start-up; the title screen's
      Mods list shows every mod with its state, toggles mods with a click and
      saves the choice; data applies live, replaced assets need a restart)
- [~] Data-driven definitions (external text/binary data, not compiled in):
      blocks, items, tools, recipes, loot tables, biomes, structures, features,
      entities, behaviours, enchantments, spells, quests, dialogue, sounds
      (data packs add blocks, items, dialogue lines, loot rules, recipes and
      event rules at runtime; entities, biomes and behaviours are still
      compiled-in tables)
- [~] Resource packs: textures, models, animations, sounds, music, fonts,
      language files, UI themes, shaders, with pack selection and load order
      (every runtime asset resolves through the enabled mods before the base
      assets; the Mods screen selects packs and the folder listing sets the
      order)
- [x] Mod packaging format, manifest (id, version, dependencies, game version),
      discovery from `<exe_dir>/mods/` (manifest validation with version and
      dependency checks; see docs/MODDING.md and examples/more_kind_words)
- [~] Scripting API for gameplay logic (events, hooks, custom items/blocks/
      entities/spells/gui) with sandboxing, error isolation and hot reload
      during development (event rules in data/events.txt fire on defeats and
      trades, gifting items and showing a line; per-tick scripts, custom
      entities/spells/gui and hot reload are open)
- [ ] Optional native plugin ABI for performance-critical mods
- [ ] Mod config screens, keybind registration, translation strings
- [ ] Developer tools: in-game content browser, live asset reload, block/model
      viewer, animation previewer, world-edit commands, profiler overlay
- [~] Documentation, example mods, modding wiki and template project
      (docs/MODDING.md and examples/more_kind_words cover manifests, resource
      packs, data packs and events; the wiki and template are open)
- [ ] Versioned save/network compatibility for modded content; graceful
      handling when a mod is missing (placeholders, warnings, recovery)
- [ ] Mod distribution helper / community index (optional)

---

## 11. Audio and music (runs alongside all milestones)

- [~] Runtime audio system with categories (master, music, ambient, blocks,
      creatures, players, UI, weather) and spatial 3D sound (one audio module
      with master and music sliders, pitch jitter, distance attenuation and
      panning for placed sounds, pause ducking; separate category sliders are
      open)
- [~] Block sounds by material: footsteps, break, place, hit, fall, slide,
      water splash, swim, ladder climb, door/chest open, lever, piston
      (footsteps, break and place pick a per-material variant — stone, wood,
      grass, sand, glass — plus splash and door sounds; chests, levers and
      pistons are open)
- [~] Creature sounds: ambient calls, footsteps, attacks, hurt, death, idle
      vocalisations, boss themes and roars (hits, critical hits and defeats
      sound where the creature stands, the Warden roars when it wakes and
      its theme plays; ambient calls and vocalisations are open)
- [~] Player sounds: hurt, eat/drink, burp, level-up, enchant, portal,
      footsteps per surface, landing, splash (hurt, eating, footsteps,
      advancement and enchanting chimes, bow shots and splashes; drinking,
      per-surface footsteps, portals and landings are open)
- [ ] Ambient loops per biome and weather (forest birds, wind, rain, ocean,
      cave drips, jungle insects, volcanic rumble)
- [~] Dynamic adaptive music: menu theme, calm day exploration, night tension,
      underground, underwater, boss battles, victory stings, jukebox discs
      (generated day, night/underground and boss loops with cross-fades;
      menu theme, underwater, victory stings and jukebox discs are open)
- [~] UI sounds: hover, click, back, error, save success, menu transitions
      (windows chime when they open and refused actions buzz; hover, click,
      back, save success and menu transitions are open)
- [ ] Subtitles/closed captions for important sounds with directional hints
- [~] Audio settings sliders and device selection; volume ducking during pause
      (master and music sliders existed and now drive the audio; ducking is
      in; device selection is open)
- [~] In-house soundtrack and sound design plan; all audio loaded at runtime
      from assets/ so resource packs can replace it (every sound is a WAV
      under assets/audio loaded at start-up, so packs can swap them; the
      soundtrack itself is still a placeholder)

---

## 12. UI/UX, accessibility and localisation (M11, continuous)

- [ ] Unified UI style system: panels, buttons, icons, tooltips, toasts,
      scrolling, focus rings, keyboard/gamepad navigation everywhere
- [ ] Animated transitions between menu screens, subtle background parallax
- [ ] Loading screens with progress for big world loads/chunk generation
- [~] World map and minimap (toggleable), waypoints, death markers, biome map
      (a toggleable corner minimap (`N`) shows relief and material classes
      around the player; the map item's survey exists; waypoints, death
      markers and biome colouring are open)
- [~] Recipe browser, item/block encyclopedia, status screens (inventory,
      equipment, stats, advancements) (the catalog browses and searches every
      item — including mod items and blocks — and its details panel is an
      encyclopedia page: what the item makes, what it is used in, how the
      block is harvested and which mod it comes from; equipment and the
      journal with statistics and advancements exist)
- [~] Accessibility: UI scaling, high-contrast mode, colour-blind palettes,
      subtitles, reduced motion (disable camera bob/screen shake), FOV range,
      hold/toggle options for sprint/crouch/fly, text speed, screen-reader
      friendly menus, controller remapping, adjustable difficulty and damage
      (UI scaling, FOV range, key remapping, difficulty and the keep-inventory
      rule existed; high contrast, two colour-blind palettes, reduced motion
      and sound subtitles are in; tap-to-toggle sprint and flight are in
      (hold remains the sprint default); text speed and screen-reader
      friendly menus are open)
- [~] Localisation framework with runtime language files and font glyph
      coverage; initial languages plus community translations (language files
      under `assets/lang` load at runtime with English fallback and as the
      default; English, German and French cover the main menus, the mod list
      and the world list — multi-word strings translate too; most in-game
      texts and non-Latin glyphs are open)
- [ ] Input glyphs adapt to keyboard/mouse/gamepad and are rebindable
- [ ] Rich text for item tooltips and dialogue, icons inline, search/filter
- [ ] Consistent error screens with copyable diagnostics and log file path
- [~] Crash handler writing a report file with stack trace, version, world
      info and mod list (fatal signals write `crash_report.txt` next to the
      executable with time, signal, version, world name and seed; stack
      traces are open)

---

## 13. Engine, Nocturne migration and technical quality (M10, continuous)

- [ ] Refactor gameplay into clear modules/systems (world, simulation, render,
      input, UI, audio, save, network) with minimal coupling
- [x] ECS-like or component-based entity system for creatures, items, projectiles
- [~] Tick-based deterministic simulation separated from variable rendering:
      fixed 20 Hz or similar game ticks, interpolation, sleeping/acceleration
      when possible (e.g. furnaces/smelting) and chunk ticking tickets
      (done: 20 Hz entity tick with interpolation for creatures, drops and
      arrows; survival rules and machines run on their own fixed steps.
      Missing: idle devices are still evaluated every tick, no per-chunk tick
      tickets beyond skipping chunks without devices)
- [x] Indexed, compressed storage for modified chunks with recovery and
      migration from earlier save versions
- [~] Save editor/repair utility and automated save compatibility test suite
      (tests/storage.c loads real saves of every earlier version v7–v11 and
      checks the migrated fields; interrupted saves are recovered and tested.
      Missing: a standalone editor or repair tool)
- [~] Memory: arenas/pools for meshes, blocks, entities, avoiding fragmentation;
      leak-free world switching; sanitizer-clean test runs (fixed-capacity pools
      for creatures, drops, arrows and particles; the whole suite runs clean
      under AddressSanitizer and UBSan in CI and locally; no mesh arena, and
      leak detection is off because raylib frees at process exit)
- [ ] Performance: multithreading, SIMD-friendly meshing where useful, shader
      batching, frustum/occlusion culling, fast lighting propagation, fast
      noise; target 60+ FPS on modest hardware with reasonable render distance
- [~] Network-ready architecture so LAN multiplayer does not require a rewrite
      (LAN play was added as one module plus hooks in the edit path, with no
      rewrite of gameplay; only players and block edits are replicated)
- [~] Crash-resistant error handling (never silently lose a world) (saves are
      written to a temp file, flushed and renamed over the old one, two backup
      generations rotate, interrupted saves are recovered at start-up and a
      crash report is written; `--repair` salvages damaged worlds — unreadable
      regions are skipped and reported, a bad checksum alone keeps the data —
      into a new file beside the original)
- [~] Automated tests: unit tests (save, noise, crafting, inventory, AI
      utilities), save/load roundtrips, deterministic world generation
      snapshots, screenshot regression tests, input-scripted UI smoke tests,
      two-client network tests; CI builds and sanitizer jobs (17 test programs
      cover saves and migrations, items, crafting, survival, combat, bundles,
      the entity system, creatures, progression, enchanting, audio, language
      files, mods, the network loop, pathfinding, player input, scale/streaming/
      simulation/meshing/fluids and the workshop; three UI test programs drive
      menus and panels; `tools/ci.sh` and `.github/workflows/ci.yml` run build, tests and
      an AddressSanitizer+UBSan job. The gate also renders three menu scenes
      and compares them with committed baselines (mean and hot-cell tolerance,
      so driver noise passes and missing widgets fail), and plays a scripted
      smoke session through the real game (`--script`, tests/smoke.txt) with
      screenshots at each stop. Open: profiling overlays, and CI results could
      not be checked from the build sandbox's network)
- [ ] Profiling tools and in-game debug overlays (frame timings, chunk stats,
      entity counts, memory)
- [ ] **Nocturne migration**: incremental renderer/platform abstraction layer,
      port window/input/rendering/audio first, then run side-by-side feature
      parity checklist until Raylib can be removed; keep build instructions
      and save compatibility intact
- [ ] Mod loader integration with Nocturne's content and event systems
- [~] Platform hardening: Linux, Windows and macOS builds from the same source;
      packaging scripts; reproducible builds; optional `.desktop`/installer
      metadata (Linux and 64-bit Windows cross-compile from one source tree:
      `make windows` builds a static MinGW-w64 executable with WinSock LAN
      play and mods support, and CI cross-compiles and uploads it; the exe
      compiles and links warning-free but has not been run on Windows yet —
      macOS and packaging stay open)

---

## 14. Art direction and asset replacement plan

Current assets are deliberate placeholders: 16×16 procedural pixel block
textures generated by `tools/gen_assets.py`, simple box critters with 32×16
face textures, and a generated window icon. They exist to prove the runtime
asset pipeline and gameplay — they are not the final look.

- [ ] Define the final visual identity: stylised voxel world with rich,
      handcrafted-looking high-resolution texture packs (16×16, 32×32, 64×64
      and HD options) and consistent material language
- [ ] High-quality block textures with proper PBR-friendly maps later (normal/
      roughness/emission), animated textures (water, lava, leaves, portals,
      magical blocks)
- [ ] Real 3D models and rigs for every creature, NPC, item, tool, block entity
      and first-person view model, produced in Blender by artists (the project
      quality bar is Dead-Arrival's detailed animated characters — walking,
      attacking, breaking wooden barriers, etc.)
- [ ] Full animation sets per creature family
- [ ] VFX: particles, spell effects, weather, water, lava, fire, smoke, magic
      trails, hit sparks, block break particles per material
- [ ] UI art: crisp fonts, icons, frames, buttons, logo animation, world
      thumbnails, loading illustrations
- [ ] Original soundtrack and sound library
- [ ] Promotional art, screenshots, trailers and a showcase world
- [ ] All assets remain external and moddable; asset READMEs document formats
      and replacement guides
- [ ] Note: the programming work does not create Blender models; placeholder
      procedural assets are replaced once real artist-made assets are delivered

---

## 15. More ideas beyond the core plan (too many to list)

- [ ] Boats, sailing, fishing boats, submarines, airships, gliders, minecart
      networks and train-like logistics
- [ ] Dynamic trading economy, caravans, shipping routes, guilds and contracts
- [ ] Town building with villagers moving in, taxes, festivals and events
- [ ] Procedural quests, lore books, archaeology, museums and collectible sets
- [~] Seasonal events, weather disasters (meteor strikes, floods, volcanic
      eruptions), aurora nights, eclipse rituals (aurora nights are in: the
      sky shader waves a green-teal curtain whose strength cycles night by
      night, verified by screenshot; the disasters and rituals are open)
- [ ] Cooking competitions, farming contests, arena battles, racing courses
- [ ] Advanced agriculture: cross-breeding plants, orchards, apiaries,
      aquaculture, terraced farms
- [ ] Beekeeping, silk harvesting, mushroom farming, crystal growing
- [ ] Taming and riding dragons, giant wolves, birds, sea serpents
- [ ] Necromancy, summoning, golemancy, familiar companions
- [ ] Player-owned shops, signs, mail system, auction house (multiplayer)
- [ ] Replay system, world sharing, challenge modes, speedrun timer, seeded
      daily worlds, leaderboards (optional)
- [ ] Steam/itch.io-style release packaging, community servers, mod repository,
      wiki and issue tracker integration
- [ ] Demo/creative showcase world, modding jam and community contests
- [ ] Console/mobile ports considered only after PC release, if ever
- [ ] Whatever else the world needs — the roadmap is a compass, not a cage

---

## 16. Immediate next steps after the M2/M3 pass

1. ~~Build the settings/options screen and persist configuration.~~ (done)
2. ~~World-variety first pass: rivers, ravines, 12 biomes, flora, more
   structures (watchtowers, ruins), torch lighting, moon phases, biome
   weather.~~ (completed, including flowing water and biome edge blending)
3. ~~Finish the M4 block library, building tools and Rune systems.~~
   The shared items, crafting, farming and economy features are in §5.
4. ~~Make world saves chunk-based (store only modified chunks) so large worlds
   stay small; backup rotation already landed.~~ (completed with v5 regional storage and v1–v4 loading)
5. Replace the critter placeholder boxes with a skeletal animated model
   pipeline as the first step toward the Dead-Arrival quality bar.
6. Begin the renderer/UI abstraction that will eventually become Nocturne.
7. Add the audio system so the volume sliders in settings actually do
   something (block sounds, ambient loops, UI clicks).
