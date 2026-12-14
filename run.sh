#!/bin/sh
# run.sh <atoe|atoj> <frames> <out dir> [replay]
# One headless run of a plain build: the picture at the last frame, the memory
# dumps (iwram/ewram/vram/oam/pal/io .bin) and the log, all in <out dir>.
# Each run has its own save file there, so runs do not see each other's.
set -e
here="$(cd "$(dirname "$0")" && pwd)"
g="$1"; frames="$2"; out="$3"; replay="$4"
case "$g" in
  atoe) exe="$here/atoe/build-macos/AtoePlain"; rom="$here/atoe/atoe.gba" ;;
  atoj) exe="$here/atoj/build-macos/AtojPlain"; rom="$here/atoj/atoj.gba" ;;
  *) echo "run.sh: atoe or atoj" >&2; exit 2 ;;
esac
mkdir -p "$out"
out="$(cd "$out" && pwd)"
cd "$out"    # the miss list and the coverage report are written to the working directory
if [ -n "$replay" ]; then export GBARECOMP_INPUT_REPLAY="$replay"; fi
GBARECOMP_SELFHEAL_RECOMPILE=0 GBARECOMP_IWRAM_DUMP="$out/iwram.bin" GBARECOMP_MEM_DUMP_DIR="$out" \
  "$exe" --rom "$rom" --bios "$here/../../../gbarecomp/bios/gba_bios.bin" --save-path "$out/game.sav" \
  --no-window --frames "$frames" --dump-png "$out/frame.png" > "$out/run.log" 2>&1
