# WildLands — progress log

Working log for the long autonomous session started 2027-01-02. Read this
first after any context loss: it says what is finished, what is half done,
which decisions were made and the exact next step.

## Session setup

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
`LDFLAGS=-L/tmp/wl-deps/usr/lib/x86_64-linux-gnu`.

There is no GPU and no `xauth`, so `xvfb-run` cannot be used. UI tests and
screenshots run on a plain `Xvfb :99` display with Mesa software GL:

```sh
(Xvfb :99 -screen 0 1280x720x24 -nolisten tcp &)
DISPLAY=:99 make test-ui
DISPLAY=:99 build/bin/wildlands --seed 7 --frames 40 --screenshot /tmp/render/shot.png
```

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

- (none yet beyond the setup above)

## Item status

| # | Item | Status | Notes |
| --- | --- | --- | --- |
| 1 | Survival core | in progress | next: see "Next step" |

## Next step

Start item 1 (survival core): add a pure-C `survival.c` (health, hunger,
stamina, temperature, wetness, air, status effects, damage types, difficulty
and rules), save it in save version 7 with a migration test, then wire the
HUD, death screen and beds.
