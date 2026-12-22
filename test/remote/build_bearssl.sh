#!/usr/bin/env bash
# Builds BearSSL as a static library for the PC tests.
# Usage: build_bearssl.sh <BearSSL source folder with src/ and inc/> <output folder>
# The ESP8266 Arduino core ships the exact source it uses in tools/sdk/ssl/bearssl.
set -eu
src="$1"
out="$2"
mkdir -p "$out/obj" "$out/shim"
# the ESP8266 flavour of BearSSL includes <alloca.h>, which some platforms (MinGW) only have as <malloc.h>
[ -f /usr/include/alloca.h ] || [ -f "$out/shim/alloca.h" ] || echo "#include <malloc.h>" > "$out/shim/alloca.h"
# only the primitives the protocol uses (AES-GCM, HMAC-SHA256 and X25519), not the TLS engine or the system random number sources
for f in $(find "$src/src/aead" "$src/src/codec" "$src/src/hash" "$src/src/mac" "$src/src/symcipher" "$src/src/kdf" -name '*.c'); do
    o="$out/obj/$(echo "${f#$src/src/}" | tr '/' '_').o"
    [ -f "$o" ] || gcc -O2 -w -c -I"$out/shim" -I"$src/inc" -I"$src/src" "$f" -o "$o"
done
for f in "$src/src/ec/ec_c25519_m15.c" "$src/src/ec/ec_curve25519.c"; do
    o="$out/obj/$(echo "${f#$src/src/}" | tr '/' '_').o"
    [ -f "$o" ] || gcc -O2 -w -c -I"$out/shim" -I"$src/inc" -I"$src/src" "$f" -o "$o"
done
rm -f "$out/libbearssl.a"
ar rcs "$out/libbearssl.a" "$out"/obj/*.o
echo "built $out/libbearssl.a"
