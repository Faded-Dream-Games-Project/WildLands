#!/bin/sh
# WildLands continuous integration: the same steps on a developer machine and
# on GitHub Actions (.github/workflows/ci.yml).
#
#   tools/ci.sh             build, run the test suite, run the UI tests
#   tools/ci.sh sanitize    the same under AddressSanitizer and UBSan
#
# Environment: JOBS (default -j2), DISPLAY (UI tests need a display; without
# one they run under xvfb-run when it is installed, otherwise they are skipped).
set -eu
cd "$(dirname "$0")/.."
JOBS=${JOBS:--j2}

step() { printf '\n== %s\n' "$*"; }

step "generated assets match the committed ones"
make regen-assets >/dev/null
if ! git diff --quiet -- assets; then
    echo "assets/ differs from what tools/*.py generate; run 'make regen-assets' and commit the result"
    git status --short -- assets
    exit 1
fi

step "raylib"
[ -f deps/raylib/src/libraylib.a ] || make deps

if [ "${1:-}" = "sanitize" ]; then
    BUILD_FLAGS="BUILD=build-san BIN_DIR=build-san/bin OBJ_DIR=build-san/obj"
    step "sanitizer build (address + undefined behaviour)"
    # Added to whatever CFLAGS/LDFLAGS the environment already provides.
    export CFLAGS="${CFLAGS:-} -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer"
    export LDFLAGS="${LDFLAGS:-} -fsanitize=address,undefined"
    make "$JOBS" $BUILD_FLAGS
    step "tests under sanitizers"
    # Leak reports are off: raylib and the audio driver keep allocations that
    # are only released by process exit; the test binaries assert on results.
    ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 make test $BUILD_FLAGS
else
    step "build"
    make "$JOBS"
    step "tests"
    make test
    # One display serves the UI tests, the screenshot regression and the
    # scripted smoke run. xvfb-run needs xauth, which minimal images lack, so
    # Xvfb is started directly.
    if [ -n "${DISPLAY:-}" ]; then
        HAVE_DISPLAY=1
    elif command -v Xvfb >/dev/null 2>&1; then
        Xvfb -screen 0 1280x800x24 -nolisten tcp :97 >/dev/null 2>&1 &
        XVFB_PID=$!
        trap 'kill "$XVFB_PID" 2>/dev/null || true' EXIT
        sleep 1
        DISPLAY=:97
        export DISPLAY
        HAVE_DISPLAY=1
    fi

    step "UI tests"
    if [ "$HAVE_DISPLAY" ]; then
        make test-ui
    else
        echo "no display and no Xvfb: UI tests skipped"
    fi

    step "screenshot regression"
    # Sanitizer builds render too slowly; the plain build covers the scenes.
    if [ "$HAVE_DISPLAY" ]; then
        tools/screenshot_check.sh
    else
        echo "no display and no Xvfb: screenshot regression skipped"
    fi

    step "scripted smoke test"
    if [ "$HAVE_DISPLAY" ]; then
        fail=0
        SMOKE=$(mktemp -d)
        ROOT=$(pwd)
        rc=0
        (cd "$SMOKE" && "$ROOT/build/bin/wildlands" --saves saves --seed 20250102 \
            --script "$ROOT/tests/smoke.txt" >/dev/null 2>&1) || rc=$?
        for name in walk inventory catalog pause; do
            if [ -s "$SMOKE/smoke-$name.png" ]; then
                echo "ok smoke-$name.png"
            else
                echo "FAIL smoke-$name.png missing (game exit $rc)"
                fail=1
            fi
        done
        rm -rf "$SMOKE"
        [ "$fail" = 0 ]
    else
        echo "no display and no Xvfb: scripted smoke test skipped"
    fi
fi

step "done"
