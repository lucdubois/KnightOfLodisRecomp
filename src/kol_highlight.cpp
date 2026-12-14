// kol_highlight.cpp — see-through movement-range highlight. See the header.
//
// HOW A HIGHLIGHT CELL IS RECOGNISED
//
// Colour index 1 is reserved as the highlight colour across the terrain palette
// banks: banks 0-3 all hold the same bright blue there, and no ordinary terrain
// tile uses it. Measured on both reference states by diffing the tilemap with
// and without the range displayed:
//
//   S_move_highlight : 28 highlight tiles, 28 tiles containing index 1,
//                      sets identical — no false positives, no misses.
//   T_move_highlight2: 64 highlight tiles, 54 containing index 1 — every one a
//                      genuine highlight, 10 missed.
//
// So the test never mistakes terrain for a highlight, which is the direction
// that matters: a false positive would blend away real scenery. The 10 misses
// in T are cells whose replacement tile carries no flat blue at all (14 cells
// of 164), so they are not the opaque slabs this is here to fix and they render
// unchanged. In neither state does an ORIGINAL tile contain index 1, so a
// recovered tile is never re-detected as a highlight.
//
// TWO SHADOWS: ONE PER WORLD CELL, ONE PER RING SLOT
//
// The world shadow is the one that is used. The guest keeps the whole
// battlefield composed in EWRAM (kol_map_source.cpp), and the highlight is
// painted into that array as well as into VRAM, so every cell of the map —
// on screen or not — can be seen clean the moment the battle is up, before
// any range is opened. It is kept per WORLD cell (array row and column), and
// the renderer's sample seam (g_ws_bg_underlay_sample_provider) places each
// screen pixel on its world cell with the same mapping the margins use. That
// is what keeps the range see-through while the map scrolls: a cell scrolled
// in under an open range was captured long before, off screen.
//
// The ring shadow is the older design, kept as the fallback for frames the
// composed map is not armed on. It is keyed on VRAM tilemap slots, so it has
// to drop a slot the moment it leaves the window (the slot gets recycled for
// different terrain), which is exactly why the range used to go opaque while
// scrolling. It also cannot name a world cell at 270 lines, where 34 tile
// rows are on screen against a 32-row ring.
//
// WHEN IT FALLS BACK
//
// A cell has a recorded shadow if we have seen it un-highlighted since the
// battle came up or the last state load. A save state loaded straight into
// an active highlight has none for the range's cells: the originals exist in
// no guest memory (DEVLOG "Map mirror at 0x02008440"). Since 2026-12-09 those
// cells take the entries the game's own redraw (0x08024CA0) would write with
// no range up, worked out from the cell records it reads (redraw_clean_entry;
// DEVLOG "The range see-through after a state load"). Every one is compared
// with the game's picture when the range closes. What still falls back to
// opaque: a cell the rule cannot name (BG1 served from kol_map_source's keep,
// an array not 96 rows).
//
// Both shadows are dropped on every state load (g_runtime_state_epoch) and on
// leaving the battle map. A stale shadow would blend the WRONG scenery into
// the map, and being confidently wrong is a worse failure than staying opaque.

#include "kol_highlight.h"
#include "kol_map_source.h"   // the composed map the world shadow is read from
#include "kol_region.h"       // usa(): the redraw's EWRAM tables
#include "kol_widescreen.h"   // is_battle_scene

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "runtime_arm.h"          // g_runtime_state_epoch
#include "runtime_bus_bridge.h"   // gbarecomp::active_bus()
#include "gba_bus.h"
#include "gba_io.h"
#include "gba_ppu.h"

namespace kol {
namespace {

constexpr int kMapW = 64;   // BG0 is size code 1: 64x32 tiles
constexpr int kMapH = 32;
constexpr std::uint16_t kNoShadow = 0xFFFFu;

// The highlight is painted on both scrolling terrain layers, so each keeps its
// own shadow. BG0 and BG1 share geometry (64x32, char base 0) but not screen
// base, and a cell highlighted on one may be ordinary terrain on the other.
constexpr int kLayers = 2;
std::uint16_t g_shadow[kLayers][kMapH][kMapW];
bool g_installed = false;
bool g_enabled = true;
// Whether colour index 1 is the highlight's this frame: the four terrain
// banks hold one colour there. In a battle (and its preparation) the game
// writes its animated highlight colour to index 1 of banks 0-3 together
// (live PAL RAM, eight battle states: 0x7ED6, 0x7DEF, 0x7C42, 0x7FBD, 0x7DAD,
// 0x7CA5, 0x14DF, and 0x03E0 with no range up), and no terrain tile uses the
// index. A story scene's map need not keep it: map 84's ice cliff has 0x03E0,
// 0, 0, 0x24E6 there and draws its art with bank 3's, a dark navy (474 of
// BG1's cells, every crystal's outline, and 240 of BG0's). Those cells read
// as a range's, and the lighting spared their index-1 pixels as the range's
// own (kol_focus range_keep): pale dashes in the shape of the crystals'
// outlines over the shaded stairs behind them (states/thor/0183, the user
// saw the crystals' outline on the stairs). While the banks
// disagree there is no highlight colour: nothing is blended or handed out
// as lit. KOL_HIGHLIGHT_ANY_PALETTE=1: as before.
// Clean cells are still recorded meanwhile: a tile with no index-1 pixel is
// terrain whatever the palette says. Back from the unit sheets the banks
// disagree until a range is shown (the range writes its colour to all four),
// and the cells that still held the window's art were read again only once
// the range was already painted over them: never seen clean, opaque
// (states/thor/0104: A, B, then B, B, A).
bool g_reserved = true;
// Which BG palette banks carry the highlight's colour this frame. The game
// pulses the range's colour into index 1 of banks 0 and 1 from ROM
// (0x0806E3DE: two stores, 0x05000002 and 0x05000022) and into banks 2 and 3
// from a routine in IWRAM (0x030012A2); on map 57 (dev state 0331, a battle
// on the ice) the IWRAM one does not run, so banks 2 and 3 keep their art's
// index 1 (0000, 0442) while the range pulses in 0 and 1, and the four-bank
// gate above kept the range opaque. Index 1 of a bank the pulse does not
// reach is ordinary art (map 84's crystal outlines in bank 3; map 57's 45
// BG1 cells in bank 3), so a cell wears the highlight only when its own
// bank's index 1 is the pulsed colour: g_reserved now asks banks 0 and 1 to
// agree, and each cell's bank is checked against bank 0 (entry_has_ink).
// 2026-12-14.
bool g_bank_hl[16] = {};
int g_stat_shadowed = 0;
int g_stat_fallback = 0;

// Per-frame memo for "does this tile's art use the highlight colour index".
// Reset every frame because the game streams tile art in by DMA.
std::int8_t g_has_ink[1024];

const std::uint8_t* g_vram = nullptr;
std::uint32_t g_char_base = 0;

// The world shadow: one entry per composed-map cell, and a copy of the array
// as last read, so a frame only classifies the cells that changed. 256 rows is
// kol_map_source's own bound on the array.
constexpr int kWorldCols = 128;
constexpr int kWorldMaxRows = 256;
std::uint16_t g_world[kLayers][kWorldMaxRows][kWorldCols];
std::uint16_t g_world_seen[kLayers][kWorldMaxRows][kWorldCols];
// Each cell wearing the highlight now: which of its 8x8 pixels are in the
// highlight's colour (bit y * 8 + x, as drawn: the entry's flips applied),
// 0 for none. The range's own pixels, for the lighting to spare (kol_focus);
// a whole tile spared lit the floor beside the range's edge too.
std::uint64_t g_world_lit[kLayers][kWorldMaxRows][kWorldCols];
// How many cells of g_world_lit are non-zero: with none, there is no range
// to hand out (and nothing for kol_focus to copy and scan every frame).
int g_world_lit_cells[kLayers] = {0, 0};
// The cells last read wearing the highlight's colour, looked at again every
// frame: a cell is read when its array entry changes, but its tile's ART
// can change under the same entry. Back from the unit sheets (B on the map,
// B again) the array is read the first frame the battle is up, while some
// terrain tiles still hold the window's art, which uses the highlight's
// index: 950 terrain cells were taken for highlight and never recorded,
// and a range opened over them stayed opaque (states/thor/0104).
// KOL_HIGHLIGHT_NO_RECHECK=1: read only when the entry changes, as before.
std::vector<std::uint32_t> g_world_inked[kLayers];
std::uint8_t g_world_in_list[kLayers][kWorldMaxRows][kWorldCols];
// Cells whose shadow came from the game's redraw rule (redraw_clean_entry)
// because they were never seen clean: a state loaded into an open range.
// The first time the game shows one clean, the two are compared.
std::uint8_t g_world_computed[kLayers][kWorldMaxRows][kWorldCols];
int g_stat_computed_right = 0, g_stat_computed_wrong = 0;

std::uint64_t ink_mask(std::uint16_t entry) {
    const std::uint32_t base = g_char_base + (entry & 0x3FFu) * 32u;
    if (!g_vram || base + 32u > 96u * 1024u) return 0;
    const unsigned want = static_cast<unsigned>(gba::g_ws_bg_underlay_index) & 0x0Fu;
    std::uint64_t m = 0;
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x) {
            const std::uint8_t b = g_vram[base + y * 4 + (x >> 1)];
            if (((x & 1) ? (b >> 4) : (b & 0x0Fu)) != want) continue;
            const int sx = (entry & 0x400u) ? 7 - x : x, sy = (entry & 0x800u) ? 7 - y : y;
            m |= std::uint64_t{1} << (sy * 8 + sx);
        }
    return m;
}
const std::uint8_t* g_world_array[kLayers] = {nullptr, nullptr};
int g_world_rows[kLayers] = {0, 0};
bool g_world_on = true;
unsigned long long g_epoch = 0;
int g_stat_world_fallback = 0;

// Live IO page, for the ring fallback's tile coordinates.
const std::uint8_t* g_io = nullptr;

int g_clear_layer = 0;

void clear_col(int tx) {
    for (int ty = 0; ty < kMapH; ++ty) g_shadow[g_clear_layer][ty][tx] = kNoShadow;
}
void clear_row(int ty) {
    for (int tx = 0; tx < kMapW; ++tx) g_shadow[g_clear_layer][ty][tx] = kNoShadow;
}
// Window [from, from+span-1] becomes [to, to+span-1]. Scrolling forward by d
// drops [from, from+d-1]; scrolling back by d drops [from+d, ...] reduced
// modulo span. A jump of a whole span or more drops everything.
void recycle(int from, int to, int span, void (*clear)(int)) {
    int d = to - from;
    if (d >= span || d <= -span) { for (int i = 0; i < span; ++i) clear(i); return; }
    const int n = (d > 0) ? d : -d;
    for (int k = 0; k < n; ++k) {
        const int idx = (d > 0) ? (from + k) : (from + d + k);
        clear(((idx % span) + span) % span);
    }
}

bool tile_has_ink(std::uint32_t tile) {
    if (tile >= 1024u || !g_vram) return false;
    if (g_has_ink[tile]) return g_has_ink[tile] > 0;
    const std::uint32_t base = g_char_base + tile * 32u;
    bool found = false;
    if (base + 32u <= 96u * 1024u) {
        const unsigned want =
            static_cast<unsigned>(gba::g_ws_bg_underlay_index) & 0x0Fu;
        for (std::uint32_t i = 0; i < 32u && !found; ++i) {
            const std::uint8_t b = g_vram[base + i];
            found = ((b & 0x0Fu) == want) || ((b >> 4) == want);
        }
    }
    g_has_ink[tile] = found ? 1 : -1;
    return found;
}

// The cell wears the highlight: its tile's art uses the colour index AND its
// palette bank is one the game pulses the range's colour into (g_bank_hl).
bool entry_has_ink(std::uint16_t entry) {
    return g_bank_hl[(entry >> 12) & 0x0Fu] && tile_has_ink(entry & 0x3FFu);
}

// ---- The game's own redraw, for a cell never seen clean ---------------------
//
// 0x08024CA0 writes both composed maps, a pair of tiles at a time, from a
// table of u16 descriptors (one per pair, the same index as the pair):
// x = bits 0-4, y = bits 8-12 (the cell on the 32x32 grid), the part = bits
// 5-7, a side bit 0x2000, and 0xC000 "redraw me". Each pair takes the two
// entries v, v+1 of a tile record, chosen by the cell's tile set (byte 0 of
// its 4-byte record), and for the walls also by the neighbour's (x, y-1) or
// (x-1, y). The range is a remap of that byte (0x080277B4): a cell whose
// flag byte has 0x08 and not 0x20 takes its tile set through a 32-byte table,
// the second half of it when 0x10 is clear. Nothing else changes, and the
// records are never rewritten, so the clean entries are the same rule with
// the remap left out. BG1's half of the routine is the same code on its own
// descriptor and output pointers. KOL_HIGHLIGHT_NO_REDRAW=1: none of this.
constexpr std::uint32_t kRedrawDesc[kLayers] = {usa(0x02029CD0u), usa(0x02029CD8u)};
constexpr std::uint32_t kRedrawOut[kLayers] = {usa(0x02029CD4u), usa(0x02029D30u)};
constexpr std::uint32_t kCellRecords = usa(0x02029CCCu);   // u32 -> 1024 x 4 bytes
constexpr std::uint32_t kCellFlags = usa(0x02001D50u);     // 1024 bytes, not a pointer
constexpr std::uint32_t kRangeRemap = usa(0x02004434u);    // u32 -> 64 bytes
constexpr std::uint32_t kTileIndex1 = usa(0x0200442Cu);    // u32 -> u16 per tile set
constexpr std::uint32_t kTileIndex2 = usa(0x020042E0u);    // u32 -> u16 per set pair
constexpr std::uint32_t kTileRecords = usa(0x02018440u);   // the records, in halfwords
constexpr int kRedrawRows = 96;   // the routine's own loop: 96 rows of 64 pairs

// EWRAM and the cartridge: the tile-set tables and the range's remap are ROM
// tables reached through EWRAM pointers.
struct Ewram {
    const std::uint8_t* p = nullptr;
    const std::uint8_t* rom = nullptr;
    std::uint32_t rom_size = 0;
    // Every address read here comes from guest memory: refuse what is not
    // inside EWRAM or the ROM rather than read past either.
    bool in(std::uint32_t a, std::uint32_t n) const {
        if (a >= 0x02000000u && a <= 0x02040000u - n) return true;
        return rom && a >= 0x08000000u && a - 0x08000000u <= rom_size - n && rom_size >= n;
    }
    std::uint8_t u8(std::uint32_t a) const {
        return a >= 0x08000000u ? rom[a - 0x08000000u] : p[a - 0x02000000u];
    }
    std::uint16_t u16(std::uint32_t a) const {
        return static_cast<std::uint16_t>(u8(a) | (u8(a + 1) << 8));
    }
    std::uint32_t u32(std::uint32_t a) const {
        return static_cast<std::uint32_t>(u16(a)) | (static_cast<std::uint32_t>(u16(a + 2)) << 16);
    }
};

// 0x080277B4's byte 0: the cell's tile set, remapped when it is in the range
// and `with_range` asks for the game's own picture.
bool redraw_cell_set(const Ewram& ew, std::uint32_t x, std::uint32_t y, bool with_range,
                     std::uint8_t* out) {
    const std::uint32_t idx = (x & 0xFFFFu) + ((y & 0xFFFFu) << 5);
    const std::uint32_t rec = ew.u32(kCellRecords) + idx * 4u;
    if (!ew.in(rec, 4) || !ew.in(kCellFlags + idx, 1)) return false;
    std::uint8_t set = ew.u8(rec);
    if (with_range) {
        const std::uint8_t f = ew.u8(kCellFlags + idx);
        if ((f & 0x08u) && !(f & 0x20u)) {
            const std::uint32_t t = ew.u32(kRangeRemap) + ((f & 0x10u) ? 0u : 0x20u) + set;
            if (!ew.in(t, 1)) return false;
            set = ew.u8(t);
        }
    }
    *out = set;
    return true;
}

// The two entries 0x08024CA0 writes for one pair of a layer. False where it
// writes none: a pair it does not own, part 0x40, or a wall at the grid's
// edge (no neighbour).
bool redraw_pair(const Ewram& ew, int layer, std::uint32_t pair, bool with_range,
                 std::uint16_t* v0) {
    const std::uint32_t da = ew.u32(kRedrawDesc[layer]) + pair * 2u;
    if (!ew.in(da, 2)) return false;
    const std::uint16_t d = ew.u16(da);
    // 0x8000 marks a pair the routine owns (it redraws those with 0x4000 too
    // and clears 0x4000 after); the rest of the array is not its to draw.
    if (!(d & 0x8000u)) return false;
    const std::uint32_t x = d & 0x1Fu, y = (d & 0x1F00u) >> 8, part = d & 0xE0u;
    const bool side = (d & 0x2000u) != 0;
    std::uint8_t a = 0, b = 0;
    if (!redraw_cell_set(ew, x, y, with_range, &a)) return false;
    std::uint32_t rec = 0, off = 0;
    if (part == 0x00u || part == 0x20u) {                   // 0x080286AC
        const std::uint32_t ia = ew.u32(kTileIndex1) + a * 2u;
        if (!ew.in(ia, 2)) return false;
        rec = kTileRecords + ew.u16(ia) * 2u;
        off = (part == 0x00u ? 2u : 6u) + (side ? 2u : 0u);
    } else if (part != 0x40u) {                             // 0x080286C8
        if (side ? y == 0 : x == 0) return false;
        if (!redraw_cell_set(ew, side ? x : x - 1u, side ? y - 1u : y, with_range, &b))
            return false;
        const std::uint32_t ia = ew.u32(kTileIndex2) + (a * 32u + b) * 2u;
        if (!ew.in(ia, 2)) return false;
        rec = kTileRecords + ew.u16(ia) * 2u;
        off = ((part - 0x60u) >> 5) * 4u + (side ? 2u : 0u);  // 0x60 -> 0, ... 0xE0 -> 0x10
    } else {
        return false;
    }
    if (!ew.in(rec + off, 2)) return false;
    *v0 = ew.u16(rec + off);
    return true;
}

// The clean entry of composed-map cell (row, col) of a layer, as the game
// draws it with no range up. Only while the routine's output pointer is the
// array the world shadow reads (BG1 served from kol_map_source's keep is not).
bool redraw_clean_entry(const Ewram& ew, int layer, const std::uint8_t* arr, int rows,
                        int row, int col, std::uint16_t* out) {
    if (!ew.p || rows != kRedrawRows || row < 0 || row >= rows || col < 0 || col >= 128)
        return false;
    const std::uint32_t o = ew.u32(kRedrawOut[layer]);
    if (!ew.in(o, kRedrawRows * 0x100u) || ew.p + (o - 0x02000000u) != arr) return false;
    std::uint16_t v = 0;
    if (!redraw_pair(ew, layer, static_cast<std::uint32_t>(row * 64 + col / 2), false, &v))
        return false;
    *out = static_cast<std::uint16_t>(v + (col & 1));
    return true;
}

int g_stat_calls = 0;
int g_stat_inked = 0;

extern "C" int kol_bg_underlay(int bg, int tile_x, int tile_y,
                               std::uint16_t entry, std::uint16_t* out_entry) {
    (void)entry;
    ++g_stat_calls;
    if (bg < 0 || bg >= kLayers || !g_enabled) return 0;
    if (tile_x < 0 || tile_x >= kMapW || tile_y < 0 || tile_y >= kMapH)
        return 0;
    const std::uint16_t s = g_shadow[bg][tile_y][tile_x];
    if (s == kNoShadow) { ++g_stat_fallback; return 0; }
    *out_entry = s;
    return 1;
}

void reset_world(int b) {
    for (int y = 0; y < kWorldMaxRows; ++y)
        for (int x = 0; x < kWorldCols; ++x) g_world[b][y][x] = kNoShadow;
    std::memset(g_world_lit[b], 0, sizeof g_world_lit[b]);
    g_world_inked[b].clear();
    std::memset(g_world_in_list[b], 0, sizeof g_world_in_list[b]);
    std::memset(g_world_computed[b], 0, sizeof g_world_computed[b]);
    g_world_lit_cells[b] = 0;
    g_world_array[b] = nullptr;
    g_world_rows[b] = 0;
}

void reset_all() {
    for (int b = 0; b < kLayers; ++b) {
        for (int y = 0; y < kMapH; ++y)
            for (int x = 0; x < kMapW; ++x) g_shadow[b][y][x] = kNoShadow;
        reset_world(b);
    }
}

// The renderer's sample seam. Places the screen sample on its world cell by
// the margins' own mapping and answers from the world shadow; when the
// composed map is not armed this frame, answers from the ring shadow at the
// wrapped tile the renderer would have passed the tile-keyed seam.
extern "C" int kol_bg_underlay_sample(int bg, int sample_hx, int sample_y,
                                      std::uint16_t entry,
                                      std::uint16_t* out_entry) {
    if (bg < 0 || bg >= kLayers || !g_enabled) return 0;
    int row = 0, col = 0;
    if (map_source_world_cell(bg, sample_hx, sample_y, &row, &col)) {
        ++g_stat_calls;
        const std::uint16_t s = g_world[bg][row][col];
        if (s == kNoShadow) { ++g_stat_world_fallback; return 0; }
        *out_entry = s;
        return 1;
    }
    if (!g_io) return 0;
    // Both terrain layers are 64x32 (checked in highlight_tick): 512x256 px.
    const std::size_t scr = 0x10u + 4u * static_cast<std::size_t>(bg);
    const int hofs = (g_io[scr] | (g_io[scr + 1] << 8)) & 0x1FF;
    const int vofs = (g_io[scr + 2] | (g_io[scr + 3] << 8)) & 0x1FF;
    const int tx = static_cast<int>(
        (static_cast<std::uint32_t>(sample_hx + hofs) & 511u) >> 3);
    const int ty = static_cast<int>(
        (static_cast<std::uint32_t>(sample_y + vofs) & 255u) >> 3);
    return kol_bg_underlay(bg, tx, ty, entry, out_entry);
}

// KOL_HIGHLIGHT_WORLD_CHECK=1: wherever the ring shadow and the world shadow
// both hold a cell of the authentic 240x160, they must hold the same entry.
// Sampled once per visible tile, at its top-left pixel.
void world_check(const std::uint8_t* io) {
    static long frames = 0, agree = 0, differ = 0, world_only = 0,
                ring_only = 0;
    static int reported = 0;
    for (int b = 0; b < kLayers; ++b) {
        const std::size_t scr = 0x10u + 4u * static_cast<std::size_t>(b);
        const int hofs = (io[scr] | (io[scr + 1] << 8)) & 0x1FF;
        const int vofs = (io[scr + 2] | (io[scr + 3] << 8)) & 0x1FF;
        for (int y = -(vofs & 7); y < 160; y += 8) {
            for (int x = -(hofs & 7); x < 240; x += 8) {
                const int sy = y < 0 ? 0 : y, sx = x < 0 ? 0 : x;
                int row = 0, col = 0;
                if (!map_source_world_cell(b, sx, sy, &row, &col)) continue;
                const int tx = ((sx + hofs) & 511) >> 3;
                const int ty = ((sy + vofs) & 255) >> 3;
                const std::uint16_t r = g_shadow[b][ty][tx];
                const std::uint16_t w = g_world[b][row][col];
                if (r == kNoShadow && w == kNoShadow) continue;
                if (r == kNoShadow) { ++world_only; continue; }
                if (w == kNoShadow) { ++ring_only; continue; }
                if (r == w) { ++agree; continue; }
                ++differ;
                if (reported < 8) {
                    ++reported;
                    std::fprintf(stderr,
                        "[hl-check] MISMATCH bg%d screen(%d,%d) ring(%d,%d)=%04X "
                        "world(%d,%d)=%04X\n", b, sx, sy, tx, ty, r, row, col, w);
                }
            }
        }
    }
    if ((++frames % 60) == 0) {
        std::fprintf(stderr,
            "[hl-check] %ld frames: agree=%ld differ=%ld world_only=%ld "
            "ring_only=%ld\n", frames, agree, differ, world_only, ring_only);
        std::fflush(stderr);
    }
}

}  // namespace

void highlight_set_enabled(bool on) {
    g_enabled = on;
    // install_highlight() may not have run yet; it reads g_enabled itself.
    if (g_installed) gba::g_ws_bg_underlay_layers = on && g_reserved ? 0x3u : 0x0u;
}

void highlight_stats(int* out_shadowed, int* out_fallback) {
    if (out_shadowed) *out_shadowed = g_stat_shadowed;
    if (out_fallback) *out_fallback = g_stat_fallback;
}

void install_highlight() {
    if (g_installed) return;
    g_installed = true;
    reset_all();
    g_epoch = g_runtime_state_epoch;

    if (const char* off = std::getenv("KOL_WS_NO_HIGHLIGHT_BLEND"))
        g_enabled = !(off[0] && off[0] != '0');
    if (const char* a = std::getenv("KOL_HIGHLIGHT_ALPHA")) {
        const int v = std::atoi(a);
        if (v >= 0 && v <= 16) gba::g_ws_bg_underlay_alpha =
            static_cast<unsigned>(v);
    }
    gba::g_ws_bg_underlay_provider = kol_bg_underlay;
    // KOL_WS_NO_HIGHLIGHT_WORLD=1 goes back to the ring shadow alone, exactly
    // as the renderer used it before the sample seam existed.
    if (const char* w = std::getenv("KOL_WS_NO_HIGHLIGHT_WORLD"))
        g_world_on = !(w[0] && w[0] != '0');
    gba::g_ws_bg_underlay_sample_provider =
        g_world_on ? kol_bg_underlay_sample : nullptr;
    gba::g_ws_bg_underlay_layers = g_enabled ? 0x3u : 0x0u;   // BG0 + BG1
}

void highlight_tick() {
    install_highlight();
    if (!g_enabled) return;
    g_stat_shadowed = 0;
    g_stat_fallback = 0;
    g_stat_inked = 0;
    g_stat_world_fallback = 0;
    // A state load can land in a different battle, or in the same one with the
    // range already open; either way nothing remembered still applies.
    if (g_runtime_state_epoch != g_epoch) {
        g_epoch = g_runtime_state_epoch;
        reset_all();
    }
    if (!is_battle_scene()) {
        // Leaving the map invalidates everything: the next battle reuses the
        // same tilemap slots and array for entirely different terrain.
        reset_all();
        return;
    }
    gba::GbaBus* bus = gbarecomp::active_bus();
    if (!bus) return;
    const std::uint8_t* vram = bus->vram_ptr();
    const std::uint8_t* io = bus->io().raw();
    if (!vram || !io) return;

    std::memset(g_has_ink, 0, sizeof g_has_ink);
    g_vram = vram;
    g_io = io;
    {
        static const bool any_palette = std::getenv("KOL_HIGHLIGHT_ANY_PALETTE") != nullptr;
        const std::uint8_t* pal = bus->pal_ptr();
        const unsigned idx = static_cast<unsigned>(gba::g_ws_bg_underlay_index) & 0x0Fu;
        auto colour = [&](unsigned bank) {
            const std::size_t at = (bank * 16u + idx) * 2u;
            return static_cast<unsigned>(pal[at] | (pal[at + 1] << 8));
        };
        g_reserved = any_palette || !pal || colour(0) == colour(1);
        for (unsigned k = 0; k < 16u; ++k)
            g_bank_hl[k] = any_palette || !pal || colour(k) == colour(0);
        // (Recording below goes on either way: only the blend and the lit
        // mask need the highlight's colour.)
        gba::g_ws_bg_underlay_layers = g_reserved ? 0x3u : 0x0u;
    }

    for (int b = 0; b < kLayers; ++b) {
        const std::size_t cnt = 0x08u + 2u * static_cast<std::size_t>(b);
        const std::size_t scr = 0x10u + 4u * static_cast<std::size_t>(b);
        const std::uint16_t bgcnt =
            static_cast<std::uint16_t>(io[cnt] | (io[cnt + 1] << 8));
        const std::uint32_t char_base = ((bgcnt >> 2) & 3u) * 0x4000u;
        const std::uint32_t screen_base = ((bgcnt >> 8) & 0x1Fu) * 0x800u;
        // Both terrain layers must be the 64x32 shape this shadow assumes.
        if (((bgcnt >> 14) & 3u) != 1u) continue;
        g_char_base = char_base;

        const std::uint32_t hofs =
            static_cast<std::uint32_t>(io[scr] | (io[scr + 1] << 8)) & 0x1FFu;
        const std::uint32_t vofs =
            static_cast<std::uint32_t>(io[scr + 2] | (io[scr + 3] << 8)) & 0x1FFu;
        const int c0 = static_cast<int>(hofs >> 3);
        const int r0 = static_cast<int>(vofs >> 3);

        // Recycling, handled exactly rather than by a visible-window guess. The
        // tilemap is a ring: column tx carries world column W with W congruent
        // to tx modulo kMapW, drawn from the window [c0, c0+kMapW-1]. When c0
        // moves, the columns dropping out of that window are reused for other
        // world columns, so their shadows must go. Which ones those are is
        // exact, and does not depend on how wide a view this build presents.
        static bool have_origin[kLayers] = {false, false};
        static int last_c0[kLayers] = {0, 0}, last_r0[kLayers] = {0, 0};
        if (!have_origin[b]) {
            have_origin[b] = true; last_c0[b] = c0; last_r0[b] = r0;
        }
        g_clear_layer = b;
        recycle(last_c0[b], c0, kMapW, clear_col);
        recycle(last_r0[b], r0, kMapH, clear_row);
        last_c0[b] = c0;
        last_r0[b] = r0;

        // Record a clean sighting for every cell not currently wearing the
        // highlight. Scanning the whole ring rather than just the viewport
        // costs 2048 cheap reads and shadows terrain before it scrolls in.
        for (int ty = 0; ty < kMapH; ++ty) {
            for (int tx = 0; tx < kMapW; ++tx) {
                const std::uint32_t block = static_cast<std::uint32_t>(tx >> 5);
                const std::size_t off = screen_base + block * 0x800u +
                    (static_cast<std::size_t>(ty) * 32u +
                     static_cast<std::size_t>(tx & 31)) * 2u;
                if (off + 1 >= 96u * 1024u) continue;
                const std::uint16_t entry = static_cast<std::uint16_t>(
                    vram[off] | (vram[off + 1] << 8));
                if (entry_has_ink(entry)) {
                    ++g_stat_inked;
                    if (g_shadow[b][ty][tx] != kNoShadow) ++g_stat_shadowed;
                } else {
                    g_shadow[b][ty][tx] = entry;
                }
            }
        }
    }

    if (std::getenv("KOL_HIGHLIGHT_DEBUG")) {
        static int f = 0;
        if ((f++ % 30) == 0) {
            int inked = 0;
            for (int b = 0; b < kLayers; ++b)
                for (int ty = 0; ty < kMapH; ++ty)
                    for (int tx = 0; tx < kMapW; ++tx)
                        if (g_shadow[b][ty][tx] != kNoShadow) ++inked;
            std::fprintf(stderr,
                "[hl] on=%d layers=%u alpha=%u prov=%p shadowed=%d/%d "
                "calls=%d fallback=%d inked_cells=%d scroll=%u,%u\n",
                (int)g_enabled, gba::g_ws_bg_underlay_layers,
                gba::g_ws_bg_underlay_alpha,
                (void*)gba::g_ws_bg_underlay_provider, inked, kLayers * kMapW * kMapH,
                g_stat_calls, g_stat_fallback, g_stat_inked, 0u, 0u);
            std::fflush(stderr);
        }
        g_stat_calls = 0;
    }
}

// A cell seen clean. If its shadow was computed, the game's own picture now
// says whether the rule was right.
void record_clean(int b, int r, int c, std::uint16_t v) {
    if (g_world_computed[b][r][c]) {
        g_world_computed[b][r][c] = 0;
        if (g_world[b][r][c] == v) {
            ++g_stat_computed_right;
        } else {
            ++g_stat_computed_wrong;
            std::fprintf(stderr, "[hl-redraw] WRONG bg%d row %d col %d: computed %04X, the game drew %04X\n",
                         b, r, c, g_world[b][r][c], v);
        }
    }
    g_world[b][r][c] = v;
}

// KOL_HIGHLIGHT_REDRAW_CHECK=1: the redraw rule WITH the range must give every
// pair the game's routine writes exactly as the composed map holds it, and
// WITHOUT it every cell seen clean as it was seen.
void redraw_check(const Ewram& ew) {
    static int frame = 0;
    if ((frame++ % 60) != 0) return;
    for (int b = 0; b < kLayers; ++b) {
        const std::uint8_t* arr = g_world_array[b];
        const int rows = g_world_rows[b];
        if (!arr || rows != kRedrawRows) continue;
        const std::uint32_t o = ew.u32(kRedrawOut[b]);
        if (!ew.in(o, kRedrawRows * 0x100u) || ew.p + (o - 0x02000000u) != arr) {
            std::fprintf(stderr, "[hl-redraw] bg%d: the routine's output %08X is not the array read\n", b, o);
            continue;
        }
        int match = 0, mismatch = 0, none = 0, clean_ok = 0, clean_bad = 0, printed = 0;
        for (int pair = 0; pair < kRedrawRows * 64; ++pair) {
            const int r = pair / 64, c = (pair % 64) * 2;
            const std::uint16_t a0 = static_cast<std::uint16_t>(arr[r * 0x100 + c * 2] | (arr[r * 0x100 + c * 2 + 1] << 8));
            const std::uint16_t a1 = static_cast<std::uint16_t>(arr[r * 0x100 + c * 2 + 2] | (arr[r * 0x100 + c * 2 + 3] << 8));
            // A pair still waiting for the routine (0x4000) holds its old picture.
            if (ew.u16(ew.u32(kRedrawDesc[b]) + pair * 2u) & 0x4000u) { ++none; continue; }
            std::uint16_t v = 0;
            if (!redraw_pair(ew, b, static_cast<std::uint32_t>(pair), true, &v)) { ++none; continue; }
            const std::uint16_t v1 = static_cast<std::uint16_t>(v + 1);
            if (v == a0 && v1 == a1) {
                ++match;
            } else {
                ++mismatch;
                if (printed++ < 12)
                    std::fprintf(stderr, "[hl-redraw] bg%d pair %d (row %d col %d) desc %04X: rule %04X %04X, array %04X %04X\n",
                                 b, pair, r, c, ew.u16(ew.u32(kRedrawDesc[b]) + pair * 2u), v, v1, a0, a1);
            }
            std::uint16_t cl = 0;
            if (!redraw_pair(ew, b, static_cast<std::uint32_t>(pair), false, &cl)) continue;
            for (int k = 0; k < 2; ++k) {
                const std::uint16_t w = g_world[b][r][c + k];
                if (w == kNoShadow || g_world_computed[b][r][c + k]) continue;
                if (w == static_cast<std::uint16_t>(cl + k)) ++clean_ok; else ++clean_bad;
            }
        }
        std::fprintf(stderr, "[hl-redraw] bg%d: rule = array on %d pairs, differs on %d, writes none on %d; "
                     "clean rule = seen clean on %d cells, differs on %d; computed later seen right %d wrong %d\n",
                     b, match, mismatch, none, clean_ok, clean_bad, g_stat_computed_right, g_stat_computed_wrong);
    }
    std::fflush(stderr);
}

void highlight_world_tick() {
    if (!g_installed || !g_enabled || !g_world_on || !g_vram || !g_io) return;
    if (!is_battle_scene()) return;   // highlight_tick has already reset
    // (Read with no highlight colour too: see g_reserved. Nothing is handed
    // out then: highlight_world_lit checks it.)
    // Only a map verified THIS frame against what the guest drew is read. A
    // frame it does not verify leaves the shadow as it was.
    if (!map_source_armed()) return;
    // Nor one served with BG1's array not whole yet (map_source_rearmed: map
    // 84's scene loads its map again): its empty cells were recorded as the
    // terrain, and the crystals' tiles with ink-coloured pixels that came
    // back over them were then drawn through, their outlines gone for the
    // rest of the scene.
    if (map_source_rearmed()) return;

    int changed = 0, recorded = 0, polluted = 0, shadowed = 0, computed = 0;
    Ewram ew;
    if (gba::GbaBus* bus = gbarecomp::active_bus()) {
        ew.p = bus->ewram_ptr();
        ew.rom = bus->rom_ptr();
        ew.rom_size = static_cast<std::uint32_t>(bus->rom_size());
    }
    static const bool redraw_on = std::getenv("KOL_HIGHLIGHT_NO_REDRAW") == nullptr;
    for (int b = 0; b < kLayers; ++b) {
        int rows = 0;
        const std::uint8_t* arr = map_source_array(b, &rows);
        if (!arr || rows > kWorldMaxRows) continue;
        // A different array or shape is a different map: nothing carries over.
        const bool fresh = arr != g_world_array[b] || rows != g_world_rows[b];
        if (fresh) {
            reset_world(b);
            g_world_array[b] = arr;
            g_world_rows[b] = rows;
        }
        const std::size_t cnt = 0x08u + 2u * static_cast<std::size_t>(b);
        const std::uint16_t bgcnt =
            static_cast<std::uint16_t>(g_io[cnt] | (g_io[cnt + 1] << 8));
        g_char_base = ((bgcnt >> 2) & 3u) * 0x4000u;

        for (int r = 0; r < rows; ++r) {
            const std::uint8_t* src = arr + static_cast<std::size_t>(r) * 0x100u;
            // The terrain does not change during a battle; only the highlight
            // comes and goes. So almost every row is identical to last frame's
            // and costs one compare.
            if (!fresh && std::memcmp(src, g_world_seen[b][r], 0x100u) == 0)
                continue;
            for (int c = 0; c < kWorldCols; ++c) {
                const std::uint16_t v = static_cast<std::uint16_t>(
                    src[c * 2] | (src[c * 2 + 1] << 8));
                if (!fresh && v == g_world_seen[b][r][c]) continue;
                g_world_seen[b][r][c] = v;
                ++changed;
                const bool ink = entry_has_ink(v);
                const std::uint64_t lit = ink ? ink_mask(v) : 0;
                g_world_lit_cells[b] += (lit != 0) - (g_world_lit[b][r][c] != 0);
                g_world_lit[b][r][c] = lit;
                if (!ink) {
                    record_clean(b, r, c, v);
                    ++recorded;
                } else if (!g_world_in_list[b][r][c]) {
                    g_world_in_list[b][r][c] = 1;
                    g_world_inked[b].push_back(static_cast<std::uint32_t>(r * kWorldCols + c));
                }
            }
        }
        // The inked cells again, by their tile's art as it is this frame.
        static const bool no_recheck = std::getenv("KOL_HIGHLIGHT_NO_RECHECK") != nullptr;
        std::vector<std::uint32_t>& inked = g_world_inked[b];
        for (std::size_t i = 0; i < inked.size() && !no_recheck;) {
            const int r = static_cast<int>(inked[i] / kWorldCols), c = static_cast<int>(inked[i] % kWorldCols);
            const std::uint16_t v = g_world_seen[b][r][c];
            const bool ink = entry_has_ink(v);
            const std::uint64_t lit = ink ? ink_mask(v) : 0;
            g_world_lit_cells[b] += (lit != 0) - (g_world_lit[b][r][c] != 0);
            g_world_lit[b][r][c] = lit;
            if (ink) { ++i; continue; }
            record_clean(b, r, c, v);
            ++recorded;
            g_world_in_list[b][r][c] = 0;
            inked[i] = inked.back();
            inked.pop_back();
        }
        // Inked cells never seen clean (a state loaded into an open range):
        // the game's own redraw rule without the range. A result carrying the
        // highlight's colour itself is not taken (it would blend the range
        // with itself).
        if (redraw_on && ew.p) {
            for (const std::uint32_t at : inked) {
                const int r = static_cast<int>(at / kWorldCols), c = static_cast<int>(at % kWorldCols);
                if (g_world[b][r][c] != kNoShadow) continue;
                std::uint16_t v = 0;
                if (!redraw_clean_entry(ew, b, arr, rows, r, c, &v)) continue;
                if (entry_has_ink(v)) continue;
                g_world[b][r][c] = v;
                g_world_computed[b][r][c] = 1;
                ++computed;
            }
        }
    }

    static const bool debug = std::getenv("KOL_HIGHLIGHT_DEBUG") != nullptr;
    static const bool check =
        std::getenv("KOL_HIGHLIGHT_WORLD_CHECK") != nullptr;
    if (debug) {
        static int f = 0;
        if ((f++ % 30) == 0 || changed) {
            // A shadow whose own art now carries the highlight colour would
            // blend the highlight with itself. Counted, never expected.
            for (int b = 0; b < kLayers; ++b)
                for (int r = 0; r < g_world_rows[b]; ++r)
                    for (int c = 0; c < kWorldCols; ++c) {
                        const std::uint16_t w = g_world[b][r][c];
                        if (w == kNoShadow) continue;
                        ++shadowed;
                        if (entry_has_ink(w)) ++polluted;
                    }
            std::fprintf(stderr,
                "[hl-world] rows=%d,%d changed=%d recorded=%d computed=%d shadowed=%d "
                "polluted=%d world_fallback=%d\n",
                g_world_rows[0], g_world_rows[1], changed, recorded, computed, shadowed,
                polluted, g_stat_world_fallback);
            std::fflush(stderr);
        }
    }
    if (check) world_check(g_io);
    static const bool redraw_check_on = std::getenv("KOL_HIGHLIGHT_REDRAW_CHECK") != nullptr;
    if (redraw_check_on && ew.p) redraw_check(ew);
}

const std::uint64_t* highlight_world_lit(int bg, int* out_rows) {
    if (bg < 0 || bg >= kLayers || !g_reserved || !g_world_array[bg] || g_world_lit_cells[bg] == 0) return nullptr;
    if (out_rows) *out_rows = g_world_rows[bg];
    return &g_world_lit[bg][0][0];
}

}  // namespace kol
