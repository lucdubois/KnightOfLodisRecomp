# regionmap

Maps the addresses of one build of a GBA game onto another build of the same
game (another region or revision), from the two ROMs alone, and checks the
result by running both builds side by side. Outside every game repo; not a
git repo yet. Nothing here holds ROM content: the outputs are addresses,
counts and pictures of runs.

First use (2026-11-25): Tactics Ogre: The Knight of Lodis, USA (ATOE) to
Japan (ATOJ, `Tactics Ogre Gaiden`, SHA-1 ec257d64...).

## The tools

| File | What it does |
|---|---|
| `region_map.py` | The map. `A.gba B.gba --funcs A_functions.txt --out X.map --report X.changes --query addrs.txt --verbose`. How it works is at its top. |
| `translate_toml.py` | A gbarecomp `game.toml` for A rewritten for B. Entries placed only by an unverified kind are commented out (`--drop`, default `table`). Prints the entries whose first bytes differ and the ones that landed twice. |
| `carry_functions.py` | A's whole function list placed in B and compared with B's dispatch table; writes the ones B's finder missed as PROPOSALS (never merged). |
| `check_copies.py` | Every `[[code_copy]]` of a config against an IWRAM dump of a run. |
| `check_ram.py` | The RAM map against both games' memory at the same moment: the voted pairs' values, and the two memory images lined up by contents. |
| `ram_evidence.py` | A list of RAM addresses tested over several moments: confirmed, tracks, same, corrected, conflict or unverified, written to a checked map. |
| `rig.py` | Both plain builds driven in step over TCP (frames, inputs, pictures, memory, states). `scripts_to_worldmap.py`, `scripts_to_battle.py` and `scripts_more_moments.py` use it. `Game('kol_atoe')` / `Game('kol_atoj', env={...})` are the full builds (memory, states; their own per-frame code does not run under `run_frames`, so no sheet dumps: `kol_keys.py` for those). |
| `scan_source.py`, `wrap_source.py`, `make_region_table.py` | The source side: the game addresses in a C++ tree's code; wrap them in `usa()`; generate a region's table (with a report of what is not placed or weak). |
| `make_ctl_table.py` | The table for `usa_ctl()`: offsets inside the window control block, placed from the changes report (voted, or inside a stretch that moved alike) or by a `ctl` line of the overrides file. |
| `bare_offsets.py` | EWRAM read by a bare offset in the source (`ew[0x29D40]`), which `wrap_source.py` cannot see, with whether the table maps its address: each is written through `usa()` once it does (2026-11-26). |
| `battle_list_evidence.py` | Where the Japanese game keeps the four fields of the battle's work block the weapon and spell lists are read from: both games' memory at the command menu, the ARMS list and the TALENT list. |
| `sheet_shots.sh` | The second screen's sheet and unit list as PPMs from a full build (several states, EMBLEM page, slot taps), to compare builds. |
| `jtext.py` | The Japanese ROM's text: name records and text-bank entries, kana shown as text. |
| `jhelp.py` | The two ROMs' HELP, NAVI and battle-message entries side by side; `check` counts the entries whose numbers, figures and names agree; `png` draws Japanese entries with the ROM's font. |
| `probe_jp.py` | A plain game from a state, one picture after each key (a contact sheet); `--game atoe`, `--save NAME`. |
| `kol_keys.py` | The FULL build of a region, headless, from a state, with keys pressed in turn (an input replay); the second screen's sheet dumped at each change. One at a time per region (it asks the plain build for the state's frame number over TCP). |
| `cmp_shots.py`, `cmp_help_box.py` | Two sets of PPMs file by file (identical, or how many pixels differ; `--mask-x`); a help card of ours against the game's own help box showing the same text. |
| `menu_shots.sh` | The options menu's 14 pages as PPMs from a full build, to compare one build with another. |
| `run_kol.sh`, `run_kol_present.sh` | The FULL game (the worktree's builds) headless, or from a state with the perspective and lighting on through an invisible window. |
| `run.sh`, `runboth.sh` | One headless run of a plain build (picture, memory dumps, log in the run's folder); both builds with the same replay and a copy of the USA save, tiled into `atoj/shots/<tag>.png`. |
| `sheet.py` | Pictures in a labelled grid. |

`atoe_functions.txt` is the USA build's function list (from
`KnightOfLodisRecomp/generated/dispatch_table.cpp`, entries with resume 0).
`out/` holds the map, the changed-constants report and the lists of addresses
Knight of Lodis Recomp's source uses.

## The two plain builds

`atoj/` and `atoe/` are the two ROMs on the plain gbarecomp runtime, with none
of Knight of Lodis Recomp's own code (its hooks stay unregistered).

    cd atoj
    python3 ../translate_toml.py ../atoe/atoe.gba atoj.gba --funcs ../atoe_functions.txt \
        --in ../../KnightOfLodisRecomp/game.toml --out game.toml --id totkol_j \
        --name "Tactics Ogre Gaiden: The Knight of Lodis (Japan)" \
        --extra game_extra.toml > translate.log
    cp game.toml ../../KnightOfLodisRecomp/game_atoj.toml   # the published copy (since 2026-12-14)
    ../../gbarecomp/build/gba_recompile --rom atoj.gba --config game.toml --out generated > recompile.log 2>&1
    cmake -S . -B build-macos -G Ninja -DCMAKE_BUILD_TYPE=Release   # once
    ninja -C build-macos AtojPlain                                  # about 2 minutes

`atoe/` compiles `KnightOfLodisRecomp/generated` as it is. `atoj/game.toml`
is GENERATED: fix the map or the USA file and translate again. What only the
Japanese ROM needs (function entries its finder does not reach where the USA
one reaches their twins) is hand-written in `atoj/game_extra.toml`, in the
Japanese ROM's addresses, and appended as it is by `--extra` (2026-12-09: 15
entries, four of them the Thor's Japanese misses). gbarecomp's
rule is that a person reviews what goes into a game's config, so for a real
port this file should become a generated overlay under a small hand-written
base, with its non-exact entries reviewed.

Replays are `frame,KEYINPUT` (active low: A 0x3FE, Start 0x3F7). The USA save
(`KnightOfLodisRecomp/totkol.sav`, copied for each run) loads in the Japanese
game: `replays/c4.replay` takes both from boot through Continue to the same
story scene.

## Side by side over TCP

`rig.py` drives both plain builds through the runtime's TCP debug server:
frames, inputs, pictures, memory, save states, each call sent to both games.

    python3 scripts_to_worldmap.py    # boot > Continue > the scenes > world map (81 s); state `worldmap`
    python3 scripts_to_battle.py      # a Training battle; states prep, prep_place, start_menu, battle0,
                                      # and 15 dumped moments (shots/battle_moments.png)
    python3 ram_evidence.py atoe/atoe.gba atoj/atoj.gba --funcs atoe_functions.txt \
        --query out/kol_ram_addrs.txt --out out/kol_ram_checked.map \
        c4_5600 worldmap prep prep_place battle0 b_menu b_move b_move2 b_status \
        b_cursor b_rmenu b_rmenu_a b_select b_start b_l

States are per game (`atoe/states`, `atoj/states`): a USA state cannot load in
the Japanese game, the same name is the same moment. Shots are USA left,
Japan right.

## Where it stands (2026-11-25)

- The Japanese ROM recompiles (70,612 functions, 59 of 59 hooks matched) and
  runs on the plain runtime: opening, title, New Game's first scene, the USA
  save loaded, its scenes, the world map, Organize, the shop, Training and a
  battle. With the same inputs it shows what the USA game shows, screen for
  screen. Names kept in the save (the hero, the units) are garbled: the save
  holds them in the USA game's character codes. Names from the ROM are right.
- **The full game builds for the Japanese ROM** in the worktree
  `../KnightOfLodisRecomp-jp` (branch `region-jp`, uncommitted;
  its `docs/REGIONS.md`): addresses wrapped in `usa()`, a generated table,
  `-DKOL_REGION=ATOJ`. The wrapped USA executable is byte-identical to the
  one before. The Japanese build equals the plain runtime with enhancements
  off, and with the perspective and lighting on shows what the USA build
  shows at the same moments (battle at 384x216 and 480x270, its setup
  screen, the world map; `shots/kol_b0_persp.png`, `shots/kol_more.png`),
  text aside.
- **Japanese text** is worked out (`jtext.py`; the format is in the
  worktree's `docs/REGIONS.md`): an 8x16 font at 0x08715A5C indexed by 16-bit
  codes, 489 name records at 0x0861E4C8, everything else in 82 "m7" banks.
  The options menu works in the Japanese build (`shots/menu_jp.png`); the USA
  menu is pixel-identical to before on 14 pages (`menu_shots.sh`, baseline
  `out/menu_base/`, the bobbing hand aside). The second screen's sheet
  works too (`shots/sheet_jp.png`, `shots/sheet_jp_hired.png`: a unit hired
  and named あいう in the Japanese shop), with the USA sheet byte-identical on
  21 pictures (`sheet_shots.sh`, baseline `out/sheet_base/`).
- **HELP, NAVI and battle messages** work in the Japanese build
  (`shots/help_jp.png`, `help_jp_rows.png`, `kol_move_cards.png`,
  `kol_prepnavi_cards.png`, `kol_battle_lists.png`, `zone_help.png`): the
  Japanese HELP bank has the USA help ids (`jhelp.py check`), the card keeps
  the game's lines and colours, and its text is pixel for pixel the game's
  own help box's on three texts (`cmp_help_box.py`). States for it:
  `org17_name`, `org21_name` (the help cursor on a unit's name: the birthday
  text), `org17_help`, `b_move`, `b_cmd`, `b_arms`, `b_talent`, and
  `worldmap_navi` (Navigation turned ON: it is off in the USA save, so no
  NAVI card shows from the other states).
- **The actions** (the worktree's kol_actions.cpp) behave alike in both full
  builds: next/previous unit in Organize's status window (`org_status`), on
  the battle map and in the battle's status window (`battle2`, `b2_status`:
  a Training battle with two units a side; `prep2` is its setup), and the
  bar's seven world buttons from `worldmap` (`shots/kol_switch.png`,
  `kol_switch_battle.png`, `kol_world_buttons.png`).
- **Offsets inside the window control block** differ too (2 to 4 bytes from
  0x1B92, 0x54 from 0x1C24 on): `make_ctl_table.py` generates the table
  `usa_ctl()` reads, from the changes report. The stretch near
  0x1E00-0x2047 that the report shows "in another order" is not: the four
  offsets the source uses there are 0x54 lower like the rest
  (`battle_list_evidence.py`; the report's votes mix in other structures'
  constants), and are placed by `ctl` lines of `out/atoj_overrides.map`.
- Coverage: the save-chip routines on the stack were interpreted as in the
  USA build, plus game functions the Japanese finder did not reach
  (0x08012EDC, 0x08012F4A). Since 2026-12-09 both are compiled: the stack
  copies through Knight of Lodis Recomp's `src/kol_ram_code.cpp` (the
  Japanese library is FLASH_V124; its VerifyFlashSector_Core is 0x44 bytes,
  not the USA's 0x30), the functions through `atoj/game_extra.toml`. `carry_functions.py` lists 122 such gaps from
  the USA list; 37 are safe proposals (`atoj/carried_proposals.toml`, not
  merged).
- All 8 IWRAM code copies are byte for byte where the map put them.
- RAM, the 132 address-like numbers of the source, over 24 moments
  (`out/kol_ram_checked.map`): 63 confirmed by memory contents, 16 whose
  value changes and is followed in Japan, 4 with the same constant, 13 whose
  neighbourhood moved alike, 2 corrected, 2 in conflict, 1 doubtful, 31
  untested. (One of the 132, 0x02014B50, is a zip signature, not an
  address; 10 are our own scratch RAM, empty in both games.)
  - Corrections are in `out/atoj_overrides.map`: the height grid 0x02016440
    is at 0x020163C0; the map mirror 0x02008440 at 0x020083C0 (a guess);
    0x02037B40 and 0x020376A0 are in the heap, where an address depends on
    the screen.
  - To look at by hand: 0x02029D80 (41 of 41 votes say 0x0202A750, but the
    USA block's bytes are not there) and 0x02029D44 (its low 16 bits follow
    in Japan; the test compares 32).
  - The main block's base 0x02002B1C is 0x02026C40 (312 of 312 votes); the
    Japanese block is 4 bytes shorter right after its start, besides the
    0x54 further in.

## Not done

- HELP cards and NAVI text in Japanese, the features not yet compared,
  heap addresses, the setup screens, Android: the list is in
  `../KnightOfLodisRecomp-jp/docs/REGIONS.md`.
- More moments for the untested RAM addresses (an attack, a spell, versus
  mode), and a 16-bit value test.
- The translated game.toml as a generated overlay under a hand-written
  base, its non-exact entries reviewed; the 37 proposals reviewed.
