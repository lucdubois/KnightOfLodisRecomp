// kol_focus_roofs.cpp — build_scene_now's roofs and boxes passes
// (SceneBuild::roofs_pass, boxes_pass): the editor's roofs, awnings and
// boxes (chimneys, dormers) placed over the terrain, with their cache.

#include "kol_focus.h"
#include "kol_focus_internal.h"
#include "kol_workers.h"

namespace {
// The screen box a roof's or a box's footprint (X0..X1 x Z0..Z1, up to
// height T) can cover, unclipped: columns x0..x1 - 1, rows y0..y1 - 1.
struct ScreenBox { int x0, x1, y0, y1; };
ScreenBox footprint_box(float X0, float X1, float Z0, float Z1, float T, int ox, int oy, int kx, int ky) {
    return {static_cast<int>(std::floor((X0 - Z1) * 0.5f)) + kx + ox - 1,
            static_cast<int>(std::ceil((X1 - Z0) * 0.5f)) + kx + ox + 1,
            static_cast<int>(std::floor((X0 + Z0) * 0.25f - T * 0.5f)) + ky + oy - 1,
            static_cast<int>(std::ceil((X1 + Z1) * 0.25f)) + ky + oy + 1};
}
// A pixel's ray (screen column hx and row, scene to camera) through a
// footprint X0..X1 x Z0..Z1: its point at height 0 (cX, cZ; at height y it
// is cX + y, cZ + y) and the heights it is over the footprint between
// (ylo..yhi; ylo > yhi: it misses).
struct FootRay { float row, cX, cZ, ylo, yhi; };
FootRay foot_ray(int px, int py, float X0, float X1, float Z0, float Z1, int ox, int oy, int kx, int ky) {
    const float hx = static_cast<float>(px - ox - kx), row = static_cast<float>(py - oy - ky);
    const float cX = 2.0f * row + hx, cZ = 2.0f * row - hx;
    const float ylo = std::max(X0 - cX, Z0 - cZ), yhi = std::min(X1 - cX, Z1 - cZ);
    return {row, cX, cZ, ylo, yhi};
}
// Where a ray first goes under a surface f(y) (>= 0 under it), searched
// piece by piece down the heights cuts[0] > cuts[1] > ... (the surface
// straight between them): false when it never does.
template <class F>
bool first_root(F&& f, const float* cuts, int nc, float* hit) {
    bool found = false;
    for (int i = 0; i + 1 < nc && !found; ++i) {
        const float hi = cuts[i], lo = cuts[i + 1], fh = f(hi), fl = f(lo);
        if (fh >= 0.0f) { *hit = hi; found = true; }
        else if (fl >= 0.0f) { *hit = lo + fl / (fl - fh) * (hi - lo); found = true; }
    }
    return found;
}
// A pass's point on a pixel (a roof's, a box's, the ray's at height hit, at
// X, Z): its place, kind (face 0 a top, flat) and face, and its world X, Z.
void place_hit(std::size_t k, float row, float hit, float X, float Z, int face, bool faces, bool world) {
    g_y[k] = static_cast<std::int32_t>(std::lround(hit));
    g_xz[k] = static_cast<std::int32_t>(std::lround(4.0f * row + 2.0f * hit));
    g_covered[k] = 1;
    g_kind[k] = face == 0 ? kol::kSceneFlat : kol::kSceneUpright;
    if (faces) g_face[k] = static_cast<std::uint8_t>(face);
    if (world) {
        g_wx[k] = static_cast<std::int16_t>(std::lround(X));
        g_wz[k] = static_cast<std::int16_t>(std::lround(Z));
    }
}
struct RoofResult {
    PassBuffers pass;   // all its parts
    std::vector<std::uint8_t> roofed, awning, house_open;
    std::vector<UnderFix> under_fix;
    void take() {
        pass.take(PassBuffers::kAll);
        roofed = g_roofed; awning = g_awning; house_open = g_house_open; under_fix = g_under_fix;
    }
    void put() const {
        pass.put(PassBuffers::kAll);
        g_roofed = roofed; g_awning = awning; g_house_open = house_open; g_under_fix = under_fix;
    }
    bool same() const {
        bool uf = under_fix.size() == g_under_fix.size();
        for (std::size_t i = 0; uf && i < under_fix.size(); ++i)
            uf = under_fix[i].k == g_under_fix[i].k && std::memcmp(under_fix[i].rgb, g_under_fix[i].rgb, 3) == 0;
        return uf && pass.same(PassBuffers::kAll) && roofed == g_roofed && awning == g_awning && house_open == g_house_open;
    }
};
// A few results (the cursor's hand bobs in four steps, a unit's idle frames
// cycle: one result was thrown away every other picture), kept by when last
// used; a result is taken once its key was seen in the last kRecent pictures.
struct RoofCache : CacheStats {
    static constexpr int kSlots = 4, kRecent = 8;
    struct Slot { std::uint64_t key = 0; bool valid = false; long used = 0; RoofResult r; };
    Slot slots[kSlots];
    std::uint64_t recent[kRecent] = {};
    int recent_at = 0;
    Slot* find(std::uint64_t key) {
        for (Slot& s : slots)
            if (s.valid && s.key == key) return &s;
        return nullptr;
    }
    bool seen(std::uint64_t key) const {
        for (std::uint64_t k : recent)
            if (k == key) return true;
        return false;
    }
    void note(std::uint64_t key) {
        recent[recent_at] = key;
        recent_at = (recent_at + 1) % kRecent;
    }
    Slot& oldest() {
        Slot* o = &slots[0];
        for (Slot& s : slots)
            if (!s.valid || s.used < o->used) { o = &s; if (!s.valid) break; }
        return *o;
    }
};
RoofCache g_roof_cache;
// The closed roofs' and boxes' last result, kept up instead of thrown away
// (2026-12-16, map 6 on the Thor: 12% of the picture thread; a unit's idle
// frame before a house changed what RoofCache keys on, so it answered 120 of
// 318 pictures with the camera still). A pixel's roof goes by its own class
// (roof_classes), its outline by the pixels beside it and a chimney's outline
// (house_backs) by those again: two pixels at most. So where the classes
// changed, the passes run again over the 8-pixel cells round there alone
// (roof_cells), and the rest stays. Maps with an awning keep RoofCache (its
// cloth goes by colours, along whole rows). KOL_ROOF_NO_PATCH=1: RoofCache
// everywhere; KOL_ROOF_CACHE_CHECK=1 compares each with a whole run.
struct RoofPatch : CacheStats {
    std::uint64_t key = 0, last = 0;
    bool valid = false, store = false, hit = false;
    RoofResult r, start;
    int stride = 0;                          // classes a row: w, up to a multiple of 8
    std::vector<std::uint8_t> cls, now;      // the classes r was made with, this picture's
    std::vector<int> x0, x1;                 // the columns of a row the roofs and boxes can touch
    std::vector<std::uint8_t> keep, cells;   // [row * stride / 8 + (x >> 3)]: taken from the run, run
    long patched = 0, run_cells = 0;
};
RoofPatch g_roof_patch;
}  // namespace

namespace kol_focus_detail {
// A roof's or a box's wall (face 1 the +X one, 2 the +Z): turned away
// from the sun in its own shadow, else what the terrain casts on it, a
// little in front of it (shaded_at). And a pixel's occlusion byte as
// lit or not.
bool SceneBuild::wall_lit(int face, float X, float Z, float hit, bool awnings) {
    const float facing = face == 1 ? sun_x : sun_z;
    return facing > 0.0f && !shaded_at(face == 1 ? X + 0.5f : X, face == 2 ? Z + 0.5f : Z, hit, awnings);
}

// Lifted Walls on a house (the editor's closed roofs), 2026-12-16, map 6: the
// game keeps the terrain behind a house on BG0 under the BG1 parts of it (the
// roof's top, the chimney, the gable's edge), and a camera move should open
// onto that. What each pixel had "behind" it was whatever the pass drew there
// just before, mostly another cell of the same house, so the art stayed and
// stretched. Now the house's cells keep the last surface that is not theirs
// (put_px), the roofs and boxes leave it (below), and house_backs keeps it
// only where BG0 holds the terrain's art: elsewhere it holds the house's own
// (the slope under a dormer), which lifted off showed as holes (FA).
// KOL_LIFT_NO_HOUSES=1: as before.
static bool house_rule() {
    static const bool off = kol::env_set("KOL_LIFT_NO_HOUSES");
    return !off && lift_walls_on() && g_cap.perspective && g_cap.under_ok;
}

// Kept while the roofs and the cells' heights stay the same.
void SceneBuild::house_cells() {
    house_of.clear();
    house_key = 0;
    if (!house_rule()) return;
    bool any = false;
    for (const kol::TileRoof& r : roofs) any = any || !r.open;
    if (!any) return;
    struct Kept {
        std::vector<int> in;
        std::vector<std::uint8_t> grid;
        std::vector<std::int16_t> of;
        std::uint64_t key = 0;
    };
    static thread_local Kept kept;
    static thread_local std::vector<int> in;
    in.assign({static_cast<int>(map), static_cast<int>(terrain_map), static_cast<int>(drawn_key)});
    for (const kol::TileRoof& r : roofs)
        in.insert(in.end(), {r.x0, r.z0, r.x1, r.z1, r.eave2, r.open ? 1 : 0, r.dx8, r.dz8});
    const std::uint8_t* const grid = &ew[e(kGrid)];
    constexpr std::size_t kGridBytes = static_cast<std::size_t>(kGameSide) * kGameSide * 4u;
    if (kept.key && kept.in == in && std::memcmp(kept.grid.data(), grid, kGridBytes) == 0) {
        house_of = kept.of;
        house_key = kept.key;
        return;
    }
    house_of.assign(static_cast<std::size_t>(kGridSide) * kGridSide, -1);
    constexpr std::int16_t kUnset = -2;
    for (std::size_t i = 0; i < roofs.size(); ++i) {
        if (roofs[i].open) continue;
        const RoofExtent& x = roof_ext[i];
        for (int cz = x.cz0; cz <= x.cz1; ++cz)
            for (int cx = x.cx0; cx <= x.cx1; ++cx)
                if (in_grid(cx, cz)) house_of[gi(cx, cz)] = kUnset;
    }
    // A cell with no roof of its own between the roofs, as high as they stand
    // at the eave (the flat top between two slopes, map 6's 4,9 and 1,1), is
    // the house's too.
    auto eave_at = [&](int c) {
        int e = INT_MAX;
        for (std::size_t i = 0; i < roofs.size(); ++i) {
            const RoofExtent& x = roof_ext[i];
            if (!roofs[i].open && cell_x(c) >= x.cx0 && cell_x(c) <= x.cx1 && cell_y(c) >= x.cz0 && cell_y(c) <= x.cz1)
                e = std::min(e, 8 * roofs[i].eave2);
        }
        return e;
    };
    static constexpr int kSides[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (bool more = true; more;) {
        more = false;
        for (int c = 0; c < kGridSide * kGridSide; ++c) {
            if (house_of[c] == kUnset) continue;
            const int top = 16 * cell_height(cell_x(c), cell_y(c));
            if (top <= 0) continue;
            int beside = 0;
            for (const auto& d : kSides) {
                const int nx = cell_x(c) + d[0], nz = cell_y(c) + d[1];
                if (!in_grid(nx, nz) || house_of[gi(nx, nz)] != kUnset) continue;
                const int e = eave_at(gi(nx, nz));
                beside += top >= (e == INT_MAX ? 16 * cell_height(nx, nz) : e);
            }
            if (beside >= 2) { house_of[c] = kUnset; more = true; }
        }
    }
    std::vector<int> stack;
    std::int16_t id = 0;
    for (int c = 0; c < kGridSide * kGridSide; ++c) {
        if (house_of[c] != kUnset) continue;
        house_of[c] = id;
        stack.assign(1, c);
        while (!stack.empty()) {
            const int q = stack.back();
            stack.pop_back();
            for (const auto& d : kSides) {
                const int nx = cell_x(q) + d[0], nz = cell_y(q) + d[1];
                if (!in_grid(nx, nz) || house_of[gi(nx, nz)] != kUnset) continue;
                house_of[gi(nx, nz)] = id;
                stack.push_back(gi(nx, nz));
            }
        }
        ++id;
    }
    house_key = 1469598103934665603ull;
    for (const std::int16_t v : house_of) kol::fnv64x_mix(house_key, static_cast<std::uint64_t>(v + 1));
    kept.in = in;
    kept.grid.assign(grid, grid + kGridBytes);
    kept.of = house_of;
    kept.key = house_key;
}

// Which 8x8 tiles of the composed map's BG0 hold the terrain's art (1) and
// which a house's (0). Once a map (and roofs), over the whole map: the same
// wherever the camera is. Null until it is known (the map not composed yet,
// its tiles not captured).
namespace {
struct HouseArt {
    std::uint64_t key = 0, id = 0;
    int kx = 0, ky = 0;
    std::vector<std::uint8_t> terrain;   // [row * 128 + col]
};
HouseArt g_house_art;
// The whole composed map's two layers (EWRAM), with the tiles captured.
struct ComposedMap {
    int KX = 0, KY = 0;   // array pixel of the world's column and row 0
    int rows = 0, cols = 0, W = 0, H = 0;
    std::uint32_t p0 = 0, p1 = 0;   // BG0's and BG1's entries, in EWRAM
    // False until it can be read: not composed yet, its tiles not captured
    // (asked for here), the camera between two cells.
    bool read(int kx, int ky) {
        const Capture& cap = g_cap;
        const kol::MapExtent& ext = cap.extent;
        if (!cap.extent_ok || !cap.bg0_ok) return false;
        if (cap.bg1_chars.size() < 0x8000u) {
            g_house_art_want.store(true, std::memory_order_relaxed);
            return false;
        }
        if (scroll_lead(static_cast<int>(cap.bg0_h), ext.hofs) != 0 || scroll_lead(static_cast<int>(cap.bg0_v), ext.vofs) != 0)
            return false;
        KX = kx + ext.origin_x;
        KY = ky + ext.origin_y;
        auto ew32 = [&](std::uint32_t at) { std::uint32_t v = 0; std::memcpy(&v, cap.ew.data() + (at - 0x02000000u), 4); return v; };
        p0 = ew32(kol::usa(0x02026CA8u)) - 0x02000000u;
        p1 = ew32(kol::usa(0x02026CACu)) - 0x02000000u;
        rows = std::min<int>(ext.rows, kol::MapExtent::kMaxRows);
        cols = kol::MapExtent::kCols;
        W = cols * 8;
        H = rows * 8;
        const std::size_t bytes = static_cast<std::size_t>(std::max(rows, 0)) * cols * 2u;
        return rows > 0 && p0 + bytes <= cap.ew.size() && p1 + bytes <= cap.ew.size();
    }
    std::uint16_t entry(std::uint32_t p, int r, int c) const {
        std::uint16_t e;
        std::memcpy(&e, g_cap.ew.data() + p + (static_cast<std::size_t>(r) * cols + c) * 2u, 2);
        return e;
    }
    static int tile_of(std::uint16_t e) { return (e & 0x3FFu) | (e >> 12) << 10; }   // (either way round)
    // Array pixel (x, y) of a layer: its palette entry, 0 where empty.
    int ink(std::uint32_t p, int x, int y) const {
        const std::uint16_t e = entry(p, y >> 3, x >> 3);
        if (e == 0) return 0;
        const int tx = (e & 0x400u) ? 7 - (x & 7) : (x & 7), ty = (e & 0x800u) ? 7 - (y & 7) : (y & 7);
        const std::uint8_t b = g_cap.bg1_chars[(e & 0x3FFu) * 32u + static_cast<std::size_t>(ty) * 4u + (tx >> 1)];
        const int i = (tx & 1) ? b >> 4 : b & 15;
        return i ? (e >> 12) * 16 + i : 0;
    }
};
}  // namespace
const std::uint8_t* SceneBuild::house_art() {
    house_art_id = 0;
    if (house_of.empty()) return nullptr;
    std::uint64_t key = 1469598103934665603ull ^ static_cast<std::uint64_t>(map);
    kol::fnv64x_mix(key, house_key);
    for (const kol::TileRoof& r : roofs)
        for (int v : {r.eave2, r.ridge2, r.gables, r.shape, static_cast<int>(r.along_x), r.dx8, r.dz8})
            kol::fnv64x_mix(key, static_cast<std::uint64_t>(v + 65536));
    if (g_house_art.key == key) {
        house_art_id = g_house_art.id;
        return g_house_art.terrain.data();
    }
    ComposedMap cm;
    if (!cm.read(kx, ky)) return nullptr;
    const int KX = cm.KX, KY = cm.KY, rows = cm.rows, cols = cm.cols, W = cm.W, H = cm.H;
    const std::uint32_t p0 = cm.p0, p1 = cm.p1;
    auto ink = [&](std::uint32_t p, int x, int y) { return cm.ink(p, x, y); };
    // The houses' pixels: each roof cell's walls and slopes over the map's,
    // above the highest ground before the house (1), and down from there
    // (2: either's, left out).
    std::vector<std::uint8_t> house(static_cast<std::size_t>(W) * H, 0);
    std::vector<int> ground;
    for (int c = 0; c < kGridSide * kGridSide; ++c) {
        const int id = house_of[c];
        if (id < 0) continue;
        if (static_cast<int>(ground.size()) <= id) ground.resize(static_cast<std::size_t>(id) + 1, 0);
        for (const auto& d : {std::pair<int, int>{1, 0}, {0, 1}}) {
            const int nx = cell_x(c) + d.first, nz = cell_y(c) + d.second;
            if (in_grid(nx, nz) && house_of[gi(nx, nz)] < 0) ground[id] = std::max(ground[id], 16 * cell_height(nx, nz));
        }
    }
    for (int c = 0; c < kGridSide * kGridSide; ++c) {
        const int id = house_of[c];
        if (id < 0) continue;
        const float X0 = 32.0f * cell_x(c), Z0 = 32.0f * cell_y(c), X1 = X0 + 32.0f, Z1 = Z0 + 32.0f;
        const float flat = 16.0f * cell_height(cell_x(c), cell_y(c));   // (a cell between the roofs)
        float T = flat;
        for (std::size_t i = 0; i < roofs.size(); ++i)
            if (!roofs[i].open && roof_ext[i].X0 < X1 && roof_ext[i].X1 > X0 && roof_ext[i].Z0 < Z1 && roof_ext[i].Z1 > Z0)
                T = std::max(T, 8.0f * roofs[i].ridge2);
        const auto [sx0, sx1, sy0, sy1] = footprint_box(X0, X1, Z0, Z1, T, 0, 0, KX, KY);
        for (int y = std::max(0, sy0); y < std::min(H, sy1); ++y)
            for (int x = std::max(0, sx0); x < std::min(W, sx1); ++x) {
                std::uint8_t& m = house[static_cast<std::size_t>(y) * W + x];
                if (m == 1) continue;
                const FootRay ray = foot_ray(x, y, X0, X1, Z0, Z1, 0, 0, KX, KY);
                const float lo = std::max(0.0f, ray.ylo);
                for (float v = std::min(ray.yhi, T) - 0.5f; v >= lo; v -= 2.0f) {
                    float top = 0.0f;
                    if (!roof_only_y(ray.cX + v, ray.cZ + v, &top)) top = flat;
                    if (v > top) continue;
                    m = v > static_cast<float>(ground[id]) ? 1 : 2;
                    break;
                }
            }
    }
    long in_house[256] = {}, in_terrain[256] = {}, nh = 0, nt = 0;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const std::uint8_t m = house[static_cast<std::size_t>(y) * W + x];
            if (m == 2) continue;
            const int front = ink(p1, x, y), back = ink(p0, x, y);
            if (m == 1) {
                if (const int i = front ? front : back) { ++in_house[i]; ++nh; }
            } else if (!front && back) {
                ++in_terrain[back];
                ++nt;
            }
        }
    float like[256];   // > 0: likelier a house's
    for (int i = 0; i < 256; ++i)
        like[i] = std::log((in_house[i] + 5.0f) / (nh + 500.0f)) - std::log((in_terrain[i] + 5.0f) / (nt + 500.0f));
    // The tiles seen on the terrain and on the houses, BG0 alone and whole:
    // the maps build both of few tiles, and no tile of map 6 is in both.
    auto entry = [&](std::uint32_t p, int r, int c) { return cm.entry(p, r, c); };
    auto tile_of = ComposedMap::tile_of;
    std::vector<std::uint8_t> seen(1u << 14, 0);   // 1 on the terrain, 2 on a house
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            const std::uint16_t e = entry(p0, r, c);
            if (e == 0 || entry(p1, r, c) != 0) continue;
            int on = 0;
            for (int i = 0; i < 64; ++i) on += house[static_cast<std::size_t>(r * 8 + (i >> 3)) * W + c * 8 + (i & 7)] == 1;
            bool none = true;
            for (int i = 0; i < 64 && none; ++i) none = house[static_cast<std::size_t>(r * 8 + (i >> 3)) * W + c * 8 + (i & 7)] == 0;
            if (none) seen[tile_of(e)] |= 1u;
            else if (on == 64) seen[tile_of(e)] |= 2u;
        }
    // A tile seen on one only is that's; any other goes by its colours.
    HouseArt& A = g_house_art;
    A.terrain.assign(static_cast<std::size_t>(kol::MapExtent::kMaxRows) * cols, 0);
    int tiles = 0;
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            const std::uint16_t e = entry(p0, r, c);
            if (e == 0) continue;
            const std::uint8_t where = seen[tile_of(e)];
            bool terrain = where == 1;
            if (where == 0 || where == 3) {
                float s = 0.0f;
                for (int i = 0; i < 64; ++i)
                    if (const int v = ink(p0, c * 8 + (i & 7), r * 8 + (i >> 3))) s += like[v];
                terrain = s < 0.0f;
            }
            if (terrain) { A.terrain[static_cast<std::size_t>(r) * cols + c] = 1; ++tiles; }
        }
    A.key = key;
    A.kx = KX;
    A.ky = KY;
    ++A.id;
    house_art_id = A.id;
    g_house_art_want.store(false, std::memory_order_relaxed);
    static const bool log = kol::env_set("KOL_HOUSE_ART_LOG");
    if (log)
        for (std::size_t i = 0; i < ground.size(); ++i) std::fprintf(stderr, "[house-art] house %zu: ground %d\n", i, ground[i]);
    if (log)
        std::fprintf(stderr, "[house-art] map %d: %zu houses, %ld px of them, %ld of terrain, %d terrain tiles, world 0 at %d, %d\n",
                     static_cast<int>(map), ground.size(), nh, nt, tiles, KX, KY);
    return A.terrain.data();
}

// A house's pixels open onto the terrain behind it where BG0 holds that
// terrain (house_art), and only there.
void SceneBuild::house_backs() {
    g_house_open.clear();
    const std::size_t npx = static_cast<std::size_t>(w) * h;
    if (house_of.empty() || g_back_kind.size() != npx || g_cell_owner.size() != npx) return;
    const std::uint8_t* const art = house_art();
    const int ax0 = g_house_art.kx - ox - kx, ay0 = g_house_art.ky - oy - ky;   // array = scene + a0
    auto on_terrain = [&](int px, int py) {
        const int ax = px + ax0, ay = py + ay0;
        return art && ax >= 0 && ay >= 0 && ax < kol::MapExtent::kCols * 8 && ay < kol::MapExtent::kMaxRows * 8 &&
               art[static_cast<std::size_t>(ay >> 3) * kol::MapExtent::kCols + (ax >> 3)] != 0;
    };
    // A chimney's dark outline, a pixel outside its box, on the terrain: it
    // joins the box, as a roof's outline joins the roof (roofs_pass).
    if (art && g_scene_rgb && !boxes.empty()) {
        std::vector<std::pair<std::size_t, std::size_t>> claims;
        for (int py = 0; py < h; ++py)
            for (int px = 0; px < w; ++px) {
                if (patch_skip(px, py)) continue;
                const std::size_t k = static_cast<std::size_t>(py) * w + px;
                if (ground_layer(layers, k) != 1u || house_at(g_cell_owner[k]) >= 0 || !on_terrain(px, py)) continue;
                const std::uint8_t* c = g_scene_rgb + k * 3;
                if (c[0] + c[1] + c[2] >= 200 || c[2] < c[0]) continue;
                static constexpr int kN[4][2] = {{-1, 0}, {1, 0}, {0, 1}, {0, -1}};
                for (const auto& d : kN) {
                    const int x = px + d[0], y = py + d[1];
                    if (x < 0 || y < 0 || x >= w || y >= h) continue;
                    const std::size_t q = static_cast<std::size_t>(y) * w + x;
                    if (house_at(g_cell_owner[q]) < 0 || ground_layer(layers, q) != 1u || g_kind[q] == kol::kSceneNone) continue;
                    if (g_kind[k] != kol::kSceneNone && g_y[k] > g_y[q] + 4) continue;   // (in front)
                    claims.emplace_back(k, q);
                    break;
                }
            }
        const bool faces = g_face.size() == npx, world = g_wx.size() == npx && g_wz.size() == npx;
        for (const auto& [k, q] : claims) {
            keep_behind(k, g_covered[k] && g_kind[k] != kol::kSceneNone, npx);
            g_xz[k] = g_xz[q];
            g_y[k] = g_y[q];
            g_kind[k] = g_kind[q];
            g_covered[k] = 1;
            g_cell_owner[k] = g_cell_owner[q];
            if (faces) g_face[k] = g_face[q];
            if (world) { g_wx[k] = g_wx[q]; g_wz[k] = g_wz[q]; }
            if (g_ao.size() == npx) g_ao[k] = g_ao[q];
        }
    }
    g_house_open.assign(npx, 0);
    for (int py = 0; py < h; ++py)
        for (int px = 0; px < w; ++px) {
            if (patch_skip(px, py)) continue;
            const std::size_t k = static_cast<std::size_t>(py) * w + px;
            if (house_at(g_cell_owner[k]) < 0) continue;
            if (!on_terrain(px, py)) g_back_kind[k] = kol::kSceneNone;
            g_house_open[k] = g_back_kind[k] != kol::kSceneNone ? 1 : 2;
        }
}

// The same question for the terrain itself (2026-12-16, map 2, Thor state
// 0328): the pier's top is BG1 over BG0's water, all of it, yet only a strip
// along its back edge opened onto the water (lift_wall_surfaces_run's inlay
// goes by the nearest border), and a camera move past the strip stretched it.
// Here BG0 says it, a tile at a time and once a map: where BG1 has the cell in
// front, does BG0 hold the art of the surface behind (1), or the front's own
// (2)? By the tiles seen in the open on either's kind of surface (a map
// record's top, +X wall, +Z wall), else by the colours; 0 where neither is
// clear, the two being alike. KOL_LIFT_NO_TERRAIN_ART=1: not asked.
// KOL_HOUSE_ART_LOG=1 logs it, KOL_TERRAIN_ART_DUMP=<pgm> draws the table.
namespace {
struct TerrainArt {
    std::uint64_t key = 0;
    int kx = 0, ky = 0;
    std::vector<std::uint8_t> shows;   // [row * 128 + col]
};
TerrainArt g_terrain_art;
}  // namespace
void SceneBuild::terrain_backs() {
    wt.lap("scene.backs");
    g_back_open.clear();
    static const bool off = kol::env_set("KOL_LIFT_NO_TERRAIN_ART");
    const std::size_t npx = static_cast<std::size_t>(w) * h;
    if (off || !lift_walls_on() || !g_cap.perspective || !g_cap.under_ok || g_back_kind.size() != npx) return;
    std::uint64_t key = 1469598103934665603ull ^ static_cast<std::uint64_t>(map);
    for (int cz = field_z0; cz <= field_z1; ++cz)
        for (int cx = field_x0; cx <= field_x1; ++cx)
            kol::fnv64x_mix(key, static_cast<std::uint64_t>((heights_ready ? heights[gi(cx, cz)] : cell_height(cx, cz)) + 2));
    TerrainArt& A = g_terrain_art;
    if (A.key != key) {
        ComposedMap cm;
        if (!cm.read(kx, ky)) return;
        const int W = cm.W, H = cm.H, cols = cm.cols;
        // Each array pixel's surface and the one behind it, the cells back to
        // front as the terrain pass draws them: its class, or -1.
        std::vector<std::int16_t> front(static_cast<std::size_t>(W) * H, -1), back(front);
        std::vector<std::int16_t> fy(static_cast<std::size_t>(W) * H, 0);
        std::vector<int> class_at(3 * 65537, -1);
        int classes = 0;
        for (int diag = field_x0 + field_z0; diag <= field_x1 + field_z1; ++diag)
            for (int cx = std::max(field_x0, diag - field_z1); cx <= std::min(diag - field_z0, field_x1); ++cx) {
                const int cz = diag - cx, ch = cell_height(cx, cz);
                if (ch < 0) continue;
                const int rec = in_game(cx, cz) ? record_of(ew[e(kGrid) + game_cell(cx, cz)]) : -1;
                int cls[3];
                for (int f = 0; f < 3; ++f) {
                    int& c = class_at[static_cast<std::size_t>(std::clamp(rec, -1, 65535) + 1) * 3 + f];
                    if (c < 0) c = classes++;
                    cls[f] = c;
                }
                const int sx = 16 * (cx - cz) + cm.KX, sy = 8 * diag - 8 * ch + cm.KY;
                const int floor_x = std::max(0, cell_height(cx + 1, cz)), floor_z = std::max(0, cell_height(cx, cz + 1));
                for (int c = -16; c < 16; ++c) {
                    const int x = sx + c;
                    if (x < 0 || x >= W) continue;
                    const int half = (c >= 0 ? c : -c - 1) >> 1;
                    const int fb = sy + 16 - half, wb = fb + std::max(0, 8 * (ch - (c >= 0 ? floor_x : floor_z)));
                    for (int y = std::max(0, sy + half); y < std::min(H, wb); ++y) {
                        const std::size_t k = static_cast<std::size_t>(y) * W + x;
                        const int v = y < fb ? 16 * ch : 16 * ch - 2 * (y - fb);
                        // (Two cells' edge, the same surface: see put_px.)
                        if (front[k] >= 0 && !(std::abs(fy[k] - v) <= 2)) back[k] = front[k];
                        front[k] = static_cast<std::int16_t>(y < fb ? cls[0] : c >= 0 ? cls[1] : cls[2]);
                        fy[k] = static_cast<std::int16_t>(v);
                    }
                }
            }
        // Each class's art in the open: its colours, and its whole tiles.
        std::vector<std::array<int, 256>> inks(static_cast<std::size_t>(classes)), inks1(inks);
        for (auto& a : inks) a.fill(0);
        for (auto& a : inks1) a.fill(0);
        std::vector<int> total(static_cast<std::size_t>(classes), 0), total1(total);
        std::vector<std::vector<std::int16_t>> seen(1u << 14);
        for (int r = 0; r < cm.rows; ++r)
            for (int c = 0; c < cols; ++c) {
                const std::uint16_t e0 = cm.entry(cm.p0, r, c), e1 = cm.entry(cm.p1, r, c);
                for (int i = 0; i < 64; ++i) {
                    const int x = c * 8 + (i & 7), y = r * 8 + (i >> 3);
                    const std::int16_t f = front[static_cast<std::size_t>(y) * W + x];
                    if (f < 0) continue;
                    const int v1 = e1 ? cm.ink(cm.p1, x, y) : 0, v0 = v1 || !e0 ? 0 : cm.ink(cm.p0, x, y);
                    if (v1) { ++inks1[f][v1]; ++total1[f]; }
                    if (v0) { ++inks[f][v0]; ++total[f]; }
                    if (e0 && !e1) {
                        auto& s = seen[static_cast<std::size_t>(ComposedMap::tile_of(e0))];
                        if (std::find(s.begin(), s.end(), f) == s.end()) s.push_back(f);
                    }
                }
            }
        // (A class the game drew on BG1 alone goes by that.)
        for (int c = 0; c < classes; ++c)
            if (total[c] < 200) { inks[c] = inks1[c]; total[c] = total1[c]; }
        auto like = [&](int cls, int ink) { return std::log((inks[cls][ink] + 1.0f) / (total[cls] + 100.0f)); };
        A.shows.assign(static_cast<std::size_t>(kol::MapExtent::kMaxRows) * cols, 0);
        int n_of[3] = {}, by_tile = 0;
        struct Unsure { int r, c; float score; };
        std::vector<Unsure> unsure;   // (by the colours and the tiles beside)
        for (int r = 0; r < cm.rows; ++r)
            for (int c = 0; c < cols; ++c) {
                const std::uint16_t e0 = cm.entry(cm.p0, r, c);
                if (e0 == 0 || cm.entry(cm.p1, r, c) == 0) continue;
                const auto& s = seen[static_cast<std::size_t>(ComposedMap::tile_of(e0))];
                int n = 0, as_back = 0, as_front = 0;
                float score = 0.0f;   // > 0: likelier the surface behind
                for (int i = 0; i < 64; ++i) {
                    const int x = c * 8 + (i & 7), y = r * 8 + (i >> 3);
                    const std::size_t k = static_cast<std::size_t>(y) * W + x;
                    const int v = cm.ink(cm.p0, x, y);
                    if (!v || back[k] < 0 || !cm.ink(cm.p1, x, y)) continue;
                    ++n;
                    as_back += std::find(s.begin(), s.end(), back[k]) != s.end();
                    as_front += std::find(s.begin(), s.end(), front[k]) != s.end();
                    if (back[k] != front[k]) score += like(back[k], v) - like(front[k], v);
                }
                if (n == 0) continue;
                int shows = 0;
                if (as_back * 4 >= n * 3 && as_front * 4 <= n) shows = 1;
                else if (as_front * 4 >= n * 3 && as_back * 4 <= n) shows = 2;
                if (shows) ++by_tile;
                else unsure.push_back({r, c, std::clamp(score, -20.0f, 20.0f)});
                A.shows[static_cast<std::size_t>(r) * cols + c] = static_cast<std::uint8_t>(shows);
                ++n_of[shows];
            }
        // A tile seen nowhere else: its colours, and what the tiles round it
        // show, which weigh more (stone before stone: the colours alone took
        // the steps behind map 2's grass for the grass's own).
        for (int pass = 0; pass < 3; ++pass) {
            const std::vector<std::uint8_t> was = A.shows;
            for (const Unsure& u : unsure) {
                float score = u.score;
                for (int dr = -1; dr <= 1; ++dr)
                    for (int dc = -1; dc <= 1; ++dc) {
                        const int r = u.r + dr, c = u.c + dc;
                        if ((!dr && !dc) || r < 0 || c < 0 || r >= cm.rows || c >= cols) continue;
                        const std::uint8_t v = was[static_cast<std::size_t>(r) * cols + c];
                        score += v == 1 ? 10.0f : v == 2 ? -10.0f : 0.0f;
                    }
                std::uint8_t& v = A.shows[static_cast<std::size_t>(u.r) * cols + u.c];
                --n_of[v];
                v = std::abs(score) <= 6.0f ? 0 : score > 0.0f ? 1 : 2;
                ++n_of[v];
            }
        }
        A.key = key;
        A.kx = cm.KX;
        A.ky = cm.KY;
        if (house_of.empty()) g_house_art_want.store(false, std::memory_order_relaxed);
        static const bool log = kol::env_set("KOL_HOUSE_ART_LOG");
        if (log)
            std::fprintf(stderr, "[terrain-art] map %d: %d tiles show what is behind, %d the front's own, %d unclear (%d by the tile)\n",
                         static_cast<int>(map), n_of[1], n_of[2], n_of[0], by_tile);
        static const char* const dump = std::getenv("KOL_TERRAIN_ART_DUMP");
        if (dump && dump[0])
            if (std::FILE* f = std::fopen(dump, "wb")) {
                std::fprintf(f, "P5\n%d %d\n255\n", cols, cm.rows);
                for (int i = 0; i < cols * cm.rows; ++i) {
                    const bool both = cm.entry(cm.p0, i / cols, i % cols) && cm.entry(cm.p1, i / cols, i % cols);
                    std::fputc(!both ? 0 : 80 + 80 * A.shows[static_cast<std::size_t>(i)], f);
                }
                std::fclose(f);
            }
    }
    const int ax0 = A.kx - ox - kx, ay0 = A.ky - oy - ky;   // array = scene + a0
    g_back_open.assign(npx, 0);
    // The scene's runs of pixels on tiles that show what is behind (1): few,
    // and the only ones the claims below need look at.
    struct Run { int py, x0, x1; };
    static thread_local std::vector<Run> runs;
    runs.clear();
    const int px0 = std::max(0, -ax0), px1 = std::min(w, kol::MapExtent::kCols * 8 - ax0);
    for (int py = std::max(0, -ay0); py < std::min(h, kol::MapExtent::kMaxRows * 8 - ay0); ++py) {
        const std::uint8_t* const row = A.shows.data() + static_cast<std::size_t>((py + ay0) >> 3) * kol::MapExtent::kCols;
        std::uint8_t* const out = g_back_open.data() + static_cast<std::size_t>(py) * w;
        for (int x = px0; x < px1;) {
            const std::uint8_t v = row[(x + ax0) >> 3];
            const int end = std::min(px1, ((x + ax0) | 7) + 1 - ax0);   // (the tile's)
            if (v) {
                std::memset(out + x, v, static_cast<std::size_t>(end - x));
                if (v == 1) {
                    if (!runs.empty() && runs.back().py == py && runs.back().x1 == x) runs.back().x1 = end;
                    else runs.push_back({py, x, end});
                }
            }
            x = end;
        }
    }
    // The dark line along a top's back edge is drawn a pixel outside it, on
    // the surface behind: it joins the top it edges, as a roof's does.
    const bool faces = g_face.size() == npx, world = g_wx.size() == npx && g_wz.size() == npx;
    static thread_local std::vector<std::pair<std::uint32_t, std::uint32_t>> claims;
    claims.clear();
    for (const Run& run : runs)
        for (int px = run.x0; px < run.x1; ++px) {
            const int py = run.py;
            const std::size_t k = static_cast<std::size_t>(py) * w + px;
            if (g_kind[k] == kol::kSceneNone || ground_layer(layers, k) != 1u) continue;
            if (!g_house_open.empty() && g_house_open[k]) continue;
            static constexpr int kN[4][2] = {{0, 1}, {-1, 0}, {1, 0}, {0, -1}};
            for (const auto& d : kN) {
                const int x = px + d[0], y = py + d[1];
                if (x < 0 || y < 0 || x >= w || y >= h) continue;
                const std::size_t q = static_cast<std::size_t>(y) * w + x;
                if (g_back_open[q] != 1 || g_back_kind[q] == kol::kSceneNone) continue;
                if (std::abs(g_y[k] - g_back_y[q]) > 8 || std::abs(g_xz[k] - g_back_xz[q]) > 8) continue;
                if (g_y[q] - g_back_y[q] <= 8 && std::abs(g_xz[q] - g_back_xz[q]) <= 8) continue;   // (the same surface)
                if (ground_layer(layers, q) != 1u) continue;
                claims.emplace_back(static_cast<std::uint32_t>(k), static_cast<std::uint32_t>(q));
                break;
            }
        }
    for (const auto& [k, q] : claims) {
        keep_behind(k, g_covered[k], npx);
        g_xz[k] = g_xz[q] + 4 * (static_cast<int>(k / w) - static_cast<int>(q / w)) * (g_kind[q] == kol::kSceneFlat);
        g_y[k] = g_y[q];
        g_kind[k] = g_kind[q];
        g_cell_owner[k] = g_cell_owner[q];
        if (faces) g_face[k] = g_face[q];
        if (world) { g_wx[k] = g_wx[q]; g_wz[k] = g_wz[q]; }
        if (g_ao.size() == npx) g_ao[k] = g_ao[q];
    }
}

// What the roofs' and boxes' passes read of the frame at each pixel they can
// touch: the ground's layer there, and whether its colour can be an outline.
void SceneBuild::roof_classes(std::vector<std::uint8_t>& out) const {
    const RoofPatch& P = g_roof_patch;
    out.assign(static_cast<std::size_t>(P.stride) * h, 0);
    const std::uint8_t* const codes = g_scene_codes;
    for (int y = 0; y < h; ++y) {
        const std::size_t at = static_cast<std::size_t>(y) * w;
        std::uint8_t* const o = out.data() + static_cast<std::size_t>(y) * P.stride;
        const int x0 = P.x0[y], x1 = P.x1[y];
        if (codes) {
            const std::uint8_t* const c = codes + at;
            for (int x = x0; x < x1; ++x) {   // (ground_layer)
                const std::uint8_t top = c[x] & 0x0Fu;
                o[x] = top == 4u ? static_cast<std::uint8_t>(c[x] >> 4) : top;
            }
        } else {
            for (int x = x0; x < x1; ++x) o[x] = static_cast<std::uint8_t>(ground_layer(layers, at + x) & 0x0Fu);
        }
        if (g_scene_rgb) {
            const std::uint8_t* const c = g_scene_rgb + at * 3;
            for (int x = x0; x < x1; ++x) {   // (roof_outline's test)
                const int r = c[x * 3], g = c[x * 3 + 1], b = c[x * 3 + 2];
                o[x] = static_cast<std::uint8_t>(o[x] | ((r + g + b < 200) & (b >= r)) << 4);
            }
        }
    }
}

// This picture's roofs and boxes from the last one's (RoofPatch): the same
// (roof_hit), or the cells to run again (roof_cells; roof_patch_end).
void SceneBuild::roof_patch_begin() {
    RoofPatch& P = g_roof_patch;
    P.store = P.hit = false;
    std::uint64_t hk = 1469598103934665603ull ^ pass_key;
    auto mix = [&hk](std::uint64_t v) { kol::fnv64x_mix(hk, v); };
    (void)house_art();   // (its table, for house_backs)
    mix(house_art_id);
    mix((g_scene_rgb ? 1u : 0u) | (g_scene_codes ? 2u : 0u));
    for (const kol::TileRoof& r : roofs)
        for (int v : {r.x0, r.z0, r.x1, r.z1, static_cast<int>(r.along_x), r.gables, r.eave2, r.ridge2, r.shape, r.dx8, r.dz8})
            mix(static_cast<std::uint64_t>(v + 65536));
    for (const Box& b : boxes) {
        for (float f : {b.X0, b.X1, b.Z0, b.Z1, b.E, b.T}) {
            std::uint32_t u;
            std::memcpy(&u, &f, sizeof u);
            mix(u);
        }
        mix(static_cast<std::uint64_t>(b.along_x));
    }
    ++P.frames;
    const bool again = P.last == hk;
    P.last = hk;
    if (!(P.valid && P.key == hk)) {
        P.valid = false;
        if (!again) return;   // (a camera move: nothing worth keeping)
        P.store = true;
        P.key = hk;
        P.stride = (w + 7) & ~7;
        P.x0.assign(static_cast<std::size_t>(h), w);
        P.x1.assign(static_cast<std::size_t>(h), 0);
        auto cover = [&](float X0, float X1, float Z0, float Z1, float T) {
            const ScreenBox B = footprint_box(X0, X1, Z0, Z1, T, ox, oy, kx, ky);
            const int bx0 = std::max(0, B.x0 - 3), bx1 = std::min(w, B.x1 + 3);
            if (bx0 >= bx1) return;
            for (int y = std::max(0, B.y0 - 3); y < std::min(h, B.y1 + 3); ++y) {
                P.x0[y] = std::min(P.x0[y], bx0);
                P.x1[y] = std::max(P.x1[y], bx1);
            }
        };
        for (std::size_t i = 0; i < roofs.size(); ++i)
            cover(roof_ext[i].X0, roof_ext[i].X1, roof_ext[i].Z0, roof_ext[i].Z1, 8.0f * roofs[i].ridge2);
        for (const Box& b : boxes) cover(b.X0, b.X1, b.Z0, b.Z1, b.T);
        roof_classes(P.cls);
        return;
    }
    if (roof_cache_check) P.start.take();
    P.hit = true;
    ++P.hits;
    roof_classes(P.now);
    // The cells the passes' result can change in (a changed pixel's, and two
    // pixels round it), then those they must run over for it (two more).
    const int nc = P.stride / 8;
    const std::size_t cells = static_cast<std::size_t>(nc) * h;
    bool any = false;
    for (int y = 0; y < h; ++y) {
        const std::size_t at = static_cast<std::size_t>(y) * P.stride;
        if (std::memcmp(P.cls.data() + at, P.now.data() + at, static_cast<std::size_t>(P.stride)) == 0) continue;
        if (!any) {
            P.keep.assign(cells, 0);
            any = true;
        }
        for (int c = 0; c < nc; ++c) {
            const std::uint8_t* const a = P.cls.data() + at + c * 8;
            const std::uint8_t* const b = P.now.data() + at + c * 8;
            if (std::memcmp(a, b, 8) == 0) continue;
            const bool left = c > 0 && (a[0] != b[0] || a[1] != b[1]);
            const bool right = c + 1 < nc && (a[6] != b[6] || a[7] != b[7]);
            for (int v = std::max(0, y - 2); v <= std::min(h - 1, y + 2); ++v) {
                std::uint8_t* const o = P.keep.data() + static_cast<std::size_t>(v) * nc + c;
                o[0] = 1;
                if (left) o[-1] = 1;
                if (right) o[1] = 1;
            }
        }
    }
    if (!any) {
        roof_hit = true;
        P.r.put();
        return;
    }
    P.cells.assign(cells, 0);
    for (int y = 0; y < h; ++y)
        for (int c = 0; c < nc; ++c) {
            if (!P.keep[static_cast<std::size_t>(y) * nc + c]) continue;
            for (int v = std::max(0, y - 2); v <= std::min(h - 1, y + 2); ++v)
                for (int u = std::max(0, c - 1); u <= std::min(nc - 1, c + 1); ++u)
                    P.cells[static_cast<std::size_t>(v) * nc + u] = 1;
        }
    roof_cells = P.cells.data();
    roof_cells_row = nc;
    ++P.patched;
}

// The cells run again put in the kept result, and that result shown.
void SceneBuild::roof_patch_end() {
    RoofPatch& P = g_roof_patch;
    if (P.store) {
        P.r.take();
        P.valid = true;
        P.store = false;
        return;
    }
    if (!P.hit) return;
    P.hit = false;
    if (roof_cells) {
        struct Run { std::size_t k; int n; };
        static thread_local std::vector<Run> runs;
        runs.clear();
        const int nc = roof_cells_row;
        for (int y = 0; y < h; ++y)
            for (int c = 0; c < nc; ++c) {
                if (!P.keep[static_cast<std::size_t>(y) * nc + c]) continue;
                int end = c + 1;
                while (end < nc && P.keep[static_cast<std::size_t>(y) * nc + end]) ++end;
                const int x = c * 8, n = std::min(w, end * 8) - x;
                if (n > 0) runs.push_back({static_cast<std::size_t>(y) * w + x, n});
                c = end;
            }
        auto into = [&](auto& kept, const auto& made) {
            if (kept.size() != static_cast<std::size_t>(w) * h || made.size() != kept.size()) return;
            for (const Run& r : runs)
                std::copy_n(made.begin() + static_cast<std::ptrdiff_t>(r.k), r.n, kept.begin() + static_cast<std::ptrdiff_t>(r.k));
        };
        PassBuffers& B = P.r.pass;   // (what place_hit, keep_behind and the two write)
        into(B.xz, g_xz); into(B.y, g_y); into(B.covered, g_covered); into(B.kind, g_kind);
        into(B.face, g_face); into(B.ao, g_ao); into(B.owner, g_cell_owner);
        into(B.wx, g_wx); into(B.wz, g_wz);
        into(B.back_xz, g_back_xz); into(B.back_y, g_back_y);
        into(B.back_kind, g_back_kind); into(B.back_ao, g_back_ao);
        into(P.r.roofed, g_roofed); into(P.r.house_open, g_house_open);
        if (roof_cache_check)
            for (const std::uint8_t c : P.cells) P.run_cells += c;
        P.cls.swap(P.now);
        roof_cells = nullptr;
        P.r.put();
    }
    if (roof_cache_check) {   // the whole run from the same start, compared
        P.start.put();
        roof_hit = false;
        roof_checking = true;
        roofs_pass();
        boxes_pass();
        roof_checking = false;
        P.count_check(P.r.same(), "roof patch");
        if (P.checked % 60 == 0)
            std::fprintf(stderr, "kol-focus: roof patch: %ld of %ld pictures patched, %ld px each\n", P.patched, P.frames,
                         P.patched ? P.run_cells * 8 / P.patched : 0);
    }
}

// The editor's roofs drawn over the terrain pass's pixels (RoofCache,
// RoofPatch).
void SceneBuild::roofs_pass() {
    wt.lap("roofs.key");
    // The roofs' and boxes' cache (RoofCache).
    static const bool roof_cache_on = kol::env_not_zero("KOL_ROOF_CACHE");
    static const bool no_patch = kol::env_set("KOL_ROOF_NO_PATCH");
    if (roof_cache_on && !no_patch && !any_open && (!roofs.empty() || !boxes.empty())) {
        if (!roof_checking && !roof_par_serial_now) roof_patch_begin();
    } else if (roof_cache_on && (!roofs.empty() || !boxes.empty())) {
        std::uint64_t hk = 1469598103934665603ull ^ pass_key;
        auto mix = [&hk](std::uint64_t v) { kol::fnv64x_mix(hk, v); };
        auto mixf = [&mix](float f) {
            std::uint32_t u;
            std::memcpy(&u, &f, sizeof u);
            mix(u);
        };
        mix(static_cast<std::uint64_t>(any_open));
        (void)house_art();   // (its table, for house_backs)
        mix(house_art_id);
        // What the roofs' and boxes' pass reads of the frame, over each one's
        // screen box: the layer it takes a pixel for (scene_top, under a
        // sprite the layer below), and of the colours only whether a pixel
        // can be a roof's outline (a unit's idle frames, the hidden rain and
        // the water's animation change the colours, not those). An awning
        // reads the colours whole, and 8 px round it for its cloth, 16 for
        // the ground behind it (under-fix): those, whole, over its box grown
        // by 18. The roofs' outline joins a pixel beside one: grown by 1.
        auto ground_class = [&](std::size_t k) -> std::uint8_t {
            std::uint8_t v = static_cast<std::uint8_t>(ground_layer(layers, k) & 0x0Fu);
            if (g_scene_rgb) {
                const std::uint8_t* c = g_scene_rgb + k * 3;
                if (c[0] + c[1] + c[2] < 200 && c[2] >= c[0]) v |= 0x10u;   // (roof_outline's test)
            }
            return v;
        };
        auto cover = [&](float X0, float X1, float Z0, float Z1, float T, int margin, bool rgb) {
            const ScreenBox B = footprint_box(X0, X1, Z0, Z1, T, ox, oy, kx, ky);
            const int sx0 = std::max(0, B.x0 - margin), sx1 = std::min(w, B.x1 + margin);
            const int sy0 = std::max(0, B.y0 - margin), sy1 = std::min(h, B.y1 + margin);
            mix(static_cast<std::uint64_t>(sx0) << 48 | static_cast<std::uint64_t>(sx1) << 32 |
                static_cast<std::uint64_t>(sy0) << 16 | static_cast<std::uint64_t>(sy1));
            for (int y = sy0; y < sy1; ++y) {
                std::uint64_t acc = 0;
                int n = 0;
                for (int x = sx0; x < sx1; ++x) {
                    const std::size_t k = static_cast<std::size_t>(y) * w + x;
                    acc = acc << 8 | ground_class(k);
                    if (rgb && g_scene_rgb) {
                        const std::uint8_t* c = g_scene_rgb + k * 3;
                        mix(static_cast<std::uint64_t>(c[0]) << 16 | static_cast<std::uint64_t>(c[1]) << 8 | c[2]);
                    }
                    if (++n == 8) { mix(acc); acc = 0; n = 0; }
                }
                mix(acc);
            }
        };
        for (std::size_t ri = 0; ri < roofs.size(); ++ri) {
            const kol::TileRoof& r = roofs[ri];
            for (int v : {r.x0, r.z0, r.x1, r.z1, static_cast<int>(r.along_x), r.gables, r.eave2, r.ridge2, r.shape,
                          static_cast<int>(r.open), r.dx8, r.dz8})
                mix(static_cast<std::uint64_t>(v + 65536));
            const RoofExtent& ext = roof_ext[ri];
            cover(ext.X0, ext.X1, ext.Z0, ext.Z1, 8.0f * r.ridge2, r.open ? 18 : 1, r.open);
        }
        for (const Box& b : boxes) {
            for (float f : {b.X0, b.X1, b.Z0, b.Z1, b.E, b.T}) mixf(f);
            mix(static_cast<std::uint64_t>(b.along_x));
            cover(b.X0, b.X1, b.Z0, b.Z1, b.T, 1, false);
        }
        roof_key = hk;
        ++g_roof_cache.frames;
        if (RoofCache::Slot* slot = g_roof_cache.find(roof_key)) {
            ++g_roof_cache.hits;
            slot->used = g_roof_cache.frames;
            roof_hit = !roof_cache_check;   // check: built anyway, compared below
            if (roof_hit) slot->r.put();
        }
    }
    // Roofs set with the editor (see roof_y): a house is its footprint up to
    // the roof, `gables` prisms whose slopes fall from the ridge to the eave.
    // The grid holds a house as a flat block (map 95: every cell at 9), and
    // the block drawn under the art put square tops and walls where the art
    // has slopes and gable ends: the light fell wrong on them. Each map pixel
    // in a roof's screen box follows its ray (X = 2 row + hx + Y, Z = 2 row
    // - hx + Y, nearer as Y grows) to the first point inside the house: a
    // near wall where the ray enters the footprint at or under the roof
    // there, else the first slope it meets (a slope steeper than the ray,
    // facing away, is not met). The block's own pixels always take it; any
    // other pixel only where the house is nearer than what it shows.
    wt.lap("scene.roofs");
    // KOL_ROOF_PAR_CHECK=1: the roofs drawn again from the same start on one
    // thread (roof_par_serial_now), and everything the pass leaves compared.
    static const bool roof_par_check = kol::env_set("KOL_ROOF_PAR_CHECK");
    static thread_local RoofResult check_start;
    const bool checking_split = roof_par_check && !roof_par_serial_now && !roof_hit && !roofs.empty();
    if (checking_split) check_start.take();
    if (!roof_hit) {
        g_awning.clear();
        g_under_fix.clear();
    }
    if (!roof_hit && !roofs.empty()) {
        auto ground_layer_of = [&](std::size_t k) { return ground_layer(layers, k); };
        const std::size_t npx = static_cast<std::size_t>(w) * h;
        const bool owners = g_cell_owner.size() == npx;
        const bool faces = g_face.size() == npx;
        const bool shade = g_ao.size() == npx && (ao_s > 0.0f || sh_s > 0.0f);
        const bool world = g_wx.size() == npx && g_wz.size() == npx;
        g_roofed.assign(npx, 0);
        if (any_open) g_awning.assign(npx, 0);
        // KOL_AWNING_MASK=<path>: the pixels the awnings took this pass, as a
        // PGM (1 a slope, 2 and 3 the hanging edge), for fitting one to its
        // art over the flat frame.
        static const char* const mask_path = std::getenv("KOL_AWNING_MASK");
        std::vector<std::uint8_t> awning_mask_store;
        std::vector<std::uint8_t>* const awning_mask = mask_path && any_open ? &awning_mask_store : nullptr;
        if (awning_mask) awning_mask->assign(npx, 0);
        // Roof ri over the pixels of rows [row_lo, row_hi).
        auto draw_roof = [&](std::size_t ri, int row_lo, int row_hi) {
            const kol::TileRoof& r = roofs[ri];
            const RoofExtent& ext = roof_ext[ri];
            const float X0 = ext.X0, X1 = ext.X1, Z0 = ext.Z0, Z1 = ext.Z1;
            const float T = 8.0f * r.ridge2, E = 8.0f * r.eave2;
            const bool across_x = !r.along_x;   // the slopes fall along X
            const float a0 = across_x ? X0 : Z0, a1 = across_x ? X1 : Z1;
            const float wg = (a1 - a0) / static_cast<float>(r.gables);
            // Fall per unit: a gable's half falls over half the prism, a
            // single slope (shape 1 or 2) over all of it.
            const float run = r.shape == 0 ? 0.5f * wg : wg;
            const float s = run > 0.0f ? (T - E) / run : 0.0f;
            const float sun_a = across_x ? sun_x : sun_z;
            // A pyramid (shape 11): four planes from the middle.
            const bool pyramid = r.shape == 11;
            const float Xm = 0.5f * (X0 + X1), Zm = 0.5f * (Z0 + Z1);
            const float hxw = 0.5f * (X1 - X0), hzw = 0.5f * (Z1 - Z0);
            auto pyramid_at = [&](float X, float Z) {
                return T - (T - E) * std::max(std::abs(X - Xm) / hxw, std::abs(Z - Zm) / hzw);
            };
            // A corner peak (shape 3-6): two planes, A over the part
            // nearer the X sides (u >= v), B the Z sides.
            // A valley (7-10) is the same with the planes rising from
            // the corner at the eave: v_sign -1, base E.
            const bool corner = r.shape >= 3 && !pyramid;
            const bool valley = r.shape >= 7 && !pyramid;
            const int ci = (r.shape - 3) % 4;
            const float sxp = (ci == 0 || ci == 1) ? 1.0f : -1.0f;   // the corner's X side
            const float szp = (ci == 0 || ci == 3) ? 1.0f : -1.0f;
            const float v_sign = valley ? -1.0f : 1.0f;
            const float base = valley ? E : T;
            const float kA = (T - E) / (X1 - X0), kB = (T - E) / (Z1 - Z0);
            auto corner_at = [&](float X, float Z) {
                const float u = (sxp > 0.0f ? X1 - X : X - X0) / (X1 - X0);
                const float v = (szp > 0.0f ? Z1 - Z : Z - Z0) / (Z1 - Z0);
                return base - v_sign * (T - E) * std::max(u, v);
            };
            auto roof_at = [&](float a) {
                const int i = std::clamp(static_cast<int>((a - a0) / wg), 0, r.gables - 1);
                const float aL = a0 + i * wg;
                if (r.shape == 1) return T - s * (a - aL);
                if (r.shape == 2) return T - s * (aL + wg - a);
                return T - s * std::abs(a - (aL + 0.5f * wg));
            };
            auto in_roof_cell = [&](int cell) {
                if (cell < 0) return false;
                const int cx = cell_x(cell), cz = cell_y(cell);
                return cx >= r.x0 && cx <= r.x1 && cz >= r.z0 && cz <= r.z1;
            };
            const auto [sx0, sx1, sy0, sy1] = footprint_box(X0, X1, Z0, Z1, T, ox, oy, kx, ky);
            // An awning's art shares its layer with what stands at its
            // edge (map 89: the fishmonger's head is drawn over the cloth's
            // hem), and nothing in the shape tells them apart. Its colours
            // do: a first pass collects those of the pixels well up its
            // slopes, where only the cloth can be, and the second takes
            // only pixels wearing one of them. (Without the scene's
            // colours, the depth of field's call, every pixel is taken.)
            std::vector<std::uint32_t> cloth;
            // ... and a third pass, the cloth the game drew on BG0: in the
            // tiles where other art has BG1 (the fishmonger), so only a
            // BG0 pixel that has, along its row within kAwningNear, the
            // cloth on one side and the cloth or a BG1 pixel the second pass
            // refused on the other (BG0 between them passed over). The wall under the
            // hem wears the cloth's colours too, and has no such neighbours.
            // (Kept per thread, cleared over the box's rows only: it is
            // written in the box and read along its rows.)
            static thread_local std::vector<std::uint8_t> refused;
            if (r.open && g_scene_rgb) {
                refused.resize(npx);
                const int ry0 = std::max(0, sy0), ry1 = std::min(h, sy1);
                if (ry1 > ry0)
                    std::fill(refused.begin() + static_cast<std::ptrdiff_t>(ry0) * w,
                              refused.begin() + static_cast<std::ptrdiff_t>(ry1) * w, 0);
            }
            constexpr int kAwningNear = 8;
            for (int phase = r.open && g_scene_rgb ? 0 : 1; phase < (r.open && g_scene_rgb ? 3 : 2); ++phase)
            for (int py = std::max({0, sy0, row_lo}); py < std::min({h, sy1, row_hi}); ++py)
                for (int px = std::max(0, sx0); px < std::min(w, sx1); ++px) {
                    if (patch_skip(px, py)) continue;
                    const std::size_t k = static_cast<std::size_t>(py) * w + px;
                    const unsigned ground_layer = ground_layer_of(k);
                    if (ground_layer > 1u) continue;   // sky, interface
                    // An awning is its own art only: the layer drawn over the
                    // ground's (BG1), and the ground's own (BG0) only where
                    // it wears the cloth's colours (below): map 89 draws the
                    // cloth on BG0 in the tiles the fishmonger has on BG1,
                    // and left there it was a bite out of the hem under the
                    // stick. The ground seen past its edge stays the ground.
                    if (r.open && (ground_layer == 0u) != (phase == 2)) continue;
                    const FootRay ray = foot_ray(px, py, X0, X1, Z0, Z1, ox, oy, kx, ky);
                    const float row = ray.row, cX = ray.cX, cZ = ray.cZ, ylo = ray.ylo, yhi = ray.yhi;
                    if (ylo > yhi) continue;   // the ray misses the footprint
                    const float cA = across_x ? cX : cZ;
                    float hit = 0.0f;
                    int face = 0;   // 0 the roof, 1 the +X wall, 2 the +Z wall
                    if (r.open) {
                        // No walls: a ray that comes in under the edge goes
                        // on under the awning, to whatever stands there.
                        // Except just under it, the cloth's hanging edge
                        // (awning_skirt()), which the walls' case below takes.
                        const float Xin = cX + yhi, Zin = cZ + yhi;
                        const float edge = pyramid ? pyramid_at(Xin, Zin) : corner ? corner_at(Xin, Zin)
                                                                                   : roof_at(cA + yhi);
                        if (edge - yhi > awning_skirt()) continue;
                    }
                    if (pyramid) {
                        auto f = [&](float y) { return pyramid_at(cX + y, cZ + y) - y; };
                        if (f(yhi) >= 0.0f) {
                            hit = yhi;
                            face = X1 - cX <= Z1 - cZ ? 1 : 2;
                        } else {
                            // The height along the ray is straight between
                            // the middle lines and the two diagonals: the
                            // first piece it goes under the roof in.
                            float cuts[6];
                            int nc = 0;
                            cuts[nc++] = yhi;
                            auto cut = [&](float y) { if (y > ylo && y < yhi) cuts[nc++] = y; };
                            cut(Xm - cX);
                            cut(Zm - cZ);
                            const float dX = (cX - Xm) / hxw, dZ = (cZ - Zm) / hzw;
                            if (hxw != hzw) cut((dZ - dX) / (1.0f / hxw - 1.0f / hzw));
                            cut(-(dZ + dX) / (1.0f / hxw + 1.0f / hzw));
                            cuts[nc++] = ylo;
                            std::sort(cuts, cuts + nc, std::greater<float>());
                            if (!first_root(f, cuts, nc, &hit)) continue;
                        }
                    } else if (corner) {
                        if (yhi <= corner_at(cX + yhi, cZ + yhi)) {
                            hit = yhi;
                            face = X1 - cX <= Z1 - cZ ? 1 : 2;
                        } else {
                            // Each plane: Y = H on the ray, entered from above
                            // only where it is not steeper than the ray.
                            bool found = false;
                            const float ax = sxp > 0.0f ? X1 : X0, az = szp > 0.0f ? Z1 : Z0;
                            for (int plane = 0; plane < 2; ++plane) {
                                const float k = v_sign * (plane == 0 ? kA * sxp : kB * szp);
                                if (1.0f - k <= 0.0f) continue;
                                const float apex = plane == 0 ? ax : az, c = plane == 0 ? cX : cZ;
                                const float y = (base - k * (apex - c)) / (1.0f - k);
                                if (y < ylo || y > yhi || (found && y <= hit)) continue;
                                const float Xh = cX + y, Zh = cZ + y;
                                const float u = (sxp > 0.0f ? X1 - Xh : Xh - X0) / (X1 - X0);
                                const float v = (szp > 0.0f ? Z1 - Zh : Zh - Z0) / (Z1 - Z0);
                                if ((plane == 0) != (u >= v)) continue;   // the other plane's part
                                hit = y;
                                found = true;
                            }
                            if (!found) continue;
                        }
                    } else if (yhi <= roof_at(cA + yhi)) {
                        hit = yhi;
                        face = X1 - cX <= Z1 - cZ ? 1 : 2;
                    } else {
                        bool found = false;
                        const int top_i = std::clamp(static_cast<int>((cA + yhi - a0) / wg), 0, r.gables - 1);
                        for (int i = top_i; i >= 0 && !found; --i) {
                            const float aL = a0 + i * wg, aR = aL + wg;
                            // The ridge: the middle of a gable, the high side
                            // of a single slope (its other half is empty).
                            const float rr = r.shape == 1 ? aL : r.shape == 2 ? aR : aL + 0.5f * wg;
                            // The falling half (a past the ridge), then the rising one.
                            const float yf = (T - s * (cA - rr)) / (1.0f + s);
                            if (cA + yf >= rr - 0.01f && cA + yf <= aR + 0.01f && yf >= ylo && yf <= yhi) {
                                hit = yf;
                                found = true;
                                break;
                            }
                            if (s < 1.0f) {
                                const float yr = (T - s * rr + s * cA) / (1.0f - s);
                                if (cA + yr >= aL - 0.01f && cA + yr <= rr + 0.01f && yr >= ylo && yr <= yhi) {
                                    hit = yr;
                                    found = true;
                                }
                            }
                        }
                        if (!found) continue;
                    }
                    // (An awning owns no cell: the ground under it does.)
                    const bool own = !r.open && owners && in_roof_cell(g_cell_owner[k]);
                    if (!own && g_covered[k] && static_cast<float>(g_y[k]) > hit) continue;   // in front
                    if (r.open && ground_layer == 0u) {
                        // BG0: only in a colour learned from BG1, and only
                        // where the pixel itself shows (not under a sprite).
                        if (cloth.empty() || scene_top(layers, k) != 0u) continue;
                        // 1 the cloth, 2 refused, 0 neither, each way.
                        auto side = [&](int step) {
                            for (int d = 1; d <= kAwningNear; ++d) {
                                const int x = px + step * d;
                                if (x < 0 || x >= w) return 0;
                                const std::size_t q = static_cast<std::size_t>(py) * w + x;
                                if (g_awning[q]) return 1;
                                if (refused[q]) return 2;
                                if (scene_top(layers, q) != 0u) return 0;
                            }
                            return 0;
                        };
                        const int left = side(-1), right = side(1);
                        if (left == 0 || right == 0 || (left != 1 && right != 1)) continue;
                        const std::uint8_t* c = g_scene_rgb + k * 3;
                        const std::uint32_t rgb = static_cast<std::uint32_t>(c[0]) << 16 |
                                                  static_cast<std::uint32_t>(c[1]) << 8 | c[2];
                        if (std::find(cloth.begin(), cloth.end(), rgb) == cloth.end()) continue;
                    } else if (r.open && g_scene_rgb && scene_top(layers, k) == 1u) {
                        const std::uint8_t* c = g_scene_rgb + k * 3;
                        const std::uint32_t rgb = static_cast<std::uint32_t>(c[0]) << 16 |
                                                  static_cast<std::uint32_t>(c[1]) << 8 | c[2];
                        const bool known = std::find(cloth.begin(), cloth.end(), rgb) != cloth.end();
                        if (phase == 0) {
                            if (face == 0 && hit > E + awning_sure() * (T - E) && !known) cloth.push_back(rgb);
                            continue;
                        }
                        if (!cloth.empty() && !known) {   // something else's art
                            refused[k] = 1;
                            continue;
                        }
                    } else if (phase == 0) {
                        continue;
                    }
                    // The house's art is its own (BG1 on map 6): nothing
                    // behind it for Lifted Walls to lift it off. Lifted, the
                    // roof showed BG0 under its art as holes (FA). Except
                    // where the roof rises over ground beyond the house (its
                    // edge against the terrace behind): that ground is behind
                    // it, BG0 there, and a camera move opens onto it instead
                    // of stretching the edge.
                    // An awning: all of it is over something else, the ground
                    // and the wall the game keeps on BG0 under its art.
                    if (g_back_kind.size() == npx) {
                        const bool beyond = r.open ? g_covered[k] && g_kind[k] != kol::kSceneNone
                                          : !own && g_covered[k] && !g_roofed[k] &&
                                            g_kind[k] != kol::kSceneNone &&
                                            hit - static_cast<float>(g_y[k]) > 16.0f;
                        // With the house rule, the terrain pass kept what is
                        // behind the house under its own pixels, and a roof
                        // over another of it leaves that: house_backs then
                        // keeps it where BG0 shows it.
                        if (r.open || house_of.empty()) keep_behind(k, beyond, npx);
                        else if (!own && !g_roofed[k] && !(owners && house_at(g_cell_owner[k]) >= 0 &&
                                                          house_at(g_cell_owner[k]) == house_at(gi(r.x0, r.z0))))
                            keep_behind(k, g_covered[k] && g_kind[k] != kol::kSceneNone, npx);
                    }
                    const float X = cX + hit, Z = cZ + hit;
                    place_hit(k, row, hit, X, Z, face, faces, world);
                    if (r.open) g_awning[k] = ground_layer == 0u ? 2 : 1;
                    else g_roofed[k] = 1;
                    if (r.open && awning_mask) (*awning_mask)[k] = static_cast<std::uint8_t>(face + 1);
                    const int hcx = std::clamp(static_cast<int>(std::floor(X / 32.0f)), r.x0, r.x1);
                    const int hcz = std::clamp(static_cast<int>(std::floor(Z / 32.0f)), r.z0, r.z1);
                    if (owners) g_cell_owner[k] = static_cast<std::int16_t>(gi(hcx, hcz));
                    // The block's own walls keep the terrain pass's light up to
                    // the eave; over it (a gable end) that pass drew the
                    // cell's top or the house behind, and lit the wall as
                    // that: shadowed wedges on a wall facing the sun (map 6).
                    if (shade && (face == 0 || !own || hit > E + 0.5f)) {
                        // A slope facing away from the sun is in its own
                        // shadow; else the shadow map (roofs in it) says.
                        bool lit = true;
                        if (sh_s > 0.0f && r.open) {
                            // An awning's cloth is not shaded by which way
                            // its slopes face: a whole slope went dark at
                            // once, along the model's ridge and not the fold
                            // the art draws, and stayed so until the sun
                            // passed one angle (the Thor, 2026-10-05: the
                            // shadow did not move). Only what the terrain
                            // casts on it.
                            lit = !shaded_at(X, Z, hit + 0.5f, false);
                        } else if (sh_s > 0.0f) {
                            if (face == 0 && pyramid) {
                                // The plane falls away from the middle.
                                const float du = (X - Xm) / hxw, dv = (Z - Zm) / hzw;
                                const float facing = std::abs(du) >= std::abs(dv)
                                    ? (du >= 0.0f ? 1.0f : -1.0f) * (T - E) / hxw * sun_x
                                    : (dv >= 0.0f ? 1.0f : -1.0f) * (T - E) / hzw * sun_z;
                                lit = facing + sun_rise > 0.0f && !shaded_at(X, Z, hit + 0.5f, !r.open);
                            } else if (face == 0 && corner) {
                                const float u = (sxp > 0.0f ? X1 - X : X - X0) / (X1 - X0);
                                const float v = (szp > 0.0f ? Z1 - Z : Z - Z0) / (Z1 - Z0);
                                // Rising toward the peak: the plane faces away
                                // from it, -sxp * kA along X (or Z).
                                const float facing = -v_sign * (u >= v ? sxp * kA * sun_x : szp * kB * sun_z);
                                lit = facing + sun_rise > 0.0f && !shaded_at(X, Z, hit + 0.5f, !r.open);
                            } else if (face == 0) {
                                const float a = across_x ? X : Z;
                                const int i = std::clamp(static_cast<int>((a - a0) / wg), 0, r.gables - 1);
                                const float side = r.shape == 1 ? 1.0f : r.shape == 2 ? -1.0f
                                                 : a >= a0 + (i + 0.5f) * wg ? 1.0f : -1.0f;
                                lit = side * s * sun_a + sun_rise > 0.0f && !shaded_at(X, Z, hit + 0.5f, !r.open);
                            } else {
                                lit = wall_lit(face, X, Z, hit, !r.open);
                            }
                        }
                        g_ao[k] = lit_ao(lit);
                    }
                }
        };
        // The roofs in order, a run of closed ones over the row pool in bands
        // of rows: each band's thread draws every roof of the run in order
        // over its own rows, so a pixel still takes the roofs in the order one
        // thread gives it (a later roof tests what an earlier one left there),
        // and a roof pixel reads and writes its own pixel only. An awning
        // (open) stays on this thread, whole: its three passes hand each other
        // the cloth's colours and the pixels refused, over all its rows.
        // (2026-11-18: map 89's 60 roofs, drawn again every picture because
        // the water under its awning never leaves their cache's key alone,
        // were 3.3 ms a job on the Steam Deck.) A helper takes this thread's
        // t_present for the run. KOL_ROOF_SERIAL=1: one thread, as before.
        // KOL_ROOF_PAR_CHECK=1: see roofs_pass's end.
        static const bool roof_serial = kol::env_set("KOL_ROOF_SERIAL");
        const bool roof_split = !roof_serial && !roof_par_serial_now;
        const bool present = t_present;
        constexpr int kRoofBand = 16;
        for (std::size_t ri = 0; ri < roofs.size();) {
            if (roofs[ri].open || !roof_split) {
                draw_roof(ri, 0, h);
                ++ri;
                continue;
            }
            std::size_t end = ri;
            while (end < roofs.size() && !roofs[end].open) ++end;
            kol::parallel_rows(h, kRoofBand, [&](int, int r0, int r1) {
                const bool was = t_present;
                t_present = present;
                for (std::size_t i = ri; i < end; ++i) draw_roof(i, r0, r1);
                t_present = was;
            });
            ri = end;
        }
        // A roof's art is outlined in dark blue one pixel outside the cells
        // it covers (its back eave, the gable's slopes): those pixels' rays
        // miss the roof and they stayed on the terrain behind, a line that
        // came away from the house under the stick (FZ, map 13: a thin
        // black line not following the house). An outline-coloured
        // pixel beside a roofed one, and not in front of it, takes its place.
        // Growing the footprint instead (2 or 4 units) pulled the ground
        // beside the house onto the roof. KOL_ROOF_NO_OUTLINE=1 leaves them.
        wt.lap("roofs.outline");
        static const bool roof_outline = !kol::env_true("KOL_ROOF_NO_OUTLINE");
        if (roof_outline && g_scene_rgb) {
            auto outline = [](const std::uint8_t* c) { return c[0] + c[1] + c[2] < 200 && c[2] >= c[0]; };
            std::vector<std::pair<std::size_t, std::size_t>> claims;   // pixel, the roof pixel it joins
            for (int py = 0; py < h; ++py)
                for (int px = 0; px < w; ++px) {
                    if (patch_skip(px, py)) continue;
                    const std::size_t k = static_cast<std::size_t>(py) * w + px;
                    if (g_roofed[k] || ground_layer_of(k) > 1u || (any_open && g_awning[k])) continue;
                    if (!outline(g_scene_rgb + k * 3)) continue;
                    static constexpr int kN[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1},
                                                     {-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
                    std::size_t from = npx;
                    for (const auto& d : kN) {
                        const int x = px + d[0], y = py + d[1];
                        if (x < 0 || y < 0 || x >= w || y >= h) continue;
                        const std::size_t q = static_cast<std::size_t>(y) * w + x;
                        if (!g_roofed[q]) continue;
                        // Not in front of it: nothing placed, or no higher
                        // than the roof beside it (along a ray, farther is
                        // lower). Screen depth was the first test (16 units
                        // deeper), and refused the line where the terrace
                        // behind the house stands high (FZ).
                        if (g_kind[k] != kol::kSceneNone && g_y[k] > g_y[q] + 4) continue;
                        from = q;
                        break;
                    }
                    if (from != npx) claims.emplace_back(k, from);
                }
            for (const auto& [k, q] : claims) {
                // Nothing behind it for Lifted Walls to open onto (as the
                // roof's own pixels): a one-pixel edge, and a lifted one
                // added atlas squares for nothing.
                // (With the house rule it opens as the roof beside it does:
                // left in the scene, the line dragged the terrain behind.)
                if (g_back_kind.size() == npx) {
                    if (house_of.empty()) g_back_kind[k] = kol::kSceneNone;
                    else if (!owners || house_at(g_cell_owner[k]) < 0 || house_at(g_cell_owner[k]) != house_at(g_cell_owner[q]))
                        keep_behind(k, g_covered[k] && g_kind[k] != kol::kSceneNone, npx);
                }
                g_xz[k] = g_xz[q];
                g_y[k] = g_y[q];
                g_kind[k] = g_kind[q];
                g_covered[k] = 1;
                g_roofed[k] = 1;
                if (faces) g_face[k] = g_face[q];
                if (owners) g_cell_owner[k] = g_cell_owner[q];
                if (world) {
                    g_wx[k] = g_wx[q];
                    g_wz[k] = g_wz[q];
                }
                if (g_ao.size() == npx) g_ao[k] = g_ao[q];
            }
        }
        // Behind the awnings' BG0 cloth (g_awning 2): the nearest BG0 pixel
        // that is not cloth, down its column first (what stands under the
        // hem), then along its row.
        wt.lap("roofs.under");
        if (any_open && g_scene_rgb)
            for (std::size_t k = 0; k < npx; ++k) {
                if (g_awning[k] != 2) continue;
                const int x0 = static_cast<int>(k % static_cast<std::size_t>(w));
                const int y0 = static_cast<int>(k / static_cast<std::size_t>(w));
                auto plain = [&](int x, int y) {
                    if (x < 0 || y < 0 || x >= w || y >= h) return false;
                    const std::size_t q = static_cast<std::size_t>(y) * w + x;
                    return !g_awning[q] && scene_top(layers, q) == 0u;
                };
                std::size_t from = npx;
                for (int d = 1; d <= 16 && from == npx; ++d) {
                    if (plain(x0, y0 + d)) from = static_cast<std::size_t>(y0 + d) * w + x0;
                    else if (plain(x0 - d, y0)) from = static_cast<std::size_t>(y0) * w + x0 - d;
                    else if (plain(x0 + d, y0)) from = static_cast<std::size_t>(y0) * w + x0 + d;
                }
                if (from == npx) continue;
                const std::uint8_t* c = g_scene_rgb + from * 3;
                g_under_fix.push_back({static_cast<std::uint32_t>(k), {c[0], c[1], c[2]}});
            }
        if (awning_mask)
            if (std::FILE* f = std::fopen(mask_path, "wb")) {
                std::fprintf(f, "P5 %d %d 255\n", w, h);
                std::fwrite(awning_mask->data(), 1, awning_mask->size(), f);
                std::fclose(f);
            }
    }
    if (checking_split) {
        static thread_local RoofResult split_out;
        split_out.take();
        check_start.put();
        roof_par_serial_now = true;
        roofs_pass();
        roof_par_serial_now = false;
        const bool same = split_out.same();
        static long checks = 0, fails = 0;
        ++checks;
        if (!same) ++fails;
        if (!same || checks % 300 == 1)
            std::fprintf(stderr, "roof-par-check: %s, %zu roofs (%ld checks, %ld with a difference)\n",
                         same ? "the same" : "DIFFERENT", roofs.size(), checks, fails);
    }
}

// The editor's boxes, then the roofs' and boxes' cache stored.
void SceneBuild::boxes_pass() {
    wt.lap("scene.boxes");
    // Boxes set with the editor (chimneys, dormers), over the roofs: the
    // art draws them on the roof's layer, and the roof's slope flattened
    // them into it. Each pixel in a box's screen box follows its ray as the
    // roofs' do, to the nearest point inside the box: a near wall, the flat
    // top, or one of its gable's slopes (the largest Y on the ray at or
    // under the box's height, found piece by piece either side of the
    // ridge); it takes that point where the box is nearer than what the
    // pixel shows. Its art stays on it (not lifted: see the roofs).
    if (!roof_hit && !boxes.empty()) {
        const std::size_t npx = static_cast<std::size_t>(w) * h;
        const bool owners = g_cell_owner.size() == npx;
        const bool faces = g_face.size() == npx;
        const bool shade = g_ao.size() == npx && (ao_s > 0.0f || sh_s > 0.0f);
        const bool world = g_wx.size() == npx && g_wz.size() == npx;
        const bool roofed = !roofs.empty() && g_roofed.size() == npx;
        for (const Box& b : boxes) {
            const auto [sx0, sx1, sy0, sy1] = footprint_box(b.X0, b.X1, b.Z0, b.Z1, b.T, ox, oy, kx, ky);
            const bool gable = b.T > b.E;
            const float am = b.along_x ? 0.5f * (b.Z0 + b.Z1) : 0.5f * (b.X0 + b.X1);   // the ridge
            for (int py = std::max(0, sy0); py < std::min(h, sy1); ++py)
                for (int px = std::max(0, sx0); px < std::min(w, sx1); ++px) {
                    if (patch_skip(px, py)) continue;
                    const std::size_t k = static_cast<std::size_t>(py) * w + px;
                    if (ground_layer(layers, k) > 1u) continue;   // sky, interface
                    const FootRay ray = foot_ray(px, py, b.X0, b.X1, b.Z0, b.Z1, ox, oy, kx, ky);
                    const float row = ray.row, cX = ray.cX, cZ = ray.cZ, ylo = ray.ylo, yhi = ray.yhi;
                    if (ylo > yhi) continue;   // the ray misses the footprint
                    auto f = [&](float y) { return box_h(b, cX + y, cZ + y) - y; };
                    float hit = 0.0f;
                    int face = 0;   // 0 the top, 1 the +X wall, 2 the +Z wall
                    if (f(yhi) >= 0.0f) {
                        hit = yhi;
                        face = b.X1 - cX <= b.Z1 - cZ ? 1 : 2;
                    } else {
                        float cuts[3];
                        int nc = 0;
                        cuts[nc++] = yhi;
                        const float ym = am - (b.along_x ? cZ : cX);
                        if (gable && ym > ylo && ym < yhi) cuts[nc++] = ym;
                        cuts[nc++] = ylo;
                        if (!first_root(f, cuts, nc, &hit)) continue;
                    }
                    if (g_covered[k] && static_cast<float>(g_y[k]) > hit) continue;   // in front
                    // Behind the box, for Lifted Walls: what the pixel showed
                    // (the terrain the chimney's art hides, BG0 under it), so a
                    // camera move opens onto it instead of stretching. Over a
                    // roof's pixel, what the roof keeps behind it (nothing on
                    // the house's own art: holes, FA).
                    // (Nor over a flat cell of a house: house_backs.)
                    if (g_back_kind.size() == npx && !(roofed && g_roofed[k]) &&
                        !(owners && house_at(g_cell_owner[k]) >= 0))
                        keep_behind(k, g_covered[k] && g_kind[k] != kol::kSceneNone, npx);
                    const float X = cX + hit, Z = cZ + hit;
                    place_hit(k, row, hit, X, Z, face, faces, world);
                    if (owners) g_cell_owner[k] = static_cast<std::int16_t>(gi(b.x, b.z));
                    if (shade) {
                        bool lit = true;
                        if (sh_s > 0.0f) {
                            if (face == 0 && gable) {
                                const float a = b.along_x ? Z : X;
                                const float half = b.along_x ? 0.5f * (b.Z1 - b.Z0) : 0.5f * (b.X1 - b.X0);
                                const float sun_a = b.along_x ? sun_z : sun_x;
                                const float side = a >= am ? 1.0f : -1.0f;
                                lit = side * (b.T - b.E) / half * sun_a + sun_rise > 0.0f &&
                                      !shaded_at(X, Z, hit + 0.5f);
                            } else if (face == 0) {
                                lit = !shaded_at(X, Z, hit + 0.5f);
                            } else {
                                lit = wall_lit(face, X, Z, hit, true);
                            }
                        }
                        g_ao[k] = lit_ao(lit);
                    }
                }
        }
    }

    if (!roof_hit) house_backs();
    wt.lap("roofs.keep");
    if (!roof_checking) roof_patch_end();
    if (roof_key != 0 && !roof_hit) {
        if (RoofCache::Slot* slot = roof_cache_check ? g_roof_cache.find(roof_key) : nullptr) {
            g_roof_cache.count_check(slot->r.same(), "roof");
        } else if (g_roof_cache.seen(roof_key)) {
            RoofCache::Slot& slot = g_roof_cache.oldest();   // the inputs came again: keep them
            slot.r.take();
            slot.key = roof_key;
            slot.valid = true;
            slot.used = g_roof_cache.frames;
        }
        g_roof_cache.note(roof_key);
    }
}
}  // namespace kol_focus_detail
