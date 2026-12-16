// kol_focus_top.cpp — what the battlefield seen from straight above shows that
// the game never drew (Options > Top View; kol_perspective top_camera): the
// ground behind a step, the far slope of a roof. SceneBuild::top_fill lists it,
// each piece with a scene pixel whose art stands in for it.

#include "kol_focus.h"
#include "kol_focus_internal.h"
#include "kol_perspective.h"

#include <algorithm>
#include <bit>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace kol_focus_detail {

// A cell's top is 256 pixels of the game's picture: columns c = -16 .. 15 from its
// back corner's, rows q = 0 .. 15 down from it. A set of them, a row a word.
namespace {
struct CellMask {
    std::uint32_t row[16] = {};
    int count() const {
        int n = 0;
        for (const std::uint32_t r : row) n += std::popcount(r);
        return n;
    }
};
// The columns of row q inside the diamond.
std::uint32_t diamond_row(int q) {
    std::uint32_t m = 0;
    for (int c = -16; c < 16; ++c) {
        const int half = (c >= 0 ? c : -c - 1) >> 1;
        if (q >= half && q < 16 - half) m |= 1u << (c + 16);
    }
    return m;
}
struct TopCell {
    int cx, cz, h, rec;
    bool range;        // the map paints the move or attack range on it
    int sx, sy;        // its top's back corner in the scene
    CellMask seen;     // the top's pixels the picture shows, and may lend to others
    CellMask need;     // ... and those it does not (no roof over them)
    int roof = -1;     // a house's: the roof art used on it (a scene pixel), and whose it is
    bool roof_own = false;
    int roof_off = 99; // how far from the cell's middle that art is (its edges are outlines)
    int roofed = 0;    // how many of its pixels are under a roof
};
// A fast hash over an array's bytes, eight at a time.
std::uint64_t mix(std::uint64_t h, std::uint64_t v) {
    h = (h ^ v) * 0x9E3779B97F4A7C15ull;
    return h ^ (h >> 32);
}
template <class T>
std::uint64_t mix_all(std::uint64_t h, const std::vector<T>& v) {
    const auto* p = reinterpret_cast<const unsigned char*>(v.data());
    const std::size_t n = v.size() * sizeof(T);
    std::size_t i = 0;
    for (std::uint64_t x; i + 8 <= n; i += 8) {
        std::memcpy(&x, p + i, 8);
        h = mix(h, x);
    }
    for (; i < n; ++i) h = mix(h, p[i]);
    return mix(h, n);
}
std::uint64_t mix_roof(std::uint64_t k, const kol::TileRoof& r) {
    for (const int v : {r.x0, r.z0, r.x1, r.z1, static_cast<int>(r.along_x), r.gables, r.eave2, r.ridge2, r.shape,
                        static_cast<int>(r.open), r.dx8, r.dz8})
        k = mix(k, static_cast<std::uint32_t>(v));
    return k;
}
std::uint64_t g_top_key = 0;   // what g_top_fill was listed from (0: nothing)
}  // namespace

// Whether g_top_fill still stands: everything top_fill reads is as it was when it was
// listed (the pieces name scene pixels, not colours, so the art may move).
// KOL_TOP_NO_CACHE=1: listed every picture. KOL_TOP_CACHE_LOG=1: how often it is kept.
bool SceneBuild::top_fill_kept() {
    static const bool off = kol::env_true("KOL_TOP_NO_CACHE"), log = kol::env_true("KOL_TOP_CACHE_LOG");
    std::uint64_t k = mix(mix(1, static_cast<std::uint64_t>(w) << 32 | static_cast<std::uint32_t>(h)),
                          static_cast<std::uint64_t>(static_cast<std::uint32_t>(ox + kx)) << 32 | static_cast<std::uint32_t>(oy + ky));
    k = mix(k, house_key);
    for (int cz = field_z0; cz <= field_z1; ++cz)
        for (int cx = field_x0; cx <= field_x1; ++cx) {
            const std::uint32_t at = in_game(cx, cz) ? e(kGrid) + game_cell(cx, cz) : 0;
            const int rec = in_game(cx, cz) ? record_of(ew[at]) : -1, range = in_game(cx, cz) ? ew[at + 2] & 0x40 : 0;
            k = mix(k, static_cast<std::uint64_t>(static_cast<std::uint32_t>(cell_height(cx, cz))) << 32 |
                           static_cast<std::uint32_t>((rec & 0xFFFF) << 8 | range | (round_of[gi(cx, cz)] >= 0 ? 1 : 0)));
        }
    for (const kol::TileRoof& r : roofs) k = mix_roof(k, r);
    k = mix_all(mix_all(mix_all(k, g_xz), g_y), g_kind);
    k = mix_all(mix_all(mix_all(mix_all(k, g_face), g_roofed), g_cell_owner), g_cursor_face);
    k = mix_all(mix_all(mix_all(mix_all(k, g_lift), g_under_xz), g_under_y), g_under_kind);
    for (const auto& b : g_blocks) k = mix(k, b.surface ? 1 : 0);
    if (!k) k = 1;
    const bool kept = !off && k == g_top_key;
    g_top_key = k;
    static int n = 0, hits = 0;
    ++n;
    hits += kept;
    if (log && n % 30 == 0) std::fprintf(stderr, "top-fill: kept %d of %d\n", hits, n);
    return kept;
}

// The grid cursor seen from above. The game's own sprites are no use there: it draws
// them where its flat view has the cell, which may be past the picture (dragged away, or
// a low cell seen from a high one's height), read a wrap off, or behind a wall or a pot
// (a drag from a map's top to its bottom left the target alone under the map, map
// 109; the user, 2026-12-16). Their pixels go (g_floating: the ground under them shows)
// and the same tiles are drawn on the cell by the warp (kol_perspective top_cursor_over),
// whole. The corners as the game lays them from the cell's middle: left and right at
// (-14, -4) and (6, -4), top and bottom at (-4, -9) and (-4, 0); the hand at -5,
// bobbing between rows -40 and -46.
void SceneBuild::top_cursor() {
    const std::size_t n = static_cast<std::size_t>(w) * h;
    bool mine[128] = {}, piece = false;
    int hand_dy = 0;
    for (int k = 0; k < g_entry_n && k < 128; ++k) {
        const ObjEntry& en = g_entries[k];
        const bool hand = cursor_hand_entry(en.a2, en.w, en.h);
        mine[k] = hand || cursor_piece_entry(en.a2, en.w, en.h);
        piece |= mine[k] && !hand;
        if (hand && slot_on) {
            const int dy = en.y + 256 * static_cast<int>(std::lround((slot_sy - 43 - en.y) / 256.0)) - slot_sy;
            if (dy >= -48 && dy <= -38) hand_dy = dy;
        }
    }
    for (std::size_t k = 0; k < n; ++k)
        if (g_obj_top[k] >= 0 && g_obj_top[k] < 128 && mine[g_obj_top[k]] && g_iface[k]) {
            g_floating[k] = 1;
            g_floating_any = true;
        }
    if (!slot_on || !cap.obj_ok) return;
    // Out: not parked at (-24, -300), as under a menu, and where the game would draw
    // it, it does. (Its screen place is a frame behind the camera: a fast drag's step off.)
    const int sx = (slot_x - slot_z) >> 1, sy = ((slot_x + slot_z) >> 2) - (slot_y >> 1);
    const bool placed = slot_sx != -24 || slot_sy != -300 || (std::abs(slot_sx - sx - kx) <= 2 && std::abs(slot_sy - sy - ky) <= 2);
    const bool in_native = slot_sx >= 16 && slot_sx < 224 && slot_sy >= 16 && slot_sy < 144;
    static const bool log = kol::env_true("KOL_TOP_CURSOR_LOG");
    if (log)
        std::fprintf(stderr, "top-cursor: cell %d,%d y %d screen %d,%d off %d,%d%s%s%s\n", slot_x >> 5, slot_z >> 5, slot_y, slot_sx, slot_sy,
                     slot_sx - sx - kx, slot_sy - sy - ky, placed ? "" : " parked", piece ? "" : " no sprites", cursor ? "" : " out of view");
    if (!placed || (in_native && !piece)) return;
    if (!hand_dy) {   // (the game's bob, a frame each)
        static constexpr std::uint8_t kBob[][2] = {{40, 12}, {41, 4}, {42, 4}, {43, 4}, {44, 4}, {45, 4}, {46, 6}, {43, 2}};
        int f = static_cast<int>(cap.serial % 40u);
        for (const auto& b : kBob) {
            hand_dy = -b[0];
            if ((f -= b[1]) < 0) break;
        }
    }
    // The back corner is behind whoever stands on the cell.
    bool stood = false;
    for (int u = 0; u < count; ++u)
        stood |= units[u].x >> 5 == slot_x >> 5 && units[u].z >> 5 == slot_z >> 5 && std::abs(units[u].y - slot_y) < 16;
    const auto add = [&](unsigned tile, int x0, int y0, int rows, bool hflip, bool vflip, bool hand) {
        for (int ty = 0; ty < rows; ++ty)
            for (int tx = 0; tx < 8; ++tx) {
                // (8 x 16: the second tile follows the first, or is a row of 32 on.)
                const unsigned t = tile + (ty >= 8 ? (g_map_1d ? 1u : 32u) : 0u);
                const int rx = hflip ? 7 - tx : tx, ry = vflip ? 7 - (ty & 7) : ty & 7;
                const std::uint8_t two = cap.obj_tiles[t * 32u + static_cast<unsigned>(ry * 4 + rx / 2)];
                const unsigned c = rx & 1 ? two >> 4 : two & 15u;
                if (!c) continue;
                const unsigned v = cap.pal[0x200u + c * 2u] | (cap.pal[0x201u + c * 2u] << 8);
                const auto up = [](unsigned q) { q &= 31u; return static_cast<std::uint8_t>(q << 3 | q >> 2); };
                g_top_cursor.push_back({static_cast<std::int8_t>(x0 + tx), static_cast<std::int8_t>(y0 + ty), up(v), up(v >> 5), up(v >> 10), hand});
            }
    };
    if (!stood) add(kCursorEnd, -4, -9, 8, false, false, false);
    add(kCursorSide, -14, -4, 8, false, false, false);
    add(kCursorSide, 6, -4, 8, true, false, false);
    add(kCursorEnd, -4, 0, 8, false, true, false);
    add(kCursorHand, -5, hand_dy, 16, false, false, true);
    g_top_cursor_at[0] = sx;
    g_top_cursor_at[1] = slot_x + slot_z;
    g_top_cursor_at[2] = slot_y;
}

void SceneBuild::top_fill() {
    if (kol::g_cam_cap_top() <= 0.0f) {
        g_top_fill.clear();
        g_top_key = 0;
        return;
    }
    if (top_fill_kept()) return;
    g_top_fill.clear();
    const std::size_t n = static_cast<std::size_t>(w) * h;
    if (g_xz.size() != n || g_y.size() != n || g_kind.size() != n) return;
    const bool unders = g_lift.size() == n && g_under_xz.size() == n && g_under_y.size() == n && g_under_kind.size() == n;
    const int bx = ox + kx, by = oy + ky;
    // Whether the picture shows the surface at height y (within `tol`) at scene pixel
    // (px, py): 1 in the scene, 2 as a lifted square's own pixel, 0 not.
    // (Its depth follows from its row and height; a slope's steep rows put a pixel a
    // few units of height off many of depth away, so `depth` is checked there.)
    auto shows = [&](int px, int py, float y, float tol, bool flat, float depth = -1.0e9f) {
        if (px < 0 || py < 0 || px >= w || py >= h) return 0;
        const std::size_t k = static_cast<std::size_t>(py) * w + px;
        if (depth > -1.0e8f && std::abs(static_cast<float>(g_xz[k]) - depth) > 4.0f) return 0;
        if (unders && g_lift[k]) {
            if (g_under_kind[k] != kol::kSceneNone && (!flat || g_under_kind[k] == kol::kSceneFlat) &&
                std::abs(static_cast<float>(g_under_y[k]) - y) <= tol)
                return 1;
            const int b = g_lift[k] - 1;
            if (b >= static_cast<int>(g_blocks.size()) || !g_blocks[b].surface) return 0;
            return g_kind[k] != kol::kSceneNone && (!flat || g_kind[k] == kol::kSceneFlat) &&
                           std::abs(static_cast<float>(g_y[k]) - y) <= tol
                       ? 2 : 0;
        }
        return g_kind[k] != kol::kSceneNone && (!flat || g_kind[k] == kol::kSceneFlat) &&
                       std::abs(static_cast<float>(g_y[k]) - y) <= tol
                   ? 1 : 0;
    };
    auto pixel = [&](int px, int py) { return py * w + px; };

    static const std::uint32_t* const diamond = [] {
        static std::uint32_t d[16];
        for (int q = 0; q < 16; ++q) d[q] = diamond_row(q);
        return d;
    }();
    // Each roof texel's stand-in is kept from picture to picture, and looked for again
    // only once the picture no longer shows it; where there was none, once the view
    // has moved half a cell. At most kSteps places are looked at a picture (the rest of
    // the roof waits in its cell's one colour): a first look at map 6's houses took a
    // quarter of a second.
    struct RoofMemo { RoofArt art; std::int16_t none_x, none_y; std::uint8_t state; };   // 0 not looked for, 1 found, 2 none
    static std::vector<RoofMemo> memo;   // 512 a cell
    static std::uint64_t memo_key = 0;
    constexpr int kSteps = 40000;
    int steps = 0;
    if (!roofs.empty()) {
        std::uint64_t key = mix(house_key, static_cast<std::uint64_t>(current_map()));
        for (const kol::TileRoof& r : roofs) key = mix_roof(key, r);
        if (key != memo_key || memo.empty()) memo.assign(static_cast<std::size_t>(kGridSide) * kGridSide * 512, RoofMemo{});
        memo_key = key;
    }
    static std::vector<TopCell> cells;
    cells.clear();
    for (int cz = field_z0; cz <= field_z1; ++cz)
        for (int cx = field_x0; cx <= field_x1; ++cx) {
            int hh = cell_height(cx, cz);
            if (hh < 0) continue;
            // (A rounded box, a barrel or a tower: the ground round its foot. Its top
            // is drawn, as it stands over what is behind it.)
            if (round_of[gi(cx, cz)] >= 0) {
                int base = INT_MAX;
                for (int dz = -1; dz <= 1; ++dz)
                    for (int dx = -1; dx <= 1; ++dx)
                        if (in_grid(cx + dx, cz + dz) && round_of[gi(cx + dx, cz + dz)] < 0)
                            if (const int nh = cell_height(cx + dx, cz + dz); nh >= 0) base = std::min(base, nh);
                if (base != INT_MAX) hh = base;
            }
            TopCell t;
            t.cx = cx; t.cz = cz; t.h = hh;
            t.rec = in_game(cx, cz) ? record_of(ew[e(kGrid) + game_cell(cx, cz)]) : -1;
            t.range = in_game(cx, cz) && (ew[e(kGrid) + game_cell(cx, cz) + 2] & 0x40u) != 0;
            t.sx = 16 * (cx - cz) + bx;
            t.sy = 8 * (cx + cz) - 8 * hh + by;
            // (Wholly off the composed scene and far from it: nothing of it is near the view.)
            const int row0 = 8 * (cx + cz) + by;
            if (t.sx < -32 || t.sx > w + 32 || row0 < -h || row0 > 2 * h + 320) continue;
            const float y = 16.0f * static_cast<float>(hh);
            const bool roofed = !roofs.empty();
            for (int q = 0; q < 16; ++q)
                for (int c = -16; c < 16; ++c) {
                    const std::uint32_t bit = 1u << (c + 16);
                    if (!(diamond[q] & bit)) continue;
                    if (roofed) {
                        const float ee = 32.0f * (cx - cz) + 2.0f * c + 1.0f, d = 32.0f * (cx + cz) + 4.0f * q + 2.0f;
                        float ry;
                        if (house_top(0.5f * (d + ee), 0.5f * (d - ee), &ry) && ry >= y) {
                            ++t.roofed;
                            // The roof there: seen, or the roof's other slope stands in.
                            const float row = static_cast<float>(by) + 0.25f * d - 0.5f * ry;
                            const int px = t.sx + c, py = static_cast<int>(std::floor(row));
                            const int off = 2 * std::abs(q - 8) + std::abs(c);
                            if (off < t.roof_off && roof_px(px, py) && g_roofed[static_cast<std::size_t>(pixel(px, py))] &&
                                !cursor_px(pixel(px, py)) && shows(px, py, ry, 6.0f, false, d)) {
                                t.roof = pixel(px, py);
                                t.roof_off = off;
                                t.roof_own = unders && g_lift[static_cast<std::size_t>(t.roof)] &&
                                             shows(px, py, ry, 6.0f, false, d) == 2;
                            }
                            if (roof_px(px, py) && shows(px, py, ry, 6.0f, false, d)) continue;
                            RoofMemo& m = memo[static_cast<std::size_t>(gi(cx, cz)) * 512 + static_cast<std::size_t>(q * 32 + c + 16)];
                            int own = 0, roof_k = m.state == 1 ? roof_art_px(m.art, &own, shows) : -1;
                            if (roof_k < 0) {
                                if (m.state == 2 && std::abs(m.none_x - bx) < 16 && std::abs(m.none_y - by) < 16) continue;
                                if (steps > kSteps) continue;
                                // One beside it carried on, else a search. Where those beside
                                // it have none either, only every fourth place each way looks:
                                // the others follow from it at the next pictures.
                                struct { int dq, dc; float dX, dZ; } constexpr kBeside[4] = {
                                    {0, -1, 1.0f, -1.0f}, {-1, 0, 2.0f, 2.0f}, {0, 1, -1.0f, 1.0f}, {1, 0, -2.0f, -2.0f}};
                                bool found = false, none = false;
                                for (const auto& b : kBeside) {
                                    const int nq = q + b.dq, nc = c + 16 + b.dc;
                                    if (nq < 0 || nq > 15 || nc < 0 || nc > 31 || !(diamond[nq] >> nc & 1u)) continue;
                                    const RoofMemo& o = (&m)[b.dq * 32 + b.dc];
                                    none |= o.state == 2;
                                    if (o.state != 1) continue;
                                    ++steps;
                                    if ((found = roof_art_next(o.art, b.dX, b.dZ, ry, &m.art, shows))) break;
                                }
                                if (!found && none && (q & 3 || c & 3)) continue;
                                if (found || top_roof_art(0.5f * (d + ee), 0.5f * (d - ee), ry, &m.art, &steps, shows)) {
                                    m.state = 1;
                                    roof_k = roof_art_px(m.art, &own, shows);
                                } else {
                                    m.state = 2;
                                    m.none_x = static_cast<std::int16_t>(bx);
                                    m.none_y = static_cast<std::int16_t>(by);
                                }
                                if (roof_k < 0) continue;
                            }
                            if (off < t.roof_off) {
                                t.roof = roof_k;
                                t.roof_own = own == 2;
                                t.roof_off = off;
                            }
                            // (The slope's fall a unit along e and d, from the roof itself.)
                            float y1 = ry, y2 = ry;
                            roof_only_y(0.5f * (d + ee + 1.0f), 0.5f * (d - ee - 1.0f), &y1, false);
                            roof_only_y(0.5f * (d + 1.0f + ee), 0.5f * (d + 1.0f - ee), &y2, false);
                            // (Past its end or over a ridge: none; a spike stood there as the view tilted.)
                            if (std::abs(y1 - ry) > 2.5f) y1 = ry;
                            if (std::abs(y2 - ry) > 2.5f) y2 = ry;
                            g_top_fill.push_back({t.sx + c, 1, static_cast<float>(32 * (cx + cz) + 4 * q), ry,
                                                  2.0f * (y1 - ry), y2 - ry, roof_k, own == 2});
                            continue;
                        }
                    }
                    if (!shows(t.sx + c, t.sy + q, y, 2.0f, true)) t.need.row[q] |= bit;
                    else if (!cursor_px(pixel(t.sx + c, t.sy + q))) t.seen.row[q] |= bit;
                }
            cells.push_back(t);
        }
    if (steps > kSteps) g_top_key = 0;   // not finished: listed again for the next picture
    // Each cell's missing pixels from the cells that show them: one of the same
    // terrain record, near, and as much of it from one cell as there is.
    struct Donor { int i; float score; };
    static std::vector<Donor> donors;
    const int whole = [&] {
        int n = 0;
        for (int q = 0; q < 16; ++q) n += std::popcount(diamond[q]);
        return n;
    }();
    static std::vector<int> whole_cells;   // those seen whole, none of it a lifted square's
    whole_cells.clear();
    for (int i = 0; i < static_cast<int>(cells.size()); ++i) {
        const TopCell& o = cells[static_cast<std::size_t>(i)];
        if (o.seen.count() != whole) continue;
        bool scene = true;
        if (unders)
            for (int q = 0; q < 16 && scene; ++q)
                for (int c = -16; c < 16 && scene; ++c)
                    if (diamond[q] >> (c + 16) & 1u)
                        scene = shows(o.sx + c, o.sy + q, 16.0f * static_cast<float>(o.h), 2.0f, true) == 1;
        if (scene) whole_cells.push_back(i);
    }
    // A cell whose roof has no art yet takes one colour: the roof pixel seen nearest the
    // middle of a cell that is all roof.
    int any_roof = -1, any_off = 99;
    bool any_own = false;
    for (const TopCell& t : cells)
        if (t.roof >= 0 && t.roofed == whole && t.roof_off < any_off) any_roof = t.roof, any_own = t.roof_own, any_off = t.roof_off;
    for (const TopCell& t : cells) {
        const float d0 = static_cast<float>(32 * (t.cx + t.cz)), y0 = 16.0f * static_cast<float>(t.h);
        if (const int k = t.roof >= 0 && t.roof_off < 8 ? t.roof : any_roof; k >= 0 && 2 * t.roofed >= whole) {
            g_top_fill.push_back({t.sx, -1, d0, y0, 0.0f, 0.0f, k, k == any_roof ? any_own : t.roof_own});
            continue;
        }
        int best = -1, score = INT_MAX;
        for (const int i : whole_cells) {
            const TopCell& o = cells[static_cast<std::size_t>(i)];
            const int dx = o.cx - t.cx, dz = o.cz - t.cz;
            const int sc = (o.range == t.range ? 0 : 8000) + (o.rec == t.rec ? 0 : 4000) + dx * dx + dz * dz;
            if (sc < score) { score = sc; best = i; }
        }
        if (best < 0) continue;
        const TopCell& o = cells[static_cast<std::size_t>(best)];
        g_top_fill.push_back({t.sx, 0, d0, y0, 0.0f, 0.0f, pixel(o.sx, o.sy), false});
    }
    for (const TopCell& t : cells) {
        CellMask need = t.need;
        int left = need.count();
        if (!left) continue;
        const int all = left;
        donors.clear();
        for (int i = 0; i < static_cast<int>(cells.size()); ++i) {
            const TopCell& o = cells[static_cast<std::size_t>(i)];
            const int dx = o.cx - t.cx, dz = o.cz - t.cz;
            int give = 0;
            for (int q = 0; q < 16; ++q) give += std::popcount(need.row[q] & o.seen.row[q]);
            if (!give) continue;
            donors.push_back({i, (o.range == t.range ? 0.0f : 800.0f) + (o.rec == t.rec ? 0.0f : 400.0f) + static_cast<float>(dx * dx + dz * dz) +
                                     2.0f * std::abs(o.h - t.h) + 60.0f * (1.0f - static_cast<float>(give) / all)});
        }
        std::sort(donors.begin(), donors.end(), [](const Donor& a, const Donor& b) {
            return a.score != b.score ? a.score < b.score : a.i < b.i;
        });
        for (const Donor& dn : donors) {
            if (!left) break;
            const TopCell& o = cells[static_cast<std::size_t>(dn.i)];
            const float oy16 = 16.0f * static_cast<float>(o.h);
            for (int q = 0; q < 16; ++q) {
                std::uint32_t take = need.row[q] & o.seen.row[q];
                need.row[q] &= ~take;
                left -= std::popcount(take);
                while (take) {
                    const int c0 = std::countr_zero(take);
                    const int own = shows(o.sx + c0 - 16, o.sy + q, oy16, 2.0f, true);
                    const int k = pixel(o.sx + c0 - 16, o.sy + q);
                    const int block = own == 2 ? g_lift[static_cast<std::size_t>(k)] : 0;
                    int len = 1;
                    while (c0 + len < 32 && (take >> (c0 + len) & 1u) &&
                           shows(o.sx + c0 + len - 16, o.sy + q, oy16, 2.0f, true) == own &&
                           (!block || g_lift[static_cast<std::size_t>(k + len)] == block))
                        ++len;
                    for (int i = 0; i < len; ++i) take &= ~(1u << (c0 + i));
                    g_top_fill.push_back({t.sx + c0 - 16, len, static_cast<float>(32 * (t.cx + t.cz) + 4 * q),
                                          16.0f * static_cast<float>(t.h), 0.0f, 0.0f, k, own == 2});
                }
            }
        }
    }
    // KOL_TOP_FILL_LOG=1: each cell that needed art: its record, how much.
    static const bool log = kol::env_true("KOL_TOP_FILL_LOG");
    static int logged = 0;
    if (log && steps) std::fprintf(stderr, "top-fill: %d steps\n", steps);
    if (log && logged++ == 30)
        for (const TopCell& t : cells)
            std::fprintf(stderr, "top-fill: cell %d,%d h %d record %d range %d seen %d need %d\n", t.cx, t.cz, t.h, t.rec,
                         t.range ? 1 : 0,
                         t.seen.count(), t.need.count());
}

}  // namespace kol_focus_detail
