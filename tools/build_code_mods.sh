#!/bin/sh
# Compiles the code mods: each code_mods/<name>.bps (a mod that changes the
# game's code, made against totkol.gba) becomes generated_mods/<name>.cpp, its
# changed routines compiled, which the USA program links (CMakeLists.txt,
# android/app/jni/CMakeLists.txt). Without it such a patch is refused at load;
# with it the patch plays with those routines switched in, and the game is
# unchanged without the patch (gbarecomp ENHANCEMENTS.md "A mod that changes
# code, compiled"; src/armv4t/runtime_code_mod.h).
#
# How: the patched ROM is recompiled with game.toml (its [identity] alone
# changed) into a scratch folder, and gbarecomp's tools/code_mod_extract.py
# keeps the routines whose generated code differs from generated/'s.
#
# Run it after every regeneration of generated/ (a new gba_recompile or a
# game.toml change): a mod file made against another generated/ is refused
# at load ("made against another build of the game's code"), and the patch
# with it. A new release of a mod that changes only data still matches; one
# that changes code needs its .bps here and this script run again.
#
#   tools/build_code_mods.sh            every code_mods/*.bps
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
GB=${GBARECOMP_ROOT:-$ROOT/../gbarecomp}
cd "$ROOT"
[ -f totkol.gba ] || { echo "totkol.gba (the USA ROM) is missing"; exit 1; }
[ -f generated/dispatch_table.cpp ] || { echo "generated/ is empty: run gba_recompile first"; exit 1; }
[ -x "$GB/build/gba_recompile" ] || { echo "$GB/build/gba_recompile is missing: build gbarecomp"; exit 1; }
mkdir -p generated_mods
WORK=$(mktemp -d "${TMPDIR:-/tmp}/kol_code_mods.XXXXXX")
trap 'rm -rf "$WORK"' EXIT
found=0
for bps in code_mods/*.bps; do
    [ -f "$bps" ] || continue
    found=1
    name=$(basename "$bps" .bps)
    echo "== $name"
    python3 tools/code_mods/apply_bps.py totkol.gba "$bps" "$WORK/patched.gba"
    sha1=$(shasum -a 1 "$WORK/patched.gba" | cut -d' ' -f1)
    md5=$(python3 -c 'import hashlib,sys; print(hashlib.md5(open(sys.argv[1],"rb").read()).hexdigest())' "$WORK/patched.gba")
    sed -e "s/^sha1 = \"[0-9a-f]*\"/sha1 = \"$sha1\"/" -e "s/^md5  = \"[0-9a-f]*\"/md5  = \"$md5\"/" \
        game.toml > "$WORK/game.toml"
    [ "$(diff game.toml "$WORK/game.toml" | grep -c '^>')" = 2 ] || { echo "game.toml's [identity] lines not found"; exit 1; }
    rm -rf "$WORK/gen"
    "$GB/build/gba_recompile" --rom "$WORK/patched.gba" --config "$WORK/game.toml" --out "$WORK/gen" \
        > "$WORK/recompile.log" 2>&1 || { tail -20 "$WORK/recompile.log"; exit 1; }
    python3 "$GB/tools/code_mod_extract.py" --name "$name" --stock-rom totkol.gba \
        --patched-rom "$WORK/patched.gba" --stock-gen generated --patched-gen "$WORK/gen" \
        --out "generated_mods/$name.cpp"
    rm -rf "$WORK/gen"
done
[ "$found" = 1 ] || echo "no code_mods/*.bps"
