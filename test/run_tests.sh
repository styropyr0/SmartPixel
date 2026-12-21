#!/usr/bin/env bash
# Builds and runs the desktop tests for every configuration that matters.
# Usage: test/run_tests.sh [extra compiler flags, for example -fsanitize=address,undefined]
set -u
cd "$(dirname "$0")/.."

out="${TMPDIR:-/tmp}/smartpixel_tests"
mkdir -p "$out"
sources="test/test_smartpixel.cpp src/SmartPixel.cpp src/SmartPixelAnimations.cpp src/SmartPixelEffects.cpp src/SmartPixelPalette.cpp"
failed=0

# shared buffer 0 / 1, preset set 0 (all) / 1 (small, the AVR default)
for shared in 0 1; do
    for set in 0 1; do
        name="shared=$shared fx_set=$set"
        exe="$out/test_${shared}_${set}"
        echo "== $name"
        if ! g++ -std=c++11 -Wall -Wextra -Isrc -DSP_SHARED_BUFFER=$shared -DSP_FX_SET=$set "$@" $sources -o "$exe"; then
            echo "BUILD FAILED: $name"
            failed=1
            continue
        fi
        if "$exe" > "$out/log.txt" 2>&1; then
            tail -n 2 "$out/log.txt"
        else
            echo "TESTS FAILED: $name"
            grep -E "FAIL|Assert|ERROR" "$out/log.txt" | head -20
            failed=1
        fi
    done
done

if [ "$failed" -ne 0 ]; then
    echo "FAILED"
    exit 1
fi
echo "ALL PASSED"
