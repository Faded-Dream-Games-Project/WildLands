#!/bin/sh
# Screenshot regression: renders fixed menu scenes with the game binary and
# compares them against the committed baselines in tests/shots/.
#
#   tools/screenshot_check.sh [BIN]        check (exit 1 when a scene drifted)
#   UPDATE=1 tools/screenshot_check.sh     refresh the baselines instead
#
# Needs a display (DISPLAY, or run under xvfb-run/Xvfb like the UI tests).
# The scenes are the shaded menu screens; the title screen's animated world
# backdrop is deliberately not compared.
set -eu
cd "$(dirname "$0")/.."
BIN=${1:-build/bin/wildlands}
SHOTS=tests/shots
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

# A settings file that exists keeps the first-run welcome toast away, and a
# fixed seed pins the menu's world backdrop.
printf 'ui_scale = 100\n' > "$WORK/settings.ini"

run() { # name, then game arguments
    name=$1
    shift
    WILDLANDS_CONFIG="$WORK/settings.ini" "$BIN" --saves "$WORK/saves" --seed 20250102 "$@" \
        --frames 60 --screenshot "$WORK/$name.png" >/dev/null 2>&1
}

run settings-video --menu --menu-screen settings --settings-tab 0
run settings-gameplay --menu --menu-screen settings --settings-tab 2
run mods --menu --menu-screen mods

mkdir -p "$SHOTS"
fail=0
for name in settings-video settings-gameplay mods; do
    if [ "${UPDATE:-}" = 1 ]; then
        cp "$WORK/$name.png" "$SHOTS/$name.png"
        echo "updated $SHOTS/$name.png"
        continue
    fi
    if [ ! -f "$SHOTS/$name.png" ]; then
        echo "FAIL $name: no baseline; run UPDATE=1 tools/screenshot_check.sh"
        fail=1
        continue
    fi
    python3 tools/compare_shots.py "$SHOTS/$name.png" "$WORK/$name.png" || fail=1
done
if [ "$fail" = 0 ] && [ "${UPDATE:-}" != 1 ]; then echo "screenshot regression passed"; fi
exit $fail
