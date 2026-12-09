// kol_ram_code.cpp — see the header.
#include "kol_ram_code.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "gba_bus.h"
#include "kol_region.h"
#include "runtime_arm.h"          // g_runtime_ram_dispatch_hook, runtime_dispatch
#include "runtime_bus_bridge.h"   // gbarecomp::active_bus

namespace kol {
namespace {

// The flash library's routines that its callers copy to the stack, as the
// copy loops bound them (start and end literals in each caller). USA ROM
// addresses (FLASH_V126); the Japanese ROM's are its table's (exact places,
// the same bytes but for the two noted).
struct Helper {
    std::uint32_t rom;    // where the routine is in the cartridge (compiled there)
    std::uint32_t size;   // bytes the caller copies
    const char* name;
};
constexpr Helper kHelpers[] = {
    // Called once per byte in the chip's polling loops: first, it is the hot one.
    {usa(0x08159198u), 0x04u, "ReadFlash1"},              // copied by SetReadFlash1 0x0815919C
    {usa(0x08159260u), 0x24u, "ReadFlash_Core"},          // copied by ReadFlash 0x08159284
    // The Japanese game's library (FLASH_V124) has its own version, 0x44 bytes
    // with two literals inside the copy (0x0815C000, copied by 0x0815C044).
    {usa(0x08159300u), kRegion == Region::Japan ? 0x44u : 0x30u,
     "VerifyFlashSector_Core"},                           // copied by 0x08159330 and 0x081593A4
    {usa(0x08159710u), 0x24u, "blank check"},             // copied by 0x081595E8; its literal is inside the copy
};
constexpr unsigned kHelperCount = sizeof(kHelpers) / sizeof(kHelpers[0]);

// The stack's part of IWRAM: the copies land between 0x03007C48 and
// 0x03007E5C in every record so far. The fixed code copies all end below
// 0x03007A58 (the sound driver's), and the static table is asked first anyway.
constexpr std::uint32_t kWindowLo = 0x03007000u;
constexpr std::uint32_t kWindowHi = 0x03008000u;
constexpr std::uint32_t kIwramBase = 0x03000000u;

unsigned long long g_calls[kHelperCount] = {};
unsigned long long g_unmatched = 0;
int g_last = -1;            // the helper the last call matched: tried first
std::uint32_t g_last_base = 0;

bool matches(const std::uint8_t* iw, const std::uint8_t* rom, std::size_t rom_size,
             const Helper& h, std::uint32_t base) {
    if (base < kIwramBase || base + h.size > kIwramBase + 0x8000u) return false;
    const std::uint32_t src = h.rom - 0x08000000u;
    if (src + h.size > rom_size) return false;
    return std::memcmp(iw + (base - kIwramBase), rom + src, h.size) == 0;
}

int ram_dispatch(std::uint32_t pc, int thumb) {
    if (!thumb || pc < kWindowLo || pc >= kWindowHi) return 0;
    if (runtime_has_static_entry(pc, thumb)) return 0;
    gba::GbaBus* bus = gbarecomp::active_bus();
    if (!bus || !bus->rom_ptr()) return 0;
    const std::uint8_t* iw = bus->iwram_ptr();
    const std::uint8_t* rom = bus->rom_ptr();
    const std::size_t rom_size = bus->rom_size();

    auto run = [&](int i, std::uint32_t base) {
        g_last = i;
        g_last_base = base;
        ++g_calls[i];
        // The same offset into the compiled original. Its literal reads and
        // branches see the same bytes there as in the copy (just checked).
        runtime_dispatch((kHelpers[i].rom + (pc - base)) | 1u);
        return 1;
    };
    if (g_last >= 0 && pc >= g_last_base && pc < g_last_base + kHelpers[g_last].size &&
        matches(iw, rom, rom_size, kHelpers[g_last], g_last_base))
        return run(g_last, g_last_base);
    for (unsigned i = 0; i < kHelperCount; ++i) {
        const Helper& h = kHelpers[i];
        for (std::uint32_t off = 0; off < h.size; off += 2) {
            if (pc < off) break;
            if (matches(iw, rom, rom_size, h, pc - off)) return run(static_cast<int>(i), pc - off);
        }
    }
    ++g_unmatched;   // not one of ours: the miss path records it as before
    return 0;
}

void report() {
    unsigned long long total = 0;
    for (unsigned i = 0; i < kHelperCount; ++i) total += g_calls[i];
    if (!total && !g_unmatched) return;
    std::fprintf(stderr, "ram_code: %llu stack-copied save-chip calls ran compiled, bytes checked each call (",
                 total);
    for (unsigned i = 0; i < kHelperCount; ++i)
        std::fprintf(stderr, "%s%s %llu", i ? ", " : "", kHelpers[i].name, g_calls[i]);
    std::fprintf(stderr, "); %llu stack PC(s) matched none and went to the miss path\n", g_unmatched);
}

}  // namespace

void ram_code_install() {
    const char* off = std::getenv("KOL_NO_RAM_CODE");
    if (off && off[0] && off[0] != '0') return;
    g_runtime_ram_dispatch_hook = &ram_dispatch;
    static bool reported = false;
    if (!reported) {
        reported = true;
        std::atexit(report);
    }
}

}  // namespace kol
