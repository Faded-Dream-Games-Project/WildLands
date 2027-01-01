# Modding WildLands

WildLands loads every mod it finds in `<game folder>/mods/`. A mod is a folder
with a `manifest.txt`:

```
id = more_kind_words          # unique, used by other mods' "depends"
name = More Kind Words        # shown in lists
version = 1.0.0
game_version = 0.4            # major.minor of the game this mod is made for
depends =                     # comma-separated ids of mods that must be present
```

Mods whose `game_version` does not match the running game's major.minor, or
whose dependencies are missing, are skipped with a reason.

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

A `data/` folder inside the mod adds rules in plain text:

- `dialogue.txt` — `profession = line` for villagers (`farmer`, `smith`,
  `weaver`). When a mod provides lines, a villager uses one half the time.
- `loot.txt` — `Creature | item | min | max`: an extra drop for that kind
  of creature (names as they appear in the game, or `#id`).
- `recipes.txt` — `name | width | height | output | count | ingredients`
  with the ingredients listed row by row, `-` for an empty cell.

See `examples/more_kind_words` for a complete mod.

## Not yet available

Scripted gameplay (events, custom blocks, entities or spells), native
plugins, mod configuration screens and a content browser are open; see
`roadmap.md` section 10.
