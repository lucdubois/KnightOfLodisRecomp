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

}  // namespace kol
