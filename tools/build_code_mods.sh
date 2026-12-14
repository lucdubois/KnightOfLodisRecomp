#!/bin/sh
# Compiles the code mods: each code_mods/<name>.bps or .ips (a mod that changes the
# USA game's code, made against totkol.gba) becomes generated_mods/<name>.cpp,
# and each code_mods/japan/<name>.bps (made against the Japanese ROM)
# generated_mods/japan/<name>.cpp, its changed routines compiled, which that
# game's program links (CMakeLists.txt, android/app/jni/CMakeLists.txt).
# Without it such a patch is refused at load; with it the patch plays with
# those routines switched in, and the game is unchanged without the patch
# (gbarecomp ENHANCEMENTS.md "A mod that changes code, compiled";
# src/armv4t/runtime_code_mod.h).
#
# How: the patched ROM is recompiled with the game's config (its [identity]
# alone changed: sha1, md5, and the size when the patch grows the ROM) into a
# scratch folder, and gbarecomp's tools/code_mod_extract.py keeps the
# routines whose generated code differs from the stock corpus's.
#
# Run it after every regeneration of generated/ or generated_atoj/ (a new
# gba_recompile or a config change): a mod file made against another corpus
# is refused at load ("made against another build of the game's code"), and
# the patch with it. A new release of a mod that changes only data still
# matches; one that changes code needs its .bps here and this script run
# again.
#
#   tools/build_code_mods.sh            every code_mods/*.{bps,ips} and code_mods/japan/*.{bps,ips}
#
# The Japanese ROM is tools/regionmap/atoj/atoj.gba (a link to the user's
# file) unless KOL_ATOJ_ROM names it.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
GB=${GBARECOMP_ROOT:-$ROOT/../gbarecomp}
cd "$ROOT"
[ -x "$GB/build/gba_recompile" ] || { echo "$GB/build/gba_recompile is missing: build gbarecomp"; exit 1; }
WORK=$(mktemp -d "${TMPDIR:-/tmp}/kol_code_mods.XXXXXX")
trap 'rm -rf "$WORK"' EXIT
found=0

# build_region <game> <stock ROM> <config> <stock corpus> <patches folder> <output folder>
build_region() {
    game=$1 rom=$2 cfg=$3 gen=$4 mods=$5 out=$6
    for bps in "$mods"/*.bps "$mods"/*.ips; do
        [ -f "$bps" ] || continue
        found=1
        [ -f "$rom" ] || { echo "$rom (the $game ROM) is missing"; exit 1; }
        [ -f "$gen/dispatch_table.cpp" ] || { echo "$gen is empty: run gba_recompile first"; exit 1; }
        mkdir -p "$out"
        name=$(basename "$bps"); name=${name%.*}
        echo "== $game: $name"
        case "$bps" in
            *.ips) python3 tools/code_mods/apply_ips.py "$rom" "$bps" "$WORK/patched.gba" ;;
            *)     python3 tools/code_mods/apply_bps.py "$rom" "$bps" "$WORK/patched.gba" ;;
        esac
        sha1=$(shasum -a 1 "$WORK/patched.gba" | cut -d' ' -f1)
        md5=$(python3 -c 'import hashlib,sys; print(hashlib.md5(open(sys.argv[1],"rb").read()).hexdigest())' "$WORK/patched.gba")
        size=$(printf '0x%08X' "$(wc -c < "$WORK/patched.gba" | tr -d ' ')")
        # [identity]: sha1, md5, and the ROM's size (the 8 MiB line; a patch may
        # grow the ROM, and the recompiler reads no further than this).
        sed -e "s/^sha1 = \"[0-9a-f]*\"/sha1 = \"$sha1\"/" -e "s/^md5  = \"[0-9a-f]*\"/md5  = \"$md5\"/" \
            -e "s/^size *= 0x00800000.*/size         = $size/" \
            "$cfg" > "$WORK/game.toml"
        changed=$(diff "$cfg" "$WORK/game.toml" | grep -c '^>' || true)
        [ "$changed" = 2 ] || [ "$changed" = 3 ] || { echo "$cfg's [identity] lines not found"; exit 1; }
        rm -rf "$WORK/gen"
        "$GB/build/gba_recompile" --rom "$WORK/patched.gba" --config "$WORK/game.toml" --out "$WORK/gen" \
            > "$WORK/recompile.log" 2>&1 || { tail -20 "$WORK/recompile.log"; exit 1; }
        # A data-only patch (texts, tables) needs no mod: the extractor says so
        # and the next patch is tried; any other refusal stops the script.
        if ! msg=$(python3 "$GB/tools/code_mod_extract.py" --name "$name" --stock-rom "$rom" \
            --patched-rom "$WORK/patched.gba" --stock-gen "$gen" --patched-gen "$WORK/gen" \
            --out "$out/$name.cpp" 2>&1); then
            echo "$msg"
            case "$msg" in *"data-only patch needs no code mod"*) rm -f "$out/$name.cpp"; rm -rf "$WORK/gen"; continue ;; esac
            exit 1
        fi
        echo "$msg"
        rm -rf "$WORK/gen"
    done
}

build_region USA totkol.gba game.toml generated code_mods generated_mods
build_region Japanese "${KOL_ATOJ_ROM:-tools/regionmap/atoj/atoj.gba}" game_atoj.toml generated_atoj \
    code_mods/japan generated_mods/japan
[ "$found" = 1 ] || echo "no code_mods/*.bps, no code_mods/japan/*.bps"
