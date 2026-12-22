#!/usr/bin/env bash
# Builds and runs the remote control firmware tests on a PC.
# The crypto is the BearSSL source that ships with the ESP8266 Arduino core, so the tests use the same code as the board.
# Usage: test/remote/run_tests.sh <path to the esp8266 core folder> [work folder]
set -eu
core="$1"
work="${2:-$(mktemp -d)}"
here="$(cd "$(dirname "$0")" && pwd)"
root="$here/../.."
bearssl="$core/tools/sdk/ssl/bearssl"

bash "$here/build_bearssl.sh" "$bearssl" "$work"
g++ -std=c++11 -Wall -Wextra -Werror -I"$root/src" -I"$root/examples/RemoteControl" -I"$bearssl/inc" \
    "$here/remote_test.cpp" "$root"/src/SmartPixel.cpp "$root"/src/SmartPixelAnimations.cpp \
    "$root"/src/SmartPixelEffects.cpp "$root"/src/SmartPixelPalette.cpp "$work/libbearssl.a" -o "$work/remote_test"
"$work/remote_test"
