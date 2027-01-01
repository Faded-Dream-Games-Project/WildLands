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
    step "UI tests"
    if [ -n "${DISPLAY:-}" ]; then
        make test-ui
    elif command -v Xvfb >/dev/null 2>&1; then
        # xvfb-run needs xauth, which some minimal images lack: start Xvfb directly.
        Xvfb -screen 0 1280x720x24 -nolisten tcp :99 >/dev/null 2>&1 &
        XVFB_PID=$!
        trap 'kill "$XVFB_PID" 2>/dev/null || true' EXIT
        sleep 1
        DISPLAY=:99 make test-ui
    else
        echo "no display and no Xvfb: UI tests skipped"
    fi
fi

step "done"
