#!/usr/bin/env bash
# Builds the PC simulator: test/build/sim. Extra flags (e.g. -fsanitize=address) in $EXTRA.
set -euo pipefail
cd "$(dirname "$0")/.."; B=test/build/${NAME:-core}; mkdir -p "$B"
[ -f test/build/libmupdf.a ] || bash scripts/host_lib.sh
M=lib/mupdf
I="-Ilib/core -I$M -I$M/include -I$M/scripts/libjpeg -I$M/thirdparty/libjpeg -I$M/thirdparty/zlib -I$M/thirdparty/freetype/include $(grep -E '^-D(FZ|TOFU)' $M/flags.txt | tr '\n' ' ')"
gcc -std=gnu11 -O1 -g ${EXTRA:-} -Ilib/core -c lib/core/qrcode.c -o "$B/qrcode.c.o"
for f in lib/core/*.cpp test/sim.cpp lib/core/assets.S; do
  o=$B/$(basename "$f").o
  gcc -std=gnu++17 -fno-exceptions -Wall -Wno-psabi -O1 -g ${EXTRA:-} $I -c "$f" -o "$o" 2>&1 | grep -v "cc1: warning" &
done; wait
g++ ${EXTRA:-} -o test/build/${OUT:-sim} "$B"/*.o test/build/libmupdf.a -lm -lpthread
