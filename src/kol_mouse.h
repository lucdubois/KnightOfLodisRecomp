#pragma once

namespace kol {

// The mouse (Options > Gameplay > Mouse Control, off by default): the battle
// map's cursor follows it, and a left click is A. See kol_mouse.cpp. Install
// after the options menu's key filter, which it wraps, and after the stick
// cursor, whose task hook it rides.
void mouse_install();

// Whether the keys pan the map now (Mouse Control on, the map's cursor out
// under the pad, the menu closed): A and S are then W A S D's, not next /
// previous unit (kol_desktop's key hook).
bool mouse_keys_pan();

// The camera's look from the mouse: a drag with the right button (or two
// fingers on a trackpad) moves it as the right stick does, x and y each -1..1 as the
// stick's, right and down positive. Let go, it goes back to rest, except
// while the acting unit's move or target is being chosen on the map, where
// it stays (to reach cells hidden behind something) until that choice ends.
// False at rest. Called once a frame, on the guest's thread (kol_perspective).
bool mouse_look(float* x, float* y);

// Whether the map's picture is the mouse's to keep still: the mouse placed
// the cursor or panned, and the game has not moved its camera since. The top
// view then does not follow the cursor's cell (kol_perspective top_camera).
// Once a captured frame, on the guest's thread.
bool mouse_holds_view();

// Typing a name on the keyboard (desktop, USA game): true while a name grid
// is up and the keyboard types into it (the host's text mode on; no key of
// the keyboard is the game's). Text and keys come from kol_desktop's hooks.
bool name_typing_up();
void name_type_text(const char* utf8);
enum class NameKey { Backspace, Enter, Up, Down, Left, Right };
void name_type_key(NameKey k);
// Whether the keyboard is the player's now (not a controller's in player
// mode); typing is off until this is given.
void name_typing_keyboard(bool (*live)());

}  // namespace kol
