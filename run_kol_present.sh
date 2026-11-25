#!/bin/sh
# run_kol_present.sh <atoe|atoj> <out dir> <state name> <frames> [width height]
# The full game from a state of rig.py, with the perspective and lighting on,
# through an invisible window (SDL's dummy video driver, software renderer):
# the PRESENTED picture at the last frame, as <out dir>/present.png.
set -e
here="$(cd "$(dirname "$0")" && pwd)"
g="$1"; out="$2"; state="$3"; frames="$4"; w="${5:-384}"; h="${6:-216}"
kol="$here/../KnightOfLodisRecomp-jp"
case "$g" in
  atoe) exe="$kol/build/KnightOfLodisRecomp"; rom="$here/atoe/atoe.gba" ;;
  atoj) exe="$kol/build-atoj/KnightOfLodisRecomp-jp"; rom="$here/atoj/atoj.gba" ;;
esac
mkdir -p "$out"; out="$(cd "$out" && pwd)"; cd "$out"
cp "$here/../KnightOfLodisRecomp/totkol.sav" game.sav
rm -f p*.bmp
: "${KOL_SETTINGS_ON:=perspective,lift_props,lift_walls,unit_shadows}"
export KOL_SETTINGS_ON
( SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software \
  GBARECOMP_SELFHEAL_RECOMPILE=0 \
  GBARECOMP_PRESENT_DUMP="$out/p%ld.bmp" GBARECOMP_PRESENT_DUMP_AT=$((frames - 2)) GBARECOMP_PRESENT_DUMP_COUNT=1 \
  KOL_SHADOWS="${KOL_SHADOWS:-1}" KOL_PERSP_AO="${KOL_PERSP_AO:-0.5}" KOL_PERSP_AO_R=32 \
  KOL_VIEW_SIZE="${w}x${h}" GBARECOMP_VIEW_EXTRA_Y=$(( (h - 160) / 2 )) \
  "$exe" --rom "$rom" --bios "$here/../gbarecomp/bios/gba_bios.bin" --save-path "$out/game.sav" \
  --window --scale 1 --view-width "$w" --load-state "$here/$g/states/$state.state" --frames "$frames" \
  > "$out/run.log" 2>&1 ) &
pid=$!
( sleep 60; kill $pid 2>/dev/null ) & guard=$!
wait $pid || true
kill $guard 2>/dev/null || true
f="$(ls p*.bmp 2>/dev/null | head -1)"
[ -n "$f" ] && python3 -c "
from PIL import Image; import sys
Image.open(sys.argv[1]).convert('RGB').save('present.png')" "$f"
