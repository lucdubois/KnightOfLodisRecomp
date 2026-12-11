// kol_ram_code.h — the save chip's helpers that the game runs from its stack,
// sent to their compiled ROM originals once their bytes are checked.
//
// The cartridge's flash library (FLASH_V126; FLASH_V124 in the Japanese game)
// copies four small routines into a buffer on the stack and calls them there:
// ReadFlash1, ReadFlash_Core, VerifyFlashSector_Core and a blank check.
// Where they land depends on how deep the stack is, so no fixed [[code_copy]]
// can name them, and until now every call went through the interpreter (the
// 0x03007Cxx-0x03007Exx misses of every session's coverage report).
//
// The four are position-independent leaves (relative branches, literals
// inside the copied bytes, no calls out), and each is compiled at its ROM
// address already. gbarecomp's game-owned RAM dispatch hook
// (g_runtime_ram_dispatch_hook) is the seam made for this: a PC on the stack
// that the static table does not know is matched against the four, byte for
// byte over the whole routine on every call, and run as the same offset into
// the compiled ROM routine. Anything that does not match still goes to the
// miss path and is reported as before.
#pragma once

namespace kol {

// Installs the hook. Call before gbarecomp::run_game (run_game clears it on
// return). KOL_NO_RAM_CODE=1 leaves it out (the old interpreted path).
void ram_code_install();

}  // namespace kol
