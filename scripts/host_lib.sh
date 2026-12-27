#!/usr/bin/env bash
# Builds MuPDF for the PC simulator: test/build/libmupdf.a
set -euo pipefail
cd "$(dirname "$0")/.."; B=$PWD/test/build/mupdf; mkdir -p "$B"
cd lib/mupdf; FL=$(tr '\n' ' ' < flags.txt)
tr '\n' '\0' < sources.txt | xargs -0 -P"$(nproc)" -I{} sh -c 'o="'"$B"'/$(echo {} | tr / _).o"; [ "$o" -nt "{}" ] || eval gcc -O1 -g '"'$FL'"' -c "{}" -o "$o"'
rm -f "$B/../libmupdf.a"; ar rcs "$B/../libmupdf.a" "$B"/*.o
