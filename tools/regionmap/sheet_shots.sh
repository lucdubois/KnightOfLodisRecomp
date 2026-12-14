#!/bin/sh
# sheet_shots.sh <atoe|atoj> <out dir>: the second screen's pictures from a
# full build, without a device: the unit sheet (KOL_SHEET_DUMP, every change
# of it over the run) from several states, plain, on its EMBLEM page and with
# a tap on an equipment and a talent slot (their HELP cards), and the unit
# list (KOL_LIST_DUMP). The same set each time, to compare builds.
here="$(cd "$(dirname "$0")" && pwd)"; g="$1"; out="$2"; rm -rf "$out"; mkdir -p "$out"; out="$(cd "$out" && pwd)"
one() {  # name state [VAR=value ...]
  name="$1"; state="$2"; shift 2
  env "$@" KOL_UNIT_DUMP=1 KOL_SHEET_DUMP="$out/${name}_%04d.ppm" \
      "$here/run_kol.sh" "$g" "$here/$g/runs/sheet_$name" --load-state "$here/$g/states/$state.state" --frames 90 &
}
for st in battle0 prep prep_place worldmap start_menu; do
  one "$st" "$st" KOL_X=1
  one "${st}_emb" "$st" KOL_SHEET_EMBLEMS=1
  one "${st}_eq" "$st" KOL_SHEET_TAP=40:120
  one "${st}_eq3" "$st" KOL_SHEET_TAP=40:152
  one "${st}_tal" "$st" KOL_SHEET_TAP=170:168
done
wait
KOL_LIST_DUMP="$out/list_battle0.ppm" "$here/run_kol.sh" "$g" "$here/$g/runs/sheet_list" \
    --load-state "$here/$g/states/battle0.state" --frames 90
for n in battle0 prep; do cp "$here/$g/runs/sheet_$n/run.log" "$out/$n.log"; done
ls "$out" | wc -l
