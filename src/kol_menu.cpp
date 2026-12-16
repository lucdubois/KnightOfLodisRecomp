// kol_menu.cpp — see the header.

#include "kol_desktop.h"
#include "kol_dev.h"
#include "kol_menu.h"

#include <SDL.h>
#include <filesystem>

#include <cmath>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "gba_bus.h"
#include "gba_ppu.h"
#include "kol_a7.h"
#include "kol_cheevos.h"
#include "kol_crash.h"
#include "kol_fast_actions.h"
#include "kol_rumble.h"
#include "kol_settings.h"
#include "kol_shaders.h"
#include "kol_sheet.h"
#include "kol_vs_cpu.h"
#include "kol_states.h"
#include "kol_unit_data.h"
#include "mod_function_hooks.h"
#include "runtime.h"
#include "runtime.h"
#include "runtime_arm.h"
#include "runtime_bus_bridge.h"
#include "kol_region.h"
#include "kol_font.h"
#include "kol_jtext.h"

namespace kol {
namespace {

constexpr std::uint32_t kRomBase = 0x08000000u;

// ── The cartridge art (each piece matched byte for byte against VRAM with
// the game's OPTION menu open, states/B_rictor_highlighted_map + R, System,
// Option; README "The options menu on the second screen") ────────────────
constexpr std::uint32_t kBaseArchive = usa(0x086B75B4u);  // BG tiles from tile 0:
                                                     // frame 0x11-0x18, weave
                                                     // 0x05-0x08, HELP 0xD6-0xD9
constexpr std::uint32_t kOptionTab = usa(0x086BBB2Cu);    // "OPTION", 4 tiles
constexpr std::uint32_t kHandTiles = usa(0x086D7F61u);    // hand cursor, 16x8 sprite
constexpr std::uint32_t kArrowTile = usa(0x086D7FC2u);    // scroll arrow (points up)
// The battle confirmation's arrow (the dots between the two units' boxes, a
// ball rolling along them toward the chevron, "Attack?"): an A7 archive of
// 64-byte entries, two 8x8 tiles each. Found by its tiles in
// BV_attack_confirm's VRAM (OBJ 0x13C-0x14A, written by CpuSet as a scene
// loads): the game copies the joined entries 8 bytes (two rows) off, so on
// screen each dot carries the next tile's top row under it; drawn here from
// the archive's own tiles. The busy box's icon (menu_busy).
constexpr std::uint32_t kBusyArchive = usa(0x086DB348u);
constexpr int kBusyDot = 38;   // tiles: small dot, medium dot, the ball (entries 19 and 20)
constexpr std::uint32_t kIconArchive = usa(0x086DA2E4u);  // the R bar's icons, 16x16
constexpr int kOptionIcon = 2;   // its Option icon (the world map's system menu has it too: DZ)
constexpr int kSaveIcon = 17, kLoadIcon = 18;   // Save and Load, as that menu has them (EA)
// The main menu's Training and Shop (EB); its table of icons is 0x08613544
// (an entry / 2 is the icon: Organize 14, Training 20, Shop 15, System 16,
// Save 17...).
constexpr int kTrainingIcon = 20, kShopIcon = 15;
// The Organize grid's R menu (EC): Item, Spell, Class, ... in their own
// archive, 16x16 each from tile 11 (Item 11, Spell 15, Class 19; found by
// their OAM tiles), OBJ bank 0.
constexpr std::uint32_t kRosterIconArchive = usa(0x086DCE04u);
constexpr int kRosterIconTile = 11;
// In front of the archive: a header word, then each icon tile's OBJ bank, a
// nibble a tile, low first (the menu's draw, 0x08127F7C, reads them from
// 0x086DA294 + 4).
constexpr std::uint32_t kIconBanks = usa(0x086DA298u);
constexpr std::uint32_t kBgPalette = usa(0x0861DF68u);
constexpr std::uint32_t kObjPalette = usa(0x0861E288u);
constexpr int kFrameBank = 4;     // frame, weave, HELP tab and the text
constexpr int kTabBank = 12;      // the OPTION tab
// The font and its character codes: kol_font.h (they differ by cartridge).
using font::Code;
using font::kNewline;
using font::kSpace;

// ── The game's options ───────────────────────────────────────────────────
// Names and values from 0x0875F238 (each "11 00 text 8D 8A FF"), HELP texts
// from 0x0875F4B6 ("21 00 text 8D 8A FF", lines split by 0x88), both in the
// order of the definition table at 0x0860D3D4 (8 bytes an option, byte 1 the
// value count): the option, then each value.
constexpr std::uint32_t kNames = usa_only(0x0875F238u);
constexpr std::uint32_t kHelps = usa_only(0x0875F4B6u);
// The Japanese ROM keeps the same 45 texts (each option, then its values) as
// the entries of two text banks (kol_jtext.h).
constexpr std::uint32_t kNamesBank = japan_only(0x08754A4Cu);
constexpr std::uint32_t kHelpsBank = japan_only(0x087535E4u);
constexpr std::uint32_t kOptionDefs = usa(0x0860D3D4u);
constexpr int kGameOptions = 12;
constexpr int kDefaultOption = 11;   // "Default": an action, restores these
// Where the game keeps them: EWRAM 0x0200132C, the eight bytes its OPTION
// menu copies to its work area at open (0x0801C9FA) and reads through the
// getter 0x0801CE80. Options 0-2 are bytes 0-2; 3-7 are bits 0-4 of byte 3
// (set = ON, the first value); 8-10 are bytes 4-6.
constexpr std::uint32_t kSettings = usa(0x0200132Cu);
constexpr std::uint32_t kMenuWork = usa(0x02028950u);   // -> the open menu's work area
constexpr std::uint32_t kMenuCopy = 0x1194u;       // its copy of the eight bytes
// The defaults, as every save state here holds them before any change.
constexpr std::uint8_t kDefaults[7] = {0x00, 0x01, 0x00, 0xFF, 0x00, 0x01, 0x00};

constexpr std::uint32_t kSoundMain = usa(0x0815B838u);  // MP2K SoundMain, every frame
constexpr char kHookId[] = "kol.options";

struct Text {
    std::vector<Code> codes;
    int strip = -1;   // a pre-rendered name (0x81 NN), drawn from its bitmap
};

struct GameOption {
    Text name, help;
    std::vector<Text> values, value_help;
};

struct Art {
    bool ok = false;
    std::vector<std::uint8_t> bg;       // base archive tiles
    std::vector<std::uint8_t> tab;      // OPTION tab tiles
    std::vector<std::uint8_t> icons;    // R bar icons
    std::vector<std::uint8_t> roster_icons;   // the Organize grid's R menu icons
    std::vector<std::uint8_t> busy;     // the confirmation arrow's tiles (kBusyArchive)
    std::uint32_t bg_pal[16][16] = {};
    std::uint32_t obj_pal[16] = {};
    std::uint32_t obj_pals[16][16] = {};   // every OBJ bank, for the R bar's icons
    std::uint8_t icon_banks[0x4C] = {};    // their banks, a nibble a tile (low first)
    const std::uint8_t* rom = nullptr;
    std::uint32_t rom_size = 0;
    GameOption opts[kGameOptions];
};

std::uint32_t bgr555(std::uint16_t c) {
    const std::uint32_t r = (c & 0x1Fu) << 3, g = ((c >> 5) & 0x1Fu) << 3,
                        b = ((c >> 10) & 0x1Fu) << 3;
    return 0xFF000000u | ((r | (r >> 5)) << 16) | ((g | (g >> 5)) << 8) | (b | (b >> 5));
}

bool archive(const std::uint8_t* rom, std::uint32_t size, std::uint32_t a,
             std::vector<std::uint8_t>* out) {
    const int n = a7_count(rom, size, a);
    if (n <= 0) return false;
    out->clear();
    for (int i = 0; i < n; ++i) {
        std::vector<std::uint8_t> e;
        if (!a7_entry(rom, size, a, i, &e)) return false;
        out->insert(out->end(), e.begin(), e.end());
    }
    return true;
}

// The next string at or after `*pos` that starts with prefix (p0, 0x00):
// its codes up to 0x8D. A 0x81 NN escape (a pre-rendered name) is kept as
// `strip`. Advances `*pos` past the string's 0xFF.
bool next_string(const std::uint8_t* rom, std::uint32_t size, std::uint32_t* pos,
                 std::uint8_t p0, Text* out) {
    std::uint32_t o = *pos - kRomBase;
    const std::uint32_t end = std::min<std::uint32_t>(size, o + 0x800u);
    while (o + 1 < end && !(rom[o] == p0 && rom[o + 1] == 0x00)) ++o;
    if (o + 1 >= end) return false;
    o += 2;
    out->codes.clear();
    out->strip = -1;
    while (o < end && rom[o] != 0x8Du) {
        if (rom[o] == 0x81u && o + 1 < end) {
            out->strip = rom[o + 1];
            o += 2;
            continue;
        }
        out->codes.push_back(rom[o++]);
    }
    while (o < end && rom[o] != 0xFFu) ++o;
    *pos = kRomBase + o + 1;
    return true;
}

// The menu's art and the game options' texts read from `rom` into `a`.
// False, with what was missing in *why, if they are not where they are read.
bool read_art(Art& a, const std::uint8_t* rom, std::uint32_t size, const char** why) {
    a.rom = rom;
    a.rom_size = size;
    if (!archive(rom, size, kBaseArchive, &a.bg) || a.bg.size() < 0xDAu * 32u) return *why = "the windows' tiles", false;
    if (!archive(rom, size, kOptionTab, &a.tab) || a.tab.size() < 4u * 32u) return *why = "the OPTION tab", false;
    if (!archive(rom, size, kRosterIconArchive, &a.roster_icons) ||
        a.roster_icons.size() < (kRosterIconTile + 12u) * 32u) return *why = "the roster icons", false;
    if (!archive(rom, size, kIconArchive, &a.icons) ||
        a.icons.size() < (kTrainingIcon + 1u) * 128u) return *why = "the bar's icons", false;
    for (std::uint32_t addr : {kHandTiles + 64u, kArrowTile + 32u, font::glyphs(rom, size) + 0x8Au * 64u})
        if (addr - kRomBase > size) return *why = "a short ROM", false;
    for (int b = 0; b < 16; ++b)
        for (int i = 0; i < 16; ++i) {
            const std::uint32_t o = kBgPalette - kRomBase + (b * 16 + i) * 2u;
            a.bg_pal[b][i] = bgr555(static_cast<std::uint16_t>(rom[o] | (rom[o + 1] << 8)));
        }
    for (int i = 0; i < 16; ++i) {
        const std::uint32_t o = kObjPalette - kRomBase + i * 2u;
        a.obj_pal[i] = bgr555(static_cast<std::uint16_t>(rom[o] | (rom[o + 1] << 8)));
    }
    for (int b = 0; b < 16; ++b)
        for (int i = 0; i < 16; ++i) {
            const std::uint32_t o = kObjPalette - kRomBase + (b * 16 + i) * 2u;
            a.obj_pals[b][i] = bgr555(static_cast<std::uint16_t>(rom[o] | (rom[o + 1] << 8)));
        }
    if (kIconBanks - kRomBase + sizeof a.icon_banks <= size) {
        std::memcpy(a.icon_banks, rom + (kIconBanks - kRomBase), sizeof a.icon_banks);
    }
    std::uint32_t np = kNames, hp = kHelps;
    unsigned entry = 0;   // Japan: the text's place in the two banks
    // One text and its HELP: the next strings of the USA ROM's two lists, or
    // the next entry of the Japanese ROM's two banks.
    const auto next_pair = [&](Text* name, Text* help) {
        if (kRegion == Region::Japan) {
            name->strip = help->strip = -1;
            const bool ok = jtext::entry(rom, size, kNamesBank, entry, &name->codes) &&
                            jtext::entry(rom, size, kHelpsBank, entry, &help->codes);
            ++entry;
            return ok;
        }
        return next_string(rom, size, &np, 0x11u, name) && next_string(rom, size, &hp, 0x21u, help);
    };
    for (int k = 0; k < kGameOptions; ++k) {
        GameOption& g = a.opts[k];
        const int count = rom[kOptionDefs - kRomBase + k * 8u + 1u];
        if (count < 1 || count > 8) return *why = "the game options' table", false;
        if (!next_pair(&g.name, &g.help)) return *why = "the game options' names or help", false;
        g.values.resize(count);
        g.value_help.resize(count);
        for (int v = 0; v < count; ++v)
            if (!next_pair(&g.values[v], &g.value_help[v])) return *why = "the game options' values or their help", false;
    }
    a.ok = true;
    // The busy box's dots: none drawn without them, nothing else needs them.
    if (!archive(rom, size, kBusyArchive, &a.busy) || a.busy.size() < (kBusyDot + 3u) * 32u) a.busy.clear();
    if (std::getenv("KOL_MENU_DUMP_TEXT")) {
        auto ascii = [](const Text& t) {
            std::string s;
            for (Code c : t.codes) {
                if (kRegion == Region::Japan) { char b[8]; std::snprintf(b, sizeof b, "<%X>", c); s += b; }
                else if (c < 26) s += static_cast<char>('A' + c);
                else if (c < 52) s += static_cast<char>('a' + c - 26);
                else if (c >= 0x34 && c <= 0x3D) s += static_cast<char>('0' + c - 0x34);
                else if (c == kSpace) s += ' ';
                else if (c == kNewline) s += '|';
                else { char b[8]; std::snprintf(b, sizeof b, "<%02X>", c); s += b; }
            }
            if (t.strip >= 0) { char b[16]; std::snprintf(b, sizeof b, "<strip %02X>", t.strip); s += b; }
            return s;
        };
        for (const GameOption& g : a.opts) {
            std::fprintf(stderr, "menu: %s = ", ascii(g.name).c_str());
            for (const Text& v : g.values) std::fprintf(stderr, "[%s] ", ascii(v).c_str());
            std::fprintf(stderr, "\n      help: %s\n", ascii(g.help).c_str());
            for (const Text& v : g.value_help) std::fprintf(stderr, "      value help: %s\n", ascii(v).c_str());
        }
    }
    return true;
}

// The menu's art (2026-11-24, an Odin 2 Portal playing a Spanish translation
// mod: R3 and BACK held the game and no menu came, "art NOT READY"): read
// from the game as it runs, and where a mod moved what the menu reads (a
// translation's texts), from the original ROM beside the save instead (the
// game options' names then the cartridge's English ones). The menu does not
// open without it (menu_toggle).
const Art& art() {
    static Art a;
    static bool tried = false;
    if (tried) return a;
    std::uint32_t size = 0;
    const std::uint8_t* rom = unit_data_rom(&size);
    if (!rom) return a;
    tried = true;
    const char* why = "";
    if (read_art(a, rom, size, &why)) return a;
    std::fprintf(stderr, "menu: the cartridge's art is not where the menu reads it (%s)%s\n", why,
                 rom_patch_name() ? ": the mod moved it" : "");
    static std::vector<std::uint8_t> original;
    // (This game's own folder: one package plays more than one cartridge,
    // each ROM in its game's folder, kol_region.h.)
    const std::string dir = game_dir();
    if (dir.empty()) return a;
    std::ifstream in(dir + "/totkol.gba", std::ios::binary);
    if (in) original.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    Art b;
    const char* why2 = "";
    if (original.empty() ||
        !read_art(b, original.data(), static_cast<std::uint32_t>(original.size()), &why2)) {
        std::fprintf(stderr, "menu: nor in the original ROM (%s)\n", original.empty() ? "not read" : why2);
        return a;
    }
    a = std::move(b);
    std::fprintf(stderr, "menu: the art and the game options' texts from the original ROM\n");
    return a;
}

// The printable ASCII the cartridge's font has no glyph for, drawn from a plain
// one-pixel font of our own so a typed name, or a server's message, shows what
// it holds (2026-11-20, the login form: "show them in another font, even if it
// looks weird"; they were blanks before). Codes kStandIn + index: past every
// code the game's texts use (the menu's ROM texts stop at 0x8E). 16 rows as the
// font's glyphs, the capitals' rows 4-13; '#' is ink (palette index 1).
struct StandIn {
    char ch;
    std::uint8_t advance;
    const char* rows[16];
};
using font::kStandIn;
const StandIn kStandIns[] = {
    {'#', 6, {"", "", "", "", "", ".#.#.", ".#.#.", "#####", ".#.#.", ".#.#.", "#####", ".#.#.", ".#.#.", "", "", ""}},
    {'$', 6, {"", "", "", "..#..", ".####", "#.#..", "#.#..", "#.#..", ".###.", "..#.#", "..#.#", "..#.#", "####.",
              "..#..", "", ""}},
    {';', 3, {"", "", "", "", "", "", ".#", "", "", "", "", ".#", ".#", "#.", "", ""}},
    {'@', 6, {"", "", "", "", "", ".###.", "#...#", "#.###", "#.#.#", "#.#.#", "#.##.", "#....", ".####", "", "", ""}},
    {'\\', 6, {"", "", "", "#....", "#....", ".#...", ".#...", "..#..", "..#..", "..#..", "...#.", "...#.", "....#",
               "....#", "", ""}},
    {'^', 6, {"", "", "", "", "..#..", ".#.#.", "#...#", "", "", "", "", "", "", "", "", ""}},
    {'`', 3, {"", "", "", "#.", ".#", "", "", "", "", "", "", "", "", "", "", ""}},
    {'{', 5, {"", "", "..##", ".#..", ".#..", ".#..", ".#..", ".#..", "#...", ".#..", ".#..", ".#..", ".#..", ".#..",
              "..##", ""}},
    {'|', 3, {"", "", ".#", ".#", ".#", ".#", ".#", ".#", ".#", ".#", ".#", ".#", ".#", ".#", ".#", ""}},
    {'}', 5, {"", "", "##..", "..#.", "..#.", "..#.", "..#.", "..#.", "...#", "..#.", "..#.", "..#.", "..#.", "..#.",
              "##..", ""}},
    {'~', 6, {"", "", "", "", "", "", "", ".##.#", "#.##.", "", "", "", "", "", "", ""}},
    // What the USA font has and the Japanese one lacks (2026-11-25); the USA
    // build never reaches these, its font answers first.
    {'>', 6, {"", "", "", "", "", "#....", ".#...", "..#..", "...#.", "..#..", ".#...", "#....", "", "", "", ""}},
    {'<', 6, {"", "", "", "", "", "...#.", "..#..", ".#...", "#....", ".#...", "..#..", "...#.", "", "", "", ""}},
    {'&', 7, {"", "", "", "", ".##...", "#..#..", "#..#..", ".##...", "#.#.#.", "#..#..", "#..#..", ".##.#.", "", "",
              "", ""}},
    {'\'', 3, {"", "", "", ".#", ".#", "#.", "", "", "", "", "", "", "", "", "", ""}},
    {'*', 6, {"", "", "", "", "", "", "#.#.#", ".###.", "#####", ".###.", "#.#.#", "", "", "", "", ""}},
    {'"', 5, {"", "", "", "#.#.", "#.#.", "#.#.", "", "", "", "", "", "", "", "", "", ""}},
};
constexpr int kStandIns_n = static_cast<int>(sizeof kStandIns / sizeof kStandIns[0]);
bool is_stand_in(Code c) { return c >= kStandIn && c < kStandIn + kStandIns_n; }

// Plain ASCII in the game's character codes (the font's glyph order); what the
// font lacks in stand-in codes (kStandIns), anything else a space.
Text encode(const char* s) {
    Text t;
    for (; *s; ++s) {
        const char ch = *s;
        Code c = ch == '\n' ? kNewline : font::ascii(ch);
        if (c == font::kNone) {
            c = font::kAsciiSpace;
            for (int k = 0; k < kStandIns_n; ++k)
                if (kStandIns[k].ch == ch) c = static_cast<Code>(kStandIn + k);
        }
        t.codes.push_back(c);
    }
    return t;
}

// ── Drawing ──────────────────────────────────────────────────────────────
class Canvas {
public:
    Canvas(const Art& a, std::uint32_t* px, int w, int h) : a_(a), px_(px), w_(w), h_(h) {}
    void set_clip(int y0, int y1) { cy0_ = y0; cy1_ = y1; }
    void clear_clip() { cy0_ = 0; cy1_ = h_; }

    void tile4(int x0, int y0, const std::uint8_t* src, const std::uint32_t* pal,
               bool hflip = false, bool vflip = false) {
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x) {
                const int sx = hflip ? 7 - x : x, sy = vflip ? 7 - y : y;
                const std::uint8_t b = src[sy * 4 + sx / 2];
                const int i = (sx & 1) ? (b >> 4) : (b & 0xF);
                put(x0 + x, y0 + y, i, pal);
            }
    }
    void bg(int col, int row, int t, int bank) {
        tile4(col * 8, row * 8, &a_.bg[static_cast<std::size_t>(t) * 32u], a_.bg_pal[bank]);
    }
    // A window as the game draws it: frame 0x11-0x18 around the weave.
    void window(int c0, int r0, int c1, int r1) {
        for (int r = r0; r <= r1; ++r)
            for (int c = c0; c <= c1; ++c) {
                int t;
                if (r == r0) t = c == c0 ? 0x11 : c == c1 ? 0x12 : 0x15;
                else if (r == r1) t = c == c0 ? 0x13 : c == c1 ? 0x14 : 0x16;
                else if (c == c0) t = 0x17;
                else if (c == c1) t = 0x18;
                else t = 0x05 + ((c - c0 - 1) + 2 * ((r - r0 - 1) & 1)) % 4;
                bg(c, r, t, kFrameBank);
            }
    }
    void option_tab(int col, int row) {
        for (int k = 0; k < 4; ++k)
            tile4((col + k) * 8, row * 8, &a_.tab[static_cast<std::size_t>(k) * 32u],
                  a_.bg_pal[kTabBank]);
    }
    void help_tab(int col, int row) {
        for (int k = 0; k < 4; ++k) bg(col + k, row, 0xD6 + k, kFrameBank);
    }
    void hand(int x, int y) {
        const std::uint8_t* h = a_.rom + (kHandTiles - kRomBase);
        tile4(x, y, h, a_.obj_pal);
        tile4(x + 8, y, h + 32, a_.obj_pal);
    }
    void arrow(int x, int y, bool down) {
        tile4(x, y, a_.rom + (kArrowTile - kRomBase), a_.obj_pal, false, down);
    }
    // Icon k of the R bar as the menu draws it (0x08127F7C): a bank a tile,
    // a nibble each in the table before the archive (Save is bank 1, its
    // arrow red; Load bank 0). Training alone is two 8x16 sprites (template
    // 0x0861351C): its tiles in column order, the left column bank 0 and the
    // right bank 1, which is its blue and red. `dim`: greyed, each colour its
    // brightness x 0.6 (the ROM's OBJ banks 12-15 are not the menu's dimmed
    // copies: those are halved at run time; read from ROM they drew Save red
    // and Load yellow).
    // The busy box's icon, step `step` of six, its top left at (x, y): the
    // confirmation arrow's three dots, 8 apart, and its ball rolling over
    // them as the game rolls it toward the target: the first dot swells into
    // the ball, the ball goes along, a medium dot left behind it, then the
    // small dots alone. In the player's blue (OBJ bank 0; the enemy's is bank
    // 1, red). 24 x 8.
    void busy(int x, int y, int step) {
        if (a_.busy.empty()) return;
        static constexpr int kSteps[6][3] = {   // 0 small, 1 medium, 2 the ball
            {1, 0, 0}, {2, 0, 0}, {1, 2, 0}, {0, 1, 2}, {0, 0, 1}, {0, 0, 0}};
        for (int k = 0; k < 3; ++k)
            tile4(x + 8 * k, y, &a_.busy[static_cast<std::size_t>(kBusyDot + kSteps[step % 6][k]) * 32u],
                  a_.obj_pals[0]);
    }
    // Icon k (Item, Spell, Class) of the Organize grid's R menu, in OBJ
    // bank 0 (greyed as icon() greys).
    void roster_icon(int k, int x, int y, bool dim = false) {
        const std::uint8_t* t = &a_.roster_icons[static_cast<std::size_t>(kRosterIconTile + 4 * k) * 32u];
        std::uint32_t grey[16];
        for (int i = 0; i < 16; ++i) {
            const std::uint32_t v = a_.obj_pals[0][i];
            const unsigned l = static_cast<unsigned>(std::lround(
                0.6f * (0.299f * ((v >> 16) & 0xFF) + 0.587f * ((v >> 8) & 0xFF) + 0.114f * (v & 0xFF))));
            grey[i] = (v & 0xFF000000u) | (l << 16) | (l << 8) | l;
        }
        for (int q = 0; q < 4; ++q)
            tile4(x + (q & 1) * 8, y + (q >> 1) * 8, t + q * 32, dim ? grey : a_.obj_pals[0]);
    }
    void icon(int k, int x, int y, bool dim = false) {
        const std::uint8_t* t = &a_.icons[static_cast<std::size_t>(k) * 128u];
        const bool columns = k == kTrainingIcon;
        for (int q = 0; q < 4; ++q) {
            const int tile = k * 4 + q;
            const std::uint8_t b = tile / 2 < static_cast<int>(sizeof a_.icon_banks) ? a_.icon_banks[tile / 2] : 0;
            const int bank = (tile & 1) ? (b >> 4) : (b & 0xF);
            std::uint32_t grey[16];
            if (dim)
                for (int i = 0; i < 16; ++i) {
                    const std::uint32_t v = a_.obj_pals[bank][i];
                    const unsigned l = static_cast<unsigned>(std::lround(
                        0.6f * (0.299f * ((v >> 16) & 0xFF) + 0.587f * ((v >> 8) & 0xFF) +
                                0.114f * (v & 0xFF))));
                    grey[i] = (v & 0xFF000000u) | (l << 16) | (l << 8) | l;
                }
            const int col = columns ? q >> 1 : q & 1, row = columns ? q & 1 : q >> 1;
            tile4(x + col * 8, y + row * 8, t + q * 32, dim ? grey : a_.obj_pals[bank]);
        }
    }
    int advance(Code c) const {
        if (is_stand_in(c)) return kStandIns[c - kStandIn].advance;
        return font::advance(a_.rom, a_.rom_size, c);
    }
    int width(const Text& t) const {
        if (t.strip >= 0) {
            std::uint32_t addr = 0;
            return name_strip_raw(t.strip, &addr) * 8;
        }
        int w = 0;
        for (Code c : t.codes) {
            if (c == kNewline) break;
            w += advance(c);
        }
        return w;
    }
    // Text drawn greyed (a row that does nothing now: Window Size in full
    // screen): each colour's brightness taken 55% of the way to white. The
    // text is dark on the light window, so darkening it as icon() greys
    // changed nothing to see.
    bool dim_text = false;
    const std::uint32_t* text_pal() {
        if (!dim_text) return a_.bg_pal[kFrameBank];
        for (int i = 0; i < 16; ++i) {
            const std::uint32_t v = a_.bg_pal[kFrameBank][i];
            const float y = 0.299f * ((v >> 16) & 0xFF) + 0.587f * ((v >> 8) & 0xFF) + 0.114f * (v & 0xFF);
            const unsigned l = static_cast<unsigned>(std::lround(y + (255.0f - y) * 0.55f));
            text_grey_[i] = (v & 0xFF000000u) | (l << 16) | (l << 8) | l;
        }
        return text_grey_;
    }
    std::uint32_t text_grey_[16] = {};
    void glyph(std::uint32_t addr, int x0, int y0) {
        if (addr - kRomBase + 64u > a_.rom_size) return;
        const std::uint8_t* g = a_.rom + (addr - kRomBase);
        const std::uint32_t* pal = text_pal();
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 8; ++x) {
                const std::uint8_t b = g[y * 4 + x / 2];
                put(x0 + x, y0 + y, (x & 1) ? (b >> 4) : (b & 0xF), pal);
            }
    }
    // One line of text (up to a newline); returns the width.
    int text(const Text& t, int x, int y) {
        if (t.strip >= 0) {
            std::uint32_t addr = 0;
            const int cells = name_strip_raw(t.strip, &addr);
            for (int c = 0; c < cells; ++c) glyph(addr + c * 64u, x + c * 8, y);
            return cells * 8;
        }
        const int x0 = x;
        for (Code c : t.codes) {
            if (c == kNewline) break;
            if (is_stand_in(c)) stand_in(kStandIns[c - kStandIn], x, y);
            else if (font::is_glyph(c)) glyph(font::glyphs(a_.rom, a_.rom_size) + c * 64u, x - font::left(a_.rom, a_.rom_size, c), y);
            x += advance(c);
        }
        return x - x0;
    }
    void stand_in(const StandIn& s, int x0, int y0) {
        for (int y = 0; y < 16; ++y)
            for (int x = 0; s.rows[y][x]; ++x)
                if (s.rows[y][x] == '#') put(x0 + x, y0 + y, 1, text_pal());
    }
    std::uint32_t* px() { return px_; }
    // ARGB pixels as they are (a picture), clipped as the rest.
    void blit(int x0, int y0, const std::uint32_t* src, int w, int h) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) dot(x0 + x, y0 + y, src[y * w + x]);
    }
    // A filled rectangle.
    void fill(int x0, int y0, int w, int h, std::uint32_t argb) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) dot(x0 + x, y0 + y, argb);
    }
    // A rectangle's outline, `t` pixels thick.
    void frame(int x0, int y0, int w, int h, int t, std::uint32_t argb) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (x < t || y < t || x >= w - t || y >= h - t) dot(x0 + x, y0 + y, argb);
    }

private:
    void dot(int x, int y, std::uint32_t argb) {
        if (x < 0 || x >= w_ || y < cy0_ || y >= cy1_ || y >= h_) return;
        px_[y * w_ + x] = argb;
    }
    void put(int x, int y, int i, const std::uint32_t* pal) {
        if (!i || x < 0 || x >= w_ || y < cy0_ || y >= cy1_ || y >= h_) return;
        px_[y * w_ + x] = pal[i];
    }
    const Art& a_;
    std::uint32_t* px_;
    int w_, h_;
    int cy0_ = 0, cy1_ = 1 << 30;
};

// ── The rows ─────────────────────────────────────────────────────────────
enum class Kind : std::uint8_t { Game, Heading, Setting, View, Blur, Occlusion, Shadows, Sound, Music,
                                 Effects, Map, Page, Back, Preset, Rumble,
                                 FastForward, FastForwardSpeed,   // Gameplay: R2's way, and the speed
                                 Cheevo,     // the Achievements page's rows (page 8)
                                 Mod,        // a mod (a ROM patch): the platform's dialog
                                 UnlinkRom,     // Debug: back to the setup screen
                                 GameChoice,    // Technical: the cartridge played; the other on the setup screen
                                 Licenses,      // the third-party notices (the platform shows them)
                                 Logs,          // the session's log and the last crash's (kol_crash)
                                 Sync,          // Android: the saves and logs copied to a folder (SyncFolder.java)
                                 Quit,          // a desktop: ends the game, after a question
                                 DisplayMode,   // a desktop: window or full screen (kol_desktop.h)
                                 WindowSize,    // a desktop: the window's size
                                 Ratio,         // the picture's shape (kol_settings ratio_choice_*)
                                 VsMode,        // VS Mode's other player (kol_settings vs_mode_choice_*)
                                 Bios,          // the GBA BIOS or the built-in one, from the next start
                                 Scaling,       // how the picture fills the window or screen (kol_settings)
                                 BottomScaling,     // Android: the same for a second screen
                                 ShaderItem,        // the Shader page's lines (page 13, kol_shaders.h)
                                 ShaderImport,      // Android: a folder of shaders copied in
                                 ShaderOpenFolder,    // a desktop: the shaders folder opened
                                 ShaderDownload,      // libretro's GLSL pack downloaded (kol_shaders.h)
                                 ShaderParam,         // the Parameters page's (14) values
                                 ShaderParamReset };  // ... all back to the preset's own
struct Row {
    Kind kind;
    int id;               // game option index, or the Setting
    const char* name;     // ours, in ASCII
    const char* help;
};

// The main page (2026-11-21, asked: the game's options on a page of their
// own, every enhancement on another; Save States and Achievements stay here).
// Quit Game stays here too: it is how a computer with only a controller (the
// Deck in Desktop Mode) leaves the game, and Debug is a dev build's.
const Row kMain[] = {
#if defined(__3DS__)
    // The New 3DS (kol3ds, 2026-11-27): only what it has. X opens the menu;
    // the 3DS's own switches are on Display and Graphics. Save States since
    // 2026-11-30 (kol3ds takes the state requests between frames), and
    // Achievements (kol3ds's cheevos3ds: HTTP and the system's keyboard).
    {Kind::Page, 10, "Game Options", "The game's own options: cursor,\nmessages, navigation, sound."},
    {Kind::Page, 11, "Enhancements", "The 3D battlefield, its light,\nthe picture's scaling, cheats."},
    {Kind::Page, 7, "Save States", "Every numbered state:\ntap one to load it."},
    {Kind::Page, 8, "Achievements", "RetroAchievements: log in and\nsee what you have unlocked."},
#else
    {Kind::Page, 10, "Game Options", "The game's own options: cursor,\nmessages, navigation, sound."},
    {Kind::Page, 11, "Enhancements", "Presets, display, graphics,\nsound, gameplay, cheats, mods."},
    {Kind::Page, 7, "Save States", "Every numbered state:\ntap one to load it."},
    {Kind::Page, 8, "Achievements", "RetroAchievements: log in and\nsee what you have unlocked."},
#if !defined(__ANDROID__)
    // A computer with a controller has no gesture that closes the game (the
    // Steam Deck in Desktop Mode); Android has its own.
    {Kind::Quit, 0, "Quit Game", "Close the game. Save first:\nunsaved progress is lost."},
#endif
#if KOL_DEV_TOOLS
    {Kind::Page, 1, "Debug", "Tools for testing."},   // (a public build has no Debug page: kol_dev.h)
#endif
#endif
};
// Page 10, Game Options: the cartridge's twelve, with its names and HELP.
const Row kGameOptionsPage[] = {
    {Kind::Back, 0, "Back", "Return to the options."},
    {Kind::Game, 0, nullptr, nullptr}, {Kind::Game, 1, nullptr, nullptr},
    {Kind::Game, 2, nullptr, nullptr}, {Kind::Game, 3, nullptr, nullptr},
    {Kind::Game, 4, nullptr, nullptr}, {Kind::Game, 5, nullptr, nullptr},
    {Kind::Game, 6, nullptr, nullptr}, {Kind::Game, 7, nullptr, nullptr},
    {Kind::Game, 8, nullptr, nullptr}, {Kind::Game, 9, nullptr, nullptr},
    {Kind::Game, 10, nullptr, nullptr}, {Kind::Game, 11, nullptr, nullptr},
};
// Page 11, Enhancements: ours, the mod, and the Technical page.
const Row kEnhancements[] = {
    {Kind::Back, 0, "Back", "Return to the options."},
#if defined(__3DS__)
    {Kind::Page, 9, "Display", "How the picture fills the\ntop screen."},
    {Kind::Page, 4, "Graphics", "The battlefield in 3D,\nand its light."},
    {Kind::Page, 5, "Gameplay", "Fast forward and\nquicker battles."},
    {Kind::Page, 6, "Cheats", "Shortcuts past the\ngame's rules."},
#else
    {Kind::Preset, 0, "Preset", "Sets the other options at once:\nEnhanced, or the game as it was."},
#if defined(__ANDROID__)
    {Kind::Page, 9, "Display", "The picture's shape, to\nsuit this screen."},
#else
    {Kind::Page, 9, "Display", "A window or full screen, the\npicture's shape, the size."},
#endif
    {Kind::Page, 4, "Graphics", "View size and each graphics\neffect, on or off."},
    {Kind::Page, 2, "Audio", "Sound quality, volumes\nand effects."},
    {Kind::Page, 16, "Controls", "Buttons, the stick, the mouse\nand rumble."},
    {Kind::Page, 5, "Gameplay", "Fast forward and\nquicker battles."},
    {Kind::Page, 6, "Cheats", "Shortcuts past the\ngame's rules."},
    {Kind::Mod, 0, "Mod", "Load a mod file made\nfor this game."},
    {Kind::Page, 12, "Technical", "The BIOS the game runs on,\nand the licenses."},
#endif
};
// Page 12, Technical (2026-11-23, asked: the BIOS chosen from the menu, a
// restart allowed, beside the licenses).
const Row kTechnical[] = {
    {Kind::Back, 0, "Back", "Return to the options."},
    {Kind::Bios, 0, "BIOS", "The GBA BIOS, or the built-in\none. Takes effect on restart."},
    {Kind::GameChoice, 0, "Game", "The version played: USA or\nJapan, each with its own saves."},
#if defined(__ANDROID__)
    // Replaced Logs > Save (2026-11-24, asked): the logs go there too.
    {Kind::Sync, 0, "Sync Folder", "The save, states and logs\ncopied to a folder you choose."},
#else
    {Kind::Logs, 0, "Logs", "The game's logs: send them with\na bug report or after a crash."},
#endif
    // Last (asked 2026-11-24).
    {Kind::Licenses, 0, "Licenses", "The licenses of the software\nthis app is built with."},
};
// Page 9, Display: the picture's shape (2026-11-21, both platforms; it picks
// the sizes Graphics > View Size offers) and a desktop's window, which is not
// the game's view: the picture is fitted into the window, whatever its size.
// Ratio comes before Window Size, whose sizes follow it.
const Row kDisplay[] = {
    {Kind::Back, 0, "Back", "Return to the options."},
#if defined(__3DS__)
    // The top screen: Integer 1:1, Smooth 1.5x filtered, Stretch 1.5x sharp.
    {Kind::Scaling, 0, "Scaling", nullptr},
#else
#if !defined(__ANDROID__)
    {Kind::DisplayMode, 0, "Display", "A window, or the whole screen.\nAlt+Enter switches too."},
#endif
    {Kind::Ratio, 0, "Ratio", "The picture's shape. View Size\noffers sizes of this shape."},
#if !defined(__ANDROID__)
    {Kind::WindowSize, 0, "Window Size", "The window's size, in Window\nmode. 2x, 3x: the view's multiples."},
#endif
    {Kind::Scaling, 0, "Scaling", nullptr},   // help by value (scaling_choice_help)
#if defined(__ANDROID__)
    {Kind::BottomScaling, 0, "Bottom Screen", nullptr},   // the same, for a second screen
#else
    // Desktop only (2026-12-03, asked: tearing reported on Windows). Android's
    // presents already wait for the display.
    {Kind::Setting, static_cast<int>(Setting::VSync), "V-Sync",
     "Each picture waits for the\nscreen's refresh: no tearing."},
#endif
    {Kind::Page, 13, "Shader", "RetroArch GLSL presets (.glslp)\nover the picture."},
#if defined(__ANDROID__)
    // A second screen's own preset (2026-11-24, asked): page 13 for it.
    {Kind::Page, 15, "Bottom Shader", "RetroArch GLSL presets (.glslp)\nover the second screen."},
#endif
#endif
};
const Row kGraphics[] = {
    {Kind::Back, 0, "Back", "Return to the options."},
#if defined(__3DS__)
    // The 3DS's own renderer: Perspective is its 3D battlefield (the slider
    // sets the depth), Shadows its baked light (sun, shade, occlusion).
    {Kind::Setting, static_cast<int>(Setting::Perspective), "3D Battlefield",
     "The battle map in 3D, deep\nwith the 3D slider."},
    {Kind::Shadows, 0, "Light", "The sun's shadows and the\nshade of walls and corners."},
#else
    {Kind::View, 0, "View Size", "Size of the battlefield view.\nWider shows more of the map."},
    {Kind::Setting, static_cast<int>(Setting::Perspective), "Perspective",
     "The battlefield shrinks with\ndistance, like a real camera."},
    {Kind::Setting, static_cast<int>(Setting::TopView), "Top View",
#if defined(__ANDROID__)
     "Battles from straight above.\nR3 too. Needs Perspective."},
#else
     "Battles from straight above.\nR3 or T. Needs Perspective."},
#endif
    {Kind::Blur, 0, "Depth of Field", "Blurs terrain far from the\ncursor, this strongly."},
    {Kind::Occlusion, 0, "Ambient Occl.", "Shades ground near higher\nground. Not at Original size."},
    {Kind::Shadows, 0, "Shadows", "Higher ground casts shadows,\nsun at the top right."},
    {Kind::Setting, static_cast<int>(Setting::Torchlight), "Torchlight",
     "Torches cast a warm, flickering\nlight. Not at Original size."},
    {Kind::Setting, static_cast<int>(Setting::BumpMap), "Bump Mapping",
     "Wet floors glint in the lamps'\nlight. Needs Torchlight."},
    {Kind::Setting, static_cast<int>(Setting::Water), "Water",
     "Water ripples and reflects the\nshore. Not at Original size."},
    {Kind::Setting, static_cast<int>(Setting::SpecialEffects), "Special Effects",
     "Fire and smoke drawn anew.\nNeeds Lifted Props. Experimental."},
    {Kind::Setting, static_cast<int>(Setting::UnitShadows), "Unit Shadows",
     "Units cast shadows and sit in\nshade, with Shadows or AO on."},
    {Kind::Setting, static_cast<int>(Setting::LiftProps), "Lifted Props",
     "Trees and statues stand off\nthe ground. Heavy to run."},
    {Kind::Setting, static_cast<int>(Setting::LiftWalls), "Lifted Walls",
     "Pillar and wall edges show the\nwall behind. Heavy to run."},
    {Kind::Setting, static_cast<int>(Setting::PlantSway), "Plant Sway",
     "Trees and bushes move with the\nwind. Needs Lifted Props."},
    {Kind::Setting, static_cast<int>(Setting::Highlight), "Clear Move Range",
     "Movement range tiles are\nsee-through."},
    {Kind::Setting, static_cast<int>(Setting::WeatherRepeat), "Wide Weather",
     "Rain and snow fall across\nthe whole widened view."},
    {Kind::Setting, static_cast<int>(Setting::OwnRain), "New Rain",
     "Rain falls in the world and\nsplashes where it lands."},
    {Kind::Setting, static_cast<int>(Setting::WetRain), "Wet Rain",
     "Puddles grow as it rains and\ndry after; walls drip."},
    {Kind::Setting, static_cast<int>(Setting::OwnSnow), "New Snow",
     "Snow falls in the world and\nmelts where it lands."},
    {Kind::Setting, static_cast<int>(Setting::SmoothBoxes), "Smooth Boxes",
     "Dialog boxes open and close a\nlittle every frame."},
    {Kind::Setting, static_cast<int>(Setting::SmoothSky), "Smooth Sky",
     "The sky's colours blend\nwithout bands."},
    {Kind::Setting, static_cast<int>(Setting::SmoothPacing), "Smooth Pacing",
     "Frames at the screen's 60 Hz;\nthe game runs 0.5% faster."},
#endif
};
const Row kGameplay[] = {
    {Kind::Back, 0, "Back", "Return to the options."},
#if defined(__3DS__)
    // The New 3DS: the speed-ups (asked 2026-11-27). No fast forward: the
    // game alone takes ~14 of a battle frame's 16.7 ms there, ~1.2x at most.
    // Fast Actions and Quick Enemy Turns start off on it (kol3ds options3ds):
    // the work they fold into a frame takes about as long on the 3DS, so the
    // game's paced waits became frozen frames.
    {Kind::Setting, static_cast<int>(Setting::FastLoading), "Fast Loading",
     "Screens load quicker than\nthe cartridge did."},
    {Kind::Setting, static_cast<int>(Setting::FastActions), "Fast Actions",
     "No pause before each\nbattle action."},
    {Kind::Setting, static_cast<int>(Setting::FastWalk), "Fast Walking",
     "Units walk twice as fast,\nevery side."},
    {Kind::Setting, static_cast<int>(Setting::QuickEnemy), "Quick Enemy Turns",
     "The enemy decides its move\nat once."},
    // Fast Attacks and Fast Spells, the 3DS's own (kol3ds options3ds.cpp):
    // KoL's run two game frames to a shown one through gbarecomp's host loop,
    // which the 3DS neither uses nor has the CPU for; there the actors'
    // animations run twice a frame instead: a strike 300 -> 235 frames, a
    // spell 8-16% shorter, at no cost (2026-11-27).
    {Kind::Setting, static_cast<int>(Setting::FastAttack), "Fast Attacks",
     "Attack animations play twice\nas fast; a strike 1/5 shorter."},
    {Kind::Setting, static_cast<int>(Setting::FastSpells), "Fast Spells",
     "Spells' animations play twice\nas fast; a spell 1/10 shorter."},
#else
    {Kind::FastForward, 0, "Fast Forward", "R2 (2 on a keyboard): held,\nor a press turns it on or off."},
    {Kind::FastForwardSpeed, 0, "Fast Forward Speed", "How fast the game runs while\nfast forward is on."},
    {Kind::Setting, static_cast<int>(Setting::FastLoading), "Fast Loading",
     "Screens load quicker than\nthe cartridge did."},
    {Kind::Setting, static_cast<int>(Setting::FastActions), "Fast Actions",
     "No pause before each\nbattle action."},
    {Kind::Setting, static_cast<int>(Setting::FastWalk), "Fast Walking",
     "Units walk twice as fast,\nevery side."},
    {Kind::Setting, static_cast<int>(Setting::QuickEnemy), "Quick Enemy Turns",
     "The enemy decides its move\nat once."},
    {Kind::Setting, static_cast<int>(Setting::FastAttack), "Fast Attacks",
     "A strike plays twice as\nfast, every side."},
    {Kind::Setting, static_cast<int>(Setting::FastSpells), "Fast Spells",
     "A spell or an item's use\nplays twice as fast."},
    {Kind::VsMode, 0, "VS Mode", "VS's other player: the computer, or\none on this network (Exchange too)."},
#endif
};
#if !defined(__3DS__)
// Page 16, Controls (2026-12-11, asked: Gameplay's first four on a page of
// their own).
const Row kControls[] = {
    {Kind::Back, 0, "Back", "Return to the options."},
    {Kind::Setting, static_cast<int>(Setting::SwapFace), "Swap Face Buttons",
     "A and B trade places,\nand X and Y."},
    {Kind::Setting, static_cast<int>(Setting::AnalogCursor), "Analog Cursor",
     "The left stick moves the hand\nfreely; it settles on a tile."},
#if !defined(__ANDROID__)
    // Desktop only, for now. kol_mouse.
    {Kind::Setting, static_cast<int>(Setting::MouseControl), "Mouse Control",
     "Cursor and menus follow the\nmouse; clicks are A and B."},
#endif
    {Kind::Rumble, 0, "Rumble", "The handheld shakes with the\ngame's thunder, this strongly."},
};
#endif
const Row kCheats[] = {
    {Kind::Back, 0, "Back", "Return to the options."},
#if defined(__3DS__)
    {Kind::Setting, static_cast<int>(Setting::DebugNoEncounters), "No Random Battles",
     "No random battles when\ntravelling on the world map."},
#else
    {Kind::Setting, static_cast<int>(Setting::ShopAnywhere), "Shop Anywhere",
     "The Shop button works on the\nworld map away from towns."},
    {Kind::Setting, static_cast<int>(Setting::DebugNoEncounters), "No Random Battles",
     "No random battles when\ntravelling on the world map."},
    {Kind::Setting, static_cast<int>(Setting::Rewind), "Rewind",
     "L2 goes back a second at a\ntime, as held. Uses memory."},
    // (No Numbered States row: always on, the only way a player makes states; the
    // user, 2026-11-16, wanted it not to be a setting.)
#endif
};
const Row kSoundPage[] = {
    {Kind::Back, 0, "Back", "Return to the options."},
    {Kind::Sound, 0, "Sound", "HQ replays the music cleanly.\nHD: high-definition instruments."},
    {Kind::Music, 0, "Music Volume", "Volume of the music.\nNeeds HQ sound."},
    {Kind::Effects, 0, "Effects Volume", "Volume of sound effects.\nNeeds HQ sound."},
    {Kind::Setting, static_cast<int>(Setting::EffectsPlaced), "Placed Effects",
     "Sound effects come from where\nthey happen. Needs HQ sound."},
    {Kind::Setting, static_cast<int>(Setting::SoftTones), "Soft Tones",
     "Softens the square wave and\nnoise channels."},
};
const Row kDebug[] = {
    {Kind::Back, 0, "Back", "Return to the options."},
    {Kind::Setting, static_cast<int>(Setting::DebugMesh), "Perspective Mesh",
     "Paints the perspective's\nsurfaces: green flat, red upright."},
    {Kind::Setting, static_cast<int>(Setting::DebugAutoWin), "Instant Win",
     "Every battle is won at\nits first turn."},
    {Kind::Setting, static_cast<int>(Setting::DebugSunStick), "L2 Moves Sun",
     "Hold L2: the right stick\narcs the sun. Needs Shadows."},
    {Kind::Map, 0, "Battle Map",
     "Training and random battles\nare fought on this map. L/R: 10."},
    {Kind::Map, 1, "Scene Map",
     "Story scenes play on this map\n(New Game). D-pad: camera."},
    {Kind::Setting, static_cast<int>(Setting::DebugTileInfo), "Tile Info",
     "The target tile, its heights\nand its record, on screen."},
    {Kind::Page, 3, "Layers", "Hide the picture's layers\none by one."},
    {Kind::Page, 7, "Save States", "Every numbered state:\ntap one to load it."},
    {Kind::Setting, static_cast<int>(Setting::DebugNoSecondScreen), "No Second Screen",
     "As a device with one screen:\nBACK pauses, this menu on top."},
    {Kind::UnlinkRom, 0, "Unlink ROM",
     "Restarts the game on the\nsetup screen. Saves kept."},
};
// Page 7, Save States, draws its own grid (states_render); its one row is
// for the pad code that reads rows().
const Row kStatesPage[] = {
    {Kind::Back, 0, "Back", kol::kDevTools ? "Return to Debug." : "Return to the options."},
};
const Row kLayers[] = {
    {Kind::Back, 0, "Back", "Return to Debug."},
    {Kind::Setting, static_cast<int>(Setting::DebugHideBG0), "Hide BG0",
     "Battle: the map's ground.\nMenus: varies."},
    {Kind::Setting, static_cast<int>(Setting::DebugHideBG1), "Hide BG1",
     "Battle: the map's props and\nupper pieces."},
    {Kind::Setting, static_cast<int>(Setting::DebugHideBG2), "Hide BG2",
     "Battle: interface text and\npanels."},
    {Kind::Setting, static_cast<int>(Setting::DebugHideBG3), "Hide BG3",
     "Battle: interface frames."},
    {Kind::Setting, static_cast<int>(Setting::DebugHideOBJ), "Hide Sprites",
     "Units, cursors, icons and\nweather."},
};

// Page 8, Achievements (kol_cheevos.h): rows made from the account's state
// and the game's list, rebuilt when that changes. Ids: 0 the account (A logs
// in), 1 Log Out, 2 the progress, 100 + i the list's achievements.
constexpr int kCheevoAccount = 0, kCheevoLogout = 1, kCheevoProgress = 2, kCheevoEntry = 100;
std::vector<Row> g_ra_rows;
std::vector<std::unique_ptr<std::string>> g_ra_text;   // the rows' names and helps
std::vector<CheevosEntry> g_ra_list;
int g_ra_built = -1;

const char* ra_keep(std::string s) {
    g_ra_text.push_back(std::make_unique<std::string>(std::move(s)));
    return g_ra_text.back()->c_str();
}

void ra_rebuild() {
    const int v = cheevos_version();
    if (v == g_ra_built && !g_ra_rows.empty()) return;
    g_ra_built = v;
    g_ra_rows.clear();
    g_ra_text.clear();
    const CheevosStatus st = cheevos_status();
    g_ra_list = cheevos_list();
    g_ra_rows.push_back({Kind::Back, 0, "Back", "Return to the options."});
    std::string help;
    switch (st.state) {
        case CheevosState::LoggedIn:
            help = "Logged in. Softcore only:\nhardcore is not offered here.";
            break;
        case CheevosState::LoggingIn: help = "Logging in..."; break;
        case CheevosState::Failed: help = st.message + " Press A to try again."; break;
        default: help = "Press A to log in with your\nRetroAchievements account."; break;
    }
    g_ra_rows.push_back({Kind::Cheevo, kCheevoAccount, "Account", ra_keep(help)});
    if (st.state == CheevosState::LoggedIn) {
        g_ra_rows.push_back({Kind::Cheevo, kCheevoLogout, "Log Out", "Forget this account on this\ndevice (the token is deleted)."});
        std::string ph;
        if (st.game_loaded) {
            ph = std::to_string(st.points_unlocked) + " of " + std::to_string(st.points_total) +
                 " points.\nYour softcore score: " + std::to_string(st.score) + ".";
        } else {
            ph = st.message.empty() ? std::string("Loading the game's\nachievements...") : "No achievements: " + st.message;
        }
        g_ra_rows.push_back({Kind::Cheevo, kCheevoProgress, "Unlocked", ra_keep(ph)});
        if (!g_ra_list.empty()) g_ra_rows.push_back({Kind::Heading, 0, "- Achievements -", nullptr});
        for (std::size_t i = 0; i < g_ra_list.size(); ++i)
            g_ra_rows.push_back({Kind::Cheevo, kCheevoEntry + static_cast<int>(i),
                                 ra_keep(g_ra_list[i].title), ra_keep(g_ra_list[i].description)});
    }
}

// ── The Shader page (13): Reset, then the player's
// shaders folder, a folder at a time (kol_shaders.h) ─────────────────────
std::vector<Row> g_sh_rows;
std::vector<std::unique_ptr<std::string>> g_sh_text;
std::vector<ShaderEntry> g_sh_entries;   // ShaderItem's id indexes it
std::string g_sh_folder;                 // under the shaders folder, "" the top
// The Shader page's screen: 0 the main picture's preset (Display > Shader),
// 1 a second screen's own (Display > Bottom Shader, row id 15: the same
// page, page 13, for it).
int g_sh_screen = 0;
bool g_sh_dirty = true;                  // rebuilt at the next render (nothing holds a row then)
bool g_sh_has_import = false;            // (set with the platform: Android's Import Folder)
int g_sh_built_status = 0;               // the shader's status when the rows were made

// ── The Parameters page (14): the running shader's #pragma parameters ──
std::vector<Row> g_sp_rows;
std::vector<std::unique_ptr<std::string>> g_sp_text;
std::vector<std::string> g_sp_names;     // ShaderParam's id indexes it
bool g_sp_dirty = true;

const char* sp_keep(std::string s) {
    g_sp_text.push_back(std::make_unique<std::string>(std::move(s)));
    return g_sp_text.back()->c_str();
}

std::string param_number(float v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.3f", static_cast<double>(v));
    std::string s = buf;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s == "-0" ? "0" : s;
}

void sp_rebuild() {
    g_sp_dirty = false;
    g_sp_rows.clear();
    g_sp_text.clear();
    g_sp_names.clear();
    g_sp_rows.push_back({Kind::Back, 0, "Back", "Return to the shaders."});
    const std::vector<ShaderParam> ps = shaders_params(g_sh_screen);
    for (std::size_t i = 0; i < ps.size(); ++i) {
        const ShaderParam& p = ps[i];
        std::string label = p.desc.empty() ? p.name : p.desc;
        if (label.size() > 22) label = label.substr(0, 21) + ".";
        g_sp_names.push_back(p.name);
        g_sp_rows.push_back({Kind::ShaderParam, static_cast<int>(i), sp_keep(label),
                             sp_keep((p.desc.empty() ? p.name : p.desc).substr(0, 31) + "\n" +
                                     param_number(p.min) + " to " + param_number(p.max) + ", default " +
                                     param_number(p.def) + ".")});
    }
    if (ps.empty()) g_sp_rows.push_back({Kind::Heading, 0, "- No parameters -", nullptr});
    else g_sp_rows.push_back({Kind::ShaderParamReset, 0, "Reset All", "Every value back to the\npreset's own."});
}

const char* sh_keep(std::string s) {
    g_sh_text.push_back(std::make_unique<std::string>(std::move(s)));
    return g_sh_text.back()->c_str();
}

void sh_rebuild() {
    g_sh_dirty = false;
    g_sh_built_status = shaders_status(g_sh_screen);
    g_sh_rows.clear();
    g_sh_text.clear();
    g_sh_entries = shaders_list(g_sh_folder);
    const bool top = g_sh_folder.empty();
    g_sh_rows.push_back({Kind::Back, 0, "Back", top ? "Return to the display options." : "Up a folder."});
    auto item = [&](std::size_t i) {
        const ShaderEntry& e = g_sh_entries[i];
        g_sh_rows.push_back({Kind::ShaderItem, static_cast<int>(i),
                             sh_keep(e.label.size() > 26 ? e.label.substr(0, 25) + "." : e.label), sh_keep(e.help)});
    };
    if (!top) {   // a folder: "..", its folders and presets
        for (std::size_t i = 0; i < g_sh_entries.size(); ++i) item(i);
        return;
    }
    // The top (2026-11-23, the user's order): the shader in use with its
    // Parameters and Reset (none of the three without one); the shaders;
    // then where more come from.
    if (!shaders_choice(g_sh_screen).empty()) {
        std::string heading = shaders_label(g_sh_screen);
        if (heading.size() > 22) heading = heading.substr(0, 21) + ".";
        g_sh_rows.push_back({Kind::Heading, 0, sh_keep("- " + heading + " -"), nullptr});
        if (!shaders_params(g_sh_screen).empty())
            g_sh_rows.push_back({Kind::Page, 14, "Parameters", "The running shader's settings:\nits own sliders."});
        for (std::size_t i = 0; i < g_sh_entries.size(); ++i)
            if (g_sh_entries[i].none) item(i);   // Reset
    }
    g_sh_rows.push_back({Kind::Heading, 0, g_sh_screen == 1 ? "- Bottom Screen Shaders -" : "- Shaders -", nullptr});
    for (std::size_t i = 0; i < g_sh_entries.size(); ++i)
        if (!g_sh_entries[i].none) item(i);
    if (g_sh_has_import)
        g_sh_rows.push_back({Kind::ShaderImport, 0, "Import Folder...",
                             "Copy a folder of RetroArch GLSL\nshaders (.glslp) into the game."});
#if !defined(__ANDROID__)
    if (!shaders_dir().empty())
        g_sh_rows.push_back({Kind::ShaderOpenFolder, 0, "Open Folder",
                             "Your shaders folder: put\nRetroArch .glslp presets in it."});
#endif
    if (!shaders_dir().empty())
        g_sh_rows.push_back({Kind::ShaderDownload, 0,
                             shaders_pack_installed() ? "Update Shader Pack" : "Download Shader Pack",
                             "libretro's GLSL shaders (27 MB)\nfrom buildbot.libretro.com."});
}

// The selection off a heading (a page opened on its row 1, or rebuilt under
// it): the next row that can be chosen.
void sel_selectable(const std::vector<Row>& rows, int& sel) {
    const int n = static_cast<int>(rows.size());
    if (n == 0) return;
    sel = std::min(std::max(sel, 0), n - 1);
    for (int k = 0; k < n && rows[static_cast<std::size_t>(sel)].kind == Kind::Heading; ++k) sel = (sel + 1) % n;
}

// ── State ────────────────────────────────────────────────────────────────
MenuPlatform g_platform;
// Technical > Sync Folder: the folder's name and the last copy's error, from
// Java (menu_sync_state).
std::string g_sync_folder, g_sync_error;   // under g_mu
bool g_mod_pending = false;   // a mod picked this session, played from the next start
std::mutex g_mu;
// Atomic: the runtime asks it from the guest's thread at every present
// (menu_pause_query), without g_mu.
std::atomic<bool> g_open{false};
std::atomic<bool> g_dirty{false};   // the picture needs sending again
struct Dialog {
    bool up = false;
    std::string title, text;
    std::vector<std::string> buttons;
    int sel = 0;        // the pad's button
    int pressed = -1;   // the button a finger is on
    int cancel = -1;    // the button B presses (-1: B closes with -1)
    bool busy = false;  // no buttons: the arrow's dots turn until it is replaced (menu_busy)
    std::function<void(int)> done;
};
Dialog g_dlg;   // under g_mu
// The RetroAchievements login form (MenuPlatform::login_in_menu; drawn and
// driven below, login_*). Under g_mu.
struct LoginForm {
    bool up = false;
    std::string user, pass;
    int sel = 0;          // 0 the name, 1 the password, 2 Log In, 3 Cancel
    int field = 0;        // the field being typed in (the last one selected)
    bool busy = false;    // a login sent, its answer awaited
    std::string message;  // what went wrong, else empty
};
LoginForm g_login;
std::string g_login_last_user;   // the name of the last attempt, to start from
int g_page = 0;            // 0 the options, 1 Debug, 2 Audio, 3 Layers (in Debug), 4 Graphics,
                           // 5 Gameplay, 6 Cheats, 7 Save States (also in Debug), 8 Achievements,
                           // 9 Display, 10 Game Options, 11 Enhancements, 12 Technical,
                           // 13/15 Shader, 14 its parameters, 16 Controls (parent_page)
int g_states_parent = 0;   // the page Save States was opened from (0 main, 1 Debug)
std::atomic<bool> g_game_option{false};   // the game is waiting on its OPTION window: ours
int g_sel = 0;             // the selected row
bool g_value_help = false; // show the value's HELP rather than the option's
float g_scroll = 0.0f;     // pixels
float g_down_x = 0, g_down_y = 0, g_down_scroll = 0;
bool g_dragging = false, g_pressed = false;
// Save States (page 7): the selected state's place in the list, the grid's
// scroll in pixels, and the pictures made so far (by state number).
int g_st_sel = 0;
float g_st_scroll = 0.0f;
int g_st_armed = -1;   // the state a hold (or Select) marked for deleting, by number
std::chrono::steady_clock::time_point g_st_down;   // when the finger went down
struct Thumb { int w = 0, h = 0; std::vector<std::uint32_t> argb; };
std::map<int, Thumb> g_thumbs;
// The grid outside the picture: the second screen scrolls it (menu_states_*).
// Where this side last asked the grid to be (pad, page opened) and a count of
// those asks; what the rows show, counted; the thumbnail thread at work.
#if defined(__ANDROID__)
bool g_st_rows_outside = true;
#else
bool g_st_rows_outside = false;
#endif
float g_st_target = 0.0f;
int g_st_target_seq = 0;
int g_st_version = 0;
int g_st_shown[4] = {-1, -1, -1, -1};   // selected, marked, states, thumbnails
bool g_st_worker = false;

// Queued writes to the game's eight bytes (mask bit i: byte i).
std::uint8_t g_pending[8] = {};
std::uint8_t g_pending_mask = 0;

const Row* rows(int* n) {
    // A public build (kol_dev.h): no Debug row, and none of its pages (their
    // tables are then referenced nowhere and left out of the binary).
    // Save States (page 7) is in both (the user, 2026-11-16, asked for it
    // outside the dev build too).
    if constexpr (kol::kDevTools) {
        if (g_page == 1) { *n = static_cast<int>(sizeof kDebug / sizeof kDebug[0]); return kDebug; }
        if (g_page == 3) { *n = static_cast<int>(sizeof kLayers / sizeof kLayers[0]); return kLayers; }
    } else if (g_page == 1 || g_page == 3) {
        g_page = 0;
    }
    if (g_page == 7) { *n = 1; return kStatesPage; }
    // (Rebuilt only where nothing holds a row: menu_render's start, ra_rebuild.)
    if (g_page == 8) {
        if (g_ra_rows.empty()) ra_rebuild();
        *n = static_cast<int>(g_ra_rows.size());
        return g_ra_rows.data();
    }
    if (g_page == 2) { *n = static_cast<int>(sizeof kSoundPage / sizeof kSoundPage[0]); return kSoundPage; }
    if (g_page == 4) { *n = static_cast<int>(sizeof kGraphics / sizeof kGraphics[0]); return kGraphics; }
    if (g_page == 5) { *n = static_cast<int>(sizeof kGameplay / sizeof kGameplay[0]); return kGameplay; }
    if (g_page == 6) { *n = static_cast<int>(sizeof kCheats / sizeof kCheats[0]); return kCheats; }
#if !defined(__3DS__)
    if (g_page == 16) { *n = static_cast<int>(sizeof kControls / sizeof kControls[0]); return kControls; }
#endif
    if (g_page == 9) { *n = static_cast<int>(sizeof kDisplay / sizeof kDisplay[0]); return kDisplay; }
    if (g_page == 10) { *n = static_cast<int>(sizeof kGameOptionsPage / sizeof kGameOptionsPage[0]); return kGameOptionsPage; }
    if (g_page == 11) { *n = static_cast<int>(sizeof kEnhancements / sizeof kEnhancements[0]); return kEnhancements; }
    if (g_page == 12) { *n = static_cast<int>(sizeof kTechnical / sizeof kTechnical[0]); return kTechnical; }
    if (g_page == 13) {
        if (g_sh_rows.empty()) sh_rebuild();
        *n = static_cast<int>(g_sh_rows.size());
        return g_sh_rows.data();
    }
    if (g_page == 14) {
        if (g_sp_rows.empty()) sp_rebuild();
        *n = static_cast<int>(g_sp_rows.size());
        return g_sp_rows.data();
    }
    *n = static_cast<int>(sizeof kMain / sizeof kMain[0]);
    return kMain;
}

// Layout, in canvas pixels. The OPTION window takes tile rows 0-15 (its tab
// over the top edge, as the game draws it) and shows seven whole rows, as the
// game's shows four; the HELP window takes rows 16-22, two lines (every help
// is two: the game's 45, KOL_MENU_DUMP_TEXT, and ours).
constexpr int kWinTop = 0, kWinBottomRow = 15;
constexpr int kListTop = 8, kListBottom = 120;   // the rows' visible band
constexpr int kRowH = 16;
constexpr int kLabelX = 24, kValueX = 144 + 8 * (kSheetCols - 30);   // the 31st column between them
constexpr int kHelpTopRow = 16;

std::uint8_t settings_byte(int i) {
    if (g_pending_mask & (1u << i)) return g_pending[i];
    gba::GbaBus* bus = gbarecomp::active_bus();
    const std::uint8_t* ew = bus ? bus->ewram_ptr() : nullptr;
    return ew ? ew[kSettings - 0x02000000u + i] : kDefaults[i < 7 ? i : 0];
}

// The game's options changed since the menu's held state was taken
// (menu_pause_query): queued again after each load of it, which would
// otherwise put the old ones back in the game's memory.
std::uint8_t g_session[8] = {};
std::uint8_t g_session_mask = 0;

void queue_byte(int i, std::uint8_t v) {
    g_pending[i] = v;
    g_pending_mask = static_cast<std::uint8_t>(g_pending_mask | (1u << i));
    g_session[i] = v;
    g_session_mask = static_cast<std::uint8_t>(g_session_mask | (1u << i));
}

int game_value(int k) {
    if (k <= 2) return settings_byte(k);
    if (k <= 7) return (settings_byte(3) >> (k - 3)) & 1 ? 0 : 1;
    if (k <= 10) return settings_byte(k - 4);
    return 1;   // Default: "NO" until chosen
}

void set_game_value(int k, int v) {
    if (k <= 2) queue_byte(k, static_cast<std::uint8_t>(v));
    else if (k <= 7) {
        std::uint8_t b = settings_byte(3);
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << (k - 3));
        b = v == 0 ? static_cast<std::uint8_t>(b | bit) : static_cast<std::uint8_t>(b & ~bit);
        queue_byte(3, b);
    } else if (k <= 10) queue_byte(k - 4, static_cast<std::uint8_t>(v));
    else if (v == 0)    // "YES": restore the defaults
        for (int i = 0; i < 7; ++i) queue_byte(i, kDefaults[i]);
}

// A row greyed: it does nothing now (the window's size in full screen).
// On Android, Scaling when the screen is a whole multiple of the picture
// (it changes nothing there).
bool row_off(const Row& r) {
    if (r.kind == Kind::WindowSize) return display_full_screen();
#if defined(__ANDROID__)
    if (r.kind == Kind::Scaling) return scaling_exact() > 0;
    if (r.kind == Kind::BottomScaling) return bottom_scaling_exact() != 0;
    if (r.kind == Kind::Page && r.id == 15) return bottom_scaling_exact() < 0;   // no second screen
#endif
    return false;
}
bool selectable(const Row& r) { return r.kind != Kind::Heading && !row_off(r); }

float max_scroll();
void states_scroll_to(float scroll);
void follow_selection();

// The page a page goes back to: Layers to Debug, Save States where it was
// opened from, Enhancements' pages to it, the rest to the main page.
int parent_page(int page) {
    switch (page) {
        case 3: return 1;
        case 7: return kol::kDevTools ? g_states_parent : 0;
        case 2: case 4: case 5: case 6: case 9: case 12: case 16: return 11;
        case 13: return 9;
        case 14: return 13;
        default: return 0;
    }
}

// Back to the parent page, the hand on the row that opened this one.
void leave_page() {
    if (g_page == 13 && !g_sh_folder.empty()) {   // a shaders subfolder: up one first
        const auto slash = g_sh_folder.find_last_of('/');
        g_sh_folder = slash == std::string::npos ? std::string() : g_sh_folder.substr(0, slash);
        g_sh_dirty = true;
        g_sel = 1;
        g_scroll = 0;
        return;
    }
    const int from = g_page;
    g_page = parent_page(from);
    g_sel = 0;
    int n = 0;
    const Row* r = rows(&n);
    const int opener = from == 13 && g_sh_screen == 1 ? 15 : from;
    for (int i = 0; i < n; ++i)
        if (r[i].kind == Kind::Page && r[i].id == opener) g_sel = i;
    g_scroll = 0;
    follow_selection();
}

// The value shown for a row, and a step forward.
Text value_text(const Art& a, const Row& r) {
    char buf[40];
    switch (r.kind) {
        case Kind::Game: {
            const GameOption& g = a.opts[r.id];
            const int v = std::min<int>(game_value(r.id), static_cast<int>(g.values.size()) - 1);
            return g.values[std::max(v, 0)];
        }
        case Kind::Setting:
            return a.opts[3].values[setting_on(static_cast<Setting>(r.id)) ? 0 : 1];  // ON / OFF
        case Kind::View: {
            const unsigned i = width_choice_current();
            if (width_choice_width(i) == 240u && width_choice_height(i) == 160u)
                return encode("Original");
            // The largest size is marked experimental (2026-12-03, asked).
            std::snprintf(buf, sizeof buf, "%ux%u%s", width_choice_width(i), width_choice_height(i),
                          width_choice_experimental(i) ? " Exp." : "");
            return encode(buf);
        }
        case Kind::Blur: {   // OFF, or on at a strength
            if (!setting_on(Setting::DepthOfField)) return a.opts[3].values[1];
            std::string s = blur_choice_label(blur_choice_current());
            const auto p = s.find(" (");
            if (p != std::string::npos) s.resize(p);
            return encode(s.c_str());
        }
        case Kind::Occlusion: {   // OFF, or its reach
            if (ao_choice_current() == 0) return a.opts[3].values[1];
            return encode(ao_choice_current() == 1 ? "Half Tile" : "Full Tile");
        }
        case Kind::VsMode:
            return encode(vs_mode_choice_label(vs_mode_choice_current()));
        case Kind::Rumble:   // OFF, or its strength
            if (rumble_choice_current() == 0) return a.opts[3].values[1];
            return encode(rumble_choice_label(rumble_choice_current()));
        case Kind::FastForward:
            return encode(fast_forward_mode_label(fast_forward_mode_current()));
        case Kind::FastForwardSpeed: {
            char x[8];
            std::snprintf(x, sizeof x, "x%u", fast_forward_speed_current());
            return encode(x);
        }
        case Kind::Shadows:   // ON / OFF (the sun's angle is fixed, or the map's own)
            return a.opts[3].values[shadow_choice_current() != 0 ? 0 : 1];
        case Kind::Sound: {
            static const char* const kShort[] = {"Original", "HQ", "HD"};
            return encode(kShort[std::min(sound_choice_current(), 2u)]);
        }
        case Kind::Music:
        case Kind::Effects:
            std::snprintf(buf, sizeof buf, "%u%%", volume_choice_current(r.kind == Kind::Effects) * 10u);
            return encode(buf);
        case Kind::Map: {   // the game's, or the map's number, from this row's list
            const unsigned m = debug_map_current();
            if (m == 0 || debug_map_in_training(m) != (r.id == 0)) return encode("Game's");
            std::snprintf(buf, sizeof buf, "No. %u", m);
            return encode(buf);
        }
        case Kind::Preset: {   // the preset the settings match, else Custom
            const int p = preset_current();
            return encode(p < 0 ? "Custom" : preset_label(static_cast<unsigned>(p)));
        }
        case Kind::Page:
            if (r.id == 13 || r.id == 15) {   // Display > Shader / Bottom Shader: the chosen preset
                const int screen = r.id == 15 ? 1 : 0;
                const int st = shaders_status(screen);
                if (st < 0) return encode("Failed");
                std::string l = st == 2 ? std::string("...") : shaders_label(screen);
                if (l.size() > 12) l = l.substr(0, 11) + ".";
                return encode(l.c_str());
            }
            return encode(">");
        case Kind::ShaderImport:
        case Kind::ShaderOpenFolder: return encode(">");
        case Kind::ShaderDownload: {
            const int st = shaders_download_state();
            return encode(st == 1 ? "..." : st == 2 ? "Unpacking" : ">");
        }
        case Kind::ShaderParamReset: return encode(">");
        case Kind::ShaderParam: {
            if (r.id < 0 || r.id >= static_cast<int>(g_sp_names.size())) return encode("");
            for (const ShaderParam& p : shaders_params(g_sh_screen))
                if (p.name == g_sp_names[static_cast<std::size_t>(r.id)]) return encode(param_number(p.value).c_str());
            return encode("");
        }
        case Kind::ShaderItem: {
            if (r.id < 0 || r.id >= static_cast<int>(g_sh_entries.size())) return encode("");
            const ShaderEntry& e = g_sh_entries[static_cast<std::size_t>(r.id)];
            if (e.is_folder) return encode(">");
            if (e.none || e.key != shaders_choice(g_sh_screen)) return encode("");
            const int st = shaders_status(g_sh_screen);
            return encode(st < 0 ? "Failed" : st == 2 ? "..." : "On");
        }
        case Kind::Licenses: return encode(">");
        case Kind::Logs: return encode(">");
        case Kind::Sync: return encode(g_sync_folder.empty() ? "Off" : "On");
        case Kind::Bios: return encode(bios_next_real() ? "GBA BIOS" : "Built-in");
        case Kind::GameChoice: return encode(kCarts[kThisCart].short_name);
        case Kind::Quit: return encode(">");
        case Kind::DisplayMode: return encode(display_full_screen() ? "Full Screen" : "Window");
        case Kind::Scaling:
#if defined(__ANDROID__)
            if (scaling_exact() > 0) return encode("Exact");
#endif
            return encode(scaling_choice_label(scaling_choice_current()));
        case Kind::BottomScaling: {
            const int e = bottom_scaling_exact();
            if (e < 0) return encode("None");
            if (e > 0) return encode("Exact");
            return encode(scaling_choice_label(bottom_scaling_choice_current()));
        }
        case Kind::Ratio: return encode(ratio_choice_label(ratio_choice_current()));
        case Kind::WindowSize: {   // the chosen size, else the window's own
            int w = 0, h = 0;
            const int i = window_size_current();
            if (i >= 0) window_size_at(static_cast<unsigned>(i), &w, &h);
            else window_size_now(&w, &h);
            if (w <= 0 || h <= 0) return encode("-");
            if (const int k = window_size_multiple(w, h); k > 0) std::snprintf(buf, sizeof buf, "%dx%d %dx", w, h, k);
            else std::snprintf(buf, sizeof buf, "%dx%d", w, h);
            return encode(buf);
        }
        case Kind::Mod: {   // the patch's name without its extension, cut to fit
            const char* m = rom_patch_name();
            if (!m) return encode("None");
            std::string s = m;
            if (const auto dot = s.rfind('.'); dot != std::string::npos && dot > 0) s.resize(dot);
            if (s.size() > 12) s = s.substr(0, 11) + "...";
            return encode(s.c_str());
        }
        case Kind::Cheevo: {
            const CheevosStatus st = cheevos_status();
            if (r.id == kCheevoAccount) {
                if (st.state == CheevosState::LoggedIn) return encode(st.user.substr(0, 12).c_str());
                if (st.state == CheevosState::LoggingIn) return encode("...");
                return encode("Log In");
            }
            if (r.id == kCheevoProgress) {
                if (!st.game_loaded) return encode("-");
                std::snprintf(buf, sizeof buf, "%u/%u", st.unlocked, st.total);
                return encode(buf);
            }
            const std::size_t i = static_cast<std::size_t>(r.id - kCheevoEntry);
            if (r.id >= kCheevoEntry && i < g_ra_list.size()) {
                const CheevosEntry& e = g_ra_list[i];
                if (e.unlocked) return encode("Done");
                if (!e.progress.empty()) return encode(e.progress.c_str());
                std::snprintf(buf, sizeof buf, "%u pts", e.points);
                return encode(buf);
            }
            return Text{};
        }
        default: return Text{};
    }
}

// One step of a row's value: dir +1 forward, -1 back (the pad's left).
unsigned wrap(unsigned cur, int dir, unsigned n) {
    if (n == 0) return 0;
    return (cur + n + static_cast<unsigned>(dir < 0 ? n - 1 : 1)) % n;
}

// Under g_mu: the dialog up, the menu open with it.
void open_dialog(const char* title, const char* text, const std::vector<std::string>& buttons,
                 int cancel_button, std::function<void(int)> done) {
    g_dlg = Dialog{};
    g_dlg.up = true;
    g_dlg.title = title ? title : "";
    g_dlg.text = text ? text : "";
    g_dlg.buttons = buttons;
    g_dlg.cancel = cancel_button;
    g_dlg.done = std::move(done);
    g_open = true;
    g_dirty.store(true, std::memory_order_release);
}

// ── The RetroAchievements login form (MenuPlatform::login_in_menu) ──────
// A desktop's (2026-11-19: on the Steam Deck the Achievements page's Log In
// opened nothing; the desktop only printed how to log in with environment
// variables). The game's window over the dimmed page: the name and the
// password (shown as stars), a line for what is under way or went wrong
// (else how to type), Log In and Cancel. The pad moves between them, A on a
// field asks for the system's on-screen keyboard (SteamOS: Steam's), A on
// Log In or Start logs in, B cancels; the keyboard types (menu_login_text,
// menu_login_key). While it is up the host takes typed text and the
// keyboard presses nothing for the game (MenuPlatform::text_input). It
// stays up while the login is under way: it closes once logged in, and says
// what went wrong if not. The password is never kept past the form.
constexpr std::size_t kLoginMax = 64;

void login_wipe(std::string& s) {
    std::fill(s.begin(), s.end(), '\0');
    s.clear();
}

// Under g_mu (these all are).
void login_open() {
    login_wipe(g_login.pass);
    g_login = LoginForm{};
    g_login.up = true;
    g_login.user = g_login_last_user;
    g_login.sel = g_login.field = g_login.user.empty() ? 0 : 1;
    g_open = true;
    if (g_platform.text_input) g_platform.text_input(1);
    g_dirty.store(true, std::memory_order_release);
}

void login_close() {
    login_wipe(g_login.pass);
    g_login = LoginForm{};
    if (g_platform.text_input) g_platform.text_input(0);
    g_dirty.store(true, std::memory_order_release);
}

void login_submit() {
    if (g_login.busy) return;
    if (g_login.user.empty() || g_login.pass.empty()) {
        g_login.message = g_login.user.empty() ? "Enter your username." : "Enter your password.";
        g_login.sel = g_login.field = g_login.user.empty() ? 0 : 1;
        return;
    }
    g_login_last_user = g_login.user;
    g_login.busy = true;
    g_login.message.clear();
    menu_confirm_sound();
    cheevos_login(g_login.user, g_login.pass);   // (sets LoggingIn before it returns)
    login_wipe(g_login.pass);
}

// The answer to a login sent: logged in closes the form; else what went wrong.
void login_poll() {
    if (!g_login.up || !g_login.busy) return;
    const CheevosStatus st = cheevos_status();
    if (st.state == CheevosState::LoggingIn) return;
    if (st.state == CheevosState::LoggedIn) {
        login_close();
        return;
    }
    g_login.busy = false;
    g_login.message = st.message.empty() ? std::string("Login failed.") : st.message;
    g_login.sel = g_login.field = 1;   // the password again (it was cleared)
    g_dirty.store(true, std::memory_order_release);
}

void login_nav(LoginKey k) {
    int& s = g_login.sel;
    switch (k) {
        case LoginKey::Up: s = s >= 2 ? 1 : std::max(0, s - 1); break;
        case LoginKey::Down: s = s == 0 ? 1 : s == 1 ? 2 : s; break;
        case LoginKey::Left: if (s == 3) s = 2; break;
        case LoginKey::Right: if (s == 2) s = 3; break;
        case LoginKey::Tab: s = (s + 1) % 4; break;
        case LoginKey::BackTab: s = (s + 3) % 4; break;
        default: break;
    }
    if (s < 2) g_login.field = s;
}

// A (pad) or Enter (keyboard) on the selection.
void login_press(bool pad) {
    switch (g_login.sel) {
        case 0:
        case 1:
            if (pad) {
                if (g_platform.show_keyboard) g_platform.show_keyboard();
            } else if (g_login.sel == 0) {
                g_login.sel = g_login.field = 1;
            } else {
                login_submit();
            }
            break;
        case 2: login_submit(); break;
        default:
            menu_cancel_sound();
            login_close();
            break;
    }
}

// "Restart now?" after a mod or BIOS change (not under g_mu).
void ask_restart(const std::string& text, const char* title = "Mod") {
    menu_dialog(title, text.c_str(), {"Restart", "Later"}, 1, [](int b) {
        MenuPlatform p;
        {
            std::lock_guard<std::mutex> lock(g_mu);
            p = g_platform;
        }
        if (b == 0 && p.restart) p.restart();
    });
}

// Technical > Sync Folder (Android; SyncFolder.java does the copying).
MenuPlatform platform_copy() {
    std::lock_guard<std::mutex> lock(g_mu);
    return g_platform;
}

// Under g_mu: none set, Choose; one set, where, and Change / Stop.
void sync_dialog() {
    if (!g_platform.sync_pick) {
        open_dialog("Sync Folder", "Not on this platform.", {"OK"}, 0, nullptr);
        return;
    }
    if (g_sync_folder.empty()) {
        open_dialog("Sync Folder",
                    "Choose a folder: the save, the save states and the logs are copied there whenever they "
                    "change, to keep, to take to another device, or to send with a bug report.",
                    {"Choose", "Cancel"}, 1, [](int b) {
                        const MenuPlatform p = platform_copy();
                        if (b == 0 && p.sync_pick) p.sync_pick();
                    });
        return;
    }
    std::string text = "Copied to " + g_sync_folder +
                       " whenever they change: the save, the save states and the logs.";
    if (!g_sync_error.empty()) text += " The last copy failed: " + g_sync_error + ".";
    open_dialog("Sync Folder", text.c_str(), {"Change", "Stop", "OK"}, 2, [](int b) {
        const MenuPlatform p = platform_copy();
        if (b == 0 && p.sync_pick) {
            p.sync_pick();
        } else if (b == 1 && p.sync_stop) {
            p.sync_stop();
            menu_dialog("Sync Folder", "No more copies. The folder keeps what it holds.", {"OK"}, 0, nullptr);
        }
    });
}

// Technical > BIOS (under g_mu): the other BIOS from the next start, then
// "Restart now?". Read once at start (kol_desktop desktop_prepare,
// main_android), so the choice is a marker file, files/no_bios, the one the
// setup screen writes. The GBA BIOS needs gba_bios.bin beside the game.
void bios_dialog() {
    if (settings_dir().empty()) {   // a developer's run: its command line decides
        open_dialog("BIOS", "This run's BIOS is set on its command line (--bios / --no-bios).",
                    {"OK"}, 0, nullptr);
        return;
    }
    const bool real = bios_next_real();
    if (!real && !bios_file_present()) {
        if (g_platform.pick_bios) {   // Android: the file picker, then menu_bios_picked
            open_dialog("BIOS", "No GBA BIOS file yet. Choose one? (A dump of the console's BIOS, 16 KB.)",
                        {"Choose", "Cancel"}, 1, [](int b) {
                            MenuPlatform p;
                            {
                                std::lock_guard<std::mutex> lock(g_mu);
                                p = g_platform;
                            }
                            if (b == 0 && p.pick_bios) p.pick_bios();
                        });
        } else {
            open_dialog("BIOS", "No gba_bios.bin in the game's folder. Put a GBA BIOS dump there "
                                "(16 KB), then choose it here.",
                        {"OK"}, 0, nullptr);
        }
        return;
    }
    const char* text = real
        ? "Play with the built-in BIOS from the next start? (VS Network pairs only games on the same BIOS.)"
        : "Play with the GBA BIOS (gba_bios.bin) from the next start? (VS Network pairs only games on the same BIOS.)";
    open_dialog("BIOS", text, {real ? "Built-in" : "GBA BIOS", "Cancel"}, 1, [real](int b) {
        if (b != 0) return;
        bios_next_set(!real);
        // Back where it was in use: nothing to restart for.
        if (bios_in_use() == !real) return;
        ask_restart("Restart now to change the BIOS?", "BIOS");
    });
}

// Options > Mod (under g_mu): what plays, and Choose / Remove / Cancel.
void mod_dialog() {
    if (settings_dir().empty()) {   // a developer's run: its command line decides
        open_dialog("Mod", "This run's mod is set on its command line (--rom-patch).", {"OK"}, 0, nullptr);
        return;
    }
    if (!g_platform.pick_mod) {
        open_dialog("Mod", "A mod is chosen on the setup window. To open it again, quit and delete totkol.gba "
                           "in the game's folder (your save is kept), or start the game with --setup.",
                    {"OK"}, 0, nullptr);
        return;
    }
    std::string playing = "Playing: ";
    if (const char* m = rom_patch_name()) {
        std::string n = m;
        if (const auto dot = n.rfind('.'); dot != std::string::npos && dot > 0) n.resize(dot);
        playing += n;
    } else {
        playing += "the original game";
    }
    playing += ".";
    const bool removable = rom_patch_name() || g_mod_pending;
    std::vector<std::string> buttons = {"Choose"};
    if (removable) buttons.push_back("Remove");
    buttons.push_back("Cancel");
    const int cancel = static_cast<int>(buttons.size()) - 1;
    open_dialog("Mod", playing.c_str(), buttons, cancel, [removable](int b) {
        MenuPlatform p;
        {
            std::lock_guard<std::mutex> lock(g_mu);
            p = g_platform;
        }
        if (b == 0 && p.pick_mod) p.pick_mod();
        else if (removable && b == 1 && p.remove_mod) {
            p.remove_mod();
            {
                std::lock_guard<std::mutex> lock(g_mu);
                g_mod_pending = false;
            }
            ask_restart("Mod removed. Restart now?");
        }
    });
}

void step_value(const Art& a, const Row& r, int dir = 1) {
    switch (r.kind) {
        case Kind::Game: {
            const int n = static_cast<int>(a.opts[r.id].values.size());
            if (r.id == kDefaultOption) { if (dir > 0) set_game_value(r.id, 0); break; }
            set_game_value(r.id, static_cast<int>(wrap(static_cast<unsigned>(game_value(r.id)), dir,
                                                       static_cast<unsigned>(n))));
            break;
        }
        case Kind::Setting:
            setting_set(static_cast<Setting>(r.id), !setting_on(static_cast<Setting>(r.id)));
            break;
        case Kind::View:
            width_choice_set(wrap(width_choice_current(), dir, width_choice_count()));
            break;
        case Kind::Blur: {
            // One list: OFF (0), then each strength (1..n).
            const unsigned cur = setting_on(Setting::DepthOfField) ? blur_choice_current() + 1u : 0u;
            const unsigned next = wrap(cur, dir, blur_choice_count() + 1u);
            if (next > 0) blur_choice_set(next - 1u);
            setting_set(Setting::DepthOfField, next > 0);
            break;
        }
        case Kind::Occlusion:
            ao_choice_set(wrap(ao_choice_current(), dir, ao_choice_count()));
            break;
        case Kind::Shadows:
            shadow_choice_set(shadow_choice_current() != 0 ? 0u : 1u);
            break;
        case Kind::VsMode:
            vs_mode_choice_set(wrap(vs_mode_choice_current(), dir, vs_mode_choice_count()));
            break;
        case Kind::Rumble:
            rumble_choice_set(wrap(rumble_choice_current(), dir, rumble_choice_count()));
            kol::rumble_test();   // feel the new strength at once
            break;
        case Kind::FastForward:
            fast_forward_mode_set(wrap(fast_forward_mode_current(), dir, fast_forward_mode_count()));
            break;
        case Kind::FastForwardSpeed:   // x2 .. x10, around
            fast_forward_speed_set(2u + wrap(fast_forward_speed_current() - 2u, dir, 9u));
            break;
        case Kind::Sound:
            sound_choice_set(wrap(sound_choice_current(), dir, sound_choice_count()));
            break;
        case Kind::Music:
        case Kind::Effects: {
            const bool fx = r.kind == Kind::Effects;
            volume_choice_set(fx, wrap(volume_choice_current(fx), dir, volume_choice_count()));
            break;
        }
        case Kind::Map: {   // the game's (0), then this row's maps; dir may be +-10
            std::vector<unsigned> list{0u};
            for (unsigned n = 1; n <= debug_map_count(); ++n)
                if (debug_map_in_training(n) == (r.id == 0)) list.push_back(n);
            const unsigned cur = debug_map_current();
            int at = 0;
            for (int i = 0; i < static_cast<int>(list.size()); ++i)
                if (list[i] == cur) at = i;
            const int n = static_cast<int>(list.size());
            debug_map_set(list[static_cast<std::size_t>(((at + dir) % n + n) % n)]);
            break;
        }
        case Kind::Preset: {   // Custom steps to the first (right) or the last (left)
            const int cur = preset_current();
            const unsigned n = preset_count();
            preset_apply(cur < 0 ? (dir > 0 ? 0u : n - 1u) : wrap(static_cast<unsigned>(cur), dir, n));
            break;
        }
        case Kind::Page: {
            if (row_off(r)) break;
            const int to = r.id == 15 ? 13 : r.id;   // Bottom Shader: the Shader page for the second screen
            if (r.id == 13 || r.id == 15) { g_sh_screen = r.id == 15 ? 1 : 0; g_sh_folder.clear(); g_sh_dirty = true; }
            if (to == 14) g_sp_dirty = true;
            if (to == 7) g_states_parent = g_page;
            g_page = to; g_sel = 1; g_scroll = 0;
            if (to == 7) { g_st_sel = 0; states_scroll_to(0); g_st_armed = -1; }
            // (r is the Display page's row, not one of these: rebuilt at once,
            // the hand off the heading under it)
            if (to == 13) { sh_rebuild(); sel_selectable(g_sh_rows, g_sel); }
            break;
        }
        case Kind::Back: leave_page(); break;
        case Kind::DisplayMode: display_full_screen_set(!display_full_screen()); break;
        case Kind::WindowSize: window_size_step(dir); break;
        case Kind::Scaling:
            if (!row_off(r)) scaling_choice_set(wrap(scaling_choice_current(), dir, scaling_choice_count()));
            break;
        case Kind::BottomScaling:
            if (!row_off(r))
                bottom_scaling_choice_set(wrap(bottom_scaling_choice_current(), dir, scaling_choice_count()));
            break;
        case Kind::Ratio:   // the view's sizes, and a desktop's window, follow it
            ratio_choice_set(wrap(ratio_choice_current(), dir, ratio_choice_count()));
            display_ratio_changed();
            break;
        case Kind::Licenses:
            if (g_platform.show_licenses) g_platform.show_licenses();
            else open_dialog("Licenses", "See licenses.txt beside the game.", {"OK"}, 0, nullptr);
            break;
        case Kind::Logs: {
            // last_run.log is this session's; previous_run.log the one before
            // (after a crash, the one with its report).
#if defined(__ANDROID__)   // (Android has Sync Folder in its place)
            open_dialog("Logs", "In the Files app: Knight of Lodis, then logs. Send last_run.log and previous_run.log.",
                        {"OK"}, 0, nullptr);
#else
            const std::string d = crash_logs_dir();
            if (d.empty())
                open_dialog("Logs", "This run keeps no logs (a\ndeveloper's run).", {"OK"}, 0, nullptr);
            else if (SDL_OpenURL(("file://" + d).c_str()) != 0)
                open_dialog("Logs", ("The logs are in " + d).c_str(), {"OK"}, 0, nullptr);
#endif
            break;
        }
        case Kind::Sync:
            sync_dialog();
            break;
        case Kind::Quit:
            open_dialog("Quit Game", "Close the game? Unsaved progress is lost.",
                        {"Quit", "Cancel"}, 1, [](int b) {
                            if (b == 0 && g_platform.quit) g_platform.quit();
                        });
            break;
        case Kind::UnlinkRom:
            if constexpr (!kol::kDevTools) break;   // (a dev tool: its row is on the Debug page)
            if (!g_platform.unlink_rom) {
                open_dialog("Unlink ROM", "Only on Android: the desktop takes --rom.", {"OK"}, 0, nullptr);
                break;
            }
            open_dialog("Unlink ROM", "Restart on the setup screen? Saves are kept.",
                        {"Unlink", "Cancel"}, 1, [](int b) {
                            if (b == 0 && g_platform.unlink_rom) g_platform.unlink_rom();
                        });
            break;
        case Kind::Mod: mod_dialog(); break;
        case Kind::Bios: bios_dialog(); break;
        case Kind::GameChoice: {
            // The other cartridge has its own program, its own save and
            // states (kol_region.h): chosen on the setup screen, which takes
            // its ROM too.
            if (settings_dir().empty() || !g_platform.choose_game) {
                open_dialog("Game", "This run's game is set on its command line (--rom).", {"OK"}, 0, nullptr);
                break;
            }
            const std::string text = std::string("Playing ") + kCarts[kThisCart].name +
                                     ". Go to the setup screen to play the other version? The game restarts. "
                                     "Each version has its own saves; these are kept.";
            open_dialog("Game", text.c_str(), {"Setup", "Cancel"}, 1, [](int b) {
                if (b == 0 && g_platform.choose_game) g_platform.choose_game();
            });
            break;
        }
        case Kind::ShaderItem: {
            if (dir < 0 || r.id < 0 || r.id >= static_cast<int>(g_sh_entries.size())) break;
            const ShaderEntry e = g_sh_entries[static_cast<std::size_t>(r.id)];
            if (e.is_folder) {
                g_sh_folder = e.folder;
                g_sel = 1;
                g_scroll = 0;
            } else {
                shaders_choose(e.none ? std::string() : e.key, g_sh_screen);
            }
            g_sh_dirty = true;
            break;
        }
        case Kind::ShaderImport:
            if (dir > 0 && g_platform.pick_shader_folder) g_platform.pick_shader_folder();
            break;
        case Kind::ShaderParam:
            if (r.id >= 0 && r.id < static_cast<int>(g_sp_names.size()))
                shaders_param_step(g_sp_names[static_cast<std::size_t>(r.id)], dir > 0 ? 1 : -1, g_sh_screen);
            break;
        case Kind::ShaderParamReset:
            if (dir > 0) shaders_params_reset(g_sh_screen);
            break;
        case Kind::ShaderDownload:
            if (dir < 0 || shaders_download_state() != 0) break;
            open_dialog("Shaders",
                        "Download libretro's GLSL shader pack (27 MB, about 600 presets) from "
                        "buildbot.libretro.com into your shaders folder?",
                        {"Download", "Cancel"}, 1, [](int b) {
                            if (b == 0) shaders_download_start();
                        });
            break;
        case Kind::ShaderOpenFolder:
            if (dir > 0) {
                std::error_code ec;
                const std::string d = shaders_dir();
                std::filesystem::create_directories(d, ec);
                if (SDL_OpenURL(("file://" + d).c_str()) != 0)
                    open_dialog("Shaders", ("Put RetroArch .glslp presets in " + d).c_str(), {"OK"}, 0, nullptr);
            }
            break;
        case Kind::Cheevo:
            if (r.id == kCheevoAccount && cheevos_status().state != CheevosState::LoggedIn &&
                cheevos_status().state != CheevosState::LoggingIn) {
                if (g_platform.login_in_menu) login_open();
                else cheevos_request_login_form();
            }
            else if (r.id == kCheevoLogout)
                cheevos_logout();
            break;
        default: break;
    }
}

float max_scroll() {
    int n = 0;
    rows(&n);
    return std::max(0.0f, static_cast<float>(n * kRowH - (kListBottom - kListTop)));
}  // a whole number of rows: the band is seven rows

// ── Save States (page 7) ─────────────────────────────────────────────────
// The whole canvas is one window: "Save States" across the top (a tap there
// goes back), then a grid of three across, newest first: each state's
// picture in a 72 x 40 box and, under it, its number and Alphonse's level.
// Deleting takes two steps: a hold (or Select) marks one, red with
// "Delete?", and a tap on it (or A) deletes it; anything else unmarks it.
constexpr int kStTitleY = 8, kStTop = 28, kStBottom = kSheetH - 8;
constexpr int kStCols = 3, kStCellW = 80, kStCellH = 60, kStLeft = 4;
constexpr int kStThumbW = 72, kStThumbH = 40;
// The save button at the title's right end: the bottom bar's button (its
// frame, the world map's save icon), pushed in while touched; R on the pad.
constexpr int kStSaveX = kSheetW - 30, kStSaveY = 2, kStSaveSize = 24;
bool g_st_save_down = false;   // a finger on it
void button_palette(const std::uint32_t* bar, int style, std::uint32_t* out);   // (below)
bool st_on_save(float x, float y) {
    return x >= kStSaveX && x < kStSaveX + kStSaveSize && y >= kStSaveY && y < kStSaveY + kStSaveSize;
}

float states_max_scroll(int count) {
    const int rows_n = (count + kStCols - 1) / kStCols;
    return std::max(0.0f, static_cast<float>(rows_n * kStCellH - (kStBottom - kStTop)));
}
void states_follow(int count) {
    const float top = static_cast<float>((g_st_sel / kStCols) * kStCellH);
    const float band = static_cast<float>(kStBottom - kStTop);
    if (top < g_st_scroll) g_st_scroll = top;
    if (top + kStCellH > g_st_scroll + band) g_st_scroll = top + kStCellH - band;
    g_st_scroll = std::min(std::max(g_st_scroll, 0.0f), states_max_scroll(count));
    g_st_target = g_st_scroll;
    ++g_st_target_seq;
}
// The grid goes to `scroll` (the page opened).
void states_scroll_to(float scroll) {
    g_st_scroll = g_st_target = scroll;
    ++g_st_target_seq;
}
// Loads entry i of the list and closes the menu, to show the game.
void states_pick(const std::vector<StateEntry>& list, int i) {
    if (i < 0 || i >= static_cast<int>(list.size())) return;
    states_load(list[static_cast<std::size_t>(i)].number);
    menu_confirm_sound();
    g_open = false;
    g_st_armed = -1;
}
void states_remove(int number) {
    states_delete(number);
    g_thumbs.erase(number);
    g_st_armed = -1;
}
// One state's cell, its top left at x, y. With `decode` a thumbnail not made yet
// is made here; without, it stays a black box until the thread has made it.
void states_cell(Canvas& c, const StateEntry& e, bool selected, int x, int y, bool decode) {
    auto it = g_thumbs.find(e.number);
    if (it == g_thumbs.end() && decode) {
        Thumb t;
        if (!states_thumb(e.number, kStThumbW, kStThumbH, &t.argb, &t.w, &t.h)) t = Thumb{};
        it = g_thumbs.emplace(e.number, std::move(t)).first;
    }
    const int bx = x + (kStCellW - kStThumbW) / 2, by = y + 2;
    const std::vector<std::uint32_t> black(static_cast<std::size_t>(kStThumbW * kStThumbH), 0xFF101010u);
    c.blit(bx, by, black.data(), kStThumbW, kStThumbH);
    const bool armed = e.number == g_st_armed;
    if (it != g_thumbs.end() && it->second.w > 0) {
        const Thumb& t = it->second;
        c.blit(bx + (kStThumbW - t.w) / 2, by + (kStThumbH - t.h) / 2, t.argb.data(), t.w, t.h);
        if (armed) {   // darkened, under a red frame
            std::vector<std::uint32_t> dim(t.argb);
            for (std::uint32_t& p : dim) p = 0xFF000000u | ((p >> 2) & 0x3F3F3Fu) | 0x400000u;
            c.blit(bx + (kStThumbW - t.w) / 2, by + (kStThumbH - t.h) / 2, dim.data(), t.w, t.h);
        }
    }
    if (armed) c.frame(bx - 2, by - 2, kStThumbW + 4, kStThumbH + 4, 3, 0xFFE03030u);
    else if (selected) c.frame(bx - 2, by - 2, kStThumbW + 4, kStThumbH + 4, 2, 0xFFF8D040u);
    char label[24];
    if (armed) std::snprintf(label, sizeof label, "Delete %d?", e.number);
    else if (e.level > 0) std::snprintf(label, sizeof label, "%d  Lv %d", e.number, e.level);
    else std::snprintf(label, sizeof label, "%d", e.number);
    const Text l = encode(label);
    c.text(l, x + (kStCellW - c.width(l)) / 2, y + kStThumbH + 3);
}
void states_render(Canvas& c) {
    const std::vector<StateEntry> list = states_list();
    c.window(0, 0, kSheetCols - 1, kSheetRows - 1);
    const Text title = encode(list.empty() ? "Save States"
                              : g_st_armed >= 0 ? "Tap it again to delete it."
                                                : "Tap: load. Hold: delete.");
    c.text(title, (kSheetW - c.width(title)) / 2, kStTitleY);
    c.arrow(10, kStTitleY + 4, false);   // the way back, as the pages' Back row
    {   // the save button
        const Art& a = art();
        std::uint32_t pal[16];
        button_palette(a.bg_pal[kFrameBank], g_st_save_down ? 1 : 0, pal);
        for (int r = 0; r < 3; ++r)
            for (int col = 0; col < 3; ++col) {
                int t;
                if (r == 0) t = col == 0 ? 0x11 : col == 2 ? 0x12 : 0x15;
                else if (r == 2) t = col == 0 ? 0x13 : col == 2 ? 0x14 : 0x16;
                else t = col == 0 ? 0x17 : col == 2 ? 0x18 : 0x05;
                c.tile4(kStSaveX + col * 8, kStSaveY + r * 8, &a.bg[static_cast<std::size_t>(t) * 32u], pal);
            }
        const int d = g_st_save_down ? 1 : 0;
        c.icon(kSaveIcon, kStSaveX + 4 + d, kStSaveY + 4 + d);
    }
    if (list.empty()) {
        const Text a = encode("No numbered states yet."), b = encode("The save button or L3+R saves one,");
        const Text d = encode("L3+L loads the latest.");
        c.text(a, (kSheetW - c.width(a)) / 2, 72);
        c.text(b, (kSheetW - c.width(b)) / 2, 96);
        c.text(d, (kSheetW - c.width(d)) / 2, 112);
        return;
    }
    if (g_st_sel >= static_cast<int>(list.size())) g_st_sel = static_cast<int>(list.size()) - 1;
    if (g_st_rows_outside) return;   // the rows and the arrows are the second screen's
    g_st_scroll = std::min(g_st_scroll, states_max_scroll(static_cast<int>(list.size())));
    c.set_clip(kStTop, kStBottom);
    const int first_row = static_cast<int>(g_st_scroll) / kStCellH;
    for (int i = first_row * kStCols; i < static_cast<int>(list.size()); ++i) {
        const int y = kStTop + (i / kStCols) * kStCellH - static_cast<int>(g_st_scroll);
        if (y >= kStBottom) break;
        states_cell(c, list[static_cast<std::size_t>(i)], i == g_st_sel, kStLeft + (i % kStCols) * kStCellW, y, true);
    }
    c.clear_clip();
    const float max = states_max_scroll(static_cast<int>(list.size()));
    if (g_st_scroll > 0) c.arrow(kSheetW - 16, kStTop, false);
    if (g_st_scroll < max) c.arrow(kSheetW - 16, kStBottom - 8, true);
}
// A touch on page 7 (the same down / move / up as the pages' rows).
void states_touch(int action, float x, float y) {
    const std::vector<StateEntry> list = states_list();
    const float max = states_max_scroll(static_cast<int>(list.size()));
    if (action == 0) {
        g_pressed = true;
        g_dragging = false;
        g_down_x = x; g_down_y = y; g_down_scroll = g_st_scroll;
        g_st_down = std::chrono::steady_clock::now();
        g_st_save_down = st_on_save(x, y);
        return;
    }
    if (!g_pressed) return;
    if (g_st_save_down) {   // the save button: pushed in until the finger leaves or lifts
        if (action == 1) { g_st_save_down = st_on_save(x, y); return; }
        g_pressed = false;
        g_st_save_down = false;
        if (action == 2 && st_on_save(x, y)) {
            menu_confirm_sound();
            states_save_new();
        }
        return;
    }
    if (action == 1) {
        if (!g_dragging && std::abs(y - g_down_y) > 4.0f) g_dragging = true;
        if (g_dragging) g_st_scroll = std::min(std::max(g_down_scroll - (y - g_down_y), 0.0f), max);
        return;
    }
    g_pressed = false;
    if (action != 2 || g_dragging) { g_dragging = false; return; }
    const bool hold = std::chrono::steady_clock::now() - g_st_down >= std::chrono::milliseconds(450);
    int i = -1;
    if (y >= kStTop && y < kStBottom && x >= kStLeft && x < kStLeft + kStCols * kStCellW) {
        const int col = static_cast<int>((x - kStLeft) / kStCellW);
        const int row = static_cast<int>((y - kStTop + g_st_scroll) / kStCellH);
        i = row * kStCols + col;
        if (i >= static_cast<int>(list.size())) i = -1;
    }
    if (g_st_armed >= 0) {   // marked: a tap on it deletes it, any other unmarks it
        if (i >= 0 && list[static_cast<std::size_t>(i)].number == g_st_armed && !hold)
            states_remove(g_st_armed);
        else
            g_st_armed = -1;
        return;
    }
    if (y < kStTop) { leave_page(); return; }
    if (i < 0) return;
    g_st_sel = i;
    if (hold) g_st_armed = list[static_cast<std::size_t>(i)].number;
    else states_pick(list, i);
}

// A sound for the second screen's button, played by the game's own sound
// effect routine 0x0814506C(id) (354 calls in the ROM with a constant id:
// 0xAD confirms, as the preparation screen's dispatch does; 0xB0 is the next
// most used, taken as the cancel). It is called where the game calls it,
// in the VBlank handler right after the game's tasks have run: 0x080020B8
// (called at 0x080005F4) only flips the byte 0x030032B8. With a sound
// pending, the hook flips it itself and runs the sound routine in its place,
// which returns to the handler as 0x080020B8 would have.
constexpr std::uint32_t kPlaySound = usa(0x0814506Cu);
constexpr std::uint32_t kAfterTasks = usa(0x080020B8u);
constexpr std::uint32_t kAfterTasksFlag = usa(0x030032B8u);   // what it flips
constexpr char kSoundHookId[] = "kol.menu-sound";
constexpr int kSoundOpen = 0xAD, kSoundClose = 0xB0;
std::atomic<int> g_sound_request{-1};

#if !defined(__ANDROID__)
// Desktop tools for the HD music mock-ups (README "Any song, from any
// state"), both off unless their variable is set:
// KOL_PLAY_SONG=n starts song n (1..32: the music) on the third call, through
// MP2K's m4aSongNumStart 0x0815C4E8, the routine the game's sound routine
// calls once its sound bit is set; player 0 then plays it as if the game had
// asked. KOL_MP2K_DUMP=path appends, every call, what tools/mockup/sound's
// capture.py reads over TCP: SoundInfo (from [0x03007FF0]) with its channels,
// the CGB channels and IO 0x04000060..8F, one record a frame.
constexpr std::uint32_t kSongStart = usa(0x0815C4E8u);
int song_test_take() {
    static int left = [] {
        const char* e = std::getenv("KOL_PLAY_SONG");
        return e ? std::atoi(e) : 0;
    }();
    static int calls = 0;
    if (left <= 0 || ++calls < 3) return -1;
    const int n = left;
    left = 0;
    std::fprintf(stderr, "song test: m4aSongNumStart(%d)\n", n);
    return n;
}
void mp2k_dump() {
    static FILE* f = [] {
        const char* e = std::getenv("KOL_MP2K_DUMP");
        return e ? std::fopen(e, "wb") : nullptr;
    }();
    if (!f) return;
    std::uint8_t rec[4 + 0xFB0 + 0x100 + 0x30] = {};
    const std::uint32_t si = bus_read_u32(0x03007FF0u);
    std::memcpy(rec, &si, 4);
    if ((si >> 24) == 2) {
        for (std::uint32_t i = 0; i < 0xFB0; ++i) rec[4 + i] = bus_read_u8(si + i);
        const std::uint32_t cgb = bus_read_u32(si + 0x1C);
        if ((cgb >> 24) == 2 || (cgb >> 24) == 3)
            for (std::uint32_t i = 0; i < 0x100; ++i) rec[4 + 0xFB0 + i] = bus_read_u8(cgb + i);
    }
    for (std::uint32_t i = 0; i < 0x30; ++i) rec[4 + 0xFB0 + 0x100 + i] = bus_read_u8(0x04000060u + i);
    std::fwrite(rec, sizeof rec, 1, f);
    std::fflush(f);
}
#endif

int on_after_tasks(std::uint32_t, int, ArmCpuState* cpu) {
    if (gbarecomp::runtime_excursion_active()) return 0;
    // VS over a network: the game runs on the other machine too, where no
    // menu sound is played into it (kol_vs_net): none here either.
    if (settings_net_match_on()) {
        g_sound_request.store(-1);
        return 0;
    }
#if !defined(__ANDROID__)
    mp2k_dump();
    const int song = song_test_take();
    if (song > 0) {
        bus_write_u8(kAfterTasksFlag, bus_read_u8(kAfterTasksFlag) ^ 1u);
        cpu->R[0] = static_cast<std::uint32_t>(song);
        cpu->R[15] = kSongStart;   // returns to the handler, as below
        return 1;
    }
#endif
    const int id = g_sound_request.exchange(-1);
    if (id < 0) return 0;
    bus_write_u8(kAfterTasksFlag, bus_read_u8(kAfterTasksFlag) ^ 1u);
    cpu->R[0] = static_cast<std::uint32_t>(id);
    cpu->R[15] = kPlaySound;   // r14 is still the handler's return
    return 1;
}

void write_pending_options();

int on_frame_hook(std::uint32_t, int, ArmCpuState* cpu) {
    // Inside the game, between its own frames: apply the queued writes to
    // the game's settings (and to the game's OPTION menu, if it is open, so
    // it does not write its older copy back on close). Declines the call,
    // unless Fast Attacks skips this tick of the sound driver.
    if (gbarecomp::runtime_excursion_active()) return 0;
    // (VS over a network: kept until the match ends; the other machine's
    // copy of this game would not get them.)
    if (!settings_net_match_on()) write_pending_options();
    return kol::fast_attack_on_sound_main(cpu) ? 1 : 0;
}

void write_pending_options() {
    std::lock_guard<std::mutex> lock(g_mu);
    if (!g_pending_mask) return;
    gba::GbaBus* bus = gbarecomp::active_bus();
    std::uint8_t* ew = bus ? bus->ewram_ptr() : nullptr;
    if (!ew) return;
    const std::uint32_t work = ew[kMenuWork - 0x02000000u] |
                               (ew[kMenuWork - 0x02000000u + 1] << 8) |
                               (ew[kMenuWork - 0x02000000u + 2] << 16) |
                               (static_cast<std::uint32_t>(ew[kMenuWork - 0x02000000u + 3]) << 24);
    const bool menu_open = work >= 0x02000000u && work + kMenuCopy + 8u < 0x02040000u;
    for (int i = 0; i < 8; ++i) {
        if (!(g_pending_mask & (1u << i))) continue;
        ew[kSettings - 0x02000000u + i] = g_pending[i];
        if (menu_open) ew[work - 0x02000000u + kMenuCopy + i] = g_pending[i];
    }
    std::fprintf(stderr, "menu: game options written (mask %02X)\n", g_pending_mask);
    g_pending_mask = 0;
}

// A button's colours: 0 as they are, 1 pressed in (a brightness decrease of 4/16,
// as the PPU computes one on 5-bit colours), 2 greyed (by their brightness).
void button_palette(const std::uint32_t* bar, int style, std::uint32_t* out) {
    for (int i = 0; i < 16; ++i) {
        const std::uint32_t v = bar[i];
        if (style == 1) {
            std::uint32_t o = v & 0xFF000000u;
            for (int sh = 0; sh <= 16; sh += 8) {
                std::uint32_t q = ((v >> sh) & 0xFFu) >> 3;
                q -= (q * 4u) >> 4;
                o |= ((q << 3) | (q >> 2)) << sh;
            }
            out[i] = o;
        } else if (style == 2) {
            const unsigned l = static_cast<unsigned>(std::lround(0.299f * ((v >> 16) & 0xFF) +
                                                                 0.587f * ((v >> 8) & 0xFF) +
                                                                 0.114f * (v & 0xFF)));
            out[i] = (v & 0xFF000000u) | (l << 16) | (l << 8) | l;
        } else {
            out[i] = v;
        }
    }
}


// ── A dialog over the menu (menu_dialog) ────────────────────────────────
// The game's window centred over the dimmed page: a title, the text wrapped,
// and buttons in the bottom bar's buttons' frame, pushed in while a finger is
// on one, as the bar's are; the hand points at the pad's choice.

struct DialogLayout {
    int c0, r0, c1, r1;                  // the window, in tiles
    std::vector<std::string> lines;      // the text, wrapped
    int text_y;
    std::vector<int> bx, bw;             // each button's x and width (pixels)
    int by;                              // the buttons' top
};
constexpr int kDlgButtonH = 24;

DialogLayout dialog_layout(Canvas& c) {
    DialogLayout L;
    L.c0 = 1; L.c1 = kSheetCols - 2;
    const int inner = (L.c1 - L.c0 + 1) * 8 - 24;
    // Words to lines (a '\n' in the text breaks one).
    std::string line, word;
    auto flush = [&](bool hard) {
        const std::string tryl = line.empty() ? word : word.empty() ? line : line + " " + word;
        if (!line.empty() && c.width(encode(tryl.c_str())) > inner) { L.lines.push_back(line); line = word; }
        else line = tryl;
        word.clear();
        if (hard) { L.lines.push_back(line); line.clear(); }
    };
    for (char ch : g_dlg.text) {
        if (ch == ' ') flush(false);
        else if (ch == '\n') flush(true);
        else word += ch;
    }
    flush(false);
    if (!line.empty()) L.lines.push_back(line);
    // Buttons: as wide as their label (+ 12 a side), in tiles, centred in a row.
    int total = 0;
    for (const std::string& b : g_dlg.buttons) {
        const int w = ((c.width(encode(b.c_str())) + 24 + 7) / 8) * 8;
        L.bw.push_back(w);
        total += w;
    }
    const int gap = 8;
    total += gap * std::max<int>(0, static_cast<int>(g_dlg.buttons.size()) - 1);
    const int body = 22 + 16 * static_cast<int>(L.lines.size()) + 6 + kDlgButtonH + 8;
    const int rows = std::min((body + 7) / 8 + 1, kSheetRows - 1);
    L.r0 = std::max(0, (kSheetRows - rows) / 2);
    L.r1 = L.r0 + rows - 1;
    L.text_y = L.r0 * 8 + 24;
    L.by = (L.r1 + 1) * 8 - 8 - kDlgButtonH;
    int x = (kSheetW - total) / 2;
    for (int w : L.bw) { L.bx.push_back(x); x += w + gap; }
    return L;
}

int dialog_button_at(Canvas& c, float x, float y) {
    const DialogLayout L = dialog_layout(c);
    for (std::size_t i = 0; i < L.bx.size(); ++i)
        if (x >= L.bx[i] && x < L.bx[i] + L.bw[i] && y >= L.by && y < L.by + kDlgButtonH)
            return static_cast<int>(i);
    return -1;
}

void dialog_render(Canvas& c, std::uint32_t* argb, const Art& a, int bob) {
    // The page under it, at half brightness.
    for (int i = 0; i < kSheetW * kSheetH; ++i)
        argb[i] = 0xFF000000u | ((argb[i] >> 1) & 0x7F7F7Fu);
    const DialogLayout L = dialog_layout(c);
    c.window(L.c0, L.r0, L.c1, L.r1);
    c.text(encode(g_dlg.title.c_str()), L.c0 * 8 + 12, L.r0 * 8 + 6);
    for (std::size_t i = 0; i < L.lines.size(); ++i)
        c.text(encode(L.lines[i].c_str()), L.c0 * 8 + 12, L.text_y + 16 * static_cast<int>(i));
    std::uint32_t up[16], down[16];
    button_palette(a.bg_pal[kFrameBank], 0, up);
    button_palette(a.bg_pal[kFrameBank], 1, down);
    for (std::size_t i = 0; i < L.bx.size(); ++i) {
        const bool pushed = g_dlg.pressed == static_cast<int>(i);
        const int cols = L.bw[i] / 8;
        for (int r = 0; r < 3; ++r)
            for (int col = 0; col < cols; ++col) {
                int t;
                if (r == 0) t = col == 0 ? 0x11 : col == cols - 1 ? 0x12 : 0x15;
                else if (r == 2) t = col == 0 ? 0x13 : col == cols - 1 ? 0x14 : 0x16;
                else t = col == 0 ? 0x17 : col == cols - 1 ? 0x18 : 0x05;
                c.tile4(L.bx[i] + col * 8, L.by + r * 8, &a.bg[static_cast<std::size_t>(t) * 32u],
                        pushed ? down : up);
            }
        const Text t = encode(g_dlg.buttons[i].c_str());
        const int off = pushed ? 1 : 0;   // the label goes in with the button, as the bar's icon does
        c.text(t, L.bx[i] + (L.bw[i] - c.width(t)) / 2 + off, L.by + 5 + off);
    }
    // Busy: the dots where the buttons go, a step each time the hand's bob
    // steps (133 ms; the picture is sent again then anyway).
    if (g_dlg.busy) {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now().time_since_epoch()).count();
        c.busy((kSheetW - 24) / 2, L.by + 8, static_cast<int>((ms / 133) % 6));
    }
    // The hand points at the pad's choice, bobbing as the menu's does.
    if (g_dlg.sel >= 0 && g_dlg.sel < static_cast<int>(L.bx.size()))
        c.hand(L.bx[g_dlg.sel] - kHandW - 1 + bob, L.by + 8);
}

// The login form (login_open), over the dimmed page: the menu's own window,
// rows 2-20, the labels where the menu's are.
constexpr int kLoginR0 = 2, kLoginR1 = 20;
constexpr int kLoginBoxX = 104, kLoginBoxW = kSheetW - 16 - kLoginBoxX, kLoginBoxH = 18;
constexpr int kLoginFieldY[2] = {44, 68};   // each field's text line
constexpr int kLoginMsgY = 94;
constexpr int kLoginButtonsY = (kLoginR1 + 1) * 8 - 8 - kDlgButtonH;

// The buttons' places (Log In, Cancel): x and width.
void login_buttons(Canvas& c, int bx[2], int bw[2]) {
    static const char* const kLabels[2] = {"Log In", "Cancel"};
    constexpr int gap = 8;
    for (int i = 0; i < 2; ++i) bw[i] = ((c.width(encode(kLabels[i])) + 24 + 7) / 8) * 8;
    bx[0] = (kSheetW - bw[0] - gap - bw[1]) / 2;
    bx[1] = bx[0] + bw[0] + gap;
}

void login_render(Canvas& c, std::uint32_t* argb, const Art& a, int bob) {
    for (int i = 0; i < kSheetW * kSheetH; ++i)
        argb[i] = 0xFF000000u | ((argb[i] >> 1) & 0x7F7F7Fu);
    c.window(0, kLoginR0, kSheetCols - 1, kLoginR1);
    c.text(encode("RetroAchievements"), kLabelX, kLoginR0 * 8 + 6);
    // The fields: a pale box, its text's end in view (the start dropped while
    // it is too long), a blinking bar after it in the field typed in.
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count();
    const bool caret_on = (ms / 532) % 2 == 0;
    static const char* const kNames[2] = {"Username", "Password"};
    for (int f = 0; f < 2; ++f) {
        const int y = kLoginFieldY[f];
        c.text(encode(kNames[f]), kLabelX, y);
        c.fill(kLoginBoxX, y - 1, kLoginBoxW, kLoginBoxH, 0xFFFFF6DCu);
        c.frame(kLoginBoxX, y - 1, kLoginBoxW, kLoginBoxH, 1, 0xFF5A3A1Eu);
        std::string s = f == 0 ? g_login.user : std::string(g_login.pass.size(), '*');
        Text t = encode(s.c_str());
        while (!t.codes.empty() && c.width(t) > kLoginBoxW - 10) t.codes.erase(t.codes.begin());
        const int w = c.text(t, kLoginBoxX + 4, y);
        if (g_login.sel == f && !g_login.busy && caret_on)
            c.fill(kLoginBoxX + 4 + w + 1, y + 2, 1, 12, 0xFF5A3A1Eu);
    }
    // What is under way or went wrong, else how to type: two lines at most.
    const std::string msg = g_login.busy ? std::string("Logging in...")
                          : !g_login.message.empty() ? g_login.message
                          : g_platform.keyboard_hint ? std::string(g_platform.keyboard_hint)
                                                     : std::string("Type with the keyboard.");
    {
        const int inner = kSheetW - 2 * kLabelX;
        std::vector<std::string> lines;
        std::string line, word;
        auto flush = [&]() {
            const std::string tryl = line.empty() ? word : word.empty() ? line : line + " " + word;
            if (!line.empty() && c.width(encode(tryl.c_str())) > inner) { lines.push_back(line); line = word; }
            else line = tryl;
            word.clear();
        };
        for (char ch : msg) {
            if (ch == ' ') flush();
            else word += ch;
        }
        flush();
        if (!line.empty()) lines.push_back(line);
        for (std::size_t i = 0; i < lines.size() && i < 2; ++i)
            c.text(encode(lines[i].c_str()), kLabelX, kLoginMsgY + 16 * static_cast<int>(i));
    }
    // Log In and Cancel, in the dialog's buttons.
    int bx[2], bw[2];
    login_buttons(c, bx, bw);
    std::uint32_t up[16];
    button_palette(a.bg_pal[kFrameBank], 0, up);
    static const char* const kLabels[2] = {"Log In", "Cancel"};
    for (int i = 0; i < 2; ++i) {
        const int cols = bw[i] / 8;
        for (int r = 0; r < 3; ++r)
            for (int col = 0; col < cols; ++col) {
                int tile;
                if (r == 0) tile = col == 0 ? 0x11 : col == cols - 1 ? 0x12 : 0x15;
                else if (r == 2) tile = col == 0 ? 0x13 : col == cols - 1 ? 0x14 : 0x16;
                else tile = col == 0 ? 0x17 : col == cols - 1 ? 0x18 : 0x05;
                c.tile4(bx[i] + col * 8, kLoginButtonsY + r * 8, &a.bg[static_cast<std::size_t>(tile) * 32u], up);
            }
        const Text t = encode(kLabels[i]);
        c.text(t, bx[i] + (bw[i] - c.width(t)) / 2, kLoginButtonsY + 5);
    }
    // The hand: at the field's label, or beside the button.
    if (g_login.sel < 2) c.hand(kLabelX - kHandW - 1 + bob, kLoginFieldY[g_login.sel] + 4);
    else c.hand(bx[g_login.sel - 2] - kHandW - 1 + bob, kLoginButtonsY + 8);
}

}  // namespace

bool menu_is_open() {
    std::lock_guard<std::mutex> lock(g_mu);
    return g_open;
}

// The game held while the menu is open, on every layout (asked 2026-11-23:
// the second screen's menu had dimmed a running game; now the picture stays
// as it is, held, so a change shows on it). After each change of a setting
// (settings_revision) the game runs kNudgeFrames frames with the music
// silent, so the picture is drawn again with it: most effects are set up
// in the frame hook, which a held game never reaches, and a view size is
// applied between frames. Those frames start from a state saved as the menu
// opened (the user's idea, the same day), so however many changes are made
// the game never gets further than one run of them from where it was held;
// a state loaded meanwhile (Save States) is saved again. Never in a network
// match (the other player's game would wait for this one).
// Those frames are not heard (asked 2026-11-26: a bit of sound played at
// each change, the same frames each time): the output is muted from the
// change until the game is held again (gba_audio_request_mute). The game is
// silent on either side, held, so nothing clicks.
}  // namespace kol
namespace gba {                            // gba_audio.h
void gba_audio_request_mute(bool on);
}
namespace kol {
namespace {
constexpr int kNudgeFrames = 4;
constexpr int kHoldSlot = 91;   // (kol_states: 90 is a picked load)
enum : int { kSnapNone, kSnapSaving, kSnapReady };
std::atomic<int> g_nudge{0};
std::atomic<unsigned> g_nudge_seen{0};
std::atomic<int> g_snap{kSnapNone};
// A load of it asked for and not yet made: the frames are counted from the
// load (the runner reaches the point where it can load a frame or two on).
std::atomic<bool> g_load_pending{false};

const std::string& hold_path() {
    static const std::string p = [] {
        const std::string dir = settings_dir();
        // Not "*.state": Android's Files app shows those (SavesProvider).
        if (!dir.empty()) return dir + "/menu_hold_state.tmp";
        std::error_code ec;
        const auto tmp = std::filesystem::temp_directory_path(ec);
        return ec ? std::string() : (tmp / "kol_menu_hold_state.tmp").string();
    }();
    return p;
}

void nudge_mute(bool on) {
    static bool muted = false;   // (asked about 100 times a second)
    if (on == muted) return;
    muted = on;
    gba::gba_audio_request_mute(on);
}
}  // namespace

int menu_pause_query() {
    const unsigned rev = settings_revision();
    if (!g_open.load(std::memory_order_relaxed) || settings_net_match_on()) {
        g_nudge_seen.store(rev, std::memory_order_relaxed);
        g_nudge.store(0, std::memory_order_relaxed);
        g_snap.store(kSnapNone, std::memory_order_relaxed);
        nudge_mute(false);
        return 0;
    }
    // In a VS Computer match the game is held too, but no state is taken or
    // loaded (vs_match_on): a change runs its frames on from where it is.
    const bool vs = vs_match_on();
    if (g_snap.load(std::memory_order_relaxed) == kSnapNone && !hold_path().empty() && !vs) {
        {
            std::lock_guard<std::mutex> lock(g_mu);
            g_session_mask = 0;
        }
        g_snap.store(kSnapSaving, std::memory_order_relaxed);
        gbarecomp::runtime_request_state_save(kHoldSlot);
    }
    if (g_nudge_seen.exchange(rev, std::memory_order_relaxed) != rev) {
        g_nudge.store(kNudgeFrames, std::memory_order_relaxed);
        if (g_snap.load(std::memory_order_relaxed) == kSnapReady && !vs) {
            {
                std::lock_guard<std::mutex> lock(g_mu);
                for (int i = 0; i < 8; ++i)
                    if (g_session_mask & (1u << i)) {
                        g_pending[i] = g_session[i];
                        g_pending_mask = static_cast<std::uint8_t>(g_pending_mask | (1u << i));
                    }
            }
            g_load_pending.store(true, std::memory_order_relaxed);
            gbarecomp::runtime_request_state_load(kHoldSlot);
        }
    }
    const bool nudging = g_nudge.load(std::memory_order_relaxed) > 0;
    nudge_mute(nudging);   // held again: the next sound heard is the game's own
    return nudging ? 0 : 1;
}

const char* menu_hold_state_path(int slot) {
    if (slot != kHoldSlot || hold_path().empty()) return nullptr;
    g_load_pending.store(false, std::memory_order_relaxed);   // (asked as it is saved or loaded)
    return hold_path().c_str();
}

bool menu_hold_saved(const char* path) {
    if (!path || hold_path().empty() || hold_path() != path) return false;
    int saving = kSnapSaving;
    g_snap.compare_exchange_strong(saving, kSnapReady, std::memory_order_relaxed);
    return true;
}

void menu_hold_forget() { g_snap.store(kSnapNone, std::memory_order_relaxed); }

void menu_frame_tick() {
    // Once a guest frame (the frame hook can run twice in one: after a load,
    // a view-size change).
    static std::uint64_t last = ~0ull;
    const gba::GbaPpu* ppu = gbarecomp::active_ppu();
    const std::uint64_t frame = ppu ? ppu->frame_count() : 0;
    const int n = g_nudge.load(std::memory_order_relaxed);
    if (n > 0 && frame != last && !g_load_pending.load(std::memory_order_relaxed))
        g_nudge.store(n - 1, std::memory_order_relaxed);
    last = frame;
    settings_music_quiet(n > 0);
}

// The top screen's frame while the menu has the focus (2026-11-23: the
// user's pick E of five mock-ups; the picture is no longer dimmed): the
// OPTION window's own border (tiles 0x11-0x18, bank 4: dark, yellow, olive),
// its outer 3 pixels only (at kFrameScale), laid round the picture at the view's size as the
// game lays it round a window, steady (a blink was tried the same day and
// taken out). Present time only (gbarecomp's overlays): frames and
// screenshots of the game never have it.
namespace {
// The tiles drawn at twice their size (asked the same day): each of the
// border's three lines two pixels of the picture, 6 in all.
constexpr int kFrameScale = 2;
constexpr int kFrameDepth = 3 * kFrameScale;
std::vector<std::uint32_t> g_frame_px;
int g_frame_w = 0, g_frame_h = 0;
unsigned g_frame_version = 0;

void build_focus_frame(const Art& a, int w, int h) {
    g_frame_px.assign(static_cast<std::size_t>(w) * h, 0u);
    const std::uint32_t* pal = a.bg_pal[kFrameBank];
    // One tile at (x0, y0), its pixels inside the picture and within the
    // border's depth of its edge.
    constexpr int T = 8 * kFrameScale;   // a tile's size as drawn
    auto tile = [&](int x0, int y0, int t) {
        const std::uint8_t* src = &a.bg[static_cast<std::size_t>(t) * 32u];
        for (int y = 0; y < T; ++y)
            for (int x = 0; x < T; ++x) {
                const int gx = x0 + x, gy = y0 + y;
                if (gx < 0 || gy < 0 || gx >= w || gy >= h) continue;
                if (std::min(std::min(gx, gy), std::min(w - 1 - gx, h - 1 - gy)) >= kFrameDepth) continue;
                const int sx = x / kFrameScale, sy = y / kFrameScale;
                const std::uint8_t b = src[sy * 4 + sx / 2];
                const int i = (sx & 1) ? (b >> 4) : (b & 0xF);
                if (i) g_frame_px[static_cast<std::size_t>(gy) * w + gx] = pal[i] | 0xFF000000u;
            }
    };
    for (int x = T; x < w - T; x += T) {   // the edges first, the corners over their ends
        tile(x, 0, 0x15);
        tile(x, h - T, 0x16);
    }
    for (int y = T; y < h - T; y += T) {
        tile(0, y, 0x17);
        tile(w - T, y, 0x18);
    }
    tile(0, 0, 0x11);
    tile(w - T, 0, 0x12);
    tile(0, h - T, 0x13);
    tile(w - T, h - T, 0x14);
    g_frame_w = w;
    g_frame_h = h;
    ++g_frame_version;
}
}  // namespace

bool menu_focus_frame(gbarecomp::PresentOverlay* out) {
    if (!g_open.load(std::memory_order_relaxed)) return false;
    const int w = gbarecomp::g_present_frame_view[2], h = gbarecomp::g_present_frame_view[3];
    const int* r = gbarecomp::g_present_picture_rect;
    const Art& a = art();
    if (!a.ok || w < 16 || h < 16 || r[2] <= 0 || r[3] <= 0) return false;
    if (w != g_frame_w || h != g_frame_h) build_focus_frame(a, w, h);
    out->argb = g_frame_px.data();
    out->w = w;
    out->h = h;
    out->x = r[0];
    out->y = r[1];
    out->dw = r[2];
    out->dh = r[3];
    out->version = g_frame_version;
    return true;
}

int menu_focus_frame_provider(gbarecomp::PresentOverlay* out, int max, int, int) {
    return max >= 1 && menu_focus_frame(out) ? 1 : 0;
}

void menu_confirm_sound() { g_sound_request.store(kSoundOpen); }
void menu_cancel_sound() { g_sound_request.store(kSoundClose); }

bool menu_toggle() {
    std::lock_guard<std::mutex> lock(g_mu);
    // Nothing to draw it with: not opened (it held the game, unseen).
    if (!g_open && !art().ok) {
        static bool told = false;
        if (!told) std::fprintf(stderr, "menu: not opened: the cartridge's art could not be read\n");
        told = true;
        return false;
    }
    g_open = !g_open;
    if (!g_open && g_login.up) login_close();   // (the host stops taking typed text)
    g_sound_request.store(g_open ? kSoundOpen : kSoundClose);   // the game's confirm / cancel
    // It opens where it was closed: the same page (a submenu too), row and
    // scroll. Resetting only the page put the hand on the main page's row
    // with the submenu's row number.
    if (g_open) g_value_help = false;
    g_pressed = g_dragging = false;
    return g_open;
}

bool menu_pad_toggle() {
    const bool open = menu_toggle();
    g_dirty.store(true, std::memory_order_release);
    return open;
}

void menu_touch(int action, float x, float y) {
    const Art& a = art();
    if (!a.ok) return;
    {   // A dialog takes every touch: a button pushes in under the finger and
        // acts when the finger lifts on it, as the bottom bar's do.
        std::function<void(int)> fire;
        int idx = -1;
        bool handled = false, cancel = false;
        {
            std::lock_guard<std::mutex> lock(g_mu);
            if (g_open && g_dlg.up) {
                handled = true;
                Canvas m(a, nullptr, 0, 0);
                const int at = dialog_button_at(m, x, y);
                if (action == 0) {
                    g_dlg.pressed = at;
                    if (at >= 0) g_dlg.sel = at;
                } else if (action == 1) {
                    if (g_dlg.pressed >= 0 && at != g_dlg.pressed) g_dlg.pressed = -1;
                } else {
                    const int was = g_dlg.pressed;
                    g_dlg.pressed = -1;
                    if (action == 2 && was >= 0 && at == was) {
                        idx = was;
                        cancel = was == g_dlg.cancel;
                        fire = std::move(g_dlg.done);
                        g_dlg.up = false;
                    }
                }
                g_dirty.store(true, std::memory_order_release);
            }
        }
        if (idx >= 0) {
            if (cancel) menu_cancel_sound();
            else menu_confirm_sound();
            if (fire) fire(idx);
        }
        if (handled) return;
    }
    std::lock_guard<std::mutex> lock(g_mu);
    if (!g_open) return;
    if (g_page == 7) { states_touch(action, x, y); return; }
    if (action == 0) {
        g_pressed = true;
        g_dragging = false;
        g_down_x = x; g_down_y = y; g_down_scroll = g_scroll;
        return;
    }
    if (!g_pressed) return;
    if (action == 1) {
        if (!g_dragging && std::abs(y - g_down_y) > 4.0f) g_dragging = true;
        if (g_dragging)
            g_scroll = std::min(std::max(g_down_scroll - (y - g_down_y), 0.0f), max_scroll());
        return;
    }
    g_pressed = false;
    if (action != 2 || g_dragging) {
        // Settle on whole rows, as the game's window only ever shows.
        g_scroll = std::min(std::max(static_cast<float>(static_cast<int>(g_scroll / kRowH + 0.5f) * kRowH),
                                     0.0f), max_scroll());
        g_dragging = false;
        return;
    }
    // A tap. The arrows scroll a row; a row is selected, and its value steps
    // when the tap lands on the value.
    int n = 0;
    const Row* r = rows(&n);
    if (y >= kListTop && y < kListBottom) {
        if (x >= 216 && y >= kListBottom - 16 && g_scroll < max_scroll()) {
            g_scroll = std::min(g_scroll + kRowH, max_scroll());
            return;
        }
        if (x >= 216 && y < kListTop + 16 && g_scroll > 0) {
            g_scroll = std::max(g_scroll - kRowH, 0.0f);
            return;
        }
        const int i = static_cast<int>((y - kListTop + g_scroll) / kRowH);
        if (i < 0 || i >= n || !selectable(r[i])) return;
        const bool on_value = x >= kValueX - 8 || r[i].kind == Kind::Page ||
                              r[i].kind == Kind::Back;
        const bool was = g_sel == i;
        g_sel = i;
        g_value_help = false;
        if (on_value || was) {
            step_value(a, r[i]);
            g_value_help = r[i].kind == Kind::Game;
        }
    }
}

namespace {

// The hand bobs toward its row: 0, 1, 2, 1 pixels, a step every 133 ms (a
// 32-frame cycle). The picture is sent again whenever the step changes.
int hand_bob() {
    static constexpr int kBob[4] = {0, 1, 2, 1};
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count();
    return kBob[(ms / 133) % 4];
}
std::atomic<int> g_bob_drawn{-1};

// Keep the selected row inside the visible band.
void follow_selection() {
    const float top = static_cast<float>(g_sel * kRowH);
    const float band = static_cast<float>(kListBottom - kListTop);
    if (top < g_scroll) g_scroll = top;
    if (top + kRowH > g_scroll + band) g_scroll = top + kRowH - band;
    g_scroll = std::min(std::max(g_scroll, 0.0f), max_scroll());
}

void move_selection(int dir) {
    int n = 0;
    const Row* r = rows(&n);
    int i = g_sel;
    for (int k = 0; k < n; ++k) {
        i = (i + dir + n) % n;
        if (selectable(r[i])) break;
    }
    g_sel = i;
    g_value_help = false;
    follow_selection();
}

std::atomic<bool> g_mouse_back{false};   // a right click, for the next poll (menu_mouse_back)
}  // namespace

std::uint16_t menu_filter_keys(std::uint16_t keyinput) {
    // While the menu is open the pad drives it and the game sees nothing
    // pressed. A press acts at once; up, down, left and right repeat when held
    // (after 300 ms, every 80 ms), timed by the clock because the input is
    // polled more than once a frame.
    using clock = std::chrono::steady_clock;
    // A button held while the menu was open stays hidden from the game until
    // it is released: the B that closes the menu must not also reach the game.
    static std::uint16_t prev = 0x03FFu;
    static std::uint16_t swallowed = 0;
    static clock::time_point next_repeat[10];
    const Art& a = art();
    std::unique_lock<std::mutex> lock(g_mu);
    // The mouse's right click (menu_mouse_back): B for this poll, as the pad's.
    if (g_mouse_back.exchange(false) && g_open && a.ok) keyinput = static_cast<std::uint16_t>(keyinput & ~0x0002u);
    const std::uint16_t held = static_cast<std::uint16_t>(~keyinput & 0x03FFu);
    if (!g_open || !a.ok) {
        swallowed &= held;
        prev = keyinput;
        return static_cast<std::uint16_t>(keyinput | swallowed);
    }
    swallowed |= held;
    const auto now = clock::now();
    const std::uint16_t was = static_cast<std::uint16_t>(~prev & 0x03FFu);
    prev = keyinput;
    auto fired = [&](int bit, bool repeats) {
        const bool down = held & (1u << bit);
        if (!down) return false;
        if (!(was & (1u << bit))) {
            next_repeat[bit] = now + std::chrono::milliseconds(300);
            return true;
        }
        if (repeats && now >= next_repeat[bit]) {
            next_repeat[bit] = now + std::chrono::milliseconds(80);
            return true;
        }
        return false;
    };
    if (g_platform.page_up && g_platform.page_up()) {   // the platform's page (MenuPlatform::page_up)
        if (fired(6, true)) g_platform.page_scroll(-1, false);
        if (fired(7, true)) g_platform.page_scroll(+1, false);
        if (fired(9, true) || fired(5, true)) g_platform.page_scroll(-1, true);   // L, left
        if (fired(8, true) || fired(4, true)) g_platform.page_scroll(+1, true);   // R, right
        if (fired(1, false) || fired(0, false)) {                                 // B, A
            menu_cancel_sound();
            g_platform.page_close();
        }
        return 0x03FFu;
    }
    if (g_login.up && !g_dlg.up) {   // the login form (login_open): only the pad's keys reach here
        login_poll();
        const int was_sel = g_login.sel;
        const bool was_up = g_login.up, was_busy = g_login.busy;
        if (fired(6, true)) login_nav(LoginKey::Up);
        if (fired(7, true)) login_nav(LoginKey::Down);
        if (fired(5, true)) login_nav(LoginKey::Left);
        if (fired(4, true)) login_nav(LoginKey::Right);
        if (fired(0, false)) login_press(true);          // A
        else if (fired(3, false)) login_submit();         // Start
        else if (fired(1, false)) {                       // B
            menu_cancel_sound();
            login_close();
        }
        if (g_login.sel != was_sel || g_login.up != was_up || g_login.busy != was_busy)
            g_dirty.store(true, std::memory_order_release);
        return 0x03FFu;
    }
    if (g_dlg.up) {   // the dialog: left/right move the hand, A presses, B cancels
        if (g_dlg.busy) return 0x03FFu;   // nothing to press until the work answers
        const int n = static_cast<int>(g_dlg.buttons.size());
        bool changed = false, close = false;
        int idx = -1;
        if (fired(5, true) && g_dlg.sel > 0) { --g_dlg.sel; changed = true; }
        if (fired(4, true) && g_dlg.sel < n - 1) { ++g_dlg.sel; changed = true; }
        if (fired(0, false)) { idx = g_dlg.sel; close = true; }
        else if (fired(1, false)) { idx = g_dlg.cancel; close = true; }
        if (!close) {
            if (changed) g_dirty.store(true, std::memory_order_release);
            return 0x03FFu;
        }
        const bool cancel = idx == g_dlg.cancel;
        std::function<void(int)> fire = std::move(g_dlg.done);
        g_dlg.up = false;
        g_dirty.store(true, std::memory_order_release);
        lock.unlock();
        if (cancel) menu_cancel_sound();
        else menu_confirm_sound();
        if (fire) fire(idx);
        return 0x03FFu;
    }
    if (g_page == 7) {   // Save States: the D-pad moves in the grid, A loads, B goes back
        const std::vector<StateEntry> list = states_list();
        const int count = static_cast<int>(list.size());
        int sel = g_st_sel;
        if (fired(6, true)) sel -= kStCols;
        if (fired(7, true)) sel += kStCols;
        if (fired(5, true)) sel -= 1;
        if (fired(4, true)) sel += 1;
        if (count > 0) sel = std::min(std::max(sel, 0), count - 1);
        const bool moved = sel != g_st_sel;
        g_st_sel = sel;
        if (moved) { states_follow(count); g_st_armed = -1; }
        bool changed = moved;
        const int at = count > 0 ? list[static_cast<std::size_t>(g_st_sel)].number : -1;
        if (fired(2, false) && count > 0) { g_st_armed = g_st_armed == at ? -1 : at; changed = true; }   // Select
        if (fired(8, false)) { menu_confirm_sound(); states_save_new(); changed = true; }   // R: save
        if (fired(0, false) && count > 0) {                                                             // A
            if (g_st_armed == at) states_remove(at);
            else states_pick(list, g_st_sel);
            changed = true;
        }
        if (fired(1, false)) {                                                                          // B
            if (g_st_armed >= 0) g_st_armed = -1;
            else leave_page();
            changed = true;
        }
        if (changed) g_dirty.store(true, std::memory_order_release);
        return 0x03FFu;
    }
    int n = 0;
    const Row* r = rows(&n);
    if (g_sel >= n) g_sel = 0;
    bool changed = false;
    if (fired(6, true)) { move_selection(-1); changed = true; }         // up
    if (fired(7, true)) { move_selection(+1); changed = true; }         // down
    const Row& sel = r[g_sel];
    const bool page_row = sel.kind == Kind::Page || sel.kind == Kind::Back;
    if (fired(4, true) && !page_row) { step_value(a, sel, +1); g_value_help = sel.kind == Kind::Game; changed = true; }
    if (fired(5, true) && !page_row) { step_value(a, sel, -1); g_value_help = sel.kind == Kind::Game; changed = true; }
    // R and L: ten maps at a time on the battle map's row.
    if (sel.kind == Kind::Map && fired(8, true)) { step_value(a, sel, +10); changed = true; }
    if (sel.kind == Kind::Map && fired(9, true)) { step_value(a, sel, -10); changed = true; }
    if (fired(0, false)) {                                              // A
        step_value(a, sel, +1);
        g_value_help = sel.kind == Kind::Game;
        if (page_row) follow_selection();
        changed = true;
    }
    if (fired(1, false)) {                                              // B
        if (g_page != 0) leave_page();
        else g_open = false;
        changed = true;
    }
    if (changed) g_dirty.store(true, std::memory_order_release);
    return 0x03FFu;
}

// ── The mouse (kol_mouse; the desktop, Mouse Control on) ────────────────
// Asked 2026-12-08: "Make our own custom options menu compatible with mouse
// control". The pointer is the hand: the row under it takes it (no scroll:
// the rows rest on whole rows), and a click is then Android's tap on the
// selected row, which is A on it (menu_touch: a page opens, a value steps
// forward, wrapping); a drag scrolls as a finger does, and a long press on a
// save state marks it for deleting. The wheel moves the hand a row and
// stops at the ends. The right button is B, through the pad's own handling
// (menu_filter_keys), so every page goes back as it does with the pad.
namespace {
std::atomic<int> g_scr_x{0}, g_scr_y{0}, g_scr_w{0}, g_scr_h{0};
int g_login_down = -1;   // the login item the left button went down on

// The login form's item under (x, y): 0, 1 the fields, 2 Log In, 3 Cancel; -1 none.
int login_item_at(float x, float y) {
    if (x < 8 || x >= kSheetW - 8) return -1;
    for (int f = 0; f < 2; ++f)
        if (y >= kLoginFieldY[f] - 3 && y < kLoginFieldY[f] - 1 + kLoginBoxH + 2) return f;
    Canvas m(art(), nullptr, 0, 0);
    int bx[2], bw[2];
    login_buttons(m, bx, bw);
    for (int i = 0; i < 2; ++i)
        if (x >= bx[i] && x < bx[i] + bw[i] && y >= kLoginButtonsY && y < kLoginButtonsY + kDlgButtonH) return 2 + i;
    return -1;
}

// The save state under (x, y) on page 7, or -1.
int states_cell_at(float x, float y, int count) {
    if (y < kStTop || y >= kStBottom || x < kStLeft || x >= kStLeft + kStCols * kStCellW) return -1;
    const int i = static_cast<int>((y - kStTop + g_st_scroll) / kStCellH) * kStCols +
                  static_cast<int>((x - kStLeft) / kStCellW);
    return i < count ? i : -1;
}

bool platform_page_up() { return g_platform.page_up && g_platform.page_up(); }
}  // namespace

void menu_set_screen_rect(int x, int y, int w, int h) {
    g_scr_x.store(x);
    g_scr_y.store(y);
    g_scr_h.store(h);
    g_scr_w.store(w);
}

bool menu_point(int px, int py, float* x, float* y) {
    const int w = g_scr_w.load(), h = g_scr_h.load();
    if (w <= 0 || h <= 0) return false;
    *x = (static_cast<float>(px - g_scr_x.load()) + 0.5f) * static_cast<float>(kSheetW) / static_cast<float>(w);
    *y = (static_cast<float>(py - g_scr_y.load()) + 0.5f) * static_cast<float>(kSheetH) / static_cast<float>(h);
    return true;
}

void menu_mouse_hover(float x, float y) {
    if (!art().ok) return;
    std::lock_guard<std::mutex> lock(g_mu);
    if (!g_open || platform_page_up() || x < 0 || x >= kSheetW || y < 0 || y >= kSheetH) return;
    bool changed = false;
    if (g_dlg.up) {
        if (g_dlg.busy) return;
        Canvas m(art(), nullptr, 0, 0);
        const int at = dialog_button_at(m, x, y);
        if (at >= 0 && at != g_dlg.sel) {
            g_dlg.sel = at;
            changed = true;
        }
    } else if (g_login.up) {
        const int at = login_item_at(x, y);
        if (at >= 0 && at != g_login.sel && !g_login.busy) {
            g_login.sel = at;
            if (at < 2) g_login.field = at;
            changed = true;
        }
    } else if (g_page == 7) {
        const int at = states_cell_at(x, y, static_cast<int>(states_list().size()));
        if (at >= 0 && at != g_st_sel) {
            g_st_sel = at;
            changed = true;
        }
    } else if (y >= kListTop && y < kListBottom) {
        int n = 0;
        const Row* r = rows(&n);
        const int i = static_cast<int>((y - kListTop + g_scroll) / kRowH);
        if (i >= 0 && i < n && i != g_sel && selectable(r[i])) {
            g_sel = i;
            g_value_help = false;
            changed = true;
        }
    }
    if (changed) g_dirty.store(true, std::memory_order_release);
}

void menu_mouse_button(int action, float x, float y) {
    {
        std::lock_guard<std::mutex> lock(g_mu);
        if (!g_open || !art().ok || platform_page_up()) return;   // the licenses: B, Escape, the wheel
        if (g_dlg.up && g_dlg.busy) return;                       // nothing to press until the work answers
        if (g_login.up && !g_dlg.up) {
            const int at = login_item_at(x, y);
            if (action == 0) {
                g_login_down = at;
                return;
            }
            if (action != 2) return;
            const int down = g_login_down;
            g_login_down = -1;
            if (at < 0 || at != down) return;
            g_login.sel = at;
            if (at < 2) {
                if (!g_login.busy) g_login.field = at;   // the keyboard types there
            } else if (at == 2) {
                login_submit();
            } else {
                menu_cancel_sound();
                login_close();
            }
            g_dirty.store(true, std::memory_order_release);
            return;
        }
    }
    menu_touch(action, x, y);
    g_dirty.store(true, std::memory_order_release);
}

void menu_mouse_wheel(int steps) {
    if (steps == 0 || !art().ok) return;
    std::lock_guard<std::mutex> lock(g_mu);
    if (!g_open || platform_page_up()) return;   // the licenses take the wheel themselves
    const int dir = steps > 0 ? -1 : 1;          // + is up: toward the first
    const int count = std::abs(steps);
    if (g_dlg.up) {   // the buttons, left to right
        if (g_dlg.busy) return;
        const int n = static_cast<int>(g_dlg.buttons.size());
        g_dlg.sel = std::clamp(g_dlg.sel + dir * count, 0, std::max(0, n - 1));
    } else if (g_login.up) {
        for (int k = 0; k < count; ++k) login_nav(dir < 0 ? LoginKey::Up : LoginKey::Down);
    } else if (g_page == 7) {
        const int n = static_cast<int>(states_list().size());
        if (n <= 0) return;
        const int sel = std::clamp(g_st_sel + dir * count * kStCols, 0, n - 1);
        if (sel != g_st_sel) {
            g_st_sel = sel;
            g_st_armed = -1;
            states_follow(n);
        }
    } else {
        int n = 0;
        const Row* r = rows(&n);
        for (int k = 0; k < count; ++k) {
            int i = g_sel + dir;
            while (i >= 0 && i < n && !selectable(r[i])) i += dir;
            if (i < 0 || i >= n) break;
            g_sel = i;
        }
        g_value_help = false;
        follow_selection();
    }
    g_dirty.store(true, std::memory_order_release);
}

void menu_mouse_back() { g_mouse_back.store(true); }

void menu_open_states() {
    {
        std::lock_guard<std::mutex> lock(g_mu);
        if (g_open && g_page == 7) {
            g_open = false;
            g_sound_request.store(kSoundClose);
        } else {
            // Back from it goes to the main page's Save States row.
            g_states_parent = 0;
            g_open = true;
            g_page = 7;
            g_sel = 0;
            g_st_sel = 0;
            states_scroll_to(0);
            g_st_armed = -1;
            g_value_help = false;
            g_pressed = g_dragging = false;
            g_sound_request.store(kSoundOpen);
        }
    }
    g_dirty.store(true, std::memory_order_release);
}

// The thumbnails, one at a time and off every thread that draws: the one nearest
// the grid's place first. It ends when none is left or the page has gone.
static void states_thumb_worker() {
    for (;;) {
        int number = -1;
        {
            std::lock_guard<std::mutex> lock(g_mu);
            if (g_open && g_page == 7) {
                const std::vector<StateEntry> list = states_list();
                const int at = static_cast<int>(g_st_scroll) / kStCellH * kStCols;
                int best = -1;
                for (int i = 0; i < static_cast<int>(list.size()); ++i) {
                    if (g_thumbs.count(list[static_cast<std::size_t>(i)].number)) continue;
                    if (best < 0 || std::abs(i - at) < std::abs(best - at)) best = i;
                }
                if (best >= 0) number = list[static_cast<std::size_t>(best)].number;
            }
            if (number < 0) { g_st_worker = false; return; }
        }
        Thumb t;
        if (!states_thumb(number, kStThumbW, kStThumbH, &t.argb, &t.w, &t.h)) t = Thumb{};
        {
            std::lock_guard<std::mutex> lock(g_mu);
            g_thumbs.emplace(number, std::move(t));
        }
        g_dirty.store(true, std::memory_order_release);
    }
}

bool menu_states_info(int* info) {
    std::lock_guard<std::mutex> lock(g_mu);
    if (!g_open || g_page != 7 || !g_st_rows_outside) return false;
    const std::vector<StateEntry> list = states_list();
    const int count = static_cast<int>(list.size());
    const int shown[4] = {g_st_sel, g_st_armed, count, static_cast<int>(g_thumbs.size())};
    if (!std::equal(shown, shown + 4, g_st_shown)) {
        std::copy(shown, shown + 4, g_st_shown);
        ++g_st_version;
    }
    const bool missing = std::any_of(list.begin(), list.end(), [](const StateEntry& e) {
        return g_thumbs.count(e.number) == 0;
    });
    if (!g_st_worker && missing) {
        g_st_worker = true;
        std::thread(states_thumb_worker).detach();
    }
    info[0] = (count + kStCols - 1) / kStCols;
    info[1] = g_st_version;
    info[2] = g_st_target_seq;
    info[3] = static_cast<int>(g_st_target);
    info[4] = kStTop;
    info[5] = kStBottom;
    info[6] = kStCellH;
    return true;
}

bool menu_states_row(int row, std::uint32_t* argb) {
    const Art& a = art();
    if (!a.ok || !argb || row < 0) return false;
    std::lock_guard<std::mutex> lock(g_mu);
    const std::vector<StateEntry> list = states_list();
    const int first = row * kStCols;
    if (first >= static_cast<int>(list.size())) return false;
    std::fill(argb, argb + kSheetW * kStCellH, 0u);
    Canvas c(a, argb, kSheetW, kStCellH);
    c.clear_clip();
    for (int i = first; i < first + kStCols && i < static_cast<int>(list.size()); ++i)
        states_cell(c, list[static_cast<std::size_t>(i)], i == g_st_sel, kStLeft + (i - first) * kStCellW, 0, false);
    return true;
}

void menu_states_scroll(float scroll) {
    std::lock_guard<std::mutex> lock(g_mu);
    g_st_scroll = scroll;
}

bool menu_take_dirty() {
    const bool bob = menu_is_open() && hand_bob() != g_bob_drawn.load(std::memory_order_relaxed);
    // The Achievements page redraws as the account or the list changes.
    static std::atomic<int> ra_seen{-1};
    const int ra = cheevos_version();
    const bool ra_changed = menu_is_open() && ra_seen.exchange(ra) != ra;
    // A shader preset loads (or fails) on the render thread: its row changes.
    static std::atomic<int> sh_seen{0};
    const int sh = (shaders_status() + 2) * 64 + (shaders_status(1) + 2) * 8 + shaders_download_state();
    const bool sh_changed = menu_is_open() && sh_seen.exchange(sh) != sh;
    return g_dirty.exchange(false, std::memory_order_acq_rel) || bob || ra_changed || sh_changed;
}

bool menu_render(std::uint32_t* argb) {
    const Art& a = art();
    if (!a.ok || !argb) return false;
    std::lock_guard<std::mutex> lock(g_mu);
    std::fill(argb, argb + kSheetW * kSheetH, 0xFF000000u);
    Canvas c(a, argb, kSheetW, kSheetH);
    if (g_page == 7) {
        states_render(c);
        return true;
    }
    if (g_page == 8) ra_rebuild();   // before any row is held
    if (g_page == 13 && (g_sh_dirty || g_sh_rows.empty() || g_sh_built_status != shaders_status(g_sh_screen))) {
        sh_rebuild();
        sel_selectable(g_sh_rows, g_sel);
    }
    if (g_page == 14 && (g_sp_dirty || g_sp_rows.empty() || g_sp_names.size() != shaders_params(g_sh_screen).size())) {
        sp_rebuild();
        g_sel = std::min(g_sel, static_cast<int>(g_sp_rows.size()) - 1);
    }
    // The OPTION window, its tab over the top edge as the game has it.
    c.window(1, kWinTop, kSheetCols - 1, kWinBottomRow);
    c.option_tab(2, kWinTop);
    int n = 0;
    const Row* r = rows(&n);
    if (g_sel >= n) g_sel = 0;
    // A row that went grey under the hand (Alt+Enter on Window Size): the
    // hand goes to the row above.
    while (g_sel > 0 && !selectable(r[g_sel])) --g_sel;
    // The rows, clipped to the window's inner band.
    c.set_clip(kListTop, kListBottom);
    const int first = static_cast<int>(g_scroll) / kRowH;
    for (int i = first; i < n && i <= first + 8; ++i) {
        const int y = kListTop + i * kRowH - static_cast<int>(g_scroll);
        const Row& row = r[i];
        if (row.kind == Kind::Heading) {
            const Text t = encode(row.name);
            c.text(t, (kSheetW - c.width(t)) / 2, y);
            continue;
        }
        Text name = row.kind == Kind::Game ? a.opts[row.id].name : encode(row.name);
        if (row.kind == Kind::Cheevo) {
            // An achievement's title is cut to the label's column, with "..."
            const Text value = value_text(a, row);
            const int room = kSheetW - 16 - c.width(value) - 6 - kLabelX - (row.id >= kCheevoEntry ? 20 : 0);
            if (c.width(name) > room) {
                const Text dots = encode("...");
                while (!name.codes.empty() && c.width(name) + c.width(dots) > room) name.codes.pop_back();
                name.codes.insert(name.codes.end(), dots.codes.begin(), dots.codes.end());
            }
            // An achievement: its badge, 16 x 16, before the title.
            int tx = kLabelX;
            const std::size_t ei = static_cast<std::size_t>(row.id - kCheevoEntry);
            if (row.id >= kCheevoEntry && ei < g_ra_list.size()) {
                const auto badge = cheevos_badge(g_ra_list[ei].badge, 16, !g_ra_list[ei].unlocked);
                if (!badge.empty()) c.blit(kLabelX, y, badge.data(), 16, 16);
                tx = kLabelX + 20;
            }
            c.text(name, tx, y);
            c.text(value, kSheetW - 16 - c.width(value), y);
            continue;
        }
        c.dim_text = row_off(row);
        c.text(name, kLabelX, y);
        c.text(value_text(a, row), kValueX, y);
        c.dim_text = false;
    }
    c.clear_clip();
    // The hand points at the selected row, over the window's left edge.
    const int hy = kListTop + g_sel * kRowH - static_cast<int>(g_scroll) + 4;
    const int bob = hand_bob();
    g_bob_drawn.store(bob, std::memory_order_relaxed);
    if (hy >= kListTop - 4 && hy + 8 <= kListBottom + 4) c.hand(bob, hy);
    if (g_scroll > 0) c.arrow(kSheetW - 24, kListTop, false);
    if (g_scroll < max_scroll()) c.arrow(kSheetW - 24, kListBottom - 8, true);

    // The HELP window: the selected option's text (or, just after a change,
    // the value's), lines as the game breaks them.
    c.window(0, kHelpTopRow, kSheetCols - 1, kSheetRows - 1);
    c.help_tab(2, kHelpTopRow);
    Text help;
    std::vector<unsigned> help_badge;
    const Row& sel = r[g_sel];
    if (sel.kind == Kind::Game) {
        const GameOption& g = a.opts[sel.id];
        const int v = std::min<int>(game_value(sel.id), static_cast<int>(g.values.size()) - 1);
        help = g_value_help && sel.id != kDefaultOption ? g.value_help[std::max(v, 0)] : g.help;
    } else if (sel.kind == Kind::Cheevo && sel.help && !std::strchr(sel.help, '\n')) {
        // An achievement's description (or a server's message), word-wrapped into
        // the box's two lines; an achievement's badge, 32 x 32, at the box's left.
        const std::size_t ei = static_cast<std::size_t>(sel.id - kCheevoEntry);
        if (sel.id >= kCheevoEntry && ei < g_ra_list.size())
            help_badge = cheevos_badge(g_ra_list[ei].badge, 32, !g_ra_list[ei].unlocked);
        const int room = kSheetW - 20 - (help_badge.empty() ? 0 : 40);
        std::string line, out;
        int lines_used = 0;
        std::string word;
        auto flush_word = [&](bool end) {
            if (word.empty() && !end) return;
            const std::string tryl = line.empty() ? word : line + " " + word;
            if (!line.empty() && c.width(encode(tryl.c_str())) > room && lines_used == 0) {
                out += line + "\n";
                ++lines_used;
                line = word;
            } else {
                line = tryl;
            }
            word.clear();
        };
        for (const char* p = sel.help; *p; ++p) {
            if (*p == ' ' || *p == '\n') flush_word(false);
            else word += *p;
        }
        flush_word(true);
        out += line;
        help = encode(out.c_str());
    } else if (sel.kind == Kind::Scaling) {   // the chosen value's (2026-11-23, asked)
#if defined(__ANDROID__)
        if (scaling_exact() > 0) help = encode("This screen is a whole multiple\nof the picture: already even.");
        else
#endif
        help = encode(scaling_choice_help(scaling_choice_current()));
    } else if (sel.kind == Kind::ShaderItem && sel.id >= 0 && sel.id < static_cast<int>(g_sh_entries.size()) &&
               g_sh_entries[static_cast<std::size_t>(sel.id)].key == shaders_choice(g_sh_screen) &&
               !g_sh_entries[static_cast<std::size_t>(sel.id)].is_folder && shaders_status(g_sh_screen) < 0) {
        // Why it failed, cut to the box's two lines (the log has the rest).
        std::string why = shaders_error(g_sh_screen);
        for (char& ch : why) if (ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
        if (why.size() > 62) why = why.substr(0, 59) + "...";
        const std::size_t cut = why.size() > 31 ? why.rfind(' ', 31) : std::string::npos;
        if (cut != std::string::npos && cut > 0) why[cut] = '\n';
        help = encode(why.c_str());
    } else if (sel.kind == Kind::View && width_choice_experimental(width_choice_current())) {
        // The largest size, chosen: why it is marked (2026-12-03, asked).
        help = encode("Experimental: the maps were\nnot made for a view this big.");
    } else if (sel.kind == Kind::BottomScaling) {
        const int e = bottom_scaling_exact();
        help = encode(e < 0   ? "The same, for a second screen:\nthere is none here."
                      : e > 0 ? "The bottom screen is a whole\nmultiple: already even."
                              : scaling_choice_help(bottom_scaling_choice_current()));
    } else if (sel.help) {
        help = encode(sel.help);
    }
    // Split on 0x88 and centre each line, as the game's HELP box does.
    std::vector<Text> lines(1);
    for (Code ch : help.codes) {
        if (ch == kNewline) { lines.emplace_back(); continue; }
        lines.back().codes.push_back(ch);
    }
    const int top = kHelpTopRow * 8 + 14;
    int left = 0;
    if (!help_badge.empty()) {
        c.blit(12, top, help_badge.data(), 32, 32);
        left = 40;
    }
    for (std::size_t k = 0; k < lines.size() && k < 2; ++k)   // every help is two lines
        c.text(lines[k], left + (kSheetW - left - c.width(lines[k])) / 2, top + static_cast<int>(k) * 16);
    login_poll();
    if (g_login.up) login_render(c, argb, a, bob);
    if (g_dlg.up) dialog_render(c, argb, a, bob);
    return true;
}


bool menu_zone_render(std::uint32_t* argb, int h, int pressed, int world) {
    const Art& a = art();
    if (!a.ok || !argb || h < kMenuButtonSize) return false;
    std::fill(argb, argb + kSheetW * h, 0u);
    Canvas c(a, argb, kSheetW, h);
    // The bar in the frame of the game's status window as Organize shows it
    // (tiles 0x09-0x10 of this archive, bank 4: a bevel with rounded
    // corners; DY), over the parchment weave. The button keeps the SUPPLY
    // menu's frame (0x11-0x18); pressed, its window darkens by a brightness
    // decrease of 4/16, as the PPU computes one on 5-bit colours.
    const std::uint32_t* bar = a.bg_pal[kFrameBank];
    std::uint32_t button[16];   // a pressed button's colours
    button_palette(bar, 1, button);
    auto piece = [&](int x, int y, int t) {
        c.tile4(x, y, &a.bg[static_cast<std::size_t>(t) * 32u], bar);
    };
    std::uint32_t grey[16];   // a greyed button's frame: the colours by their brightness
    button_palette(bar, 2, grey);
    auto button_piece = [&](int x, int y, int t, const std::uint32_t* pal) {
        c.tile4(x, y, &a.bg[static_cast<std::size_t>(t) * 32u], pal);
    };
    // Rows of 8 from the top; the last one, the bottom edge, pinned to the
    // bottom whatever the height, over the row it overlaps.
    constexpr int cols = kSheetW / 8;
    for (int r = 0;; ++r) {
        const int y = std::min(r * 8, h - 8);
        const bool top = r == 0, bottom = y == h - 8;
        for (int col = 0; col < cols; ++col) {
            int t;
            if (top) t = col == 0 ? 0x09 : col == cols - 1 ? 0x0A : 0x0D;
            else if (bottom) t = col == 0 ? 0x0B : col == cols - 1 ? 0x0C : 0x0E;
            else if (col == 0) t = 0x0F;
            else if (col == cols - 1) t = 0x10;
            else t = 0x05 + ((col - 1) + 2 * ((r - 1) & 1)) % 4;
            piece(col * 8, y, t);
        }
        if (bottom) break;
    }
    // The buttons, as the corner one: a 3x3 window with an icon of the R
    // bar's (Option; on the world map also Save and Load, as its system
    // menu has them).
    const int by = menu_zone_button_y(h);
    for (int b = 0; b < ((world & 3) != kZoneWorldNone ? kZoneButtons : 1); ++b) {
        const int bx = menu_zone_button_x(b);
        const bool off = !menu_zone_button_live(b, world);
        const bool down = pressed == b && !off;
        for (int r = 0; r < 3; ++r)
            for (int col = 0; col < 3; ++col) {
                int t;
                if (r == 0) t = col == 0 ? 0x11 : col == 2 ? 0x12 : 0x15;
                else if (r == 2) t = col == 0 ? 0x13 : col == 2 ? 0x14 : 0x16;
                else t = col == 0 ? 0x17 : col == 2 ? 0x18 : 0x05;
                button_piece(bx + col * 8, by + r * 8, t, off ? grey : down ? button : bar);
            }
        static constexpr int kIcons[kZoneButtons] = {kOptionIcon, kSaveIcon, kLoadIcon, 0, 0, 0,
                                                     kTrainingIcon, kShopIcon};
        const int ix = bx + 4 + (down ? 1 : 0), iy = by + 4 + (down ? 1 : 0);
        if (b >= kZoneItem && b <= kZoneClass) c.roster_icon(b - kZoneItem, ix, iy, off);
        else c.icon(kIcons[b], ix, iy, off);
    }
    return true;
}

int menu_zone_help_render(int button, std::uint32_t* argb) {
    // The game's own name for each and its HELP text (the R menus' and the
    // world map menus' help boxes, read from the HELP banks).
    struct Help { const char* name; unsigned id; };
    static constexpr Help kHelp[kZoneButtons] = {
        {"Option", 0x266},     // "Customize the game's settings."
        {"Save", 0x264},       // "Up to three data files can be saved."
        {"Load", 0x265},       // "Data can be loaded from one of your three saved files."
        {"Item", 0x1D6},       // "Items can be equipped and unequipped."
        {"Spell", 0x1D7},      // "Spellbooks can be equipped and unequipped."
        {"Class", 0x1D8},      // "By meeting certain criteria, a character can change class."
        {"Training", 0x262},   // "Strengthen characters and obtain emblems in Training Mode..."
        {"Shop", 0x261},       // "Buy items and spellbooks, or employ new characters."
    };
    if (button < 0 || button >= kZoneButtons || !argb) return 0;
    UnitInfo text;
    if (!help_text_for(kHelp[button].id, &text)) return 0;
    font::Code title[16];
    int n = 0;
    for (const char* p = kHelp[button].name; *p && n < 16; ++p) title[n++] = font::ascii(*p);
    return render_help_card(title, n, text, argb);
}

bool menu_draw_window(std::uint32_t* argb, int w, int h, int c0, int r0, int c1, int r1) {
    const Art& a = art();
    if (!a.ok) return false;
    Canvas c(a, argb, w, h);
    c.window(c0, r0, c1, r1);
    return true;
}

int menu_draw_text(std::uint32_t* argb, int w, int h, const char* s, int x, int y) {
    const Art& a = art();
    if (!a.ok) return 0;
    Canvas c(a, argb, w, h);
    return c.text(encode(s), x, y);
}

int menu_text_width(const char* s) {
    const Art& a = art();
    if (!a.ok) return 0;
    Canvas c(a, nullptr, 0, 0);
    return c.width(encode(s));
}

bool menu_hand_render(std::uint32_t* argb) {
    const Art& a = art();
    if (!a.ok || !argb) return false;
    std::fill(argb, argb + kHandW * kHandH, 0u);
    Canvas c(a, argb, kHandW, kHandH);
    c.hand(0, 0);
    return true;
}

bool menu_window_render(std::uint32_t* argb, int cols, int rows, int style) {
    const Art& a = art();
    if (!a.ok || !argb || cols < 2 || rows < 2) return false;
    std::fill(argb, argb + cols * 8 * rows * 8, 0u);
    Canvas c(a, argb, cols * 8, rows * 8);
    std::uint32_t pal[16];
    button_palette(a.bg_pal[kFrameBank], style, pal);
    for (int r = 0; r < rows; ++r)
        for (int col = 0; col < cols; ++col) {
            int t;
            if (r == 0) t = col == 0 ? 0x11 : col == cols - 1 ? 0x12 : 0x15;
            else if (r == rows - 1) t = col == 0 ? 0x13 : col == cols - 1 ? 0x14 : 0x16;
            else if (col == 0) t = 0x17;
            else if (col == cols - 1) t = 0x18;
            else t = 0x05 + ((col - 1) + 2 * ((r - 1) & 1)) % 4;
            c.tile4(col * 8, r * 8, &a.bg[static_cast<std::size_t>(t) * 32u], pal);
        }
    return true;
}

std::vector<std::uint32_t> menu_cheevo_popup(const char* title, unsigned points,
                                             const std::uint32_t* badge32, int* w, int* h) {
    char pts[24];
    std::snprintf(pts, sizeof pts, "%u pts", points);
    return menu_notice_popup("Achievement Unlocked!", pts, title, badge32, w, h);
}

std::vector<std::uint32_t> menu_notice_popup(const char* heading, const char* corner, const char* line,
                                             const std::uint32_t* badge32, int* w, int* h) {
    const Art& a = art();
    if (!a.ok) return {};
    // Measured on a scratch canvas (widths need the font only).
    std::vector<std::uint32_t> scratch(8 * 8);
    Canvas m(a, scratch.data(), 8, 8);
    const int x = badge32 ? 48 : 10;          // text starts after the badge
    constexpr int kMargin = 10, kGap = 12, kLineH = 16;
    const Text hd = encode(heading ? heading : ""), cr = encode(corner ? corner : "");
    const int top_w = m.width(hd) + (cr.codes.empty() ? 0 : kGap + m.width(cr));
    // The line's words, wrapped later to the width chosen.
    const std::string body = line ? line : "";
    const int line_w = m.width(encode(body.c_str()));
    // Wider first, up to kCheevoPopupMaxCols; then the line wraps and the
    // window grows down (two tiles a line).
    const int need = x + std::max(top_w, line_w) + kMargin;
    const int cols = std::clamp((need + 7) / 8, kCheevoPopupCols, kCheevoPopupMaxCols);
    const int W = cols * 8, right = W - kMargin, room = right - x;
    std::vector<std::string> lines;
    {
        std::string cur;
        std::size_t i = 0;
        while (i <= body.size()) {
            const std::size_t sp = body.find(' ', i);
            const std::string word = body.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
            const std::string tryl = cur.empty() ? word : cur + " " + word;
            if (!cur.empty() && m.width(encode(tryl.c_str())) > room) {
                lines.push_back(cur);
                cur = word;
            } else {
                cur = tryl;
            }
            if (sp == std::string::npos) break;
            i = sp + 1;
        }
        lines.push_back(cur);
        if (lines.size() > 4) {   // at most four lines; the rest is cut
            lines.resize(4);
            lines.back() += "...";
        }
    }
    const int rows = kCheevoPopupRows + 2 * (static_cast<int>(lines.size()) - 1);
    const int H = rows * 8;
    std::vector<std::uint32_t> argb(static_cast<std::size_t>(W) * H, 0u);
    Canvas c(a, argb.data(), W, H);
    c.window(0, 0, cols - 1, rows - 1);
    if (badge32) c.blit(8, 8, badge32, 32, 32);
    auto fit = [&](Text t, int width) {   // cut to `width` with "..."
        if (c.width(t) <= width) return t;
        const Text dots = encode("...");
        while (!t.codes.empty() && c.width(t) + c.width(dots) > width) t.codes.pop_back();
        t.codes.insert(t.codes.end(), dots.codes.begin(), dots.codes.end());
        return t;
    };
    c.text(fit(hd, room - (cr.codes.empty() ? 0 : kGap + c.width(cr))), x, 7);
    if (!cr.codes.empty()) c.text(cr, right - c.width(cr), 7);
    for (std::size_t i = 0; i < lines.size(); ++i)
        c.text(fit(encode(lines[i].c_str()), room), x, 24 + kLineH * static_cast<int>(i));
    if (w) *w = W;
    if (h) *h = H;
    return argb;
}

int menu_encode(const char* text, font::Code* out, int max) {
    const Text e = encode(text);
    int n = 0;
    for (const auto b : e.codes)   // (the stand-ins are this file's canvas's alone)
        if (n < max) out[n++] = is_stand_in(b) ? font::kAsciiSpace : b;
    return n;
}

bool menu_arrow_render(std::uint32_t* argb, bool down) {
    const Art& a = art();
    if (!a.ok || !argb) return false;
    std::fill(argb, argb + 8 * 8, 0u);
    Canvas c(a, argb, 8, 8);
    c.arrow(0, 0, down);
    return true;
}

bool menu_button_render(std::uint32_t* argb) {
    const Art& a = art();
    if (!a.ok || !argb) return false;
    std::fill(argb, argb + kMenuButtonSize * kMenuButtonSize, 0u);
    Canvas c(a, argb, kMenuButtonSize, kMenuButtonSize);
    c.window(0, 0, 2, 2);
    c.icon(kOptionIcon, 4, 4);
    return true;
}

void menu_debug_frame() {
    // KOL_ZONE_PPM=path,h: the zone under the page, once (desktop check):
    // as it is, pushed in, and with the hand beside the button as StatsView
    // draws it while the menu is open, one under the other.
    static bool zone_done = false;
    if (!zone_done && art().ok) {
        zone_done = true;
        if (const char* z = std::getenv("KOL_ZONE_PPM")) {
            std::string spec = z;
            const auto comma = spec.find(',');
            const int h = comma == std::string::npos ? 32 : std::atoi(spec.c_str() + comma + 1);
            const std::size_t one = static_cast<std::size_t>(kSheetW) * std::max(h, 0);
            std::vector<std::uint32_t> px(one * 3), hand(kHandW * kHandH);
            if (menu_zone_render(px.data(), h, -1, kZoneWorldOn | kZoneNoShop) && menu_zone_render(px.data() + one, h, -1, kZoneWorldGreyed | kZoneOrganizeOn) &&
                menu_hand_render(hand.data())) {
                {
                    std::uint32_t* out = px.data() + one * 2;
                    menu_zone_render(out, h, kZoneSave, kZoneWorldOn);
                    const int hx = menu_zone_button_x() - (kHandW + 2);
                    const int hy = menu_zone_button_y(h) + (kMenuButtonSize - kHandH) / 2;
                    for (int y = 0; y < kHandH; ++y)
                        for (int x = 0; x < kHandW; ++x)
                            if (hand[y * kHandW + x] >> 24) out[(hy + y) * kSheetW + hx + x] = hand[y * kHandW + x];
                }
            }
            if (!px.empty())
                if (FILE* f = std::fopen(spec.substr(0, comma).c_str(), "wb")) {
                    std::fprintf(f, "P6 %d %d 255\n", kSheetW, h * 3);
                    for (const std::uint32_t c : px) {
                        const unsigned char rgb[3] = {static_cast<unsigned char>(c >> 16),
                                                      static_cast<unsigned char>(c >> 8),
                                                      static_cast<unsigned char>(c)};
                        std::fwrite(rgb, 1, 3, f);
                    }
                    std::fclose(f);
                }
        }
    }
    // KOL_STOCK_HELP_PPM=path (with a %d): the stock screens' help card each
    // time the item or spellbook under the cursor changes (desktop check).
    if (const char* sp = std::getenv("KOL_STOCK_HELP_PPM")) {
        static int last = -1, count = 0;
        UnitInfo u;
        const int item = stock_help(&u) || shop_spell_help(&u) ? u.help_item : 0;
        if (item != last) {
            last = item;
            std::vector<std::uint32_t> px(kSheetW * kSheetH);
            const int h = item ? render_help_card(nullptr, 0, u, px.data()) : 0;
            std::fprintf(stderr, "stock_help: item %04X card %d\n", item, h);
            char name[512];
            std::snprintf(name, sizeof name, sp, count++);
            if (h > 0)
                if (FILE* f = std::fopen(name, "wb")) {
                    std::fprintf(f, "P6 %d %d 255\n", kSheetW, h);
                    for (int i = 0; i < kSheetW * h; ++i) {
                        const unsigned char rgb[3] = {static_cast<unsigned char>(px[i] >> 16),
                                                      static_cast<unsigned char>(px[i] >> 8),
                                                      static_cast<unsigned char>(px[i])};
                        std::fwrite(rgb, 1, 3, f);
                    }
                    std::fclose(f);
                }
        }
    }
    // KOL_ZONE_HELP_PPM=path: the bar's help cards, all of them one under the
    // other (desktop check).
    static bool help_done = false;
    if (!help_done && art().ok)
        if (const char* hp = std::getenv("KOL_ZONE_HELP_PPM")) {
            help_done = true;
            std::vector<std::uint32_t> all, one(kSheetW * kSheetH);
            int rows = 0;
            for (int b = 0; b < kZoneButtons; ++b) {
                const int h = menu_zone_help_render(b, one.data());
                all.insert(all.end(), one.begin(), one.begin() + kSheetW * (h + 4));
                rows += h + 4;
            }
            if (FILE* f = std::fopen(hp, "wb")) {
                std::fprintf(f, "P6 %d %d 255\n", kSheetW, rows);
                for (const std::uint32_t c : all) {
                    const unsigned char rgb[3] = {static_cast<unsigned char>(c >> 16),
                                                  static_cast<unsigned char>(c >> 8),
                                                  static_cast<unsigned char>(c)};
                    std::fwrite(rgb, 1, 3, f);
                }
                std::fclose(f);
            }
        }
    // KOL_MENU_PPM=path[,taps]: once the ROM art is up, open the menu, replay
    // "x:y" taps (';'-separated, canvas pixels), and write the image as a PPM
    // (desktop checks, no window needed). Also KOL_MENU_DUMP_TEXT=1.
    static int state = 0;
    if (state < 0) return;
    const char* e = std::getenv("KOL_MENU_PPM");
    if (!e || !art().ok) return;
    static const int wait = [] {   // KOL_MENU_PPM_WAIT=n: n frames first (8)
        const char* w = std::getenv("KOL_MENU_PPM_WAIT");
        return w ? std::atoi(w) : 8;
    }();
    if (++state < wait) return;   // after the save state has been applied
    state = -1;
    std::string spec = e, path = spec, taps;
    const auto comma = spec.find(',');
    if (comma != std::string::npos) { path = spec.substr(0, comma); taps = spec.substr(comma + 1); }
    if (!menu_is_open()) menu_toggle();
    // KOL_MENU_DIALOG="title|text|b1,b2,..|pressed": a dialog over it, one
    // button pushed in (or -1), to see the look.
    if (const char* d = std::getenv("KOL_MENU_DIALOG")) {
        std::vector<std::string> f;
        std::string cur;
        for (const char* q = d;; ++q) {
            if (*q == '|' || !*q) { f.push_back(cur); cur.clear(); if (!*q) break; }
            else cur += *q;
        }
        f.resize(4);
        std::vector<std::string> buttons;
        std::string b;
        for (char ch : f[2] + ",") {
            if (ch == ',') { if (!b.empty()) buttons.push_back(b); b.clear(); }
            else b += ch;
        }
        if (f[2] == "busy") menu_busy(f[0].c_str(), f[1].c_str());   // the busy box, its dots
        else menu_dialog(f[0].c_str(), f[1].c_str(), buttons, static_cast<int>(buttons.size()) - 1, nullptr);
        std::lock_guard<std::mutex> lock(g_mu);
        g_dlg.pressed = f[3].empty() ? -1 : std::atoi(f[3].c_str());
    }
    std::size_t at = 0;
    while (at < taps.size()) {
        const auto semi = taps.find(';', at);
        const std::string t = taps.substr(at, semi == std::string::npos ? std::string::npos : semi - at);
        float x = 0, y = 0;
        if (std::sscanf(t.c_str(), "%f:%f", &x, &y) == 2) {
            menu_touch(0, x, y);
            menu_touch(2, x, y);
        } else if (t.rfind("k", 0) == 0) {    // k<hex>: one pad press (KEYINPUT bits)
            unsigned bits = 0;
            std::sscanf(t.c_str() + 1, "%x", &bits);
            menu_filter_keys(static_cast<std::uint16_t>(~bits & 0x03FFu));
            menu_filter_keys(0x03FFu);
        } else if (t == "states") {   // the Save States page, opened directly
            menu_open_states();
        } else if (t.rfind("type:", 0) == 0) {   // text typed into the login form
            menu_login_text(t.c_str() + 5);
        } else if (t == "bs") {                  // Backspace in the login form
            menu_login_key(LoginKey::Backspace, false);
        } else if (t == "enter") {               // Enter there, a controller attached (the Deck)
            menu_login_key(LoginKey::Enter, true);
        } else if (std::sscanf(t.c_str(), "drag%f", &y) == 1) {
            menu_touch(0, 120, 60);
            menu_touch(1, 120, 60 - y);
            menu_touch(2, 120, 60 - y);
        }
        if (semi == std::string::npos) break;
        at = semi + 1;
    }
    if (std::getenv("KOL_STATES_ROWS_CHECK") && g_page == 7) {
        // The page as the second screen puts it together (frame, then the rows
        // at a scroll, then the arrows) against the page drawn whole.
        g_st_rows_outside = true;
        int info[7] = {};
        const auto t0 = std::chrono::steady_clock::now();
        for (int tries = 0; tries < 2000; ++tries) {
            menu_states_info(info);
            {
                std::lock_guard<std::mutex> lock(g_mu);
                if (!g_st_worker) break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        const int ms = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0).count());
        std::fprintf(stderr, "states rows: %d rows, version %d, thumbnails made in %d ms (%zu)\n",
                     info[0], info[1], ms, g_thumbs.size());
        const int count_rows = info[0];
        const int max = std::max(0, count_rows * info[6] - (info[5] - info[4]));
        const int scrolls[] = {0, 13, 60, 137, max / 2, max};
        for (int want : scrolls) {
            const int scroll = std::min(want, max);
            std::vector<std::uint32_t> whole(kSheetW * kSheetH), built(kSheetW * kSheetH), row(kSheetW * kStCellH);
            g_st_rows_outside = false;
            g_st_scroll = static_cast<float>(scroll);
            menu_render(whole.data());
            g_st_rows_outside = true;
            menu_render(built.data());
            for (int r = scroll / info[6]; r < count_rows; ++r) {
                const int y0 = info[4] + r * info[6] - scroll;
                if (y0 >= info[5] || !menu_states_row(r, row.data())) break;
                for (int y = std::max(0, -y0 + info[4]); y < info[6] && y0 + y < info[5]; ++y)
                    for (int x = 0; x < kSheetW; ++x) {
                        const std::uint32_t p = row[static_cast<std::size_t>(y) * kSheetW + x];
                        if (p >> 24) built[static_cast<std::size_t>(y0 + y) * kSheetW + x] = p;
                    }
            }
            std::vector<std::uint32_t> arrow(8 * 8);
            for (int d = 0; d < 2; ++d) {
                if (d == 0 ? scroll <= 0 : scroll >= max) continue;
                menu_arrow_render(arrow.data(), d == 1);
                const int ay = d == 0 ? info[4] : info[5] - 8;
                for (int y = 0; y < 8; ++y)
                    for (int x = 0; x < 8; ++x)
                        if (arrow[static_cast<std::size_t>(y) * 8 + x] >> 24)
                            built[static_cast<std::size_t>(ay + y) * kSheetW + kSheetW - 16 + x] =
                                arrow[static_cast<std::size_t>(y) * 8 + x];
            }
            int diff = 0;
            for (std::size_t i = 0; i < whole.size(); ++i) diff += whole[i] != built[i];
            std::fprintf(stderr, "states rows: scroll %d: %d pixels differ\n", scroll, diff);
        }
    }
    std::vector<std::uint32_t> px(kSheetW * kSheetH);
    std::vector<std::uint32_t> btn(kMenuButtonSize * kMenuButtonSize);
    if (!menu_render(px.data()) || !menu_button_render(btn.data())) return;
    if (std::FILE* f = std::fopen(path.c_str(), "wb")) {
        std::fprintf(f, "P6 %d %d 255\n", kSheetW + kMenuButtonSize + 8, kSheetH);
        for (int y = 0; y < kSheetH; ++y)
            for (int x = 0; x < kSheetW + kMenuButtonSize + 8; ++x) {
                std::uint32_t p = 0xFF202020u;
                if (x < kSheetW) p = px[y * kSheetW + x];
                else if (x >= kSheetW + 8 && y >= kSheetH - kMenuButtonSize) {
                    const std::uint32_t b = btn[(y - (kSheetH - kMenuButtonSize)) * kMenuButtonSize +
                                                (x - kSheetW - 8)];
                    if (b >> 24) p = b;
                }
                const unsigned char rgb[3] = {static_cast<unsigned char>(p >> 16),
                                              static_cast<unsigned char>(p >> 8),
                                              static_cast<unsigned char>(p)};
                std::fwrite(rgb, 1, 3, f);
            }
        std::fclose(f);
        std::fprintf(stderr, "menu: wrote %s\n", path.c_str());
    }
}

void menu_set_platform(const MenuPlatform& p) {
    std::lock_guard<std::mutex> lock(g_mu);
    g_platform = p;
    g_sh_has_import = p.pick_shader_folder != nullptr;
    g_sh_dirty = true;
}

bool menu_login_up() {
    std::lock_guard<std::mutex> lock(g_mu);
    return g_open && g_login.up;
}

void menu_login_text(const char* utf8) {
    if (!utf8) return;
    std::lock_guard<std::mutex> lock(g_mu);
    if (!g_open || !g_login.up || g_login.busy) return;
    if (g_login.sel >= 2) g_login.sel = g_login.field;   // typing goes back to the field
    std::string& f = g_login.field == 0 ? g_login.user : g_login.pass;
    for (const char* p = utf8; *p; ++p) {
        const unsigned char ch = static_cast<unsigned char>(*p);
        if (ch >= 0x20 && ch < 0x7F && f.size() < kLoginMax) f.push_back(static_cast<char>(ch));
    }
    g_login.message.clear();
    g_dirty.store(true, std::memory_order_release);
}

bool menu_login_key(LoginKey k, bool pad) {
    std::lock_guard<std::mutex> lock(g_mu);
    if (!g_open || !g_login.up) return false;
    if (k == LoginKey::Backspace) {
        if (!g_login.busy) {
            if (g_login.sel >= 2) g_login.sel = g_login.field;
            std::string& f = g_login.field == 0 ? g_login.user : g_login.pass;
            if (!f.empty()) f.back() = '\0', f.pop_back();
            g_login.message.clear();
        }
    } else if (k == LoginKey::Enter && (!pad || g_login.sel < 2)) {
        // On a field, Enter is the keyboard's also with a controller (2026-11-20,
        // the Deck: Enter on the name did nothing; Steam's keyboard types it):
        // the name goes on to the password, the password logs in. On the
        // buttons it is the pad's A (the Deck's Desktop Mode types Enter from A
        // as well, which would press them twice).
        if (!g_login.busy) login_press(false);
    } else if (pad) {
        return true;   // the pad drives the form (menu_filter_keys)
    } else if (k == LoginKey::Escape) {
        menu_cancel_sound();
        login_close();
    } else {
        login_nav(k);
    }
    g_dirty.store(true, std::memory_order_release);
    return true;
}

void menu_dialog(const char* title, const char* text, const std::vector<std::string>& buttons,
                 int cancel_button, std::function<void(int)> done) {
    std::lock_guard<std::mutex> lock(g_mu);
    open_dialog(title, text, buttons, cancel_button, std::move(done));
}

void menu_busy(const char* title, const char* text) {
    std::lock_guard<std::mutex> lock(g_mu);
    open_dialog(title, text, {}, -1, nullptr);
    g_dlg.busy = true;
}

void menu_mod_picked(const char* name, const char* error) {
    if (!name) {
        menu_dialog("Mod", error ? error : "The file could not be used.", {"OK"}, 0, nullptr);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_mu);
        g_mod_pending = true;
    }
    std::string n = name;
    if (const auto dot = n.rfind('.'); dot != std::string::npos && dot > 0) n.resize(dot);
    ask_restart("Restart to play " + n + "?");
}

void menu_shaders_imported(int presets, const char* name, const char* error) {
    {
        std::lock_guard<std::mutex> lock(g_mu);
        g_sh_dirty = true;
        g_dirty.store(true, std::memory_order_release);
    }
    if (error && *error) {
        menu_dialog("Shaders", error, {"OK"}, 0, nullptr);
        return;
    }
    const std::string n = name && *name ? name : "the folder";
    const std::string text = presets > 0
        ? std::to_string(presets) + (presets == 1 ? " preset" : " presets") + " imported from " + n +
              ". They are listed under Your Shaders."
        : "No .glslp preset in " + n + ": choose a folder of RetroArch GLSL shaders.";
    menu_dialog("Shaders", text.c_str(), {"OK"}, 0, nullptr);
}

void menu_sync_state(const char* folder, const char* error) {
    std::lock_guard<std::mutex> lock(g_mu);
    g_sync_folder = folder ? folder : "";
    g_sync_error = error ? error : "";
    g_dirty.store(true, std::memory_order_release);
}

void menu_sync_ask(const char* text) {
    menu_dialog("Sync Folder", text, {"Folder's", "Game's", "Cancel"}, 2, [](int b) {
        const MenuPlatform p = platform_copy();
        if (p.sync_answer) p.sync_answer(b == 0 || b == 1 ? b : 2);
    });
}

void menu_sync_done(const char* text, bool restart) {
    if (restart) ask_restart(text ? text : "", "Sync Folder");
    else menu_dialog("Sync Folder", text ? text : "", {"OK"}, 0, nullptr);
}

void menu_bios_picked(const char* error) {
    if (error) {
        menu_dialog("BIOS", error, {"OK"}, 0, nullptr);
        return;
    }
    ask_restart("GBA BIOS loaded. Restart now to play with it?", "BIOS");
}

// The game's own OPTION window, replaced by this menu (asked 2026-11-18: a
// way into the menu that needs no button of its own, since this menu holds
// the game's twelve options anyway). game.toml has the two routines. The
// set-up hook opens this menu on its main page and returns to the caller; the
// poll's answers 0 while the menu is open and 1 once it has closed, which is
// what both callers wait for before they go back to their System menu (the
// battle's frees the work area, the world map's draws its menu again).
// Nothing of the game's window is set up, so there is nothing of it to take
// down. In a speculative excursion the hooks answer the same way and leave
// the menu alone.
constexpr char kOptionInitHookId[] = "kol.game-option-init";
constexpr char kOptionPollHookId[] = "kol.game-option-poll";
constexpr std::uint32_t kGameOptionInit = usa(0x0801C970u), kGameOptionPoll = usa(0x0801D9C0u);
int on_game_option_init(std::uint32_t, int, ArmCpuState* cpu) {
    if (!gbarecomp::runtime_excursion_active()) {
        {
            std::lock_guard<std::mutex> lock(g_mu);
            g_open = true;
            g_page = 0;   // the main page (asked 2026-12-16; its options' page before), on Game Options
            g_sel = 0;
            g_scroll = 0;
            g_value_help = false;
            g_pressed = g_dragging = false;
            g_sound_request.store(kSoundOpen);
        }
        g_dirty.store(true, std::memory_order_release);
        g_game_option.store(true, std::memory_order_release);
    }
    cpu->R[15] = cpu->R[14] & ~1u;   // back to the caller, as its bl expects
    return 1;
}

int on_game_option_poll(std::uint32_t, int, ArmCpuState* cpu) {
    // Waiting with no menu of ours behind it: a state saved from the menu the game's
    // OPTION opened (Save States, or L3 + R), loaded in another run. Closed, back to
    // the System menu: the game's own poll ran on a window never set up and the game
    // hung (2026-12-16). (KOL_GAME_OPTION=1, the game's window: no hook here.)
    bool open = false;
    if (g_game_option.load(std::memory_order_acquire)) {
        std::lock_guard<std::mutex> lock(g_mu);
        open = g_open;
    }
    if (!open && !gbarecomp::runtime_excursion_active()) g_game_option.store(false, std::memory_order_release);
    cpu->R[0] = open ? 0u : 1u;
    cpu->R[15] = cpu->R[14] & ~1u;
    return 1;
}

void menu_install() {
    static bool done = false;
    if (done) return;
    done = true;
    if (std::getenv("KOL_NO_MENU_OPTIONS")) return;
    if (!std::getenv("KOL_GAME_OPTION") &&
        (!gba_mod_register_function_entry_plugin(kOptionInitHookId, kGameOptionInit, 1, &on_game_option_init) ||
         !gba_mod_set_function_hook_enabled(kOptionInitHookId, 1) ||
         !gba_mod_register_function_entry_plugin(kOptionPollHookId, kGameOptionPoll, 1, &on_game_option_poll) ||
         !gba_mod_set_function_hook_enabled(kOptionPollHookId, 1)))
        std::fprintf(stderr, "menu: the game's OPTION hooks NOT installed\n");
    gbarecomp::g_host_keyinput_filter = &menu_filter_keys;
    if (!gba_mod_register_function_entry_plugin(kSoundHookId, kAfterTasks, 1, &on_after_tasks) ||
        !gba_mod_set_function_hook_enabled(kSoundHookId, 1))
        std::fprintf(stderr, "menu: sound hook NOT installed\n");
    if (!gba_mod_register_function_entry_plugin(kHookId, kSoundMain, 1, &on_frame_hook) ||
        !gba_mod_set_function_hook_enabled(kHookId, 1))
        std::fprintf(stderr, "menu: SoundMain hook NOT installed\n");
}

}  // namespace kol
