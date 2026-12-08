#pragma once

namespace kol {

// The left stick moves the battle map's hand cursor freely, as fast as the
// stick is pushed, and the hand settles on the nearest cell when the stick is
// let go: three reviewed function hooks, see kol_stick_cursor.cpp. Options >
// Analog Cursor; KOL_NO_STICK_CURSOR=1 leaves them out.
void stick_cursor_install();

// Called first in each call of the cursor's task (0x08056E90), before the
// stick looks at the cell, when set (kol_mouse). It may write the cell as
// the pad's step does; the stick then takes it as the game's move.
extern void (*g_cursor_task_first)();

}  // namespace kol
