# Modding WildLands

WildLands loads every mod it finds in `<game folder>/mods/`. A mod is a folder
with a `manifest.txt`:

```
id = more_kind_words          # unique, used by other mods' "depends"
name = More Kind Words        # shown in the mod list
version = 1.1.0
game_version = 0.4            # major.minor of the game this mod is made for
depends =                     # comma-separated ids of mods that must be present
```

Mods whose `game_version` does not match the running game's major.minor, or
whose dependencies are missing, are skipped with a reason.

## The mod list

The title screen has a **Mods** entry. It lists every mod found with its
version and state (enabled, disabled, or the reason it was skipped), and a
click toggles a mod on or off. The choice is saved in the settings file
(`disabled_mods`) and applied straight away: data packs and event rules load
or unload immediately. Replaced textures and sounds are read when the game
starts, so those need a restart. Toggling is only offered at the title screen
— inside a world, block and item ids must not shift.

`Open Mods Folder` shows the directory the game scans.

## Resource packs

Any file a mod places under its folder with the same relative path as a game
asset replaces that asset when it loads — textures, models, sounds, music,
shaders and language files alike:

```
mods/more_kind_words/textures/entities/critter_white_card.png
mods/more_kind_words/audio/hit.wav
mods/more_kind_words/lang/de.txt
```

With several mods providing the same file, the first mod in the folder
listing wins. Nothing is compiled in; the base `assets/` folder stays intact.

## Data packs

A `data/` folder inside the mod adds rules in plain text. Blocks and items of
all enabled mods register first, so every file below can name them.

- `dialogue.txt` — `profession = line` for villagers (`farmer`, `smith`,
  `weaver`). When a mod provides lines, a villager uses one half the time.
- `loot.txt` — `Creature | item | min | max`: an extra drop for that kind
  of creature (names as they appear in the game, or `#id`).
- `recipes.txt` — `name | width | height | output | count | ingredients`
  with the ingredients listed row by row, `-` for an empty cell.
- `blocks.txt` — `key | Label | base block`: a new placeable block that
  reuses the base's shape, tool and tile.
- `items.txt` — `key | Label | base item | max stack`: a new item that
  reuses the base's icon and kind.
- `events.txt` — event rules, the scripting layer (below).

Anywhere an item is expected you can use its in-game name (`Gold Ingot`), a
`#id` number, a block key (`stone_bricks`), or a key your mod defined. New
blocks and items get ids above the built-ins, so save files and `/give`
commands keep working; a world saved without the mod shows its blocks as
"Missing block" until the mod returns.

## Events: the scripting layer

`events.txt` holds rules that react to the game:

```
# event match | give item count | say text
defeat * | give kind_charm 1 | The forest spirits leave you a charm.
trade Wool | give kind_brick 2 | Your wool is woven into kind bricks.
```

- `defeat` fires when you defeat a creature; `match` is the creature's name
  or `*` for any.
- `trade` fires when you sell to a villager; `match` is the item's name or
  `*`.

The first matching rule wins. It gifts the item (a built-in, a mod item or a
mod block) and shows its line on screen. That is the whole API for now —
scripts that run every tick or add UI are still open; see `roadmap.md`
section 10.

See `examples/more_kind_words` for a complete mod using all of the above.
