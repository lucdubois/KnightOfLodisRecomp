#!/bin/sh
# menu_shots.sh <atoe|atoj> <out dir>: the options menu's pages as PPMs, from
# the battle state, through the full build's KOL_MENU_PPM (taps in canvas
# pixels). The same set each time, to compare a build with another.
here="$(cd "$(dirname "$0")" && pwd)"; g="$1"; out="$2"; mkdir -p "$out"; out="$(cd "$out" && pwd)"
i=0
for taps in "" "60:17" "60:17;60:33" "60:17;60:161" "60:33" "60:33;60:17" "60:33;60:33" "60:33;60:49" "60:33;60:65" "60:33;60:81" "60:33;60:97" "60:49" "60:65" "60:97"; do
  i=$((i+1)); name=$(printf "m%02d" $i)
  spec="$out/$name.ppm"; [ -n "$taps" ] && spec="$spec,$taps"
  KOL_MENU_PPM="$spec" KOL_MENU_DUMP_TEXT=1 "$here/run_kol.sh" "$g" "$here/$g/runs/menu_$name" \
      --load-state "$here/$g/states/battle0.state" --frames 40 &
done
wait
