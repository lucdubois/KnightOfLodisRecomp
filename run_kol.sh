#!/bin/sh
# run_kol.sh <atoe|atoj> <out dir> [runtime args...]
# One headless run of the FULL game (Knight of Lodis Recomp's own code) built
# in ../KnightOfLodisRecomp-jp for that region. Environment switches pass
# through. Picture, memory dumps and log land in <out dir>.
set -e
here="$(cd "$(dirname "$0")" && pwd)"
g="$1"; out="$2"; shift 2
kol="$here/../KnightOfLodisRecomp-jp"
case "$g" in
  atoe) exe="$kol/build/KnightOfLodisRecomp"; rom="$here/atoe/atoe.gba" ;;
  atoj) exe="$kol/build-atoj/KnightOfLodisRecomp-jp"; rom="$here/atoj/atoj.gba" ;;
  *) echo "run_kol.sh: atoe or atoj" >&2; exit 2 ;;
esac
mkdir -p "$out"; out="$(cd "$out" && pwd)"; cd "$out"
[ -f game.sav ] || cp "$here/../KnightOfLodisRecomp/totkol.sav" game.sav
GBARECOMP_SELFHEAL_RECOMPILE=0 GBARECOMP_IWRAM_DUMP="$out/iwram.bin" GBARECOMP_MEM_DUMP_DIR="$out" \
  "$exe" --rom "$rom" --bios "$here/../gbarecomp/bios/gba_bios.bin" --save-path "$out/game.sav" \
  --no-window --dump-png "$out/frame.png" "$@" > "$out/run.log" 2>&1
