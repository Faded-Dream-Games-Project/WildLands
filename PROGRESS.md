# WildLands — progress log

Working log for the long autonomous sessions on WildLands. Read this first
after any context loss: it says what is finished, what is half done, which
decisions were made and the exact next step.

## Session 2 (started 2027-01-02, after the first session's report)

The first session (below) completed roadmap items 1–13 and left items 14–16
partial; CI passed on its final push. This session closes the open ends, in
this order (the user's list, numbered S1–S13 to avoid clashing with the
roadmap's own numbering):

| # | Item | Status | Notes |
| --- | --- | --- | --- |
| S1 | LAN in the menu | done | "Open to LAN" in the pause menu (free port 7777–7784, toggle to Close LAN), join screen with UDP discovery and manual IP:port, clear join errors |
| S2 | LAN shared world | partial | host owns and streams creatures, drops and projectiles (10 Hz snapshots, blended on clients); client commands for strikes (with acks), arrows, feeding, pickups and item drops; host owns inventories (joining kit + change sync); contact damage against remote players; interpolated remote players and creatures. Open: containers and machines still per-player, no reconciliation/lag compensation, trades and progression count locally, PvP off |
| S3 | LAN safety and control | done | every frame shape-validated, rate limit 40 msg/s per client, protocol+game-version handshake with plain-word refusals, kick/ban by address, /help /tp /time /weather /give /kick /ban with host+operator permissions, dedicated server via `--world NAME --server PORT --op ...` (hidden window), join screen takes a player name. Not done: whitelist, in-game op promotion, /gamemode /seed /save /stop, config file, admin console |
| S4 | Survival and combat leftovers | done | three effect motes per active effect (per-effect tint, pure and tested), day length as a per-world rule (Default or 2-60 min, save v12, applied on load and rules change), death buries a gravestone container at the fall spot (gear first, overflow drops), respawn message with the coordinates and a minimap waypoint for the session. Open: the waypoint is not persisted across reloads, grave contents are not protected from other players on a LAN |
| S5 | Creature leftovers | done | milking, shearing, light-level spawning, ladders (A*, physics, minds), fire panic, storm shelter, goat/deer/fox, debug census |
| S6 | Villages and quests | done | daily errands per trade (gather, deliver), guard bounties, accept/turn-in by talking, journal list, save v13; separate factions, villager inventories/families and a village economy stay open |
| S7 | Magic and skills | done | seven skills grown from saved statistics with perks at 4 and 7, a Skills tab, wand perks, essence orbs for the altar, save v14 for the cast count; remaining spell schools, staves, spell crafting, rituals, relics and curses stay open |
| S8 | Bosses and dungeons | done | the Aether Colossus (kind 19, crystal daises in quartz courts), plus three pre-existing boss bugs fixed: arenas never generated (landmark gate), the dais check read the wrong layer (bosses never woke) and arenas near arrival courts lost their dais; boss music and the bar were already there; dungeon types and three more bosses stay open |
| S9 | Modding | done | event scripting (defeat/trade rules that gift items and speak), data-driven blocks and items (ids above the built-ins, base's shape/tool/tile reused), a title-screen Mods list with live toggling that persists in the settings file, and the extended example mod; per-tick scripts, custom entities and mod config screens stay open |
| S10 | Audio and UI | done | per-material footstep/break/place sounds (stone, wood, grass, sand, glass), the catalog as an item/block encyclopedia (mod content included, usages and harvest hints), tap-to-toggle sprint and flight, and the de/fr/en translations of the new menus — including a fixed i18n key bug (multi-word strings never translated) and an English default (fresh installs used to start in German); biome ambience, creature calls, UI click sounds and in-game text translations stay open |
| S11 | Testing and tools | done | screenshot regression (three menu scenes against committed baselines with mean + hot-cell tolerance), a scripted smoke session through the real game (--script plays tests/smoke.txt: walk, inventory, catalog, pause, with screenshots), and a save repair tool (--repair salvages damaged worlds into '<name> (repaired).wlw'); profiling overlays stay open |
| S12 | Windows build | done (compile-verified) | net.c ported to WinSock (WSAStartup, closesocket, char* buffers, SHUT_RDWR/SD_BOTH, SO_REUSEPORT guarded), the raylib/windows.h symbol clashes fixed with NOGDI/NOUSER + LPMSG as raylib's own audio backend does, MinGW cross-build in `make windows` (own raylib copy, zlib compiled in, static exe with assets), and a CI job that cross-compiles and uploads the exe; the binary has not been run on Windows yet |
| S13 | Bigger world (stretch) | partial | aurora nights verified live (the shader's green-teal curtain cycles in strength night by night — 15,596 bright pixels on a peak night, none on a trough); the rest of the §15 wishlist (meteor strikes, cities, airships, extreme biomes) stays open |

Rules carried over: C99, runtime assets only, no new warnings, never
renumber block/item IDs, every older save loads, `[x]` only when it works in
the game and has a test, placeholders only from `tools/`, no GPU so no
performance claims, skip the Nocturne migration, commit+push per slice with
`make` and `make test` green first, no force pushes, no Co-Authored-By.

## Session 1 setup

- **Sync check (start of session):** no local copy existed, so the repository
  was cloned from `Faded-Dream-Games-Project/WildLands`. `git fetch` +
  `git status -sb` showed `main...origin/main` with a clean tree: nothing to
  pull or push. Work continues directly on `main`.
- Commit style: small slices, `make` + `make test` green before every push,
  no force pushes, no `Co-Authored-By` trailer (the user's standing rule).

## Sandbox notes (not part of the game)

The build sandbox has no root access and lacked the X11 extension headers
that the bundled raylib needs. The Debian `libxrandr-dev`, `x11proto-dev`,
`libxinerama-dev`, `libxi-dev`, `libxcursor-dev`, `libxfixes-dev`, `libgl-dev`,
`libglx-dev` and `libxext-dev` packages were downloaded with
`apt-get download` and unpacked under `/tmp/wl-deps` (no root, no new project
dependency). Builds use `CPATH=/tmp/wl-deps/usr/include` and
`LDFLAGS=-L/tmp/wl-deps/usr/lib/x86_64-linux-gnu` (kept in `/tmp/wl-env.sh`).

There is no GPU and no `xauth`, so `xvfb-run` cannot be used. UI tests and
screenshots run on a plain `Xvfb :99` display with Mesa software GL:

```sh
(Xvfb :99 -screen 0 1280x720x24 -nolisten tcp &)
DISPLAY=:99 make test-ui
DISPLAY=:99 build/bin/wildlands --seed 7 --frames 60 --screenshot /tmp/render/shot.png
```

Sanitizer builds: `CFLAGS="-O1 -g -fsanitize=address -fno-omit-frame-pointer
-I/tmp/wl-deps/usr/include" LDFLAGS="-fsanitize=address
-L/tmp/wl-deps/usr/lib/x86_64-linux-gnu" make BUILD=build-san BIN_DIR=build-san/bin
OBJ_DIR=build-san/obj` (`build-san/` is git-ignored).

## Push status

**Resolved after the final report.** The session's first token authenticated
but every push was refused (`403 ... denied to FemBoyGamerTechGuy`; most
likely missing *Contents: write*), and once its in-memory credential cache
expired no further push was possible in that session. The user then supplied
a replacement token: the cache was primed again and `git push origin main`
succeeded, so all 19 session commits (d9ba375..311ce79) are on GitHub.
That push also triggered the new CI workflow
(`.github/workflows/ci.yml`) for the first time. The token was used only
to authenticate git and was never written to a file, the remote URL or a
commit.

## Baseline (before item 1)

| Check | Result |
| --- | --- |
| `make` | OK, 0 warnings |
| `make test` | storage, items, bundles, scale, workshop: all pass |
| `make test-scale-large` | 5,000,001 edits committed and streamed: pass |
| `make test-ui` | menu/settings/sky and workshop UI tests: pass (Xvfb) |
| `--screenshot` smoke run | renders correctly under software GL |

Catalogue at baseline: 1,533 block IDs, 1,796 items, 239 tiles, save version 6.

## Decisions

- Survival rules live in a pure-C module (`survival.c`, no raylib or world
  dependency) that runs on a fixed 20 Hz step. `survival_env.c` samples the
  world into a `SurvivalEnv` once per frame. This keeps the rules testable
  without a window and gives item 3 (entity system) a tick rate to share.
- Health moved from `Player` into `Survival`; `Player.hurt` and
  `Player.exposure` are gone. Armour reduction and insulation are computed by
  `workshop_protection()` / `workshop_insulation()` so the gear system stays
  the single source of armour values.
- Potion effects map straight onto `StatusEffect` (same order as the potion
  kinds in `gear.def`); `Workshop.effects[13]` was replaced by the shared
  `Survival` ticks.
- Save version 7 appends the survival record after the workshop section.
  Versions 1–6 still load and get default survival values (tested).
- Difficulty is chosen on the new world screen, with `--difficulty NAME`, and
  changed later in **Pause → World Rules** (hardcore is locked). "Brutal"
  hunger mode adds thirst.
- Status effect icons are generated by `tools/gen_hud.py` into
  `assets/textures/ui/hud.png` and loaded at runtime like every other asset.
- Day length stays a global setting (not a per-world rule) for now.
- `--die TYPE` (testing flag) shows the death screen for screenshots.

## Item status

| # | Item | Status | Notes |
| --- | --- | --- | --- |
| 1 | Survival core | done | drinking (empty hand on water) added with item 2; effect particles and per-world day length still open |
| 2 | Combat | done | melee cooldowns/crits/blocking/bash/knockback/dodge, charged bows and crossbows, four arrow types, power enchantment on hit |
| 3 | Entity system | done | 20 Hz tick + interpolation for critters, drops and arrows; idle devices not yet skipped |
| 4 | Model pipeline | done | glTF rigs with cross-fades and state tables, attachments, 3 LOD levels, first-person hand; placeholders only |
| 5 | Creatures | done | roster of 13 kinds on rigs, spawn rules and caps, drops, breeding, taming, save v8; milking/shearing/light checks open |
| 6 | AI | done | voxel A* with a per-tick budget, needs, herds, combat states, doors and barriers, ranged archer; ladders, fire/weather fleeing and personality traits open |
| 7 | NPCs and civilisations | done | villagers with trades, schedules and homes in the generated villages, guards, dialogue, reputation, night raids, save v9; families, inventories, village economy, factions and quests open |
| 8 | Progression | done | 16 saved statistics, 18-advancement tree with a Journal panel and unlock notices, 8 gated recipes, save v10; quests, objectives and relic rewards open |
| 9 | Enchanting, magic, skills | done | 11-entry enchant table with altar offers, reroll and disenchant and real effects; 3 wands with mana; spell schools beyond three elements, staves, spell crafting, skill trees open |
| 10 | Bosses and dungeons | done | Hollow Warden boss with three phases in generated warden arenas, boss bar, unique drop, elites, save v11; more bosses, dungeon structures beyond arenas and boss music open |
| 11 | Audio | done | runtime WAV sound effects with jitter and placement, three adaptive music loops, volume and ducking, all generated by tools/gen_audio.py; captions, device selection, per-material sounds and a real soundtrack open |
| 12 | UI/UX, accessibility, localisation | done | high contrast, reduced motion, colour-blind palettes, sound subtitles, minimap, crash reports, language files (en/de/fr) with fallback; most texts untranslated, non-Latin glyphs, hold/toggle options, encyclopedia open |
| 13 | Modding | done | mod discovery with manifests, version and dependency checks, resource packs overriding any runtime asset, data packs for dialogue, loot and recipes, docs and an example; scripting, native plugins, mod screens, data-driven blocks/items open |
| 16 | Bigger world (stretch) | partial | maximum render distance raised from 8 to 10 chunks (Ultra preset), verified running at 10; the 5,000,001-edit save test passes with the v11 format (its build line had been broken by earlier items and is fixed). The scale foundation (roadmap 3.5) was already complete before this session; no other world-size work |
| 15 | Technical quality | partial | stricter warnings on by default and all fixed; the whole suite is clean under AddressSanitizer and UBSan (two real UB findings fixed); GCC static analyzer pass; `tools/ci.sh` + GitHub Actions workflow (build, tests, UI tests, sanitizer job, asset-consistency check), verified locally. Open: screenshot regression tests, scripted-input UI tests, save repair tool, arenas, Nocturne (skipped by request) |
| 14 | LAN multiplayer | partial | `--host PORT` / `--join IP:PORT` over TCP: joining players load the host's seed and clock in a temporary world, see each other as block figures with name tags, share block edits (host-authoritative) and chat (T); verified live with two game instances. Open: menu entry and LAN discovery, interpolation/prediction, shared creatures/inventories/containers, permissions and commands, dedicated server, rate limits |

Item 1 details: hearts/hunger/stamina/air/temperature HUD, damage types with
numbers and death messages, death screen (respawn at bed or world spawn;
hardcore has no respawn), fall/fire/lava/drowning/freezing/heat/suffocation/
starvation/thirst/poison/thorns/lightning damage, status effects with icons,
beds (spawn point + skip night), eating time, difficulty and rules, save v7.
Tests: `tests/survival.c`, v6→v7 migration in `tests/storage.c`, eating/bed/
gear in `tests/workshop.c`, rules screen in `tests/menu.c`.

Item 2 details: `combat.c` holds the weapon table (sword, dagger, spear,
hammer, axe, bare hands), critical rules (head hit or falling), the shield
bash, the dodge impulse, the bow/crossbow charge curve and projectile hit
tests. `Critter` now has hit points, knockback, stun and burn/venom/chill
timers; `critter_hurt()` applies hits. New items: Ember, Frost, Venom and
Voltaic arrows (appended to `gear.def`, so no existing id moved) with
fletching recipes. New keybind: Dodge (Left Alt). Tests: `tests/combat.c`
plus creature hits and an arrow flight in `tests/workshop.c`.
Projectiles were a plain array at first; item 3 moved them onto the entity
system.

Item 3 details: `ecs.c` is a small component store (`Ecs`: transform +
body components, handles with generations, 256 entities). `ecs_update()` runs
whole 20 Hz ticks (physics pass, then systems) and keeps the remainder as the
interpolation fraction; `ecs_render_pos()` interpolates. Critters, drops and
arrows each keep their table (`Critters`, `ItemDrops`, `Projectiles`) with an
`Entity` per row and run as systems (`critters_tick`, `drops_tick`,
`projectiles_tick`); `main.c: simulate()` runs them once per frame for both
the menu backdrop and the game. Decisions: entity generations start at 1 so a
zeroed handle is never valid; `reset_entities()` in main.c empties every table
before the store is re-created between worlds; the floating-origin shift is
applied at once (`ecs_shift`), not deferred; a dead creature whose table row is
reused before the next tick has its body released immediately; arrows use the
averaged-velocity gravity from the combat tests. Tests: `tests/ecs.c`
(handles, components, tick counts, interpolation, creature/item/projectile
physics, shifts) and the workshop test now runs a real entity tick with the
arrow flight.

Item 4 details: `src/rig.c` wraps raylib 6.2's glTF loader
(`LoadModel`/`LoadModelAnimations`, `UpdateModelAnimationEx` for blending):
a `Rig` is the shared asset (model, clips, the game's state table, the
distance card) and a `RigPlayer` the per-entity playback (clip, time,
cross-fade, automatic return to a follow-up state, batched updates at
distance). `tools/gen_models.py` writes the placeholder rigs
(`critter_white.glb`, `critter_pink.glb`, `hand.glb`) and the distance cards
with the Python standard library; the drop-in format is documented in
`assets/models/rigs/README.md`. White and pink critters now use the rigs
(idle/walk/run by pace, hit on damage, a death animation before the body is
removed); the moth and the stalker keep their placeholder boxes.
`src/viewmodel.c` draws the first-person arm in camera space with the held
block (textured cube) or item icon at `attach_hand`, and animates swings,
placements, eating and equipping from workshop events. Decisions: raylib
bakes the mesh node's transform into vertices, so the generator puts the
mesh on an identity node with the skeleton below it; glTF quaternions are
(x, y, z, w) while raylib's `Transform` is also (x, y, z, w) — the generator
keeps (w, x, y, z) internally and converts at the boundary; the hand is drawn
with the depth test disabled after the rest of the 3D scene. No new
dependency (cgltf is bundled inside raylib). Tests: `tests/rig.c` (loading,
playback timing, cross-fades, attachments, LOD, rendering, view model) runs
in `make test-ui`.

Item 5 details: `src/creatures.def` holds one row per kind (name, model,
size, health, damage, speeds, temper, realm/biome-group/day-night spawn
rules, weight, herd size, cap, drops, breeding and taming food, products)
and `src/creatures.c` the pure rules (habitat groups per biome, eligibility,
weighted pick under caps, drop rolls, feeding rules). Roster: snow/blossom
critter, Aether moth (procedural), sheep, pig, cow, chicken, rabbit, wolf,
horse, Hollow stalker, cave crawler, bone archer — all but the moth on rigs
from `tools/gen_models.py`. entity.c: `spawn_one` picks a kind by rules and
caps (passive 30 / neutral 8 / hostile 14 near the player, per-kind caps,
herds of 1–4), neutral kinds turn on the player when hurt, passive ones
flee, hostiles chase and wound on contact (`critters_threat` in main.c),
tamed pets follow, teleport when left behind, sit on command (empty hand)
and regenerate; feeding (breed food → love mode → baby, grows over 300 s;
tame food → chance per feeding) lives in `critter_feed`, called from the
workshop's use-item path; chickens lay eggs; drops appear when the death
animation ends. Save version 8 appends `CreatureRecord`s (tamed + passive
wildlife within 64 blocks). Decisions: day/night only matters on the
surface (the other realms have no sun); `CreatureRecord` lives in its own
header (`creature_record.h`) to avoid an include cycle save.h → creatures.h
→ world.h → save.h; new items Raw Meat, Leather, Bone and Egg were appended
to gear.def (ids unchanged); `MAX_CRITTERS` rose to 96. Tests:
`tests/creatures.c` (roster integrity, habitats, spawn rules, weighted
picks and caps, drops, feeding), v7→v8 migration and record roundtrip in
`tests/storage.c`, feeding/breeding/taming/threat/save-restore in
`tests/workshop.c`. Sanitizer build and all suites clean.

Item 6 details: `pathfind.c` is pure navigation logic over an "is this cell
solid?" callback: `ai_find_path` (A* with a binary heap, 1200 nodes, 64
waypoints, 24-block search radius, per-call node budget), `ai_step_ok`
(step up one block, drop up to three, two blocks of head room),
`ai_ground_cell`, `ai_line_walkable` and `ai_line_of_sight`. `main.c` gives
every tick a shared budget of three route searches (`AI_PATHS_PER_TICK`);
`steer_toward()` in entity.c walks straight when the line is clear and
otherwise follows the route's waypoints, recomputing at most every 1.5–2.5 s
or when the target moves to another cell. Minds (`critters_tick`): hunger
rises and sends passive kinds grazing for three seconds; day animals settle
at night; anger spreads to kin within 12 blocks so packs rally; wounded
hostiles back off for four seconds; the bone archer stands its ground at
4+ blocks and shoots every 2.2 s, aiming high by the gravity drop over the
flight (the old fixed +1.5 lead overshot at close range); tame pets follow
from six blocks out, or from two when a wall still separates them. Blocked
bodies open doors in their way (every half second, via `machine_use`) and
hostiles chop axe-breakable blocks after three seconds of pushing (via
`world_edit`), and give up a stale route after 2.5 s. Creature physics now
slide along walls per axis instead of stopping dead — that alone fixed
followers snagging on wall corners. Decisions: the A* treats bodies as
points with head room (no width), which the sliding step makes good enough;
arrow speed and gravity are named constants (`ARROW_SPEED`,
`PROJECTILE_GRAVITY`). Tests: `tests/pathfind.c` (straight and detour
routes, walls, steps and drops, radius and budget limits, line checks) and
the minds block in `tests/workshop.c` (a follower routes around a wall
within the budget and ends on the player's side; an archer's arrow wounds
the player — only outside creative mode and peaceful difficulty — while a
sheep in the line of fire is untouched). Open: ladders, gap jumping,
swimming, strafing/kiting, fleeing fire and weather, personality traits.

Item 7 details: villagers and guards are two roster kinds (`CRE_VILLAGER`,
`CRE_GUARD`, generated rigs `villager.glb`/`guard.glb`) that never spawn in
the wild (no realm bits, weight 0). `critters_villages()` (entity.c) places
them: every hut of a village near the player whose market stall block exists
gets a villager of the stall's trade (profession = the stall's merchant
index: farmer, smith, weaver), with the hut's centre as home; a village gets
one guard whose patrol runs between the village centre and the foot of the
watchtower. Hut and village positions come from the existing terrain
functions `village_cell`/`village_hut` (now declared in ecology.h), so no
blocks are scanned. Minds (`npc_mind`): villagers stroll in front of their
hut by day, now and then standing at their stall, and walk home at run speed
at night or when a hostile is within ten blocks; guards chase hostiles
within 14 blocks and strike once a second (`critter_hurt_ex(..., player =
false)`), hunt the player while angry, and otherwise patrol. Melee hostiles
go for the nearest villager or guard when it is closer than the player;
raiders (flag `raid`) despawn at 80 blocks instead of 48 and leave at dawn.
Raids: once per night at 20:00–22:00 a village within 40 blocks has a
`RAID_CHANCE` (50%) chance of 2–4 Hollow creatures landing 14–20 blocks from
its centre; the game reports a new raid through `critters.raids`.
Talking (`workshop_talk`, also reached with the use key) greets the player
with a deterministic name ("Aldo the smith"), a time-of-day line and the
trade, and opens the existing TRADE panel with the villager's merchant row;
guards answer instead. Standing (`WorkshopData.reputation`): +1 per trade,
−8 per villager struck (`workshop_npc_struck`, which also angers guards
within 24 blocks), −10% prices at 20 or more, refused below 0, angry-looking
guards below 0. Save v9 appends reputation (biased u16) and up to 16
`NpcRecord`s (kind, profession, position, health, home and work in world
coordinates); `npcs_collect`/`npcs_restore` handle them and plain creature
records skip NPC kinds. Fixes found on the way: creature yaw now stays
wrapped in [-π, π]; neutral creatures no longer turn on the player when a
creature hurts them. Decisions: villagers do not alter hut blocks (no beds
added) — "home" is the hut's centre cell; NPC kinds keep `cap 1` so the
roster test's rule holds; the spawner only acts on chunks that are already
generated (it checks for the stall block). Tests: roster rules for NPC
kinds (`tests/creatures.c`), v7→v9 and v8→v9 migration plus NPC record
roundtrip (`tests/storage.c`), and a minds block in `tests/workshop.c`
(night walk home across the wall, day stroll, guard defeats a raider, a
raider wounds the nearer villager, guards angered by a hurt villager,
talking opens the trade, trade raises standing and prices drop, refusal
below zero, striking costs standing, collect/restore of NPCs, and the
village spawner on a generated seed-1 world: one villager at the stall
matching its trade plus one guard, idempotent, out of reach from afar).
Sanitizer build and all suites clean. Open: families, villager inventories,
farming/cooking/building economy, more professions, factions, quests,
raids on player settlements.

Item 8 details: `progress.c` is pure progression logic. `Stats` holds
sixteen `uint64` counters (`Stat` enum); `Progress` adds a 32-bit unlock
word. `ADVANCEMENTS[]` is the data-driven tree (id, name, description, stat,
goal, `requires` = the id of the previous step); `progress_add()` bumps a
stat and returns the first advancement that unlocks, `progress_next()`
reports the rest in tree order, `progress_fraction()`/`progress_value()`
feed the Journal. Realms are a bit mask (Realm Walker counts bits). Recipe
gates are a small table in progress.c (`recipe_gate()`): steel and coke
wait for Deep Down, bow and crossbow for Hunter, saddle, lead and horse
armour for Beast Friend, shears for Green Thumb; `workshop_make()` refuses
locked recipes with the advancement's name and the catalog shows it.
Hooks: block edits (`build_single`), crafting, market trades, defeats
(`workshop_defeated`, called from melee and arrow hits), pickups
(`DropsContext.progress`: items and logs), taming, sleeping in a bed,
fishing, harvesting, damage/deaths/realms (tracked in `workshop_tick`
from the survival state) and distance (whole blocks in main.c). The
Journal is a new panel (`J` toggles it) listing every advancement with
progress and a statistics footer; unlock notices go through `feedback()`
at most every 1.5 s. Save v10 appends the statistics and the unlock word
(unknown bits dropped on load); v7, v8 and v9 files still load
(migration tests updated for the longer tail). Decision: no experience
points or levels — the advancement tree is the progression, matching the
roadmap's wording; regional difficulty is left open. Tests:
`tests/progress.c` (tree integrity, unlock order and requirements, realm
bits, gates name real advancements), v9→v10 migration and roundtrip in
`tests/storage.c`, and the hooks in `tests/workshop.c` (edits count, a
locked recipe refuses and names its advancement, unlocking opens it,
trades and defeats count). Sanitizer build and all suites clean.

Item 9 details: `enchant.c` replaces the altar's two fixed slots with a
table of eleven enchantments (bit, name, description, which item groups
accept it, offer weight); `ENCH_ENDURANCE` (1) and `ENCH_POWER` (2) keep
their old meaning so existing items in saves are unchanged. `enchant_targets`
groups items by tool kind (armour pieces, bows, tools and weapons; wands and
utility items take none), `enchant_fits` adds the rules (nothing twice,
Fortune and Silk Touch never together), `enchant_offers` draws up to three
distinct weighted offers with an LCG seeded from the world and stops at
`ENCH_MAX_PER_ITEM` (3). The altar (`tune` → `workshop_enchant_open`) opens
the new ENCHANT panel: the item, its enchantments, the offers with their
cost in azurite (`enchant_cost`: 1 + what is carried), a reroll button and
disenchant; sneaking at the altar strips everything. Effects: Bane and
Knockback in `combat_melee` (Bane only counts against Hollow creatures —
`strike` divides it out otherwise), Fire Aspect sets creatures burning,
Looting flags the creature for extra drops, Efficiency/Power speed mining,
Fortune doubles mined drops, Silk Touch drops the block itself, Protection
adds armour reduction (legacy Power on armour still counts), Feather
Falling on boots halves fall damage through `Survival.feather` (recomputed
each tick, not saved). Magic: three wands (`ITEM_WAND_EMBER/FROST/STORM`,
new `TK_WAND` tool kind, crafted from a stick, azurite and coal/ice/
starstone shard) cast bolts as the matching arrow kinds (fire, frost,
voltaic) at 26 blocks/s for 4 damage, costing 25 of 100 mana with a 0.8 s
cooldown; mana refills at 5 per second (`Survival.mana`, not saved) and
shows as a bar above the hotbar while a wand is held. Decisions: no
enchantment levels (bits only, as the item format has a 16-bit `mods`);
`feedback()` returns false by convention, so the new actions return their
own success. Tests: `tests/enchant.c` (table, fit rules, offers, costs,
lists) and workshop hooks (offers open and apply with azurite, disenchant,
effects in melee, feather falling, casting with mana and cooldown). Open:
essence orbs and levels, staves/scrolls/sigils, other spell schools, spell
crafting, altars and rituals, magic blocks, skill trees, curses, end-game.

Item 10 details: the Hollow Warden is roster kind 15 (`CRE_HOLLOW_WARDEN`,
reuses the stalker rig at 1.4×3.2 blocks, 240 hp, 8 damage, drops a
Warden Heart — new item `ITEM_WARDEN_HEART`, appended to gear.def with a
new generated HEART icon). `warden_arena_at()` (landmarks.c, declared in
ecology.h) places a paved 21-block court with four obsidian-and-ember
pillars and a runic dais in about a third of the Hollow's 128-block cells;
`landmarks_generate` builds it for the Hollow realm. `critters_bosses()`
(runs with the 4-second places timer) wakes the boss when the player is in
the Hollow within 14 blocks of a generated arena (its dais block exists)
and no boss is awake there; the game reports "The Hollow Warden awakens"
through `critters.bosses_woken`. Abilities on a clock (`boss_abilities`):
a ground slam when the player is within four blocks (through a new
`CritterContext.smite` callback; main.c applies mob damage), three-arrow
volleys and two crawler summons (max four alive) from 60% health, and a
faster clock and speed from 25%. A boss bar with its name draws in the HUD
while a boss is within 40 blocks. Elites: `ELITE_CHANCE` (8%) of wild
hostiles spawn with double health, `critter_damage()` ×1.5 (main.c's
contact damage now uses it), "Elite" in `critter_name()`, a 1.25× draw
scale and guaranteed loot. Defeating a boss counts `STAT_BOSSES_DEFEATED`
(save v11 appends it after the v10 progression section; `PROGRESS_STATS_V10`
marks the older layout) and unlocks "Warden Slayer". Fix found by the
test: NPC checks used "kind ≥ villager", which swallowed the new boss kind
(its id is higher), so the Warden chased and hit itself; NPC kinds are now
exactly villagers and guards (`CREATURE_NPC_LAST`). Tests: Warden roster
rules (`tests/creatures.c`), v10→v11 migration plus the longer tails in
the older migration tests (`tests/storage.c`), and a boss block in
`tests/workshop.c` (slam and approach in phase one, volleys and summons in
phase two, faster abilities in phase three, elites, the deterministic arena
lookup). Open: other bosses, dungeon structures with rooms and loot,
arena locks and cutscenes, boss music, named elite modifiers.

Item 11 details: `tools/gen_audio.py` (stdlib `wave`) synthesises 19
effects and 3 music loops (22050 Hz mono 16-bit WAV) into
`assets/audio/`, hooked into `make regen-assets` (2.5 MB committed).
`audio.c` loads them at start-up through raylib (`InitAudioDevice`; when
no device answers — as in this sandbox — everything is a silent no-op that
still counts requests), plays sounds with ±6% pitch jitter and
`audio_play_at` attenuates by distance (1/(1 + d/8)) and pans by the side
of the listener. Music: `audio_track_for(boss, night, underground)` picks
the track, `audio_update` cross-fades (two seconds out, two in) and keeps
the other loops silent. Volumes come from the existing master/music
sliders; `audio_set_duck` lowers everything to 35% outside play. Hooks in
the workshop and building code: footsteps while walking on the ground,
block break/place (placed), strike/critical/defeat (placed at the
creature), pickups (through `DropsContext.audio`), eating, hurt, windows
opening, refused actions in `feedback()`, bow release, enchanting,
advancements, raid and boss notices, splashes on entering water, doors
(use key). Decisions: WAV instead of OGG to stay dependency-free; the
existing procedural `tone()` for note blocks stays; no captions yet (the
`played[]` counters are kept for them). Tests: `tests/audio.c` checks
that every file exists and loads with the right format, that requests are
counted and nothing crashes without a device, volume clamping, ducking,
track choice and the cross-fade timing. Open: captions, device selection,
per-category sliders, per-material and creature vocalisations, menu and
underwater music, victory stings.

Item 12 details: Settings gained `high_contrast`, `reduce_motion`,
`subtitles`, `colour_blind` (0..2) and `language`, persisted in
settings.cfg (older files load with the defaults). `ui_apply_theme()` in
ui.c drives a `UiTheme` (amber, soft, mint, text, dim, panel) that the
workshop UI and panels use instead of constants: high contrast brightens
secondary text and darkens panels, palette 1 turns the green accents blue
and palette 2 yellow (red/green confusion); `reduce_motion` also switches
view bobbing off in `player_camera_settings`. Subtitles: `Audio` remembers
the last sound, its age and its side; `audio_caption()` writes "Hit
(left)" for 1.5 s and main.c draws it above the hotbar when enabled.
Localisation: `i18n.c` scans `assets/lang/*.txt` (sorted), loads
`English = translation` lines at runtime and `T("…")` falls back to the
English key; `en/de/fr` files cover the main menu, pause menu and panel
tabs. Minimap: `N` toggles a 32×32-column relief map in the corner
(brightness by height, tint by material class; water, lava, wood, earth,
plants, stone), refreshed every 0.4 s into a texture. Crash reports:
`crash.c` installs SIGSEGV/SIGABRT/SIGFPE/SIGILL/SIGBUS handlers that write
time, signal, version, world name and seed to `crash_report.txt` beside the
executable and re-raise. Decisions: the language setting is a file index
shown as a number (the option list has no enum labels yet); the minimap
uses material classes because the runtime has no per-block colour table;
translation coverage is deliberately small but the mechanism is complete.
Tests: `tests/i18n.c` (scan order, translations and fallback, missing
root, theme palettes, captions, crash report contents and failure). Open:
translating the remaining texts, glyph coverage for other scripts, hold/
toggle options, text speed, screen-reader support, item encyclopedia,
waypoints, stack traces.

Item 13 details: `mods.c` scans `<exe_dir>/mods/*/manifest.txt` (dirent;
folder order is the load order), parses `id/name/version/game_version/
depends`, skips mods made for another major.minor or with missing
dependencies (reason in `Mod.problem`) and keeps the enabled ones in a
static table (`mods_active()`). `mods_resolve()` looks a relative asset
path up through enabled mods before the base `assets/`, and
`mods_asset_under(root, fmt)` is the drop-in replacement for the old
`"%s/…", root` path builds: a mod's file wins, otherwise the loader gets its
own root back, so no loader depends on the scan having run (a first version
dropped the root and broke the i18n and menu tests; fixed before commit)
textures, entity cards, rigs, the hand, the title, HUD and icon sheets,
shaders, audio and language files all resolve through it. Data packs:
`data/dialogue.txt` (profession = line; a villager uses a pack line half
the time), `data/loot.txt` (creature | item | min | max; applied in
`release_corpse`), `data/recipes.txt` (name | w | h | output | count |
ingredients) appended to the crafting table through `crafting_recipe()`.
`docs/MODDING.md` documents the format and `examples/more_kind_words` is a
complete mod. Decisions: no new dependency (dirent is POSIX; raylib's
directory listing only returns files); mods are scanned before assets load,
so resource packs apply from the first frame; nothing about mods is saved
with the world yet (open). Tests: `tests/mods.c` builds four fake mods in a
temp folder (valid, missing dependency, wrong version, missing manifest)
and checks discovery and problems, asset override and fallback, and the
parsing of all three data pack files including bad lines and the crafting
table extension. Open: scripting API, native plugins, mod config and keybind
registration, in-game content browser and reload, data-driven blocks/items/
entities, saved mod lists and missing-mod recovery.

Item 14 details: `net.c` is a small TCP protocol (POSIX sockets and
pthreads, no library; not Windows-portable yet, the only new system
dependency this session along with dirent for mods). Frames are
`[u32 length][u8 kind][body]`; kinds are HELLO, WELCOME, REFUSED, POS, EDIT,
CHAT, PEERS, PING, PONG and BYE. A client sends HELLO with the protocol
version and its name; the host's game loop answers WELCOME (seed, origin,
clock, client id) or REFUSED (full, protocol) through `net_welcome()`.
Clients send their position ten times a second and block edits with their
author id; the host applies edits through its own game loop and echoes
them to everyone including the author, relays chat the same way, and
sends the full peer list (with names) to everyone ten times a second.
Malformed frames drop the connection; `SO_REUSEADDR` lets a host restart
at once. Game side: `--host PORT` opens the current world; `--join IP:PORT`
connects *before* the world loads and then builds a temporary copy of the
host's world (same seed and clock), so the joining player's saves are never
touched and both see the same land. `net_tick()` in main.c drains events:
edits apply with `applying_remote` set so they are not sent on again,
chat shows as "name: text", leaving players get a message, and a lost host
closes the session. Remote players are drawn as block figures with name
tags (`workshop_scene`/`workshop_hud`). Decisions: TCP rather than UDP
because edits and chat must arrive once and in order, and 10 Hz positions
are plenty for building together; no interpolation yet (remote figures
step at 10 Hz); each player keeps their own inventory, creatures, drops and
machines (not replicated); chat uses the existing message line. Verified
live under Xvfb with two instances (screenshots lan_host6/lan_client7:
the client without a seed rendered the host's seed-7 world and saw the
"Host" figure; the host saw the "Player" figure; logs showed join, peer
list, positions and leave). Chat typing reuses the tested text-entry
helper and the protocol path is tested, but typing itself was not driven
in a live run (no key injection in the sandbox). Open: menu entry
("Open to LAN") and discovery, interpolation/prediction, shared
creatures, inventories, containers and time/weather, permissions and
commands, rate limits, dedicated server, Windows support.

Item 15 details: the build now adds `-Wshadow -Wcast-qual
-Wmissing-prototypes` to `-Wall -Wextra` and is warning-free; the 13 fixes
were three shadowed names (one of them, in `recipes.c`, was a real trap:
renaming the inner variable exposed that the loop body had been reading the
shadowed outer `id`), eight const-discarding casts (the two creature
finders now return mutable pointers because callers hurt what they find;
`net_clients`/`net_client_name` take a mutable session since they lock it;
`world_edit_list()` gives the save snapshot a non-const alias) and a
missing header include. `-Wundef` was tried and left out: every report is
inside raylib's own header. UBSan over the whole suite found two real
problems, both fixed: `memcpy` was called with a null body for empty
frames (`send_simple`), and `projectiles_init` read `active` from an
uninitialised struct in two tests (the contract is now documented and the
tests zero the struct). AddressSanitizer and UBSan runs of all 17 test
programs are clean. GCC's `-fanalyzer` on the newer modules reports only
file-descriptor "leaks" through `net_close`, which does close every
descriptor (traced by hand); reading it did find one robustness gap, now
fixed: a failed thread start no longer joins a thread that was never
created, and closed descriptors are reset to -1. CI: `tools/ci.sh` (checks
that `make regen-assets` reproduces the committed assets, builds, runs
`make test` and `make test-ui` under `xvfb-run` when there is no display;
`sanitize` argument repeats it under ASan+UBSan) and
`.github/workflows/ci.yml` (push and pull-request jobs: build-and-test,
sanitizers). The script was run locally end to end in both modes (the
sanitizer mode keeps whatever CFLAGS/LDFLAGS the environment provides,
which the sandbox needs for its X11 libraries); the workflow itself
cannot run until pushes work. Decisions: `-Wdeclaration-after-statement`
(1,415 reports) and `-Wswitch-enum` were deliberately not enabled; the
roadmap lines for saves, memory, crash resistance, tests and network
readiness moved to `[~]` with what is missing; Nocturne migration and
Windows/macOS builds skipped (not verifiable here). Open: screenshot
regression tests and scripted-input UI tests, a save repair tool, mesh
arenas, real leak checking, platform builds.

Item 16 details: interpreted "bigger world" as how far the player can see
and how much world the save format holds, since the streaming, coordinate
and storage foundation (roadmap 3.5) was already complete. The render
distance setting now goes up to 10 chunks (`SETTINGS_RENDER_MAX`, the
"Ultra" preset; the default stays at 5), the 192 MiB resident cache cap
and the 3 ms streaming budget are unchanged, so the extra ring trades
frame rate for distance on machines that can afford it; the menu test
expects the new preset value and a 420-frame run at distance 10 rendered
without errors (screenshots distance10/distance10b; the sandbox has no
GPU, so this is a correctness check, not a performance measurement).
`make test-scale-large` (5,000,001 edits, streamed) passes in 5.7 s with
the v11 format after its link line was updated to the shared source list
(it had been broken since save.c started calling progress.c and
survival.c). Open: a measured performance pass on real hardware, more
structure types at distance, and a true world-size increase beyond the
2^55 coordinate limit is not needed.

S1 details: `net.c` gained UDP discovery: hosts answer probes on port
31920 (`net_discovery_announce`, a socket plus thread, `SO_REUSEADDR`/
`SO_REUSEPORT` so several hosts on one machine all answer) with
"WLDP1|<tcp port>|<players>|<name>"; a client scan thread
(`net_discover_start/list/stop`) probes 255.255.255.255 and 127.0.0.1 every
~1.5 s and keeps a deduplicated list under a mutex (names are sanitised:
control characters dropped, '|' replaced by a space). The main menu has a
seventh button "Join LAN Game" (layout grew a row; the test's Play/Settings
clicks moved with it), the join screen lists discovered games (click twice to
join) with a manual `IP:port` field and Connect/Back, and the pause menu got
"Open to LAN"/"Close LAN" (grid re-arranged: Save & Quit is now the right
half of a pair row). WELCOME carries a flags byte (bit 0 = the host's
seasonal-terrain setting, so joined worlds match; older hosts decode without
it). main.c: `lan_open`/`lan_close` (announce stops before the session
closes, discovery name = the world's name), `start_joined_world` extracted
from the `--join` path and shared with the new MENU_EVENT_JOIN_GAME handler
(failures land on the join screen with the reason: unreachable, no answer,
refused with the host's reason). Joining while joined, or opening a second
world while a client, is refused with a message. i18n: "Join LAN Game",
"Open to LAN" and "Close LAN" are translated (de/fr) and the i18n test
count moved to 14. Verified live under Xvfb: a hosting instance's world
("Forest World", 1 playing) appeared in a second instance's join screen
(screenshot s1_join.png); the pause menu screenshot shows the new entry
(s1_pause.png); `--join` to a dead port prints "Could not reach a host at
127.0.0.1:7778". Tests: the discovery round trip incl. pipe-stripping and
disappearance after announcing stops (tests/net.c), the join screen open/
manual-connect/Back and the OPEN_LAN button (tests/menu.c — net.o joined
its link line). Note: LAN discovery cannot be verified across real machines
in this sandbox; loopback (127.0.0.1 probe) and the broadcast path share
the code.

S2 details (first slice): the host now owns the world's entities. Protocol
additions (net.c): NET_STATE (a 10 Hz snapshot of up to 64 creatures, 48
drops and 24 arrows with slot, kind, flags, health, absolute position, yaw
and speed; frames grew to 4 KB and the event queue shrank to 64 because
NetEvent carries the snapshot inline), NET_STRIKE/NET_ACK (a client sends
its own combat math for a creature; the host applies it and answers whether
the creature died — the client flashes its local copy and counts the defeat
on the ack), NET_FIRE (the host spawns a client's bow shot or wand bolt),
NET_PICKUP/NET_GRANT (drops are host-owned; a client requests, the host
removes and grants the stack), NET_DAMAGE (host-side contact damage against
each client, 1 s rate limit, scaled by the host's difficulty; the client's
own armour applies on arrival), NET_FEED, NET_INV in both directions (the
host assigns the starter kit on join and mirrors every change at 0.5 s via
a CRC check), NET_DROP_CMD (a client's mined block drops spawn host-side)
and NET_NOTICE (raid and boss announcements broadcast to clients).
src/remote.c: remote_snapshot/apply/blend — the client's tables mirror the
host's by slot (a changed kind or item teleports rather than slides),
transform-only ECS entities (no local physics), per-frame exponential
smoothing toward the snapshot targets, rig states driven by the snapshot
speed, hurt/burn/dying timers for visuals. simulate() on a client runs the
ECS tick machinery with zero systems and the blend pass instead of the
three simulation systems; the local threat check is skipped (the host
sends NET_DAMAGE instead). Remote players blend between POS/PEERS updates
(workshop_peer_moved/render_pos, 0.12 s). Local movement is predicted by
construction: the client moves itself and the host never corrects it.
Fixes found by tests: NET_PICKUP's decoder expected FEED's 3-byte body and
dropped the connection; NET_GRANT's decoder demanded DROP_CMD's length;
net_send_fire wrote 33 bytes into a 30-byte buffer (a real
-Wstringop-overflow warning — frame bodies now carry size comments).
Verified live under Xvfb (screenshot s2_client.png): the client rendered
the host's figure AND the host's sheep, blended, with the "starter kit"
message from the host's inventory assignment. Open: containers and
machines per-player (a later slice if time allows), reconciliation/lag
compensation, host-validated inventory math, trades/progression shared,
PvP.

S3 details: net.c hardening — every frame is decoded under per-kind shape
checks (a malformed frame drops that client), the host thread accepts only
client-speakable kinds (a host-only kind from a client is a protocol
violation), each client has a token bucket (burst 30, refill 40/s; POS at
10 Hz plus commands stays far below) and "flood" refusals, HELLO now carries
the game version after the name and `net_expect_version` makes the host
refuse mismatches ("version"), bans are an address table checked at accept
(so banned clients cannot reconnect), and net_kick/net_ban_client/
net_client_ip/net_client_version expose control to the game. NET_WORLD
broadcasts the host's clock and weather (so /time and /weather reach
everyone) and NET_TELEPORT moves one client's player. src/command.c: the
parser for /help /tp /time /weather /give /kick /ban (multi-word item
names with an optional trailing count, weather by the game's own names,
clear usage errors) plus `command_allowed` (host player and --op operators
run host-only commands; /help and /tp are open to everyone). main.c: chat
submission moved out of the workshop into `lan_chat` (commands run locally
when hosting, travel to the host otherwise; the host executes a client's
command and answers with a notice), `lan_command` executes each kind
(teleports move the host player or send NET_TELEPORT, /give resolves names
via the new items.c `item_from_name`, kick/ban resolve player names to ids),
`--name` names the joining player (the join screen gained a name field),
`--op NAME,NAME` lists operators, and `--world/--load NAME --server PORT`
runs the dedicated server: a hidden window keeps the simulation, autosave
and network ticking with no input, the parked host player neither takes
damage nor starves, and commands/answers are logged to stderr (its
console). The crash handler steps aside under WILDLANDS_NO_CRASH_HANDLER=1
so sanitizers can report. Two real bugs found while verifying live (both
fixed): the NET_STATE decoder demanded 26 bytes per drop but drops encode
22 — with several drops on the wire the client's reader rejected the frame
and dropped the connection (the earlier "mystery disconnect"); and
command_allowed was handed `char[8][16]` cast as `char*[]`, so strcmp read
string bytes as a pointer — the ASan server crashed in strcmp and clients
were wrongly refused ("Only the host may do that"); operators are now a
real pointer array. Verified live under Xvfb: `--server` + client join with
`--name Tester`, the client's `/time day` (Tester is an --op) was allowed,
executed host-side, and the reply "Time set to 0.00" appeared on the
client; the server log shows both command executions and stayed up. Tests:
tests/command.c (parsing, limits, usage errors, permissions), the net test
gained version refusal, ban-by-address, flood cut-off and the WORLD/
TELEPORT round trips; the remote test covers WORLD/TELEPORT too, and the
menu test's Connect click moved with the join screen's new name field.

S8 details: the Aether Colossus is kind 19 (appended, so older saves load),
    on the horse rig at 300 health and 9 damage, hostile and never wild
    (weight 0), dropping its Core (a new appended item, 1811 before it) and
    amethyst. colossus_arena_at() mirrors warden_arena_at() with its own
    hash salts: one cell in three, a quartz court with six crystal spires
    and a crystal dais; critters_bosses() now dispatches on the realm —
    Hollow daises wake the Warden, Aether daises the Colossus — and the
    colossus kit diverges in boss_abilities(): a wider slam (radius 5) and
    a two-shard volley from phase two, but no summons. The wake notice and
    the LAN broadcast now name the boss that woke. Three pre-existing bugs
    surfaced while live-testing and are fixed: (1) boss arenas were placed
    behind landmarks_generate's generic-landmark gate, so arena chunks
    returned early and no arena ever generated — both arenas now generate
    wherever their cell puts them; (2) the wake check compared the block
    one below the runic dais, so no boss could ever wake (Session 1's bar
    tests spawned bosses directly and never caught it); (3) arenas within
    64 blocks of a realm's arrival court lost their centre to the court's
    early return — such sites are now rejected outright. Verified live
    under Xvfb with the debug census: standing on a crystal dais in the
    Aether showed "Creatures: Aether Colossus 1" with the boss bar up, and
    standing on a runic dais in the Hollow ended in "You were slain by
    Hollow Warden" — the strongest kind of proof. Known open end, noted
    honestly: a warden arena can generate under a low hollow roof (one in
    six probed on seed 41 was buried; the dais still generates and the
    boss still wakes, but the fight is cramped) — a clearance check needs
    roof-height access the arena picker does not have. Tests: the roster
    row and the 20-kind loop (creatures), the colossus fight — wake,
    phase-one slam at radius 5, phase-two shards with no crawlers, the
    name and damage (workshop) — and arena determinism for both kinds.

S7 details: skills live in src/skills.c, pure and stateless on purpose: every
skill counts one or two of the saved statistics as experience (exploration
divides distance by ten), so nothing new is saved and every older save opens
with its levels already earned. Seven skills on a square-root curve (level 2
at 25 xp, 4 at 225, 7 at 900, 10 at 2025): mining, building, combat, farming,
exploration, trading and magic. Perks at level 4 — Prospector (mine 15%
faster), Scaffolder (one placement in ten is free), Brawler (+1 melee
damage), Green Thumb (crops grow a third faster: the growth tick runs every
24 ticks instead of 32), Strider (+15% move speed on top of the survival
factor), Haggler (market prices a tenth lower, stacking with reputation) —
and at 7 for three of them: Vein Sense (one find in five doubles), Slayer
(+2 melee) and Overcharge (wand bolts 25% harder). Magic counts wand casts,
a new statistic appended in save v14 (older saves read zero; migration
tests strip it both ways), and Attuned at level 4 cuts the mana cost of a
cast by a fifth. The workshop gained a fourth tab, Skills, with level pips
and the perks (the tab array now maps panels explicitly — CATALOG + i no
longer holds). Essence orbs close the roadmap's "essence orbs" gap: a new
appended item (1810 before it, ids never renumber) dropped by one defeated
creature in four, which the altar drinks one-for-one in place of azurite.
Honest note: like S6's panels, no live screenshot of the Skills tab was
taken (opening a tab needs a keypress and a click); the panel is verified by
the UI test, which types B, clicks the tab, sets a statistic and renders
the pips. Tests: tests/skills.c (curve, caps, dual-stat farming, the
exploration scale, well-formed rows), the storage test's v14 roundtrip and
v14→v13 migration, the workshop test's Haggler and Attuned checks (real
market prices, real casts with a real projectile pool), and the UI case.

S6 details: quests live in src/quest.c (pure: no raylib, no world) with the
state in WorkshopData.quests, saved as save version 13 (one section of four
quests plus a completed count appended after the day length; all older
saves load with an empty log — migration tests strip the section both ways
and refuse a quest of an unknown kind). Every giver has one quest slot: the
three trades and the guard. Offers are derived, not rolled —
`quest_offer(seed, day, giver, target)` hashes the world seed, the day and
the giver, so re-talking shows the same errand until it is accepted; the
farmer/smith/weaver ask for a basket of their own goods (three to eight,
paid at double the piece price) and about one offer in four is a delivery
to the nearest villager of another trade (passed in by name and home so no
world types leak into the module); the guard posts a bounty on cave
crawlers, bone archers or Hollow stalkers (two to four, eight crowns a
head). Talk drives everything: talking to a villager hands a finished
errand in on the spot (items taken, crowns paid, two standing), otherwise
the errand rides along with the trade panel — an Accept button under the
goods when none is running, the task and its pay while one is; the guard
opens the new QUEST panel (offer, Accept bounty, or progress) and pays out
bounties on talk; kills tick a matching bounty along in
workshop_defeated; deliveries only complete at the villager they are
addressed to (matched by home). The journal lists the running errands and
the completed count under the statistics. Open ends, noted honestly: no
live screenshot of the panels was taken — aiming at an NPC blind in a
headless run is not practical — so the flow is proven by the workshop test
(real accept/turn-in/delivery/bounty functions against real critters) and
the UI test (the trade row's Accept click, the guard's board and the
journal, rendered and clicked in a real window); quests are host-side in
LAN play like trades (a client's local quest log is its own); the
delivery-quest UI names the addressee but the journal line does not say
which village they live in. Tests: tests/quest.c (determinism, well-formed
offers for every giver over many seeds and days, delivery odds, hunt
progress and capping, texts), the storage test's v13 roundtrip and
v13→v12 migration, and the workshop test's end-to-end accept → gather →
deliver → bounty flow.

S5 details: milking and shearing live in `workshop_milk()`/`workshop_shear()`
(the use path aims a bucket at a cow or shears at a sheep): the bucket
becomes milk, wool goes straight into the inventory, babies never produce,
and the product timer gates both (two minutes for milk, three for wool).
Light-level spawning: `critters_spot_dark()` (entity.c) says a cell is dark
when no emissive block sits within six blocks sideways or five above, and
`spawn_one` refuses hostile kinds at lit spots — a torch field keeps the
night quiet. Ladders, end to end: `ai_step_ok` accepts climbing, holding
and descending inside ladder/vine shafts without solid ground (`AiGrid`
gained a climb callback; A* also generates the vertical steps within a
shaft column), `EcsWorldOps` gained the same callback and `step_creature`
clings — vertical speed moves the body, gravity stays off, falls into a
shaft brake to a slow slide, a ceiling stops the climb — and the mind turns
a vertical waypoint into climbing speed while suppressing sideways drift
(the player's ladder handling was already there). Fire panic: passive kinds
within four blocks of lava or a campfire get `fire_flee` and run the other
way for two seconds. Storm shelter: when it rains or snows, exposed passive
kinds walk to the nearest covered cell within four blocks (and the trek now
outranks the wander drive) while sheltered ones wait it out; a pre-existing
engine limitation remains — the column-based ground query freezes bodies
under low solid ceilings, so trekkers press against the shelter's edge
rather than step under it (physics backlog). New kinds 16-18: goat
(mountains/snow, neutral, reuses the sheep rig), deer (forest/meadow,
passive, horse rig), fox (forest/snow at night, neutral, wolf rig, tames
with bones at 25%) — appended, so every older save loads. The debug overlay
gained a census line (total plus the four most numerous kinds). Verified
live under Xvfb with the census: seed 99 day showed "Deer 7", seed 41 night
in the taiga showed "Fox 4" (with rabbits, wolves and cave crawlers), seed
41 day in the mountains showed goats among the sheep — `--time` now also
applies to the spawn that follows a `--pos` override (the night flag was
stale before). Tests: milk/shear refusal, refill and baby gates plus the
dark-spot geometry (workshop); fire panic, its decay after escaping the
fire, the storm trek and the sheltered wait all through `critters_tick`
(workshop, on a built platform); ladder rules, whole routes up and down a
shaft, a blocked shaft and the no-ladder refusal (pathfind); shaft cling,
climbing, braking and the ceiling cap (ecs); spawn rules for the three new
kinds and the roster loop over 19 kinds (creatures).

S4 details: `effect_particle()` in survival.c is the pure source for status
effect motes (three per active effect; instant effects like healing show
none; every timed effect has its own tint; the orbit/rise/fade is
deterministic from (effect, index, time) so the renderer and the test
agree), drawn by main.c as small cubes around the player when particles
are on. WorldRules gained `day_length_min` (0 = follow the global setting,
else 2-60 minutes): the rules screen cycles it as a fifth row, save v12
appends it after the boss statistic (all older versions load; migration
tests updated and a new v11→v12 one added), and it is applied on world
load, on rules-done and (only for worlds on Default) when the Settings
slider changes. Death: `place_gravestone()` (main.c) finds an air cell at
or above the feet, places BLOCK_GRAVESTONE (a new appended block id with a
generated tile: rounded slab, engraved cross, turf), registers its Store,
broadcasts the edit on a LAN, and `workshop_bury()` (workshop.c) copies
non-empty stacks into it — equipment first (hardest to replace), then
inventory, STORE_SLOTS=27 of them; enter_death then drops whatever the
grave could not take, so nothing is kept or lost silently
(keep-inventory and creative skip all of it; joined clients keep their
items because only the host may place the block — noted as open). The
death position (already saved since v7) now sets `has_death`: respawn
prints "Your items rest at X, Y, Z" for five seconds and the minimap
draws a marker at the spot (clamped to the map edge with an arrow when
out of view) until the session ends. Verified live under Xvfb: a fresh
world with the starter kit died from a fall, and loading the saved world
showed the gravestone in the grass exactly at the death spot (screenshots
s4_death/s4_grave). Tests: effect motes (survival), day-length migration
and roundtrip (storage), rules-screen cycling (menu), gravestone block
invariants and workshop_bury's ordering/overflow (workshop).

## Next step

Session 2 is complete: S1-S12 done (S12 compile-verified, not run on
Windows), S13 partial as above. The final report covers it. For the
next session, the natural order: run the Windows build on a real
machine (or fix whatever CI's new windows job reports), then §15's
meteor strikes as a weather-driven event, and the §13 profiling
overlays.

S12 details: the cross toolchain was unpacked without root (apt-get
download + dpkg -x into /tmp, like the X11 deps) — x86_64-w64-mingw32
gcc 14 (posix flavour for pthreads). net.c now compiles for WinSock:
WSAStartup runs lazily before every socket(), closesocket via a
sock_close macro, char* buffer casts, MSG_NOSIGNAL=0, SHUT_RDWR mapped
to SD_BOTH, setsockopt's const char* fourth argument, and SO_REUSEPORT
stays POSIX-only (Windows has SO_REUSEADDR). The raylib/windows.h
clashes (Rectangle, CloseWindow, ShowCursor, LoadImage) resolve with
NOGDI/NOUSER plus the LPMSG typedef raylib's raudio uses; crash.c
guards SIGBUS (MinGW has none). `make windows` builds raylib for
Windows in deps/raylib-win (PLATFORM_OS=WINDOWS), compiles zlib into
the minizip archive (ZIP_WITH_ZLIB=1 — no system zlib for the cross
link), and links a static build-win/bin/wildlands.exe (the mingw driver
appends .exe to extension-less outputs, so the whole chain targets the
.exe name; -static avoids the winpthread DLL). objdump shows the
expected imports (WS2_32, GDI32, USER32, WINMM, SHELL32, msvcrt) and
the Linux build/tests stay green after the net.c changes. The zlib
fetch gained a GitHub-releases fallback (byte-identical tarball) after
this sandbox's proxy replaced zlib.net's with an HTML error page.
CI gains a windows job (cross-compile + artifact); running the exe
(Wine was attempted: the prefix needs more unpacked runtime than the
sandbox provided) is open — hence [x]-with-a-caveat, honestly
compile-verified only.

S11 details: tools/compare_shots.py scores a render against its
baseline on a 64-cell grayscale grid — mean difference and the fraction
of cells changed hard — so driver noise and the first-run toast pass
(both were flaky first drafts: the title backdrop was dropped for the
shaded screens, the backdrop seed pinned with --seed, the config file
pre-created) while a blacked-out row fails (verified by hand).
tools/screenshot_check.sh renders the settings screens (both tabs) and
the mod list; UPDATE=1 refreshes the baselines in tests/shots/. The
game gained --script (wait/key/move/click/shot/quit, injected as raylib
automation events, exit code 2 on an unknown command);
tests/smoke.txt walks, opens the inventory, catalog and pause menu with
a screenshot at each stop, and the CI gate asserts the four files exist.
save_repair (save.c) reads the manifest tolerantly — regions whose
blobs fail are dropped from the index and the edit list, the first
failing tail section resets what follows, a CRC disagreement is
reported — then rewrites the salvaged data via the normal save writer
as its own world; read_regions grew a repair mode and the header
adoption moved into a shared adopt_header (repair used to lose the
name/seed/position until the test caught it). The CLI flag --repair
resolves the saves folder before InitWindow, so it works headless.
Tests: storage (repair scenarios: dropped region, CRC-only damage,
dead header, missing file), and the gate's two new steps run live
(green locally three times in a row for the screenshots).

S10 details: blocks classify into five sound materials
(block_material in blocks.c: name classes first, then the tool — an axe
means wood — with stone as the fallback; mod blocks follow their base).
audio_block/audio_block_at play a per-material variant of step, break
and place when assets/audio has <sfx>_<material>.wav (15 new generated
WAVs; mods can override them like any asset); footsteps read the block
underfoot, breaking and placing pass the edited block, shearing plays
the wool variant. The catalog's list moved to workshop_catalog_list
(workshop.c) so the UI and tests share one filter, and it now includes
mod items and blocks; the details panel gained "From the <mod> mod"
(mod blocks/items remember their origin), "Mined with a pickaxe"-style
harvest hints and a "Used in:" line backed by crafting_used_in
(crafting.c). Settings gained Tap-to-Sprint and Tap-to-Fly (player.c:
a tap latches sprinting until the next tap; hold-to-fly keeps you
airborne only while the key is down; the gamepad trigger follows the
same mode). i18n keys keep their spaces now — the old parser truncated
at the first word, so the German workshop hint never showed — and the
language default is English (index 1; fresh runs used to load German
because the file list sorts de first). Tests: audio (variant files,
materials, selection), input (new program: hold/tap sprint, fly toggle
and hold via automation events), workshop (catalog list with mod
content, used_in), i18n (39 entries per language, multi-word keys),
menu (the two new settings rows), mods (origin fields).

S9 details: mods gain data-driven blocks and items (blocks.txt, items.txt;
a block reuses its base's shape, tool and tile — block_face_tile routes
mod ids to the base) and an event scripting layer (events.txt: defeat and
trade rules gift items and show a line; wired into workshop_defeated and
market_trade). Runtime ids: mod items at ITEM_COUNT+i, mod blocks at
MOD_BLOCK_FIRST+i = ITEM_COUNT+MOD_BLOCKS+i so a block's item form keeps
"item id == block id" without colliding with gear ids (before the fix,
the first mod block's item def aliased the Stick). mods_load_data now
registers blocks/items of all enabled mods first, so recipes, loot,
events and /give can name a mod's own content; item_from_name resolves
mod keys and block keys. The title screen gained a Mods entry (8 rows
now): the list shows each mod's state, a click toggles, the choice is
saved as disabled_mods in the settings file and applied by rescanning
(no world is loaded at the title, so ids may shift safely; resource-pack
swaps still need a restart, noted on screen). Toggling is deliberately
not offered in the pause menu. Startup now reads the settings file before
the first mods scan (the disabled list used to be ignored on launch).
--menu-screen accepts "mods". Verified live: the screen lists More Kind
Words 1.1.0 as Enabled; /give and --edit place kind_brick, which renders
pixel-identically to its base; a probe confirmed all six example data
files parse with events resolving. Tests: mods (registry, ids, events,
disabled round trip), menu (mods screen clicks, new row geometry),
workshop (defeat and trade hooks gift and speak).

Nothing further in this session: all 16 roadmap items have been worked
through in order (items 1–13 done, 14–16 partial with the gaps listed
above). Next candidates, in order of value: get pushes working and run
the new CI on GitHub; finish LAN play (menu entry, discovery,
interpolation, shared creatures and containers); screenshot regression
and scripted-input UI tests; a save repair tool; scripting API for mods.
