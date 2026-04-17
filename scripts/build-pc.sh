#!/bin/sh
# build-pc.sh — canonical PC build, test, and optionally run.
#
# Usage: scripts/build-pc.sh [--run] [--help]
#
#   --run    Start the server after tests pass (default: tests only)
#   --help   Print this message and exit
#
# Prerequisite: cmake
#   macOS:  brew install cmake
#   Linux:  sudo apt install cmake
#   Windows: https://cmake.org/download/
#
# Log files:
#   build-logs/build-pc.log       cmake build output
#   build-logs/run-pc-tests.log   test results
#   build-logs/run-pc.log         server output (only with --run)
#
# Examples:
#   scripts/build-pc.sh
#   scripts/build-pc.sh --run

set -e

RUN=0

print_help() {
    sed -n '2,14p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
}

while [ $# -gt 0 ]; do
    case "$1" in
        --run)    RUN=1;    shift ;;
        --help|-h) print_help ;;
        *) echo "Unknown option: $1" >&2; exit 1 ;;
    esac
done

# ── Prerequisite check ─────────────────────────────────────────────────────
if ! command -v cmake > /dev/null 2>&1; then
    echo "ERROR: cmake not found." >&2
    echo "  macOS:  brew install cmake" >&2
    echo "  Linux:  sudo apt install cmake" >&2
    exit 1
fi

mkdir -p build-logs

# ── Build ──────────────────────────────────────────────────────────────────
echo "==> cmake configure" >&2
cmake -B build/pc -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=OFF \
    2>&1 | tee build-logs/build-pc.log

echo "==> cmake build" >&2
cmake --build build/pc 2>&1 | tee -a build-logs/build-pc.log

# ── Tests ──────────────────────────────────────────────────────────────────
echo "==> unit tests" >&2
build/pc/tests/tests 2>&1 | tee build-logs/run-pc-tests.log
echo "Tests done — see build-logs/run-pc-tests.log" >&2

# ── Run server (optional) ──────────────────────────────────────────────────
if [ "$RUN" = "1" ]; then
    echo "==> starting server (Ctrl-C to stop) -> build-logs/run-pc.log" >&2
    build/pc/projectMM 2>&1 | tee build-logs/run-pc.log
fi
