#!/bin/sh
# runboth.sh <tag> <replay name> <frames>...: both plain builds with the same
# replay (replays/<name>.replay) and a copy of the USA save, stopped at each
# frame count; the pictures tiled into atoj/shots/<tag>.png (USA row, then
# Japan row).
here="$(cd "$(dirname "$0")" && pwd)"; cd "$here"
tag=$1; rp=$2; shift 2
for g in atoe atoj; do for f in "$@"; do
  mkdir -p $g/runs/${tag}_$f && cp ../KnightOfLodisRecomp/totkol.sav $g/runs/${tag}_$f/game.sav
  ./run.sh $g $f $g/runs/${tag}_$f "$here/replays/$rp.replay" &
done; done; wait
python3 sheet.py atoj/shots/$tag.png --cols $# --scale 2 \
  $(for f in "$@"; do echo "E_$f=atoe/runs/${tag}_$f/frame.png"; done) \
  $(for f in "$@"; do echo "J_$f=atoj/runs/${tag}_$f/frame.png"; done)
