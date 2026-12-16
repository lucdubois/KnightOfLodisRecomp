// kol_mouse.cpp — the mouse on the battle map.
//
// Options > Gameplay > Mouse Control (`mouse_control`, off by default; the
// row is on computers only). Step one (2026-12-08, asked): the map's cursor
// follows the mouse, and a left click is A.
//
// - The mouse: an SDL event watch keeps its place (in the window's output
//   pixels, as gbarecomp's g_present_picture_rect), a count of its moves and
//   of left presses. Mouse events SDL makes from a finger are left out.
// - The cell under it, from the cursor's task (0x08056E90, through
//   kol_stick_cursor's hook, before the stick), once the mouse has moved: the
//   pointer's pixel of the view, then each cell's top and its two near sides
//   (+X and +Z, down to the neighbour's height) placed as the picture drew
//   them. Through the warp's camera (kol::perspective_pick_camera) when the
//   last picture was warped, else as the game projects ((X - Z) / 2,
//   (X + Z) / 4 - Y / 2), with the camera read off the cursor's sprite slot
//   (IWRAM 0x03004150, routine 0x08057AD5: world X, Y, Z at +0x08/+0x0A/
//   +0x0C, screen x, y at +0x1C/+0x1E) and KoL's margins, even on both sides.
//   Cells are tried from the front (x + z down): the first one hit is the
//   one under the pointer. A cell off the field (byte 0xFF) is not there.
// - The cursor goes there as the pad's step takes it (the cell to +0x44/+0x48,
//   the new one to +0x3C/+0x40), when the step would go there (flag 0x20),
//   only in the task's ordinary state with the cursor out (mode 1, not
//   locked, no key held: what the stick asks too), and not while the camera
//   pans to the cursor (+0x95): the move waits for the pan's end. The mouse
//   moving is what moves it: a pan under a still pointer does not chase it.
// - A left click over the picture is A: a key filter, wrapping the ones
//   installed before it, holds A while the button is down, and for two input
//   polls at least for each press (a click shorter than a frame still counts).
//   Not while the options menu is open. Where the map can be panned (below),
//   a press is A only when it is let go without a drag: A then comes at the
//   release, for the two polls.
// - The camera stays where it is (step two, 2026-12-08, asked): the game pans
//   it to a cursor that leaves the middle of the view (the follow routine
//   0x0805748C starts a glide through 0x08027830, from 0x08057612); while the
//   mouse placed the cursor, a hook there sets the camera's target to where it
//   is (or where a pan takes it), stops it (velocity 0, so the game's step
//   0x08021E58 sets it there), and goes back without the glide (nor the
//   pan's flag +0x95). The game's other moves of the camera (a turn's start,
//   an action, the enemy) are left alone, and so is the follow once the
//   cursor moved without the mouse (the pad, the stick, the game).
// - Panning, where the cursor is out under the pad (mode 1, not locked) and
//   the options menu is closed: the arrows or W A S D (keyboard keys: not
//   with a controller attached where the keyboard yields to it; the arrows
//   are then not the D-pad, and A and S not next / previous unit), 4 pixels
//   a frame, 8 with Shift; or a drag with the left button held, the map
//   following the pointer. The camera's target is moved, kept within the
//   bounds the game gives the camera (cursor +0x5C min, +0x58 max), and
//   stopped there (velocity 0).
// - The battle's menus (2026-12-08, asked: "the mouse also controls the
//   attack, item, etc menu"): the row of icons a unit's turn opens (Attack,
//   a spell, Item, Persuade, ...; move task state 0x02, index 0x02029D66,
//   hidden slots skipped) and the lists after it (ARMS, TALENT, ITEM: the
//   battle work block's windows). The mouse over an icon or a row lights it
//   through the game's own Left / Right or Up / Down, held 2 polls (one is
//   not seen), the next once the game's hand has moved (setting the index
//   alone left the label as it was); a click on one is A once the light is
//   on it; a click elsewhere does nothing; the wheel steps a list's light
//   (it scrolls past the ends). Where they are drawn: the icons' and the
//   hand's sprites (OAM), the lists' window objects. The other boxes are
//   left to the buttons: a left click is A there.
// - The confirmation after a target (2026-12-08, asked: "the Execute, cancel
//   window as well"): Attack / Cancel, Cast / Cancel. The same as a list,
//   its box read off BG3's frame tiles around the game's hand. The wheel
//   was off there for a while (asked), then back, with a click anywhere = A
//   on the row lit (asked: "if you click anywhere, it acts as if you
//   pressed A on the currently selected option").
// - The SUPPLY list (the battle menu's Expendables) as the other lists, and
//   a small framed box of choices with one hand in it (Switch / Quantity
//   over that list; also the dialog-framed ones such as Wait / Cancel): the
//   pointer over a row lights it, the wheel steps; in the list a click on a
//   row is A, in a box a click anywhere is A on the row lit
//   (2026-12-08, asked: "I have a window open to switch or sort by
//   quantity. This also needs to work with the mouse").
// - The title's menu and the save slots (2026-12-08, asked: "The main menu
//   should work with mouse control. Same for the save selection"): the
//   pointer lights the row (the slot) under it, a click on one is A on it,
//   a click elsewhere A on the one lit (as before), the wheel steps.
// - Quest mode (2026-12-08, asked: "Same in quest mode"): its menu (a
//   third frame), the Yes / No boxes (side by side: the pointer lights a
//   choice), the book picker (the wheel or a click on the game's arrows
//   pages, a click elsewhere is A) and the winning condition (the pointer
//   focuses a field, a click on its arrows or the wheel changes it).
// - The world map (2026-12-08, asked: "Now let's work on the world map"):
//   the pointer moving over the map puts the sword's tip under it (the game's
//   pull onto a town near it does the rest), a click puts it there and is
//   A once it rests (on a town: the march), a right click is R (the world's
//   menu); the world's rows of icons as the battle's.
// - A unit's status window (2026-12-08, asked: "swipe left or right on a
//   trackpad with two fingers (or scroll on the wheel) to change to the
//   medals"): the wheel down or a swipe to the left turns to the EMBLEM
//   page, the wheel up or a swipe to the right back to the stats.
//   A long press on anything the game's HELP knows (an item, a talent, an
//   emblem, a stat; asked: "Can a long click and hold on a weapon ... show
//   the help text as if we pressed select and went to that part?") opens
//   that HELP box: Select, the HELP hand put on its row, A; a click turns
//   its pages, and when it closes the HELP goes as it came. A click (let
//   go before a long press; asked: "Can we make it so a click opens the R
//   menu?") is R: the window's row of icons, which then works as the
//   battle's (Organize's own R row over the grid too).
// - The equipment screen (2026-12-08, asked: "When you hover on an
//   equipment slot, you can click to go to the item menu ... You can also
//   click on Power type, Ideal type, Release all and Release"): the pointer
//   over a slot or a button brings the game's hand there; a click on one
//   is A, as the game has it (a slot picked; the same slot again, or a
//   double click, the item list; another slot, the two swapped), on
//   RELEASE L; a slot dragged onto another swaps them too. In the item list
//   the pointer brings the hand to a row, a click equips it, a click on a
//   tab turns to it, on an arrow pages; the wheel steps the hand. The spells
//   the same (asked: "same thing for the spell selection"). On all four
//   screens a click is the release (asked: "Can you make everything in
//   both of those menus (equipment and spells) work on click release? That
//   way we can have the click hold for the help info"): a press held still
//   brings the hand there and the game's HELP box for it (Select); a drag
//   picks its slot as it starts, and let go off the other slots puts it
//   back (B). R's Class the same way (asked: "New state is on class change.
//   Make it work there too"): the pointer over a class brings the hand, a
//   click is A (the game's CHECK box, whose Yes / No the pointer takes), a
//   long press its HELP, the wheel and the small arrows a column.
// - The pointer itself (asked: "outside of battle and of the world map, the
//   cursor is the world map sword"; then "Even in battle, show the cursor"):
//   with mouse control on, the system's arrow becomes the world map's sword
//   everywhere, from the cartridge, at the game's pixel size, turning as the
//   game turns it (pointer_tick); on the battle map the game's hand still
//   follows it. On the world map too, its own sword hidden while the
//   mouse moves it ("hide the in-game cursor ... we don't see the
//   magnetism"; world_sword_hidden). Under a shader
//   preset ("the cursor should be affected by the shader") it is drawn into
//   the picture the preset runs on instead (pointer_provider), the system's
//   pointer hidden over the picture.
// - Our own options menu (2026-12-08, asked: "Make our own custom options
//   menu compatible with mouse control"): while it is open it takes the
//   mouse and the game gets nothing of it (kol_menu menu_mouse_*): the row,
//   button or save state under the pointer takes the hand, a click is A on
//   it, a drag scrolls, the wheel moves the hand, the right button is B.
// - The army's grid of units (2026-12-08, asked: "I have a new state with a
//   list of units. I need the mouse to work in this interface"): the
//   pointer over a unit moves the cursor to it, a click on one is A once
//   the cursor is there, the wheel steps a row (the grid scrolls).
// - The army roster in battle preparation (2026-12-08, asked: "Cursor
//   should select units, scroll wheel scrolls through units. Right click
//   opens R menu. Middle click goes to free look (L)"): the pointer over a
//   unit moves the game's frame to it, a click on one is A (DISPATCH), the
//   wheel steps a row (the list scrolls), a right click is R (the row with
//   Start Game, which takes the pointer as the command menu does).
// - The middle button turns the top view on or off in a battle, at its release
//   (asked 2026-12-16); elsewhere it is L (the roster's VIEW MODE, and back).
// - The facing at the end of a turn (2026-12-08, asked: "the position of
//   the mouse relative to the character changes the selected direction"):
//   while the game's four chevrons are over the unit, it turns toward the
//   pointer (the grid way nearest in angle on the screen, from its feet;
//   through the game's own D-pad), a click anywhere turns it toward the
//   click and is A.
// - The right button is B, anywhere (backs out of a menu, as the pad's B):
//   a click, at its release, when it was not dragged. While browsing the
//   map, a right click on a cell of the field with no unit is R (the
//   game's battle menu) (2026-12-08, asked: "if you right click on a tile
//   with no unit, it presses R"). That menu takes the mouse as the command
//   menu does (asked: "In the menu that opens, I need the mouse to work").
// - The right button dragged moves the camera as the right stick does
//   (2026-12-08, asked for the middle button, then moved to the right one):
//   past 4 window points from the press it is a drag, not B; a drag of 0.4
//   of the picture's height is the stick at full tilt, right and down as
//   the stick's; while it drags the cursor does not follow the pointer. Let
//   go, the camera
//   goes back as from a stick let go, except while the acting unit's move or
//   target is chosen on the map (asked: to select hidden tiles): the map's
//   cursor out (IWRAM 0x03000FD5 = 1) with the move task's state 0x0B (move),
//   0x07 (attack), 0x17 (spell), 0x18 (item), 0x2E (persuasion); there it
//   stays until that state ends (browsing is 0x05). kol::mouse_look, read
//   by kol_perspective's look where the pad's stick is at rest.
// - Two fingers on a trackpad are that drag too (asked the same day): while
//   two or more rest on it the look is held, and their scrolling moves it as
//   the pointer would have moved (SDL's precise wheel values are a tenth of
//   the scroll in points; the system's natural scrolling undone, so the
//   camera goes the way the fingers go). Lifted, it lets go as the drag.
//   A trackpad's touches come from SDL as fingers with no window, touch id
//   SDL_MOUSE_TOUCHID (macOS); where none ever came, a scroll with fractions
//   (a precise device, not a mouse's wheel) holds the look 250 ms. In the
//   ARMS / TALENT / ITEM lists the scroll steps the list and not the camera.
//
// KOL_MOUSE_TEST="a-b:x,y;n:click;n:right;n:wheel,dy;a-b:pan,dx,dy;
// a-b:look,dx,dy;a-b:pad,sx,sy;a-b:keys,kx,ky;n:down,x,y;n:move,x,y;
// n:up,x,y;n:rdown,x,y;n:rup,x,y;n:mid,x,y;n:swheel,dy;..." (headless runs) puts
// the pointer at view pixel (x, y) from the a-th call of the cursor's task
// after a state load to its b-th (a move at a), clicks (left, right) at the
// n-th, turns the wheel by dy steps (+ up), drags by (dx, dy) view pixels a
// call, or with the right button dragging (look: let go after b), or two
// trackpad fingers down over calls a..b scrolling SDL's (sx, sy) a call with
// natural scrolling (pad: SDL events, lifted after b), or holds pan
// keys (kx, ky in -1..1) over calls a..b; down / move / up push SDL's own
// left-button events at window point (x, y) at the n-th call, rdown / rup
// the right button's, mid a middle click (down and up), swheel a real
// wheel event.
// Where the task does not run (a list is open) the input polls count on.
// KOL_MOUSE_TRACE=1 logs each look for the cell, each move of the camera and
// each step in a menu; KOL_MOUSE_NO_HOLD=1 lets the game's follow run (the
// camera pans as before).

#include "kol_mouse.h"

#include "kol_focus.h"
#include "kol_a7.h"
#include "kol_menu.h"
#include "kol_perspective.h"
#include "kol_settings.h"
#include "kol_stick_cursor.h"
#include "kol_unit_data.h"
#include "kol_unit_list.h"
#include "kol_widescreen.h"

#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "mod_function_hooks.h"
#include "runtime.h"
#include "runtime_arm.h"
#include "kol_region.h"

extern "C" int (*g_ppu_obj_hidden)(int oam_index, std::uint16_t attr0, std::uint16_t attr1,
                                   std::uint16_t attr2);   // gbarecomp gba_ppu.h

namespace kol {
namespace {

constexpr std::uint32_t kCursor = usa(0x03000FA0u);
constexpr std::uint32_t kHeld = 0x30u;              // u16 keys held
constexpr std::uint32_t kMode = 0x35u;              // 1: out under the pad
constexpr std::uint32_t kLock = 0x36u;              // 0xFF: the step refuses
constexpr std::uint32_t kCellX = 0x3Cu, kCellZ = 0x40u;
constexpr std::uint32_t kPrevX = 0x44u, kPrevZ = 0x48u;
constexpr std::uint32_t kPanning = 0x95u;           // 1 while the camera pans to the cursor
constexpr std::uint8_t kModeFree = 1;
constexpr std::uint32_t kCellsPtr = usa(0x02029CCCu);    // u32 -> 32 x 32 cells of 4 bytes
constexpr std::uint32_t kMapPtr = usa(0x02029CC0u);      // u32 -> map header (+6 width, +8 depth)
constexpr std::uint8_t kCursorMay = 0x20u;          // cell flag the step requires
constexpr std::uint8_t kOffField = 0xFFu;           // a cell's map byte off the field
constexpr std::uint32_t kSlotArray = usa(0x03004150u), kSlotStride = 0x20u;
constexpr int kSlots = 128;
constexpr std::uint32_t kCursorSlotFn = usa(0x08057AD5u);
constexpr int kClickPolls = 2;                      // a click holds A this many input polls at least
constexpr std::uint32_t kBoundMax = 0x58u, kBoundMin = 0x5Cu;   // the camera's bounds (u16 x, y each)

// The camera (EWRAM 0x02026C70): x, y at +8 (u16 each), the target it goes
// to at +0x10, its velocity at +0x18 (u16 x, y; 0 = it is set at the target).
constexpr std::uint32_t kCamPos = usa(0x02026C78u);
constexpr std::uint32_t kCamTarget = kCamPos + 8u;
constexpr std::uint32_t kCamVelocity = kCamPos + 0x10u;
constexpr std::uint32_t kGlideStart = usa(0x08027830u);    // the camera's glide to its target
constexpr std::uint32_t kFollowReturn = usa(0x08057615u);  // LR of the follow routine's call
constexpr char kGlideId[] = "kol.mouse-camera-glide";

constexpr float kKeyPan = 4.0f, kKeyPanFast = 8.0f;    // pixels a frame
constexpr int kDragStart = 4;                       // window points before a press is a drag

// The mouse, from the event watch (the thread that pumps SDL's events).
std::atomic<int> g_mx{0}, g_my{0};
std::atomic<bool> g_inside{false}, g_left{false};
std::atomic<Uint32> g_window_id{0};   // the window the pointer was last in (event thread; the pointer's scale)
std::atomic<unsigned> g_moves{0}, g_presses{0};
// A press where the map pans: a click (A at its release) unless it drags.
std::atomic<bool> g_held_press{false}, g_dragging{false};
std::atomic<unsigned> g_clicks{0};       // presses let go without a drag
std::atomic<int> g_drag_dx{0}, g_drag_dy{0};   // output pixels dragged, not yet taken
int g_press_wx = 0, g_press_wy = 0;      // the press, in window points (event thread)

// Where the map pans now (the cursor's task, read by the key filter and the
// event watch): the presented picture it was set at.
std::atomic<bool> g_pan_ok{false};
std::atomic<std::uint64_t> g_pan_ok_at{0};
std::atomic<int> g_key_pan_x{0}, g_key_pan_y{0};   // -1..1 from the keys (the key filter)
std::atomic<bool> g_key_pan_fast{false};

// The cursor's task (the guest's thread).
unsigned g_seen_moves = 0;
bool g_pending = false;          // the mouse moved: the cell under it is still to take
unsigned long long g_epoch = ~0ull;
long g_calls = 0;                // task calls since the state load (tests)
// The camera: the mouse placed the cursor (or panned), so the follow is held.
bool g_owns = false;
// mouse_holds_view: armed as g_owns is, let go when the camera moves without a pan.
bool g_view_held = false;
int g_pan_settle = 0;                 // captures left in which the camera may still move by a pan
std::uint32_t g_view_cam = 0;         // the camera's place at the last capture
int g_last_cx = -1, g_last_cz = -1;   // the cursor's cell as last seen or written
bool g_pan_set = false;               // a pan this frame, to (g_pan_tx, g_pan_ty)
int g_pan_tx = 0, g_pan_ty = 0;
float g_pan_rx = 0.0f, g_pan_ry = 0.0f;   // fractions of a pixel left over
bool g_no_hold = false;

// The key filter (the thread that polls input).
std::uint16_t (*g_prev_filter)(std::uint16_t) = nullptr;
unsigned g_seen_presses = 0, g_seen_clicks = 0;
int g_a_polls = 0;
bool g_a_hold = false;

// The right button held: B at its release, or the camera's look once it
// drags (from the event watch).
std::atomic<bool> g_right_held{false}, g_right_drag{false};
int g_rpress_wx = 0, g_rpress_wy = 0;          // the press, in window points (event thread)
std::atomic<int> g_look_dx{0}, g_look_dy{0};   // output pixels dragged, not yet taken
constexpr float kLookDrag = 0.4f;              // of the picture's height: the stick at full tilt
// A trackpad: its fingers down (SDL_MOUSE_TOUCHID's), and its scrolling for the look.
std::atomic<int> g_pad_fingers{0};
std::atomic<bool> g_pad_seen{false};           // a trackpad's touch came at all
std::atomic<int> g_scroll_dx16{0}, g_scroll_dy16{0};   // output pixels x16 scrolled, not yet taken
std::atomic<std::uint32_t> g_precise_at{0};    // SDL ticks of the last scroll with fractions (+1)
constexpr std::uint32_t kPreciseHold = 250;    // ms a precise scroll holds the look (no touches seen)
constexpr float kScrollPoints = 10.0f;         // points scrolled per precise wheel unit
// A trackpad's scrolling steps the lists and boxes far less finely than a
// mouse's wheel (2026-12-08, asked: "On my trackpad, scrolling goes a bit
// crazy with any kind of movement": a small scroll of two fingers was 9 steps
// on the winning condition, 8 more waited, and a stray hundredth here and
// there added up): a step every kPadStepUnits of the fingers' travel up or
// down (30 points), counted again after a pause of kPadRestMs or a turn,
// none from a scroll mostly sideways, and at most one step waiting.
constexpr float kPadStepUnits = 3.0f;
constexpr std::uint32_t kPadRestMs = 250;
float g_pad_rest = 0.0f, g_menu_pad_rest = 0.0f;   // (event thread)
std::uint32_t g_pad_rest_at = 0, g_menu_pad_rest_at = 0;
// A sideways swipe of two fingers pages the books (asked: "For the book
// selection, could a sideway two-finger swipe work as well?"): one page a
// swipe, the fingers to the left the next (as pages are turned on a Mac),
// once they went kPadStepUnits; the next swipe after a pause of kPadRestMs
// (the momentum after the fingers lift is the same swipe).
std::atomic<int> g_swipe{0};       // pages: +1 the next (Right), -1 the one before (Left)
float g_swipe_rest = 0.0f;          // (event thread)
std::uint32_t g_swipe_at = 0;
bool g_swipe_done = false;          // this swipe turned its page
std::uint64_t g_pad_ids[8] = {};                // the trackpad's fingers down (event watch)
int g_pad_n = 0;
bool g_list_shown = false;                     // a list took the wheel at the last poll (guest thread)
constexpr std::uint32_t kCursorOut = usa(0x03000FD5u);   // 1: the map's cursor out (kol::cursor_on_map)
constexpr std::uint8_t kTileChoices[] = {0x0Bu, 0x07u, 0x17u, 0x18u, 0x2Eu};

// The right button: B (a press, two polls), from the event watch.
std::atomic<unsigned> g_right_presses{0};
unsigned g_seen_right = 0;
int g_b_polls = 0;
int g_r_polls = 0;              // R held this many input polls more (a right click on an empty cell)

// The battle's command menu: a row of icons (Attack, a weapon, Item, ...)
// over the label of the lit one; the game's hand stands over the lit icon.
// Left / Right step the light along the row (hidden slots skipped, round
// at the ends). The move task (0x0202A5B0) is in state 0x02 while it is up.
constexpr std::uint32_t kMoveTaskState = usa(0x0202A5B0u) + 0x27Eu;
constexpr std::uint8_t kBrowsing = 0x05u;           // its state while the cursor browses the map
constexpr std::uint8_t kCommandMenu = 0x02u;
// The battle menu R opens while browsing (End of Turn, ..., Option) is the
// same row of icons, its hand and label alike, with the task in state 0x01
// (B_rictor_highlighted_map, R: five icons at y 104, the hand at y 87).
constexpr std::uint8_t kBattleMenu = 0x01u;
constexpr unsigned kIconFirst = 0x1D7u, kIconEnd = 0x1F3u;   // the icons' tiles; the label's follow
// The world map's menus (R while roaming, A in a town; System's own row) are
// the same kind of row: the same hand (0x114) over 16x16 icons, tiles
// 0x269-0x28C (one icon as two 8x16 halves), the label's after them; the
// hand wraps and skips nothing (DW_worldmap_menu, DZ, EA, EB). Asked only
// on the world map's layers (kol::world_map_scene): the control block's
// state (+0x14 of [0x02029C5C]) stays 4 under the menu R opens.
constexpr unsigned kWorldIconFirst = 0x269u, kWorldIconEnd = 0x28Du;
// R's row over a unit's status window (Item, ...: four icons; the window
// block's screen 27) and over the army's grid (six: screen 3; EC) is the
// same kind of row again, its own tiles: the hand 0x2F4 (16x16, over the
// icon, bobbing), the icons 0x30D-0x354 (16x16; one in the grid's row is a
// 16x8 over two 8x8), the label's after them. Wraps, skips nothing.
constexpr unsigned kRRowIconFirst = 0x30Du, kRRowIconEnd = 0x355u, kRRowHand = 0x2F4u;
constexpr std::uint8_t kRRowOnStatus = 27, kRRowOnGrid = 3;
constexpr int kMaxIcons = 8;
constexpr std::uint16_t kKeyRight = 1u << 4, kKeyLeft = 1u << 5;
constexpr int kNavHold = 2;    // polls a direction is held: one poll is not seen
constexpr int kNavWait = 8;    // polls at most for the hand to move after one
constexpr int kNoIcon = -10000;
struct MenuRow {
    int n = 0;
    int x[kMaxIcons] = {};     // the icons' left edges, left to right (native screen pixels)
    int y = 0;                 // their top
    int hand = -1;             // the icon the game's hand is over
};
unsigned g_menu_seen_moves = 0;
int g_menu_target = kNoIcon;   // the left edge of the icon the mouse chose
bool g_menu_a = false;         // A once the hand is over it (a click on it)
int g_nav_polls = 0, g_nav_wait = 0;
int g_nav_fails = 0;            // steps in a row the light did not follow
std::uint16_t g_nav_key = 0;
int g_nav_from = kNoIcon;      // where the hand was when the direction went in
int g_nav_kind = 0;            // what the steps were for: 0 nothing, 1 the icons, 2 a list, 3 the confirmation, 4 the facing, 5 a box, 6 the grid, 7 the title, 8 the save slots, 9 a Yes / No box, 10 the paging arrows, 11 the fields, 12 the world map, 13 a status window's pages, 14 the equipment screen, 15 its stock, 16 the class grid, 17 the army roster, 18 a shop's list, 19 its Yes / No, 20 a shop's number, 21 a shop's NAVI line (or its keeper's words), 22 Hire's element picker, 23 its name entry, 24 choices one under the other in a dialog, 25 an item's HELP box
int g_nav_gone = 0;            // polls since neither was up
constexpr int kNavGone = 6;

// The battle's lists after the icons: ARMS (Attack), TALENT (a spell) and
// ITEM. The battle's work block [0x0202B26C] (it moves) has the list's mode
// at +0x2047 (3 ARMS or TALENT, 4 ITEM) and its window objects (0x20 bytes)
// from +0x206C: ARMS and TALENT use the first, ITEM the second. In one:
// u16 +0x0C its size (rows shown << 8 | width in tiles), +0x10 where its
// rows start (tile row << 8 | tile column), +0x14 the rows it has, +0x16
// the first row shown, +0x1A the lit row among those shown, +0x1C the rows
// shown (4 at most). The rows are 16 pixels apart; the game's hand (tile
// 0x118, 16x8) points at the lit one, 4 rows down from its top. Up and
// Down step the light (the list scrolls at its ends), R and L page ITEM.
// The same in the Japanese game (its block's offsets through usa_ctl).
constexpr std::uint32_t kWorkBlock = usa(0x0202B26Cu);
constexpr std::uint32_t kListMode = usa_ctl(0x2047u);
constexpr std::uint32_t kListWindows = usa_ctl(0x206Cu);
constexpr std::uint8_t kListArmsTalent = 3u, kListItems = 4u;
// ITEM has a second list, EQUIP. (the unit's equipment; 0328_item_list): Right
// turns to it, Left back. The block's byte +0x2045 says which is up (1 ITEM,
// 0 EQUIP.), +0x2046 is 0x11 while an item's HELP box is up (Select opened
// it; A or B closes it), 2 otherwise. The tab naming the other list
// ("EQUIP ->", "<- ITEM") sits right above the rows, its right edge at
// theirs: 32 pixels wide, 11 high (native 192..223 x 5..15 for rows from
// 16). Asked: a click on the tab = Right / Left; a long press on a row =
// Select (its HELP).
constexpr std::uint32_t kItemTab = usa_ctl(0x2045u), kItemState = usa_ctl(0x2046u);
constexpr std::uint8_t kItemHelpUp = 0x11u;
constexpr int kItemTabW = 32, kItemTabH = 11;
std::uint16_t g_item_key = 0;  // a key the item lists press (the tab's Right / Left, Select, A on the HELP box)
int g_item_polls = 0;          // ... polls it is still held
int g_item_help = -1;          // a long press's row (of all the list's): Select once it is lit
// The SUPPLY list (the battle menu's Expendables; 0315_supply_sort) is the
// first window too, with the mode byte at 0: 18 rows, 6 shown from tile row
// 4, column 8, the hand 16 to 19 pixels left of the rows (it bobs). Its rows
// scroll at the ends. A second hand stays on the row marked for a Switch,
// so the lit row is the window's, never a hand's.
constexpr std::uint8_t kListSupply = 0u;
constexpr unsigned kListHandTile = 0x118u;
constexpr std::uint16_t kKeyUp = 1u << 6, kKeyDown = 1u << 7;
struct ListView {
    int rows = 0, shown = 0, first = 0, lit = 0;   // +0x14, +0x1C, +0x16, +0x1A
    int x0 = 0, x1 = 0, y0 = 0;                    // the rows' box (native screen pixels)
    int row_h = 16;                                // pixels a row (the title's menu: 8)
    int col_w = 0;   // rows side by side this many pixels apart, one line high (a Yes / No box); Left / Right step
};
// The confirmation after a target is chosen (Attack / Cancel, Cast / Cancel
// for a spell; an item has none): mode 5 in the same byte. Its box is BG3's
// frame tiles (0x19 top left, 0x1A top right, 0x1B bottom left, 0x1C bottom
// right, 0x1D top, 0x1E bottom, 0x1F left, 0x20 right: the dialog box's), its
// rows 16 pixels apart inside the frame, the game's hand (tile 0x118, 16x8)
// left of the lit one, 6 rows down from its top. The hand jumps to the next
// row the frame after Up or Down, which wrap (BV_attack_confirm,
// BW_spell_confirm: box tiles 11..18 x 11..16, hand at y 102 then 118).
// The mode byte is never cleared, so the game's own flag for a confirmation
// waiting (IWRAM 0x03000FF1, 1 in BV and BW; kol::target_confirming) must be
// set too. In the Japanese game the forecast comes first and A brings the
// box (battle2 with the unit moved beside its target: hand at 85,102, rows
// 16 apart, its own wording).
constexpr std::uint8_t kListConfirm = 5u;
constexpr std::uint32_t kConfirming = usa(0x03000FF1u);
constexpr unsigned kFrameTopLeft = 0x19u, kFrameTopRight = 0x1Au, kFrameBottomLeft = 0x1Bu,
                   kFrameBottomRight = 0x1Cu, kFrameLeft = 0x1Fu, kFrameRight = 0x20u;
int g_list_target = -1;        // the row the mouse chose (of all the list's)
bool g_list_a = false;         // A once the light is on it (a click on it)
bool g_list_a_lit = false;     // A on whatever is lit once the light rests (the confirmation: a click anywhere)
// Rows the light went past (the game skips them: the title's greyed CONTINUE
// and QUEST MODE with no save): no longer chosen by the pointer, a click on
// one does nothing. Until the list is gone.
std::uint32_t g_list_skipped = 0;
// The facing at the end of a turn (ended with no action: after an attack the
// turn ends with none; 0314_direction): four 8x8 chevrons over the acting
// unit, two over two, 24 pixels apart (OAM tiles 0x132 top, 0x136 bottom,
// 0x135 / 0x137 the lit one; the right two flipped). The D-pad sets the
// facing (the unit's map object +0x48: 0 Right = +X, down-right on screen;
// 1 Down = +Z; 2 Left = -X; 3 Up = -Z), A ends the turn, B goes back. The
// move task's state byte differs with the way there (0x18 in 0314), so the
// chevrons say it. The object has its world X, Y (up), Z at +0x10.
constexpr std::uint32_t kActingObject = usa(0x0202A5F0u);
constexpr std::uint32_t kObjX = 0x10u, kObjY = 0x12u, kObjZ = 0x14u, kObjFacing = 0x48u;
constexpr unsigned kChevronTop = 0x132u, kChevronTopLit = 0x135u, kChevronBottom = 0x136u,
                   kChevronBottomLit = 0x137u;
constexpr std::uint16_t kFacingKeys[4] = {kKeyRight, kKeyDown, kKeyLeft, kKeyUp};
constexpr float kFacingDead = 4.0f;   // view pixels round the unit's feet that choose nothing
struct Facing {
    int facing = 0;                   // 0..3, as above
    float X = 0.0f, Y = 0.0f, Z = 0.0f;   // the unit's feet
};
int g_face_target = -1;        // the facing the mouse chose
bool g_face_a = false;         // A once the unit faces it (a click)
// The army's grid of units (the battle menu's fourth icon; 0316_unit_list):
// the window control block ([0x02002B1C], as kol_actions reads it) has the
// screen at +0x61A4 (0 = the grid), the cursor's position in the list at
// +0x5ECB (row * 4 + column) and the list of units at +0x58FC (0xFF ends).
// Right / Left step it by one, Down / Up by a row (Down stops at the last
// unit). Three rows show, 48 pixels apart from (46, 6), four columns 48
// apart; the cursor's frame is 8x8 sprites (tiles 0x3F5, 0x3F6), its top
// left at the cell's. The rows are drawn again, a row on, when the cursor
// passes the bottom or the top (no scrolling): the first row shown is at
// +0x5846 (it stays when the cursor goes back up within the rows shown).
// The frame reaches the cursor's cell a frame or more after the position
// changes.
constexpr std::uint32_t kWinCtlPtr = usa(0x02002B1Cu);
constexpr std::uint32_t kGridScreen = usa_ctl(0x61A4u), kGridPos = usa_ctl(0x5ECBu), kGridList = usa_ctl(0x58FCu);
constexpr std::uint32_t kGridFirstRow = usa_ctl(0x5846u);
constexpr unsigned kGridFrameA = 0x3F5u, kGridFrameB = 0x3F6u;
constexpr unsigned kGridTab = 0x3EDu;   // "START:DATA": two 32x8 sprites, 0x3ED then 0x3F1
constexpr int kGridTabW = 64, kGridTabH = 8;
// A unit's status window (0319_character_sheet; asked: "swipe left or right
// on a trackpad with two fingers (or scroll on the wheel) to change to the
// medals"): the same block's screen is 1 there (27 with R's row of icons
// over it), +0x61A6 the HELP mode, +0x61D6 the page (0 the stats, 1 the
// EMBLEM page), +0x61A7 1 while a page is drawn after a turn (33 frames,
// a press meanwhile is lost). Right and Left both turn to the other page.
constexpr std::uint8_t kStatusScreen = 1;
constexpr std::uint32_t kStatusHelp = usa_ctl(0x61A6u), kStatusTurning = usa_ctl(0x61A7u);
constexpr std::uint32_t kStatusPage = usa_ctl(0x61D6u);
int g_page_target = -1;        // the page the wheel or a swipe asked for
// Its HELP (asked: "Can a long click and hold on a weapon (or any other
// interface zone that supports help text) show the help text as if we
// pressed select and went to that part?"): Select puts the game's HELP hand
// on the window (+0x61A6 1), the D-pad moves it from row to row, A opens the
// row's box (+0x61A6 3; A or B turns a page, the last one closes it), B
// with the hand up leaves (0). The rows ([+0x6188]: ROM for the stats page,
// built in EWRAM for the EMBLEM page) are 12 bytes: the help id (u16), its
// kind (u16), x and y (u16, the subject's left and top: the hand is drawn
// from x - 16 to x - 2, y to y + 7), then the rows Left, Right, Up and Down
// go to. The hand's row is u16 +0x618E; written, the hand is drawn there
// and A opens that row's box. A long press (the pointer still) on a row
// does that: Select if the HELP is not up, the row, A; while a box is up a
// click is A; when it closes, B again if the long press brought the HELP.
constexpr std::uint32_t kHelpRows = usa_ctl(0x6188u), kHelpRow = usa_ctl(0x618Eu);
constexpr std::uint8_t kHelpHand = 1, kHelpBox = 3;
constexpr std::uint16_t kKeyA = 1u << 0, kKeyB = 1u << 1, kKeySelect = 1u << 2, kKeyR = 1u << 8;
constexpr std::uint16_t kKeyStart = 1u << 3;
constexpr int kStartTabX0 = 177, kStartTabX1 = 232, kStartTabY1 = 8;   // the status window's "START:DATA" tab (native)
constexpr int kHelpRowsMax = 64;
constexpr int kLongPress = 27;      // polls held (0.45 s)
constexpr int kLongSlack = 3;       // native pixels the pointer may move meanwhile
constexpr int kHelpWait = 40;       // polls at most for the game to answer a key
enum class HelpStep { Idle, Entering, Opening, Shown, Leaving };
HelpStep g_help = HelpStep::Idle;
bool g_help_ours = false;      // the long press brought the HELP up: B when its box closes
bool g_help_box_seen = false;
int g_help_row = -1, g_help_polls = 0;
int g_hold_polls = -1;         // polls the left button has been held (-1: no long press under way)
int g_hold_x = 0, g_hold_y = 0;
// The equipment screen (asked: "Make the equipment menu work with the
// mouse. When you hover on an equipment slot, you can click to go to the
// item menu and make everything work as expect. You can also click on Power
// type, Ideal type, Release all and Release"): R's Item on a status window,
// the same block's screen 28. The hand's place is u16 +0x618E: 0..3 the
// four slots (lines at y 88 + 16 r), 4..6 POWER TYPE, IDEAL TYPE and
// RELEASE ALL (x 152..199, on the slots' first three lines). Up and Down
// wrap in a column; Left and Right both go across (a slot to the button on
// its line, the fourth to RELEASE ALL; a button to the slot on its line). A
// on a slot picks it: the army's stock in Organize (screen 29), a second
// hand in a battle (A on another slot swaps the two). A on a button does it
// at once. L empties the slot under the hand (the L RELEASE button, x
// 184..231, y 136..151, is drawn only then; L does nothing elsewhere). The
// NAVI box it opens with and the stock's WARNING box are +0x61A6 3, as a
// HELP box.
// The stock (screen 29): five tabs at y 72 (x 64 + 16 t; t = u8 +0x5746;
// Right the next, Left the one before, both wrapping), four rows shown (y
// 88 + 16 k, x 56 on), the hand's row among them u8 +0x574C + t and the
// first shown u8 +0x5754 + t (each tab keeps its own), the tab's count u8
// +0x573F. Up and Down scroll past the rows shown and stop at the ends; R
// and L page four rows; up and down arrows (tile 0x2FB, x 232, y 88 and
// 144) show there is more. A on an item equips it (back to screen 28), or a
// WARNING box when none of it is free (its name in red).
// The spells (asked: "same thing for the spell selection"): R's Spell, the
// same two screens as 30 and 31: four TALENT slots, two buttons (IDEAL
// TYPE, RELEASE ALL) on the first two lines, L RELEASE; the spell list has
// six tabs. The tab count is u8 +0x5747 (5 for the items, 6 for the spells).
// The classes (asked: "New state is on class change. Make it work there
// too"): R's Class, screen 33, the classes the unit may take as pictures in
// columns of two (index = column * 2 + row; the count u8 +0x573F), four
// columns shown (x 16 + 56 c .. +40; rows y 88 and 128, 32 tall), the
// first shown u8 +0x5754 and the hand's place among them (column * 2 + row)
// u8 +0x574C: the stock's bytes, its tab (+0x5746) set to 0 as it opens.
// Right past the fourth column scrolls; Up and Down stay in a column; L
// and R do nothing. Its frame's four corners (tile 0x2FF) are the hand;
// small arrows at y 152 (x 0, x 232) blink while there is more that way. A
// is the game's CHECK box "Change character's class?" (Yes / No, screen
// byte 18), Select the class's HELP box (+0x61A6 3).
constexpr std::uint8_t kClassScreen = 33;
constexpr unsigned kClassCornerTile = 0x2FFu;
constexpr int kClassCols = 4;
constexpr int kClassStill = 6; // polls at rest before a key (it runs every second frame: keys came 2 frames after the corners)
constexpr int kClassHold = 8;  // polls a direction is held there (Right past the fourth column scrolls only when held 3 frames)
constexpr std::uint8_t kEquipScreen = 28, kStockScreen = 29, kSpellScreen = 30, kSpellStockScreen = 31;
constexpr std::uint32_t kStockCount = usa_ctl(0x573Fu), kStockTab = usa_ctl(0x5746u);
constexpr std::uint32_t kStockTabCount = usa_ctl(0x5747u);
constexpr std::uint32_t kStockHand = usa_ctl(0x574Cu), kStockTop = usa_ctl(0x5754u);   // + the tab
constexpr unsigned kEquipHandTile = 0x2F8u;
constexpr std::uint16_t kKeyL = 1u << 9;
constexpr int kEquipSlots = 4, kEquipRelease = 7;   // the buttons: 3 for the items, 2 for the spells
constexpr int kStockShown = 4, kStockTabsMax = 8, kStockTabFirst = 10, kStockUp = -2, kStockDown = -3;
constexpr int kStockHold = 4;  // polls a key is held in the stock (it reads the keys twice a frame: 2 were one frame, not seen)
int g_eq_target = -1;          // the place the mouse chose (28: 0..6; 29: a row shown, 0..3)
bool g_eq_a = false;           // A once the hand is there (a click on it)
bool g_eq_release = false;     // a click on RELEASE: L
int g_eq_tab = -1;             // the stock's tab a click chose
int g_eq_scroll = 0;           // a click on the stock's up (-1) or down (+1) arrow: a page that way (the class grid's: a column)
int g_class_still = 0;         // polls the class grid has been at rest
bool g_eq_scroll_view = false; // the class grid's step is an arrow's (the column past the view, not past the hand)
int g_eq_press_place = -1;     // the place under the press (the release is the click)
bool g_eq_hold_drag = false;   // the press moved: a drag
bool g_eq_hold_long = false;   // the press was held still: a long press (its release does nothing)
int g_eq_dragged = -1;         // the slot a drag picked: let go over another, the two swapped; elsewhere, unpicked
bool g_eq_unpick = false;      // B once the pick shows (a drag let go off the other slots)
int g_eq_help_at = -1;         // a long press's place: the hand there, then Select (its HELP box)
int g_eq_second = -1;          // the slot for A again once the pick shows (the stock, or the two swapped)
int g_eq_pending = -1;         // the slot an A was sent to, its pick not yet shown (a second click there: the stock)
int g_eq_pending_polls = 0;
int g_eq_wait = 0;             // polls left to wait for the pick to show
int g_eq_pause = 0;            // polls left after an A (let go before the next key)
constexpr int kGridCols = 4, kGridRowsShown = 3, kGridX = 46, kGridY = 6, kGridStep = 48;
struct UnitGrid {
    int pos = 0, count = 0, first_row = 0;
    bool moving = false;   // the frame not yet on the cursor's cell: wait
    int tab_x = -1, tab_y = -1;   // the "START:DATA" tab (native), which moves with the cursor
};
int g_grid_target = -1;        // the position the mouse chose
bool g_grid_a = false;         // A once the cursor is on it (a click)
// The battle preparation's army roster (states/0324_army_selection): a
// panel at the screen's left (anchored to the wide view's left edge), two
// columns of four units, 40 pixels apart. The lit unit's frame is four 8x8
// corner sprites (tile 0x11F, priority 0: top left at 9 + 40 c, 5 + 40 r,
// the others flipped 22 pixels away); they bob a pixel or two and slide
// over ~4 frames to a new cell. Each unit's portrait is two 16x16 sprites
// at 16 + 40 c, 4 + 40 r and 20 + 40 r. The lit unit's place in the whole
// list is at 0x0202A815 (row * 2 + column; the list scrolls a row when the
// cursor steps past the fourth). A: DISPATCH (placed on the blue cells), R:
// the row with Start Game, L: VIEW MODE (the map's cursor free).
constexpr std::uint32_t kRosterLit = usa(0x0202A815u);
constexpr unsigned kRosterCorner = 0x11Fu;
constexpr int kRosterCols = 2, kRosterRows = 4, kRosterStep = 40, kRosterX = 9, kRosterY = 5;
struct Roster {
    int lit = 0;          // the lit unit's place in the list
    int place = -1;       // its cell on the panel (row * 2 + column), -1 while its frame moves
    unsigned cells = 0;   // the cells with a unit's portrait
    int dx = 0, dy = 0;   // the panel's shift in the wide view
};
// A shop (0325_shop; the layers' layout BGCNT 2E03 / 2D0A / 2B08 / 2A09, mode
// 0). The Buy and Sell lists are one work block, its pointer at 0x02029CAC
// (memory kol-shop-equip): +0x498 the open tab, +0x499 the tabs, +0x49A the
// tab's items, +0x49C the state (3 the list, 5 the NAVI line, 8 Buy's
// quantity, 6 Sell's, 0x0B the "1 Leather Hat for 180 Goth?" box, 0x0D
// "anything else?"), +0x1F0 + tab the lit row among those shown, +0x1F8 +
// tab the rows scrolled; 2 while a tab turns. Tabs: 16x16 sprites at 8 + 16 t, y 16 (Left /
// Right); rows 16 apart from y 32, six shown (Up / Down, scrolling past the
// ends); the hand (tile 0x118) at x -4..0, y 36 + 16 row.
constexpr std::uint32_t kShopBlock = usa(0x02029CACu);
constexpr int kShopRowsShown = 6, kShopRowY = 32, kShopTabX = 8, kShopTabY = 16, kShopListRight = 160;
// The quantity's box (and Hire's level): one digit's arrow (tile 0x11B, not
// flipped) at x 180 or more, y 60..76.
constexpr unsigned kNumberArrow = 0x11Bu;
// The confirmation's box: sprites, its hand (0x118, priority 0) at y 54, x
// 93 on Yes, 133 on No (bobbing 2).
constexpr int kShopYesX = 93, kShopNoStep = 40, kShopYesNoY = 54;
struct ShopList {
    int tab = 0, tabs = 0, count = 0, lit = 0, scroll = 0, shown = 0;
    int dx = 0, dy = 0;
};
int g_shop_tab_target = -1;    // the tab a click chose
int g_shop_settle = 0;         // polls to wait after a tab turned (its ids are written a frame late)
int g_name_settle = 0;          // polls the name entry waits after a wheel step (the rows may scroll, the hand stays)
int g_shop_list_gone = 99;     // polls since the list was last read (after a tab's turn, a frame or two)
constexpr int kShopListGrace = 4;
int g_roster_target = -1;      // the cell the mouse chose
bool g_roster_a = false;       // A once the frame is on it (a click)
int g_roster_rest = 0;         // polls the frame has stood on one cell
int g_roster_rest_place = -1;
// The middle button: L (a press), from the event watch.
std::atomic<unsigned> g_middle_presses{0};
unsigned g_seen_middle = 0;
int g_l_polls = 0;             // L held this many input polls more
// The wheel while browsing the battle map with no unit picked (0330_map_browse;
// a unit under the cursor or not): the game's own L + A (the next unit) a
// notch down, L + B (the one before) a notch up. L alone, then L with the
// other, then L alone again; a rest after, one more notch kept meanwhile.
std::uint16_t g_chord_key = 0;
int g_chord_polls = 0, g_chord_rest = 0, g_chord_queued = 0;
constexpr int kChordPolls = 8, kChordRest = 12;
// The title's menu (NEW GAME, CONTINUE, QUEST MODE, SOUND;
// EV_slot1_title_new_game): its cursor at 0x02031E90 (0-3); the sword beside
// the lit row is two sprites, a 16x16 (tile 0x70) at x 64 and an 8x8 (tile
// 0x74) at x 80, at y 102 + 8 a row; the rows' text 8 pixels apart from y 103
// (one tile row each), from x 90 to about 165.
// The Japanese game's: the cursor at 0x02032838, the menu 8 pixels lower (the
// sword from y 110; regionmap atoj/states/title_menu).
constexpr std::uint32_t kTitleCursor = usa_only(0x02031E90u) | japan_only(0x02032838u);
constexpr unsigned kTitleSwordA = 0x70u, kTitleSwordB = 0x74u;
constexpr int kTitleRows = 4, kTitleSwordX = 64, kTitleSwordY = japan_only(1u) != 0u ? 110 : 102;
// The save slots (CONTINUE > Continue from save, T_load_slots; saving,
// AH_save_screen): three boxes side by side on BG3 in the dialog frame
// (tiles 0x19-0x20; 10 tiles wide, 11 high, from columns 0, 10 and 20 at row
// 8), the lit one in its own palette (4; the others 0xD). Right / Left move
// the light (an empty slot too). No sprite at all on that screen.
struct SaveSlots {
    int lit = 0;
    int x0[3] = {}, x1[3] = {}, y0 = 0, y1 = 0;   // the boxes (native screen pixels)
};
int g_slot_target = -1;        // the slot the mouse chose
bool g_slot_a = false;         // A once it is lit (a click on it)
bool g_slot_a_lit = false;     // A on the slot lit once the light rests (a click elsewhere)
// Quest mode (0318_quest_mode, 2026-12-08, asked: "Same in quest mode"). Its
// screens run on an event script (the script's place, EWRAM 0x020071B8,
// 0x0876127A at the menu, 0x087617AA choosing a book, 0x0876191E at "Explore
// this stage?"):
// - Quest / VS / Exchange: a list in a third frame (BG3 tiles 0x09 top left,
//   0x0A top right, 0x0B bottom left, 0x0C bottom right, 0x0D top, 0x0E
//   bottom, 0x0F left, 0x10 right), the hand (0x118) left of the lit row as
//   in the others: a framed box.
// - "Explore this stage?" Yes / No: the two side by side in the CHECK box
//   (the window frame), a box object (here EWRAM 0x020071C8) with its place
//   in tiles at +0x0A (row) / +0x0B (column) = the frame's top left, the
//   hand at +0x1E (0 Yes, 1 No), +0x1F 3 while it takes input (the VS
//   preparation's box at 0x020376A0 is the same object). The hand is drawn
//   at x = 8 column + 13 + 40 hand, y = 8 row + 30 (it bobs 0..3 to the
//   right); any direction flips it. Read off the frame and the hand's place,
//   so any such box (not only this one) takes the mouse.
// - Choosing a book: Left / Right page through the books (IWRAM 0x03000EC2,
//   wrapping), A takes it; the game's two arrows (tile 0x11A, 8x8, the left
//   one flipped, at 32 and 200, y 112) blink 17 frames on, 15 off.
//   In the Japanese game the hand is 8 further right (x = 8 column + 21 + 40
//   hand: at 29 and 69 there, regionmap/atoj/states/quest_yes_no).
constexpr int kYesNoX = japan_only(1u) != 0u ? 21 : 13, kYesNoY = 30, kYesNoStep = 40, kYesNoBob = 4;
constexpr unsigned kPageArrowTile = 0x11Au;
constexpr int kArrowHold = 30;   // polls the arrows count as up after they were last seen (15 off)
constexpr int kArrowReach = 12;  // pixels round an arrow's middle a click takes it
// A page turned hides the arrows; they come back 17 frames after the press,
// when the game takes the next (it drops one 12 frames after, takes one at
// 16): the next step waits for them (kArrowGone polls at least, kArrowWait
// at most).
constexpr int kArrowWait = 40, kArrowGone = 6;
// The world map (DO_overworld; 2026-12-08, asked: "Now let's work on the
// world map"): the game's 240x160 picture. Its roaming task (0x08128D9C,
// state 4 while it reads the pad; kol_stick_cursor's fourth hook) moves the
// sword (control [0x02029C5C] +0x1E x, +0x1F y, screen pixels, 8..232 and
// 8..152) 3 px a frame a direction, then pulls it a pixel a frame on each
// axis toward the middle of a town within 24 px. A on a town starts the
// march there (the route turns red), A elsewhere, B, L, Start do nothing,
// R opens the world's command menu at the sword. So: the pointer moving
// over the map puts the sword under it (stopped near a town, the game's
// pull takes it on); a click puts it at the click, waits for it to rest
// (the pull done) and is A; a right click is R.
constexpr std::uint32_t kSwordX = 0x1Eu, kSwordY = 0x1Fu;
// The pointer holds the sword by its top-left, the blade's tip (asked: "The
// pointer should follow the top-left of the sword"): its 16x16 sprite sits
// 8 up and left of the point, and its art (four frames, tiles 0x1C7-0x1D6)
// starts at the sprite's (1, 1), so the tip is 7 up and left of the point.
constexpr int kSwordTip = 7;
// The pull (0x0812A268, each frame): of the 24 places (ROM records
// 0x08621228, 0x2C apart, +0x11 / +0x12 the tile x / y), those whose box
// [tile * 8, tile * 8 + 22] on both axes holds the sword's point, the one
// nearest its middle (tile * 8 + 11) by dx + dy (the first of equals) pulls
// it a pixel an axis toward the middle, if the place is known (0x08144214:
// its byte at 0x0200119E + place nonzero). While a place holds the sword,
// the pointer moving inside that place's box leaves it there (asked: "When
// the cursor magnets to a spot, don't make the sword try to force out when
// the cursor moves within the magnet zone. Only when the cursor leaves the
// zone should the sword go back to the cursor").
constexpr std::uint32_t kPlaces = usa(0x08621228u), kPlaceStride = 0x2Cu;
constexpr std::uint32_t kPlaceKnownBytes = usa(0x0200119Eu);
constexpr int kPlaceCount = 24, kPlaceBox = 22, kPlaceMiddle = 11;
constexpr std::uint32_t kWorldKeysHeld = usa(0x03000820u);   // u16 keys held, as the roaming task reads them
constexpr int kWorldLive = 4;    // polls the map counts as roaming after its task's last call
int g_world_live = 0;            // (both on the guest thread)
unsigned g_world_moves = 0;      // the pointer's moves as the sword last took them
bool g_world_click = false;      // a click: the sword to it, then A once it rests
bool g_world_placed = false;     // the sword was put at the click
int g_world_cx = 0, g_world_cy = 0;   // the click's place (native screen pixels)
// The game's sword is hidden while the mouse moves it (asked: "keep the
// sword cursor that replaces the real cursor, and hide the in-game cursor.
// That way we don't see the magnetism"): the pointer is the sword, and the
// game's still goes where the pointer puts it and onto a town's middle
// within its box (the pull), unseen, so a click still picks the town. The
// pad's or the stick's move hands it back (shown) until the pointer moves.
bool g_world_mouse = false;      // the pointer moved the map's sword last
bool g_world_sword_hide = false; // (pointer_tick; read as the picture is drawn, same thread)
// Back on the map (from a town, a menu, a march, a battle, a load), the
// pointer goes to the game's sword, which the game puts on the army's place
// (asked: "When returning to the world map, can the cursor go back to the
// current location?"): pointer_tick moves it (SDL's, the main thread's).
bool g_world_warp = false;
std::uint32_t g_world_wm = 0;    // the roaming task's control block, at its last call
constexpr unsigned kWorldSwordTiles[] = {0x1C7u, 0x1CBu, 0x1CFu, 0x1D3u};   // its four frames
int g_world_lx = -1, g_world_ly = -1, g_world_still = 0;   // the sword at the last call, calls it stayed
bool g_world_a = false;          // the sword rests at the click: A at the next poll
struct PageArrows {
    int lx = 0, rx = 0, y = 0;   // the left and the right arrow (native screen pixels, top left)
    int hold = 0;                // polls left (counted down while they blink off)
};
PageArrows g_arrows;
bool g_arrows_now = false;     // both seen at this poll
// - The winning condition (T_quest_condition): fields side by side in
//   dialog frames on BG3 (the turn count, 64..96; the condition, 96..208;
//   y 72..104); the focused one has the game's yellow arrows inside its
//   right edge (tile 0x11B, 8x8: up at 78, down flipped vertically at 90;
//   only the ways it can go: the condition shows one). Left / Right move
//   between the fields, Up / Down change the focused one, A takes them.
constexpr unsigned kSpinArrowTile = 0x11Bu;
constexpr int kSpinEdge = 16;    // pixels inside a field's right edge that are its arrows
struct Fields {
    int n = 0, focus = 0;
    int x0[4] = {}, x1[4] = {}, y0 = 0, y1 = 0;   // the fields (native screen pixels)
};
int g_field_target = -1;       // the field the mouse chose
int g_spin_step = 0;           // a click on the arrows: -1 Up, +1 Down
int g_arrow_step = 0;          // a click on an arrow: the page to step (-1 left, +1 right)
// The wheel: rows to step (+ up), from the event watch.
std::atomic<int> g_wheel{0};
float g_wheel_rest = 0.0f;     // part of a step not yet taken (event thread)

// Tests: the pointer at a view pixel, clicks, drags and pan keys.
enum class TestKind { Pointer, Click, Right, Wheel, Pan, Look, PadScroll, Keys, Down, Move, Up, RDown, RUp, SWheel, Mid, Gba };
struct TestStep { long a, b; float x, y; TestKind kind; bool done = false; };   // done: an SDL event pushed (once:
// the options menu's held state is loaded again at each change, and the calls count again from 0)
std::vector<TestStep> g_test;
bool g_test_pointer = false;
float g_test_x = 0.0f, g_test_y = 0.0f;
bool g_trace = false;
float g_test_pan_x = 0.0f, g_test_pan_y = 0.0f;   // view pixels dragged this call (tests)
bool g_test_drag = false;                          // the right button dragging (tests)
float g_test_look_x = 0.0f, g_test_look_y = 0.0f;  // view pixels dragged with it, not yet taken

bool in_ewram(std::uint32_t a) { return a >= 0x02000000u && a < 0x02040000u; }

// Our options menu takes the mouse while it is open (kol_menu's menu_mouse_*):
// nothing of it reaches the game, not even a release after it closed. The
// event thread's alone.
bool g_menu_left = false, g_menu_right = false;   // the button went down over the menu
float g_menu_wheel_rest = 0.0f;
bool menu_takes() { return setting_on(Setting::MouseControl) && menu_is_open(); }
// The pointer (output pixels) as the menu's canvas pixel, to `act`.
template <typename F>
void at_menu(F act) {
    float x = 0.0f, y = 0.0f;
    if (menu_point(g_mx.load(), g_my.load(), &x, &y)) act(x, y);
}

// The window's point (x, y) as the window's output pixel.
void put(Uint32 window_id, int x, int y) {
    int px = x, py = y;
    g_window_id.store(window_id);
    if (SDL_Window* w = SDL_GetWindowFromID(window_id)) {
        int ww = 0, wh = 0, ow = 0, oh = 0;
        SDL_GetWindowSize(w, &ww, &wh);
        SDL_Renderer* r = SDL_GetRenderer(w);
        if (r && ww > 0 && wh > 0 && SDL_GetRendererOutputSize(r, &ow, &oh) == 0 && ow > 0 && oh > 0) {
            px = static_cast<int>(static_cast<long long>(x) * ow / ww);
            py = static_cast<int>(static_cast<long long>(y) * oh / wh);
        }
    }
    g_mx.store(px);
    g_my.store(py);
    g_inside.store(true);
}

// Whether the map pans now: set by the cursor's task within the last two
// pictures (it stops being called off the battle map).
bool pan_ok_now() {
    if (!g_pan_ok.load()) return false;
    const std::uint64_t at = g_pan_ok_at.load();
    return gbarecomp::g_runtime_presented_frame <= at + 2;
}

// A scroll from a trackpad (a precise device): fingers on it (where its
// touches come), one with fractions, or any within kPreciseHold of one (its
// whole steps come too). Marks the time.
bool precise_scroll(float wx, float wy) {
    const bool fractions = wx != std::floor(wx) || wy != std::floor(wy);
    if (fractions) g_precise_at.store(SDL_GetTicks() + 1u);
    if (g_pad_seen.load() && g_pad_fingers.load() >= 1) return true;
    const std::uint32_t at = g_precise_at.load();
    return at != 0u && SDL_GetTicks() + 1u - at < kPreciseHold;
}

// A mouse's wheel: a step a notch (+ up).
int wheel_steps(float* rest, float wy) {
    *rest += wy;
    const int steps = static_cast<int>(*rest);
    *rest -= static_cast<float>(steps);
    return steps;
}

// A trackpad's sideways swipe: +1 the next page, -1 the one before, once a
// swipe; 0 otherwise. dx: the fingers' way (+ right).
int pad_swipe(float dx) {
    const std::uint32_t now = SDL_GetTicks();
    if (now - g_swipe_at > kPadRestMs) {   // a new swipe
        g_swipe_rest = 0.0f;
        g_swipe_done = false;
    }
    g_swipe_at = now;
    if (g_swipe_done) return 0;
    g_swipe_rest += dx;
    if (std::abs(g_swipe_rest) < kPadStepUnits) return 0;
    g_swipe_done = true;
    return g_swipe_rest < 0.0f ? 1 : -1;
}

// A trackpad: a step every kPadStepUnits up or down, counted again after a
// pause or a turn; nothing from a scroll mostly sideways.
int pad_steps(float* rest, std::uint32_t* at, float wx, float wy) {
    const std::uint32_t now = SDL_GetTicks();
    if (now - *at > kPadRestMs || (wy > 0.0f && *rest < 0.0f) || (wy < 0.0f && *rest > 0.0f)) *rest = 0.0f;
    *at = now;
    if (std::abs(wx) > 2.0f * std::abs(wy)) return 0;
    *rest += wy;
    const int steps = static_cast<int>(*rest / kPadStepUnits);
    *rest -= static_cast<float>(steps) * kPadStepUnits;
    return steps;
}

// The pointer put away while a controller or the keyboard's arrows play
// (asked 2026-12-11), back at the mouse's next move, click or scroll.
std::atomic<bool> g_pointer_idle{false};
constexpr int kPadAxisWake = 12000;   // a stick or trigger past this: the pad is used

std::atomic<bool> g_pointer_back_warp{false};   // back on the world map: to the game's sword first

// True when the event is only the pointer coming back on the world map: it
// appears on the game's sword (asked 2026-12-11), not where the mouse was
// left, and this move is not the sword's.
bool pointer_idle_from(const SDL_Event* e) {
    bool idle = false, back = false;
    switch (e->type) {
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_JOYBUTTONDOWN:
        case SDL_JOYHATMOTION: idle = true; break;
        case SDL_CONTROLLERAXISMOTION: idle = std::abs(static_cast<int>(e->caxis.value)) > kPadAxisWake; break;
        case SDL_KEYDOWN:
            switch (e->key.keysym.scancode) {
                case SDL_SCANCODE_UP: case SDL_SCANCODE_DOWN:
                case SDL_SCANCODE_LEFT: case SDL_SCANCODE_RIGHT: idle = true; break;
                default: break;
            }
            break;
        case SDL_MOUSEMOTION: back = e->motion.which != SDL_TOUCH_MOUSEID && (e->motion.xrel || e->motion.yrel); break;
        case SDL_MOUSEBUTTONDOWN: back = e->button.which != SDL_TOUCH_MOUSEID; break;
        case SDL_MOUSEWHEEL: back = e->wheel.which != SDL_TOUCH_MOUSEID; break;
        default: break;
    }
    if (idle && !g_pointer_idle.exchange(true) && g_trace) std::printf("mouse: pointer put away (pad or arrows)\n");
    if (back && g_pointer_idle.exchange(false)) {
        const bool world = e->type == SDL_MOUSEMOTION && g_world_live > 0 && g_world_wm != 0u;
        if (g_trace) std::printf("mouse: pointer back%s\n", world ? " (to the world map's sword)" : "");
        if (world) {
            g_pointer_back_warp.store(true);
            return true;
        }
    }
    return false;
}

int on_event(void*, SDL_Event* e) {
    if (pointer_idle_from(e)) return 0;
    switch (e->type) {
        case SDL_MOUSEMOTION: {
            if (e->motion.which == SDL_TOUCH_MOUSEID) break;
            const int ox = g_mx.load(), oy = g_my.load();
            put(e->motion.windowID, e->motion.x, e->motion.y);
            if (g_menu_left) {   // a drag over the menu: scrolls it
                at_menu([](float x, float y) { menu_mouse_button(1, x, y); });
                break;
            }
            if (menu_takes()) {
                at_menu([](float x, float y) { menu_mouse_hover(x, y); });
                break;
            }
            if (g_right_held.load()) {
                if (!g_right_drag.load() && (std::abs(e->motion.x - g_rpress_wx) > kDragStart ||
                                             std::abs(e->motion.y - g_rpress_wy) > kDragStart))
                    g_right_drag.store(true);   // a drag: the look, and no B
                if (g_right_drag.load()) {      // the cell under the pointer is not taken
                    g_look_dx.fetch_add(g_mx.load() - ox);
                    g_look_dy.fetch_add(g_my.load() - oy);
                    break;
                }
            }
            if (g_held_press.load()) {
                if (!g_dragging.load() && (std::abs(e->motion.x - g_press_wx) > kDragStart ||
                                           std::abs(e->motion.y - g_press_wy) > kDragStart)) {
                    g_dragging.store(true);
                    // From the press, so the map keeps to the pointer.
                    g_drag_dx.fetch_add(g_mx.load() - ox);
                    g_drag_dy.fetch_add(g_my.load() - oy);
                    break;
                }
                if (g_dragging.load()) {
                    g_drag_dx.fetch_add(g_mx.load() - ox);
                    g_drag_dy.fetch_add(g_my.load() - oy);
                    break;   // no look for the cell while dragging
                }
            }
            g_moves.fetch_add(1);
            break;
        }
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP:
            if (e->button.which == SDL_TOUCH_MOUSEID) break;
            if (e->button.button == SDL_BUTTON_RIGHT) {
                // B at the release of a click; a drag is the camera's look.
                put(e->button.windowID, e->button.x, e->button.y);
                if (e->type == SDL_MOUSEBUTTONDOWN && menu_takes()) {
                    g_menu_right = true;
                    break;
                }
                if (e->type == SDL_MOUSEBUTTONUP && g_menu_right) {   // B in the menu
                    g_menu_right = false;
                    if (menu_takes()) menu_mouse_back();
                    if (g_trace) std::printf("mouse: call=%ld menu B\n", g_calls);
                    break;
                }
                if (e->type == SDL_MOUSEBUTTONDOWN) {
                    if (setting_on(Setting::MouseControl)) {
                        g_rpress_wx = e->button.x;
                        g_rpress_wy = e->button.y;
                        g_right_drag.store(false);
                        g_right_held.store(true);
                    }
                } else if (g_right_held.exchange(false)) {
                    if (!g_right_drag.exchange(false)) g_right_presses.fetch_add(1);
                }
                break;
            }
            if (e->button.button == SDL_BUTTON_MIDDLE) {   // L at the release
                put(e->button.windowID, e->button.x, e->button.y);
                if (e->type == SDL_MOUSEBUTTONUP && setting_on(Setting::MouseControl) && !menu_takes())
                    g_middle_presses.fetch_add(1);
                break;
            }
            if (e->button.button != SDL_BUTTON_LEFT) break;
            put(e->button.windowID, e->button.x, e->button.y);
            if (e->type == SDL_MOUSEBUTTONDOWN && menu_takes()) {
                g_menu_left = true;
                at_menu([](float x, float y) {
                    menu_mouse_hover(x, y);   // the row pressed takes the hand: the click is A on it
                    menu_mouse_button(0, x, y);
                    if (g_trace) std::printf("mouse: call=%ld menu press at %.0f,%.0f\n", g_calls, x, y);
                });
                break;
            }
            if (e->type == SDL_MOUSEBUTTONUP && g_menu_left) {
                g_menu_left = false;
                at_menu([](float x, float y) { menu_mouse_button(2, x, y); });
                break;
            }
            g_left.store(e->type == SDL_MOUSEBUTTONDOWN);
            if (e->type == SDL_MOUSEBUTTONDOWN) {
                if (setting_on(Setting::MouseControl) && pan_ok_now()) {
                    // A drag or a click: known at the release.
                    g_press_wx = e->button.x;
                    g_press_wy = e->button.y;
                    g_dragging.store(false);
                    g_held_press.store(true);
                } else {
                    g_presses.fetch_add(1);
                }
            } else if (g_held_press.exchange(false)) {
                if (!g_dragging.exchange(false)) g_clicks.fetch_add(1);
            }
            break;
        case SDL_FINGERDOWN:
        case SDL_FINGERUP: {
            // A trackpad's (macOS: no window, the mouse's touch id); not a screen's.
            if (e->tfinger.touchId != SDL_MOUSE_TOUCHID) break;
            g_pad_seen.store(true);
            const std::uint64_t id = static_cast<std::uint64_t>(e->tfinger.fingerId);
            int k = 0;
            while (k < g_pad_n && g_pad_ids[k] != id) ++k;
            if (e->type == SDL_FINGERDOWN) {
                if (k == g_pad_n && g_pad_n < 8) g_pad_ids[g_pad_n++] = id;
            } else if (k < g_pad_n) {
                g_pad_ids[k] = g_pad_ids[--g_pad_n];
            }
            g_pad_fingers.store(g_pad_n);
            if (g_trace) std::printf("mouse: trackpad fingers %d\n", g_pad_n);
            break;
        }
        case SDL_MOUSEWHEEL: {
            if (e->wheel.which == SDL_TOUCH_MOUSEID || !setting_on(Setting::MouseControl)) break;
            const bool precise = precise_scroll(e->wheel.preciseX, e->wheel.preciseY);
            if (menu_is_open()) {   // the menu's hand a row a step (+ up, as the system gives it)
                const int steps = precise ? pad_steps(&g_menu_pad_rest, &g_menu_pad_rest_at, e->wheel.preciseX,
                                                      e->wheel.preciseY)
                                          : wheel_steps(&g_menu_wheel_rest, e->wheel.preciseY);
                if (steps != 0) menu_mouse_wheel(steps);
                if (steps != 0 && g_trace) std::printf("mouse: call=%ld menu wheel %d\n", g_calls, steps);
                break;
            }
            // The look: two fingers on a trackpad (or a precise scroll where no
            // touch is ever reported), the way the fingers went.
            {
                const float wx = e->wheel.preciseX, wy = e->wheel.preciseY;
                const bool pad = g_pad_seen.load() ? g_pad_fingers.load() >= 2 : precise;
                if (g_trace) {
                    static std::uint32_t last = 0;
                    const std::uint32_t now = SDL_GetTicks();
                    if (now - last > 200u) {   // (a few a second)
                        last = now;
                        std::printf("mouse: scroll %.2f,%.2f%s fingers %d%s\n", wx, wy,
                                    e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? " flipped" : "",
                                    g_pad_fingers.load(), pad ? ": the look" : "");
                    }
                }
                if (pad) {
                    const bool flipped = e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED;
                    float scale = kScrollPoints * 16.0f;   // to output pixels x16
                    if (SDL_Window* w = SDL_GetWindowFromID(e->wheel.windowID)) {
                        int ww = 0, wh = 0, ow = 0, oh = 0;
                        SDL_GetWindowSize(w, &ww, &wh);
                        SDL_Renderer* r = SDL_GetRenderer(w);
                        if (r && wh > 0 && SDL_GetRendererOutputSize(r, &ow, &oh) == 0 && oh > 0)
                            scale *= static_cast<float>(oh) / static_cast<float>(wh);
                    }
                    // SDL's x is the scroll's right, y its up; natural scrolling
                    // (flipped) has the fingers go the content's way.
                    g_scroll_dx16.fetch_add(static_cast<int>(std::lround((flipped ? -wx : wx) * scale)));
                    g_scroll_dy16.fetch_add(static_cast<int>(std::lround((flipped ? wy : -wy) * scale)));
                }
            }
            // The lists' steps, as the system gives it (natural scrolling and all): + is up.
            if (precise) {
                const float wx = e->wheel.preciseX, wy = e->wheel.preciseY;
                if (std::abs(wx) > 2.0f * std::abs(wy)) {   // sideways: a swipe (the fingers' way)
                    const bool flipped = e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED;
                    if (const int page = pad_swipe(flipped ? -wx : wx); page != 0) {
                        g_swipe.store(page);
                        if (g_trace) std::printf("mouse: call=%ld trackpad swipe, page %d\n", g_calls, page);
                    }
                }
                const int steps = pad_steps(&g_pad_rest, &g_pad_rest_at, wx, wy);
                if (steps != 0) {   // one waiting at most
                    int cur = g_wheel.load();
                    while (!g_wheel.compare_exchange_weak(cur, std::clamp(cur + steps, -1, 1))) {
                    }
                    if (g_trace) std::printf("mouse: call=%ld trackpad step %d\n", g_calls, steps);
                }
            } else {
                const int steps = wheel_steps(&g_wheel_rest, e->wheel.preciseY);
                if (steps != 0) g_wheel.fetch_add(steps);
            }
            break;
        }
        case SDL_WINDOWEVENT:
            if (e->window.event == SDL_WINDOWEVENT_LEAVE) g_inside.store(false);
            if (e->window.event == SDL_WINDOWEVENT_FOCUS_LOST) {   // no lift may come
                g_pad_n = 0;
                g_pad_fingers.store(0);
                g_right_held.store(false);
                g_right_drag.store(false);
            }
            break;
        default:
            break;
    }
    return 1;
}

// The pointer as a pixel of the presented view, false off the picture.
bool pointer_view(float* fx, float* fy) {
    const int fw = gbarecomp::g_present_frame_view[2], fh = gbarecomp::g_present_frame_view[3];
    if (g_test_pointer) {
        *fx = g_test_x;
        *fy = g_test_y;
    } else {
        const int* r = gbarecomp::g_present_picture_rect;
        if (!g_inside.load() || r[2] <= 0 || r[3] <= 0 || fw <= 0 || fh <= 0) return false;
        *fx = (static_cast<float>(g_mx.load() - r[0]) + 0.5f) * static_cast<float>(fw) / static_cast<float>(r[2]);
        *fy = (static_cast<float>(g_my.load() - r[1]) + 0.5f) * static_cast<float>(fh) / static_cast<float>(r[3]);
    }
    return *fx >= 0.0f && *fy >= 0.0f && *fx < static_cast<float>(fw) && *fy < static_cast<float>(fh);
}

// The pointer on the game's 240x160 screen (native pixels), false off the
// picture.
bool pointer_native(int* nx, int* ny) {
    float fx = 0.0f, fy = 0.0f;
    if (!pointer_view(&fx, &fy)) return false;
    const int fw = gbarecomp::g_present_frame_view[2], fh = gbarecomp::g_present_frame_view[3];
    if (fw < 240 || fh < 160) return false;
    *nx = static_cast<int>(std::floor(fx)) - (fw - 240) / 2;
    *ny = static_cast<int>(std::floor(fy)) - (fh - 160) / 2;
    return true;
}

// World point -> view pixel, as the presented picture placed it.
struct Projection {
    bool warp = false;
    PerspectivePick pick;
    float kx = 0.0f, ky = 0.0f;   // not warped: (X - Z) / 2 + kx, (X + Z) / 4 - Y / 2 + ky
    void at(float X, float Y, float Z, float* v) const {
        if (warp) {
            perspective_pick_project(pick, X, Y, Z, &v[0], &v[1]);
        } else {
            v[0] = (X - Z) * 0.5f + kx;
            v[1] = (X + Z) * 0.25f - Y * 0.5f + ky;
        }
    }
};

int s16(std::uint32_t a) { return static_cast<std::int16_t>(bus_read_u16(a)); }

bool projection(Projection* p) {
    if (perspective_pick_camera(&p->pick)) {
        p->warp = true;
        return true;
    }
    const int fw = gbarecomp::g_present_frame_view[2], fh = gbarecomp::g_present_frame_view[3];
    if (fw < 240 || fh < 160) return false;
    // The cursor's slot, or failing that (no cursor: the facing at a turn's
    // end) the acting unit's own (+4 its map object).
    const std::uint32_t acting = bus_read_u32(kActingObject);
    int found = -1;
    for (int pass = 0; pass < 2 && found < 0; ++pass)
        for (int s = 0; s < kSlots; ++s) {
            const std::uint32_t o = kSlotArray + static_cast<std::uint32_t>(s) * kSlotStride;
            if (pass == 0 ? bus_read_u32(o) == kCursorSlotFn
                          : in_ewram(acting) && bus_read_u32(o + 4) == acting && bus_read_u32(o) != 0u) {
                found = s;
                break;
            }
        }
    if (found >= 0) {
        const std::uint32_t o = kSlotArray + static_cast<std::uint32_t>(found) * kSlotStride;
        const int X = s16(o + 0x08), Y = s16(o + 0x0A), Z = s16(o + 0x0C);
        const int sx = s16(o + 0x1C), sy = s16(o + 0x1E);
        // The game's own projection (0x080769D0), shifts and all.
        const int hw_kx = sx - ((X - Z) >> 1);
        const int hw_ky = sy - (((X + Z) >> 2) - (Y >> 1));
        p->kx = static_cast<float>(hw_kx + (fw - 240) / 2);
        p->ky = static_cast<float>(hw_ky + (fh - 160) / 2);
        return true;
    }
    return false;
}

// Whether (px, py) is inside the quad v (convex, either way round); a quad
// seen edge on holds nothing.
bool inside(const float v[4][2], float px, float py) {
    float area = 0.0f;
    int pos = 0, neg = 0;
    for (int i = 0; i < 4; ++i) {
        const float* a = v[i];
        const float* b = v[(i + 1) & 3];
        area += a[0] * b[1] - b[0] * a[1];
        const float c = (b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0]);
        if (c > 0.0f) ++pos;
        else if (c < 0.0f) ++neg;
    }
    return std::fabs(area) >= 1.0f && !(pos && neg);
}

struct Map {
    std::uint32_t cells = 0;
    int w = 0, d = 0;
    bool ok() const { return cells != 0; }
    std::uint32_t cell(int x, int z) const { return cells + static_cast<std::uint32_t>(x + z * 32) * 4u; }
    // The cell's height, or -1 off the map or off the field.
    int height(int x, int z) const {
        if (x < 0 || z < 0 || x >= w || z >= d) return -1;
        const std::uint32_t e = cell(x, z);
        if (bus_read_u8(e) == kOffField) return -1;
        return bus_read_u8(e + 1);
    }
    bool may(int x, int z) const {
        return x >= 0 && z >= 0 && x < w && z < d && (bus_read_u8(cell(x, z) + 2) & kCursorMay);
    }
};

Map map_now() {
    Map m;
    const std::uint32_t hdr = bus_read_u32(kMapPtr);
    const std::uint32_t cells = bus_read_u32(kCellsPtr);
    // The header is in the cartridge, the cells in EWRAM.
    if (!(hdr >= 0x08000000u && hdr < 0x08800000u) && !in_ewram(hdr)) return m;
    if (!in_ewram(cells)) return m;
    m.w = std::min(32, static_cast<int>(bus_read_u16(hdr + 6)));
    m.d = std::min(32, static_cast<int>(bus_read_u16(hdr + 8)));
    if (m.w <= 0 || m.d <= 0) return m;
    m.cells = cells;
    return m;
}

// The cell under view pixel (fx, fy): the nearest whose top or near side is
// drawn there.
bool pick(const Map& m, const Projection& p, float fx, float fy, int* hx, int* hz) {
    for (int s = m.w + m.d - 2; s >= 0; --s)
        for (int x = std::min(m.w - 1, s); x >= 0 && s - x < m.d; --x) {
            const int z = s - x;
            const int h = m.height(x, z);
            if (h < 0) continue;
            const float Y = static_cast<float>(h * 16);
            const float X0 = static_cast<float>(x * 32), X1 = X0 + 32.0f;
            const float Z0 = static_cast<float>(z * 32), Z1 = Z0 + 32.0f;
            float q[4][2];
            p.at(X0, Y, Z0, q[0]);
            p.at(X1, Y, Z0, q[1]);
            p.at(X1, Y, Z1, q[2]);
            p.at(X0, Y, Z1, q[3]);
            bool hit = inside(q, fx, fy);
            // The side facing +X, down to the neighbour there (the ground
            // at the map's edge).
            const int hxn = m.height(x + 1, z);
            const float yx = hxn < 0 ? 0.0f : static_cast<float>(hxn * 16);
            if (!hit && yx < Y) {
                p.at(X1, Y, Z0, q[0]);
                p.at(X1, Y, Z1, q[1]);
                p.at(X1, yx, Z1, q[2]);
                p.at(X1, yx, Z0, q[3]);
                hit = inside(q, fx, fy);
            }
            // The side facing +Z.
            const int hzn = m.height(x, z + 1);
            const float yz = hzn < 0 ? 0.0f : static_cast<float>(hzn * 16);
            if (!hit && yz < Y) {
                p.at(X0, Y, Z1, q[0]);
                p.at(X1, Y, Z1, q[1]);
                p.at(X1, yz, Z1, q[2]);
                p.at(X0, yz, Z1, q[3]);
                hit = inside(q, fx, fy);
            }
            if (hit) {
                *hx = x;
                *hz = z;
                return true;
            }
        }
    return false;
}

void forget_on_state_load() {
    if (g_epoch == g_runtime_state_epoch) return;
    g_epoch = g_runtime_state_epoch;
    g_calls = 0;
    g_pending = false;
    g_test_pointer = false;
    g_owns = false;
    g_last_cx = g_last_cz = -1;
    g_pan_set = false;
    g_pan_rx = g_pan_ry = 0.0f;
    g_drag_dx.store(0);
    g_drag_dy.store(0);
}

bool g_test_keys = false;
std::uint16_t g_test_gba = 0;   // pad keys a test holds this poll ("a-b:gba,mask")

void test_tick() {
    g_test_pan_x = g_test_pan_y = 0.0f;
    g_test_drag = false;
    g_test_gba = 0;
    if (g_test_keys) {
        g_key_pan_x.store(0);
        g_key_pan_y.store(0);
    }
    for (TestStep& t : g_test) {
        if (t.kind == TestKind::Wheel) {
            if (g_calls == t.a) g_wheel.fetch_add(static_cast<int>(t.y));
            continue;
        }
        if (t.kind == TestKind::Click || t.kind == TestKind::Right) {
            if (g_calls == t.a) (t.kind == TestKind::Click ? g_presses : g_right_presses).fetch_add(1);
            continue;
        }
        if (t.kind == TestKind::Mid) {   // a real SDL middle click (down and up) at a window point
            if (g_calls != t.a || t.done) continue;
            t.done = true;
            for (int k = 0; k < 2; ++k) {
                SDL_Event e{};
                e.type = k == 0 ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
                e.button.button = SDL_BUTTON_MIDDLE;
                e.button.x = static_cast<Sint32>(t.x);
                e.button.y = static_cast<Sint32>(t.y);
                SDL_PushEvent(&e);
            }
            continue;
        }
        if (t.kind == TestKind::SWheel) {   // a real SDL wheel event (a mouse's: whole steps)
            if (g_calls != t.a || t.done) continue;
            t.done = true;
            SDL_Event e{};
            e.type = SDL_MOUSEWHEEL;
            e.wheel.y = static_cast<Sint32>(t.y);
            e.wheel.preciseY = t.y;
            SDL_PushEvent(&e);
            continue;
        }
        if (t.kind == TestKind::PadScroll) {
            // Real SDL events: two fingers down at a, a scroll each call, lifted after b.
            if (g_calls < t.a || g_calls > t.b + 1) continue;
            SDL_Event e{};
            if (g_calls == t.a || g_calls == t.b + 1) {
                for (int f = 1; f <= 2; ++f) {
                    e = SDL_Event{};
                    e.type = g_calls == t.a ? SDL_FINGERDOWN : SDL_FINGERUP;
                    e.tfinger.touchId = SDL_MOUSE_TOUCHID;
                    e.tfinger.fingerId = f;
                    SDL_PushEvent(&e);
                }
            }
            if (g_calls <= t.b) {
                e = SDL_Event{};
                e.type = SDL_MOUSEWHEEL;
                e.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
                e.wheel.x = static_cast<Sint32>(t.x);   // (SDL2 over SDL3 takes these)
                e.wheel.y = static_cast<Sint32>(t.y);
                e.wheel.preciseX = t.x;
                e.wheel.preciseY = t.y;
                SDL_PushEvent(&e);
            }
            continue;
        }
        if (t.kind == TestKind::Down || t.kind == TestKind::Move || t.kind == TestKind::Up ||
            t.kind == TestKind::RDown || t.kind == TestKind::RUp) {
            // Real SDL events, through the event watch (window points).
            if (g_calls != t.a || t.done) continue;
            t.done = true;
            SDL_Event e{};
            if (t.kind == TestKind::Move) {
                e.type = SDL_MOUSEMOTION;
                e.motion.x = static_cast<Sint32>(t.x);
                e.motion.y = static_cast<Sint32>(t.y);
            } else {
                e.type = t.kind == TestKind::Down || t.kind == TestKind::RDown ? SDL_MOUSEBUTTONDOWN
                                                                               : SDL_MOUSEBUTTONUP;
                e.button.button = t.kind == TestKind::RDown || t.kind == TestKind::RUp ? SDL_BUTTON_RIGHT
                                                                                       : SDL_BUTTON_LEFT;
                e.button.x = static_cast<Sint32>(t.x);
                e.button.y = static_cast<Sint32>(t.y);
            }
            SDL_PushEvent(&e);
            continue;
        }
        if (g_calls < t.a || g_calls > t.b) continue;
        if (t.kind == TestKind::Pan) {
            g_test_pan_x += t.x;
            g_test_pan_y += t.y;
            continue;
        }
        if (t.kind == TestKind::Look) {
            g_test_drag = true;
            g_test_look_x += t.x;
            g_test_look_y += t.y;
            continue;
        }
        if (t.kind == TestKind::Gba) {
            if (g_calls >= t.a && g_calls <= t.b) g_test_gba = static_cast<std::uint16_t>(g_test_gba | static_cast<unsigned>(t.x));
            continue;
        }
        if (t.kind == TestKind::Keys) {
            g_test_keys = true;
            g_key_pan_x.store(static_cast<int>(t.x));
            g_key_pan_y.store(static_cast<int>(t.y));
            continue;
        }
        g_test_pointer = true;
        g_test_x = t.x;
        g_test_y = t.y;
        if (g_calls == t.a) g_moves.fetch_add(1);
    }
}

std::uint16_t cam_u16(std::uint32_t a) { return bus_read_u16(a); }

// View pixels -> the camera's pixels near the cursor's cell: the picture's
// own scale there (the warp shrinks the far rows), else 1 to 1.
void view_to_camera(float dvx, float dvy, float* dcx, float* dcy) {
    *dcx = dvx;
    *dcy = dvy;
    Projection p;
    if (!perspective_pick_camera(&p.pick)) return;
    p.warp = true;
    const Map m = map_now();
    const int cx = bus_read_u16(kCursor + kCellX), cz = bus_read_u16(kCursor + kCellZ);
    const int h = m.ok() ? std::max(0, m.height(cx, cz)) : 0;
    const float X = static_cast<float>(cx * 32 + 16), Z = static_cast<float>(cz * 32 + 16);
    const float Y = static_cast<float>(h * 16);
    // A camera pixel right is X - Z up 2; a pixel down is X + Z up 4.
    float o[2], r[2], d[2];
    p.at(X, Y, Z, o);
    p.at(X + 8.0f, Y, Z - 8.0f, r);    // 8 camera pixels right
    p.at(X + 16.0f, Y, Z + 16.0f, d);  // 8 down
    const float a = (r[0] - o[0]) / 8.0f, b = (d[0] - o[0]) / 8.0f;
    const float c = (r[1] - o[1]) / 8.0f, e = (d[1] - o[1]) / 8.0f;
    const float det = a * e - b * c;
    if (std::fabs(det) < 1e-3f) return;
    *dcx = (e * dvx - b * dvy) / det;
    *dcy = (-c * dvx + a * dvy) / det;
}

// Pan the camera by (dx, dy) of its pixels: its target moved within the
// game's bounds and stopped there, for the game's step to set it.
void pan_camera(float dx, float dy) {
    g_pan_rx += dx;
    g_pan_ry += dy;
    const int ix = static_cast<int>(g_pan_rx), iy = static_cast<int>(g_pan_ry);
    if (ix == 0 && iy == 0) return;
    g_pan_rx -= static_cast<float>(ix);
    g_pan_ry -= static_cast<float>(iy);
    int x = cam_u16(kCamPos) + ix, y = cam_u16(kCamPos + 2) + iy;
    const int x0 = bus_read_u16(kCursor + kBoundMin), y0 = bus_read_u16(kCursor + kBoundMin + 2);
    const int x1 = bus_read_u16(kCursor + kBoundMax), y1 = bus_read_u16(kCursor + kBoundMax + 2);
    if (x0 <= x1) x = std::clamp(x, x0, x1);
    if (y0 <= y1) y = std::clamp(y, y0, y1);
    // From straight above, the middle of the view stays on the map too: the game's
    // bounds are for rows its heights move, and a view held at a high cell's height
    // went half a screen past the map's bottom. A row is 4 of X + Z.
    if (const float mid = perspective_top_depth(); mid > -1.0e8f) {
        const Map m = map_now();
        int lo = INT_MAX, hi = INT_MIN;
        for (int cz = 0; m.ok() && cz < m.d; ++cz)
            for (int cx = 0; cx < m.w; ++cx)
                if (m.height(cx, cz) >= 0) lo = std::min(lo, (cx + cz) * 32), hi = std::max(hi, (cx + cz) * 32 + 64);
        const int at = cam_u16(kCamPos + 2);
        if (lo < hi) y = std::clamp(y, std::min(at, at - static_cast<int>((mid - lo) / 4.0f)), std::max(at, at + static_cast<int>((hi - mid) / 4.0f)));
    }
    if (x == cam_u16(kCamPos) && y == cam_u16(kCamPos + 2)) {
        g_pan_rx = g_pan_ry = 0.0f;   // against a bound: nothing kept for later
        return;
    }
    bus_write_u16(kCamTarget, static_cast<std::uint16_t>(x));
    bus_write_u16(kCamTarget + 2, static_cast<std::uint16_t>(y));
    bus_write_u32(kCamVelocity, 0);
    g_pan_set = true;
    g_pan_tx = x;
    g_pan_ty = y;
    g_owns = g_view_held = true;
    g_pan_settle = 4;
    if (g_trace)
        std::printf("mouse: call=%ld pan to (%d,%d) bounds (%d,%d)-(%d,%d)\n", g_calls, x, y, x0, y0, x1, y1);
}

// The camera's pans this frame: the keys and the drag.
void pan_tick(bool ok) {
    const int dxo = g_drag_dx.exchange(0), dyo = g_drag_dy.exchange(0);
    if (!ok) return;
    float dvx = g_test_pan_x, dvy = g_test_pan_y;   // view pixels the map is dragged
    const int* r = gbarecomp::g_present_picture_rect;
    const int fw = gbarecomp::g_present_frame_view[2], fh = gbarecomp::g_present_frame_view[3];
    if ((dxo || dyo) && r[2] > 0 && r[3] > 0) {
        dvx += static_cast<float>(dxo) * static_cast<float>(fw) / static_cast<float>(r[2]);
        dvy += static_cast<float>(dyo) * static_cast<float>(fh) / static_cast<float>(r[3]);
    }
    float cx = 0.0f, cy = 0.0f;
    if (dvx != 0.0f || dvy != 0.0f) {
        view_to_camera(dvx, dvy, &cx, &cy);
        cx = -cx;   // the map goes with the pointer: the camera the other way
        cy = -cy;
    }
    const float speed = g_key_pan_fast.load() ? kKeyPanFast : kKeyPan;
    cx += static_cast<float>(g_key_pan_x.load()) * speed;
    // (From straight above a camera pixel down is two of the view's: half, for the
    // same speed every way.)
    cy += static_cast<float>(g_key_pan_y.load()) * speed * (1.0f - 0.5f * perspective_top_view());
    if (cx != 0.0f || cy != 0.0f) pan_camera(cx, cy);
}

// From the cursor's task, before the stick (kol_stick_cursor).
void on_task() {
    forget_on_state_load();
    ++g_calls;
    if (!g_test.empty()) test_tick();
    g_pan_set = false;
    const unsigned moves = g_moves.load();
    if (!setting_on(Setting::MouseControl)) {
        g_seen_moves = moves;
        g_pending = false;
        g_owns = false;
        g_pan_ok.store(false);
        g_drag_dx.store(0);
        g_drag_dy.store(0);
        return;
    }
    // The cursor moved without the mouse (the pad, the stick, the game): the
    // camera follows it again.
    {
        const int cx = bus_read_u16(kCursor + kCellX), cz = bus_read_u16(kCursor + kCellZ);
        if (cx != g_last_cx || cz != g_last_cz) {
            if (g_owns && g_trace)
                std::printf("mouse: call=%ld cursor moved to (%d,%d) without the mouse: camera follows\n",
                            g_calls, cx, cz);
            g_owns = false;
            g_last_cx = cx;
            g_last_cz = cz;
        }
    }
    const bool free = bus_read_u8(kCursor + kMode) == kModeFree && bus_read_u8(kCursor + kLock) != 0xFFu;
    const bool pan_ok = free && !menu_is_open();
    g_pan_ok_at.store(gbarecomp::g_runtime_presented_frame);
    g_pan_ok.store(pan_ok);
    pan_tick(pan_ok);
    if (moves != g_seen_moves) {
        g_seen_moves = moves;
        g_pending = true;
    }
    if (g_dragging.load()) g_pending = false;
    if (!g_pending) return;
    const std::uint16_t held = bus_read_u16(kCursor + kHeld);
    if (!free ||
        // No direction, and none of A, Select, Start, R, L: the pad's step
        // path refuses on those (kol_stick_cursor).
        (held & 0x03FDu)) {
        if (g_trace)
            std::printf("mouse: call=%ld not ours: mode=%u lock=%u held=%04X\n", g_calls,
                        bus_read_u8(kCursor + kMode), bus_read_u8(kCursor + kLock), held);
        g_pending = false;
        return;
    }
    if (bus_read_u8(kCursor + kPanning) != 0) return;   // after the pan
    g_pending = false;
    float fx = 0.0f, fy = 0.0f;
    Projection p;
    const Map m = map_now();
    const bool have_pointer = pointer_view(&fx, &fy);
    const bool have_camera = projection(&p);
    if (!have_pointer || !m.ok() || !have_camera) {
        if (g_trace)
            std::printf("mouse: call=%ld no %s%s%s(view %dx%d, pointer %.1f,%.1f)\n", g_calls,
                        have_pointer ? "" : "pointer ", m.ok() ? "" : "map ",
                        have_camera ? "" : "camera ", gbarecomp::g_present_frame_view[2],
                        gbarecomp::g_present_frame_view[3], fx, fy);
        return;
    }
    int x = -1, z = -1;
    const bool hit = pick(m, p, fx, fy, &x, &z);
    const int cx = bus_read_u16(kCursor + kCellX), cz = bus_read_u16(kCursor + kCellZ);
    const bool go = hit && m.may(x, z) && (x != cx || z != cz);
    if (g_trace)
        std::printf("mouse: call=%ld pointer=(%.1f,%.1f) %s cell=(%d,%d) from (%d,%d)%s camera (%u,%u)\n", g_calls,
                    fx, fy, p.warp ? "warp" : "flat", x, z, cx, cz, go ? " moved" : "", cam_u16(kCamPos),
                    cam_u16(kCamPos + 2));
    // The cursor is the mouse's: the camera stays.
    if (hit && x == cx && z == cz) g_owns = g_view_held = true;
    if (!go) return;
    bus_write_u32(kCursor + kPrevX, bus_read_u32(kCursor + kCellX));
    bus_write_u32(kCursor + kPrevZ, bus_read_u32(kCursor + kCellZ));
    bus_write_u16(kCursor + kCellX, static_cast<std::uint16_t>(x));
    bus_write_u16(kCursor + kCellZ, static_cast<std::uint16_t>(z));
    g_last_cx = x;
    g_last_cz = z;
    g_owns = g_view_held = true;
}

// The camera's glide (0x08027830), from the follow routine only: while the
// mouse placed the cursor, the camera stays (or goes where a pan put it this
// frame), stopped, and the routine is skipped (no glide, no +0x95).
int on_glide(std::uint32_t, int, ArmCpuState* cpu) {
    if ((cpu->R[14] | 1u) != kFollowReturn || g_no_hold || !setting_on(Setting::MouseControl)) return 0;
    const int cx = bus_read_u16(kCursor + kCellX), cz = bus_read_u16(kCursor + kCellZ);
    if (cx != g_last_cx || cz != g_last_cz) {
        // Moved since the task looked (the pad's step runs after it).
        g_owns = false;
        g_last_cx = cx;
        g_last_cz = cz;
    }
    if (!g_owns) return 0;
    if (g_pan_set) {
        bus_write_u16(kCamTarget, static_cast<std::uint16_t>(g_pan_tx));
        bus_write_u16(kCamTarget + 2, static_cast<std::uint16_t>(g_pan_ty));
    } else {
        bus_write_u32(kCamTarget, bus_read_u32(kCamPos));
    }
    bus_write_u32(kCamVelocity, 0);
    if (g_trace)
        std::printf("mouse: call=%ld follow held, camera (%u,%u)\n", g_calls, cam_u16(kCamTarget),
                    cam_u16(kCamTarget + 2));
    cpu->R[15] = cpu->R[14] & ~1u;   // back to the follow routine, as its bl expects
    return 1;
}

// The keys that pan (keyboard), as -1..1 a direction; the arrows' D-pad bits
// let go while they pan. The keyboard yields to a controller (gbarecomp's
// g_host_keyboard_yields_to_pad): then no key pans.
std::uint16_t key_pan(std::uint16_t keys) {
    if (g_test_keys) return keys;
    int kx = 0, ky = 0;
    bool fast = false;
    if (pan_ok_now() && !(gbarecomp::g_host_keyboard_yields_to_pad && SDL_NumJoysticks() > 0) &&
        !gbarecomp::g_host_text_input) {
        const Uint8* ks = SDL_GetKeyboardState(nullptr);
        const auto down = [&](int sc) { return sc > SDL_SCANCODE_UNKNOWN && sc < SDL_NUM_SCANCODES && ks[sc]; };
        // KEYINPUT bits 4..7: right, left, up, down.
        const int* b = gbarecomp::g_host_key_binds;
        const bool r = down(b[4]), l = down(b[5]), u = down(b[6]), d = down(b[7]);
        kx = (r || down(SDL_SCANCODE_D) ? 1 : 0) - (l || down(SDL_SCANCODE_A) ? 1 : 0);
        ky = (d || down(SDL_SCANCODE_S) ? 1 : 0) - (u || down(SDL_SCANCODE_W) ? 1 : 0);
        fast = (SDL_GetModState() & KMOD_SHIFT) != 0;
        std::uint16_t released = 0;
        if (r) released |= 1u << 4;
        if (l) released |= 1u << 5;
        if (u) released |= 1u << 6;
        if (d) released |= 1u << 7;
        keys = static_cast<std::uint16_t>(keys | released);
    }
    g_key_pan_x.store(kx);
    g_key_pan_y.store(ky);
    g_key_pan_fast.store(fast);
    return keys;
}

// The command menu as the sprites show it (OAM, live: the icons do not
// move while it is up, and the hand's place is the freshest there). The
// icons are the 16x16 sprites of tiles 0x1D7-0x1F2 on one row (the label's
// pieces, 0x1F3 on, are under it; the same tiles in the Japanese game); the
// hand is the 16x16 sprite over one of them (8-24 rows up: it bobs).
// One row of icons with tiles in [first, end) and the hand above one of them.
// narrow: an icon may be two 8x16 halves side by side (the world's).
// pieces: an icon may be a 16x8 over smaller pieces (R's rows): the row is
// the icons' top line, the pieces under it go with it. hand: the hand's
// tile (0: any 16x16 over an icon).
bool icon_row(MenuRow* m, unsigned first, unsigned end, bool narrow, bool pieces = false, unsigned hand = 0) {
    struct Obj { int x, y; unsigned tile; bool half, square; };
    Obj small[128];
    int n_small = 0;
    m->n = 0;
    for (int k = 0; k < 128; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const unsigned a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u) continue;                     // not drawn
        const bool square = (a0 >> 14) == 0u && (a1 >> 14) == 1u;     // 16x16
        const bool half = narrow && (a0 >> 14) == 2u && (a1 >> 14) == 0u;   // 8x16
        const bool piece = pieces && (a1 >> 14) == 0u && (a0 >> 14) <= 1u;  // 16x8, 8x8
        if (!square && !half && !piece) continue;
        int x = static_cast<int>(a1 & 0x1FFu), y = static_cast<int>(a0 & 0xFFu);
        if (x >= 256) x -= 512;
        if (y >= 160) y -= 256;
        small[n_small++] = Obj{x, y, a2 & 0x3FFu, half, square};
    }
    auto icon = [&](const Obj& s) { return s.tile >= first && s.tile < end; };
    int top = 1000;   // pieces: the icons' top line
    if (pieces)
        for (int i = 0; i < n_small; ++i)
            if (icon(small[i])) top = std::min(top, small[i].y);
    for (int i = 0; i < n_small; ++i) {
        const Obj& s = small[i];
        if (!icon(s)) continue;
        if (pieces && s.y != top) continue;   // a piece under an icon's top
        if (pieces && !s.square) {            // a piece inside another's 16 on the top line is that icon's
            bool inner = false;
            for (int j = 0; j < n_small; ++j)
                if (j != i && icon(small[j]) && small[j].y == top && small[j].x < s.x && small[j].x + 16 > s.x)
                    inner = true;
            if (inner) continue;
        }
        if (s.half) {   // the right half of an icon: its left half stands for it
            bool right_half = false;
            for (int j = 0; j < n_small; ++j)
                if (j != i && small[j].half && icon(small[j]) && small[j].y == s.y && small[j].x == s.x - 8)
                    right_half = true;
            if (right_half) continue;
        }
        if (m->n > 0 && s.y != m->y) return false;   // not one row: not the menu
        if (m->n == kMaxIcons) return false;
        m->y = s.y;
        m->x[m->n++] = s.x;
    }
    if (m->n == 0) return false;
    std::sort(m->x, m->x + m->n);
    m->hand = -1;
    for (int i = 0; i < n_small && m->hand < 0; ++i) {
        const Obj& s = small[i];
        if (icon(s) || s.half || !s.square) continue;
        if (hand != 0u && s.tile != hand) continue;
        if (s.y < m->y - 24 || s.y > m->y - 8) continue;
        for (int j = 0; j < m->n; ++j)
            if (s.x == m->x[j]) m->hand = j;
    }
    return true;
}

bool command_menu(MenuRow* m) {
    const std::uint8_t task = bus_read_u8(kMoveTaskState);
    // In battle preparation, R's row (Start Game first: an icon of two 8x16
    // halves, then three 16x16; 0324_army_selection) is the same row. So is
    // System's row in a Training battle (R, System: End Training first, two
    // halves at x 88 / 96, tiles 0x1D7 / 0x1D9; 2026-12-09, the user: the
    // menu to quit a training session did not take the mouse, its first
    // icon unseen). Halves are taken in every battle row: the command menu
    // and R's rows (CL, CP, B_rictor, the Training battle's) draw none in
    // these tiles.
    if ((task == kCommandMenu || task == kBattleMenu) && icon_row(m, kIconFirst, kIconEnd, true))
        return true;
    // The battle's task byte keeps its last value on the world map.
    if (world_map_scene() && icon_row(m, kWorldIconFirst, kWorldIconEnd, true)) return true;
    const std::uint32_t ctl = bus_read_u32(kWinCtlPtr);
    if (ctl < 0x02000000u || ctl >= 0x02040000u - 0x6200u) return false;
    const std::uint8_t screen = bus_read_u8(ctl + kGridScreen);
    return (screen == kRRowOnStatus || screen == kRRowOnGrid) &&
           icon_row(m, kRRowIconFirst, kRRowIconEnd, false, true, kRRowHand);
}

// Nothing chosen, no step under way (and the mouse's moves so far seen):
// when neither the icons nor a list is up, and when one gives way to the other.
void nav_forget() {
    g_menu_seen_moves = g_moves.load();
    g_item_key = 0;
    g_item_polls = 0;
    g_item_help = -1;
    g_menu_target = kNoIcon;
    g_menu_a = false;
    g_list_target = -1;
    g_list_a = false;
    g_list_a_lit = false;
    g_list_skipped = 0;
    g_face_target = -1;
    g_face_a = false;
    g_grid_target = -1;
    g_grid_a = false;
    g_roster_target = -1;
    g_roster_a = false;
    g_roster_rest = 0;
    g_shop_tab_target = -1;
    g_shop_settle = 0;
    g_name_settle = 0;
    g_slot_target = -1;
    g_slot_a = false;
    g_slot_a_lit = false;
    g_arrow_step = 0;
    g_field_target = -1;
    g_spin_step = 0;
    g_world_click = g_world_a = false;
    g_page_target = -1;
    g_help = HelpStep::Idle;
    g_help_ours = g_help_box_seen = false;
    g_hold_polls = -1;
    g_eq_target = g_eq_tab = -1;
    g_eq_a = g_eq_release = g_eq_scroll_view = false;
    g_class_still = 0;
    g_eq_scroll = 0;
    g_eq_second = g_eq_pending = g_eq_press_place = g_eq_dragged = g_eq_help_at = -1;
    g_eq_hold_drag = g_eq_hold_long = g_eq_unpick = false;
    g_eq_wait = g_eq_pause = g_eq_pending_polls = 0;
    g_nav_polls = g_nav_wait = g_nav_fails = 0;
    g_nav_kind = 0;
}

void nav_kind(int kind) {
    if (g_nav_kind != kind) {
        if (g_trace) std::printf("mouse: call=%ld box kind %d -> %d\n", g_calls, g_nav_kind, kind);
        nav_forget();
    }
    g_nav_kind = kind;
}

// The icon under the pointer, or -1.
int icon_under_pointer(const MenuRow& m) {
    float fx = 0.0f, fy = 0.0f;
    if (!pointer_view(&fx, &fy)) return -1;
    const int fw = gbarecomp::g_present_frame_view[2], fh = gbarecomp::g_present_frame_view[3];
    if (fw < 240 || fh < 160) return -1;
    // The native screen sits in the middle of the view (the icons are
    // interface: drawn where their OAM says, the warp or not).
    const int nx = static_cast<int>(std::floor(fx)) - (fw - 240) / 2;
    const int ny = static_cast<int>(std::floor(fy)) - (fh - 160) / 2;
    if (ny < m.y || ny >= m.y + 16) return -1;
    for (int i = 0; i < m.n; ++i)
        if (nx >= m.x[i] && nx < m.x[i] + 16) return i;
    return -1;
}

// While the command menu is up: the mouse over an icon lights it, through
// the game's own Left / Right (the light, the hand, the label and the sound
// all as the pad does it); a click on an icon is A once the light is on it;
// a click elsewhere does nothing.
std::uint16_t menu_keys(std::uint16_t keys, const MenuRow& m, bool pressed) {
    const int over = icon_under_pointer(m);
    const unsigned moves = g_moves.load();
    if (moves != g_menu_seen_moves) {
        g_menu_seen_moves = moves;
        if (over >= 0) g_menu_target = m.x[over];
    }
    if (pressed && over >= 0) {
        g_menu_target = m.x[over];
        g_menu_a = true;
    }
    if (pressed && g_trace) std::printf("mouse: call=%ld menu click on icon %d\n", g_calls, over);
    if (g_nav_polls > 0) {   // a direction going in
        --g_nav_polls;
        if (g_nav_polls == 0) g_nav_wait = kNavWait;
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    if (g_nav_wait > 0) {    // let go: wait for the hand to move
        --g_nav_wait;
        if (m.hand < 0 || m.x[m.hand] == g_nav_from) return keys;
        g_nav_wait = 0;
        return keys;         // one poll let go before the next
    }
    int t = -1;
    for (int i = 0; i < m.n; ++i)
        if (m.x[i] == g_menu_target) t = i;
    if (t < 0) {             // none chosen, or the row changed
        g_menu_target = kNoIcon;
        g_menu_a = false;
        return keys;
    }
    if (m.hand < 0) return keys;   // no hand seen: wait for it
    if (m.hand != t) {
        // The shorter way round.
        const int right = (t - m.hand + m.n) % m.n;
        g_nav_key = right <= m.n - right ? kKeyRight : kKeyLeft;
        g_nav_from = m.x[m.hand];
        g_nav_polls = kNavHold - 1;
        if (g_trace)
            std::printf("mouse: menu %d icons, hand on %d, to %d: %s\n", m.n, m.hand, t,
                        g_nav_key == kKeyRight ? "right" : "left");
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    // The hand is over it: done; A if it was a click. The pad is free again.
    g_menu_target = kNoIcon;
    if (g_menu_a) {
        g_menu_a = false;
        g_a_polls = kClickPolls;
        if (g_trace) std::printf("mouse: menu A on icon %d\n", t);
    }
    return keys;
}

// The hands drawn now (the 16x8 hand, tile 0x118): their OAM attributes.
int list_hands(std::uint16_t (*h)[3], int max) {
    int n = 0;
    for (int k = 0; k < 128 && n < max; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u || (a2 & 0x3FFu) != kListHandTile) continue;
        if ((a0 >> 14) != 1u || (a1 >> 14) != 0u) continue;   // 16x8
        h[n][0] = a0;
        h[n][1] = a1;
        h[n][2] = a2;
        ++n;
    }
    return n;
}

// The list open now, as the game keeps it; false when none is, or when the
// game's hand is not beside its rows (the window is not the one shown).
bool battle_list(ListView* l) {
    const std::uint32_t b = bus_read_u32(kWorkBlock);
    if (!in_ewram(b) || !in_ewram(b + 0x2100u)) return false;
    const unsigned mode = bus_read_u8(b + kListMode);
    if (mode != kListArmsTalent && mode != kListItems && mode != kListSupply) return false;
    const std::uint32_t w = b + kListWindows + (mode == kListItems ? 0x20u : 0u);
    const unsigned size = bus_read_u16(w + 0x0Cu), at = bus_read_u16(w + 0x10u);
    const int width = static_cast<int>(size & 0xFFu), col = static_cast<int>(at & 0xFFu);
    const int row0 = static_cast<int>(at >> 8);
    l->rows = bus_read_u16(w + 0x14u);
    l->first = bus_read_u16(w + 0x16u);
    l->lit = bus_read_u16(w + 0x1Au);
    l->shown = std::min<int>(bus_read_u16(w + 0x1Cu), l->rows - l->first);
    if (width < 1 || col + width > 30 || row0 >= 20 || l->rows < 1 || l->rows > 99 || l->shown < 1 ||
        l->shown > 8 || l->lit >= l->shown)
        return false;
    if (mode == kListSupply) {
        // A hand among the rows is a box's over the list (Switch / Quantity).
        std::uint16_t h[8][3];
        const int n = list_hands(h, 8);
        for (int i = 0; i < n; ++i) {
            const int hx = h[i][1] & 0x1FF, hy = h[i][0] & 0xFF;
            if (hx >= col * 8 && hx < (col + width) * 8 && hy >= row0 * 8 && hy < row0 * 8 + l->shown * 16)
                return false;
        }
    }
    for (int k = 0; k < 128; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u || (a2 & 0x3FFu) != kListHandTile) continue;
        // Beside the rows (it slides from one to the next as the light moves).
        const int hy = static_cast<int>(a0 & 0xFFu);
        if (hy < row0 * 8 || hy > row0 * 8 + l->shown * 16) continue;
        // The mode byte is left at 0 by much else: there the hand must be
        // at the rows' left too.
        const int hx = static_cast<int>(a1 & 0x1FFu);
        if (mode == kListSupply && (hx < col * 8 - 28 || hx > col * 8 - 8)) continue;
        // The box anchored to an edge of the wide view takes its hand along.
        int dx = 0, dy = 0;
        kol::ui_sprite_shift(a0, a1, a2, &dx, &dy);
        l->x0 = col * 8 - 24 + dx;   // the hand's place too
        l->x1 = (col + width) * 8 + dx;
        l->y0 = row0 * 8 + dy;
        return true;
    }
    return false;
}

// A box framed on a background (BG3 but the shop's; the corners and sides' tiles).
struct FrameTiles {
    unsigned top_left, top_right, bottom_left, bottom_right, left, right;
    int bg = 3;
};
// A background's scroll (its 512-pixel range).
void bg_scroll(int bg, int* hofs, int* vofs) {
    *hofs = bus_read_u16(0x04000010u + 4u * static_cast<unsigned>(bg)) & 0x1FF;
    *vofs = bus_read_u16(0x04000012u + 4u * static_cast<unsigned>(bg)) & 0x1FF;
}
constexpr FrameTiles kDialogFrame{kFrameTopLeft, kFrameTopRight, kFrameBottomLeft, kFrameBottomRight, kFrameLeft,
                                  kFrameRight};
// The windows' frame (the SUPPLY list's and the Switch / Quantity box over
// it: 0x11 top left, 0x12 top right, 0x13 bottom left, 0x14 bottom right,
// 0x15 top, 0x16 bottom, 0x17 left, 0x18 right).
constexpr FrameTiles kWindowFrame{0x11u, 0x12u, 0x13u, 0x14u, 0x17u, 0x18u};
// Quest mode's menus (Quest / VS / Exchange): 0x09 top left, 0x0A top right,
// 0x0B bottom left, 0x0C bottom right, 0x0D top, 0x0E bottom, 0x0F left,
// 0x10 right.
constexpr FrameTiles kMenuFrame{0x09u, 0x0Au, 0x0Bu, 0x0Cu, 0x0Fu, 0x10u};
// The window block's small boxes (Organize's CHECK "Change character's
// class?", Yes / No beside the class picked): 0x19 top left, 0x1A top
// right, 0x1B bottom left, 0x1C bottom right, 0x1D top, 0x1E bottom, 0x1F
// left, 0x20 right; its hand is the block's 16x8 (tile 0x2F8).
constexpr FrameTiles kCheckFrame{0x19u, 0x1Au, 0x1Bu, 0x1Cu, 0x1Fu, 0x20u};
// A shop's MENU (Buy / Sell / Hire / Exit; 0325_shop), on BG0: 0x3D1 top
// left, 0x3D2 top right, 0x3D3 bottom left, 0x3D4 bottom right, 0x3D5 top,
// 0x3D6 bottom, 0x3D7 left, 0x3D8 right; its text on BG1, its hand the
// lists' 16x8 (tile 0x118), rows 16 apart.
constexpr FrameTiles kShopFrame{0x3D1u, 0x3D2u, 0x3D3u, 0x3D4u, 0x3D7u, 0x3D8u, 0};

// The box on the frame's background (a 256x256 map) in frame f round the
// screen pixel (px, py): its frame's tiles in box[] (left, top, right, bottom
// columns and rows of the map). False when no such box is round it.
bool frame_round(const FrameTiles& f, int px, int py, int box[4]) {
    const unsigned cnt = bus_read_u16(0x04000008u + 2u * static_cast<unsigned>(f.bg));
    if (cnt & 0xC000u) return false;   // a 256x256 map only (the boxes')
    const std::uint32_t map = 0x06000000u + ((cnt >> 8) & 31u) * 0x800u;
    int hofs = 0, vofs = 0;
    bg_scroll(f.bg, &hofs, &vofs);
    auto tile = [&](int c, int r) {
        return bus_read_u16(map + static_cast<std::uint32_t>(((r & 31) * 32 + (c & 31)) * 2)) & 0x3FFu;
    };
    const int c = (px + hofs) >> 3, r = (py + vofs) >> 3;
    int left = c, right = c, top = r, bottom = r;
    while (left > c - 31 && tile(left, r) != f.left) --left;
    while (right < c + 31 && tile(right, r) != f.right) ++right;
    while (top > r - 31 && tile(left, top) != f.top_left) --top;
    while (bottom < r + 31 && tile(left, bottom) != f.bottom_left) ++bottom;
    if (tile(left, r) != f.left || tile(right, r) != f.right || tile(left, top) != f.top_left ||
        tile(left, bottom) != f.bottom_left || tile(right, top) != f.top_right ||
        tile(right, bottom) != f.bottom_right)
        return false;
    box[0] = left;
    box[1] = top;
    box[2] = right;
    box[3] = bottom;
    return true;
}

// The box on BG3 (a 256x256 map) whose inside the hand's tip (OAM entry
// a0..a2, the 16x8 hand) points into, as a list of its rows 16 apart; its
// inside's tile box in *in (left, top, right, bottom, map tiles). False when
// no such box is round it.
bool box_round_hand(const FrameTiles& f, std::uint16_t a0, std::uint16_t a1, std::uint16_t a2, ListView* l,
                    int in[4]) {
    int hofs = 0, vofs = 0;
    bg_scroll(f.bg, &hofs, &vofs);
    const int hx = static_cast<int>(a1 & 0x1FFu), hy = static_cast<int>(a0 & 0xFFu);
    // From the tile the hand's tip points into, out to the frame.
    int box[4];
    if (!frame_round(f, hx + 16, hy + 4, box)) return false;
    const int left = box[0], top = box[1], right = box[2], bottom = box[3];
    const int inner_top = (top + 1) * 8 - vofs;
    const int rows = (bottom - top - 1) * 8 / 16;
    const int lit = (hy - 6 - inner_top + 8) / 16;   // the nearest row
    if (rows < 1 || rows > 8 || lit < 0 || lit >= rows) return false;
    // The box anchored to an edge of the wide view takes its hand along.
    int dx = 0, dy = 0;
    kol::ui_sprite_shift(a0, a1, a2, &dx, &dy);
    l->rows = l->shown = rows;
    l->first = 0;
    l->lit = lit;
    l->x0 = left * 8 - hofs - 16 + dx;   // the hand's place too
    l->x1 = (right + 1) * 8 - hofs + dx;
    l->y0 = inner_top + dy;
    in[0] = left + 1;
    in[1] = top + 1;
    in[2] = right - 1;
    in[3] = bottom - 1;
    return true;
}

// The confirmation box up now, as a list of its rows (all shown); false when
// it is not, or when the game's hand is not inside a frame on BG3.
bool confirm_box(ListView* l) {
    const std::uint32_t b = bus_read_u32(kWorkBlock);
    if (!in_ewram(b) || !in_ewram(b + 0x2100u)) return false;
    if (bus_read_u8(b + kListMode) != kListConfirm || bus_read_u8(kConfirming) != 1u) return false;
    std::uint16_t h[8][3];
    const int n = list_hands(h, 8);
    int in[4];
    for (int i = 0; i < n; ++i)
        if (box_round_hand(kDialogFrame, h[i][0], h[i][1], h[i][2], l, in)) return true;
    return false;
}

// Choices one under the other in a dialog box, under its question (a
// shop's "Hire?" Yes / No beside the keeper's portrait, T_shop_hire_list):
// the game's hand (tile 0x118, priority 0) two columns left of the lit
// one, the text on BG2 in lines 16 high from the box's second tile row. A
// line is a choice when it has ink just right of the hand's two columns
// and none in them (the question has some there); two of them at least,
// with the hand's line. yes_no_box read this one's Yes as a side-by-side
// No (the hand where that No's goes), so a click on No was Yes.
bool dialog_choices(ListView* l) {
    int hx = -1, hy = -1, k = 0;
    std::uint16_t a0 = 0, a1 = 0, a2 = 0;
    for (; k < 128; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        a0 = bus_read_u16(o);
        a1 = bus_read_u16(o + 2);
        a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u || (a2 & 0x3FFu) != 0x118u || ((a2 >> 10) & 3u) != 0u || (a0 >> 14) != 1u ||
            (a1 >> 14) != 0u)
            continue;
        hx = a1 & 0x1FF;
        hy = a0 & 0xFF;
        break;
    }
    if (hx < 0 || hx >= 240) return false;
    int box[4];
    if (!frame_round(kDialogFrame, hx + 16, hy + 4, box)) return false;
    int hofs = 0, vofs = 0;
    bg_scroll(3, &hofs, &vofs);
    const int text_top = (box[1] + 1) * 8 - vofs;   // the first line's top
    if (hy - 6 < text_top || (hy - 6 - text_top) % 16 != 0) return false;
    const int hand_line = (hy - 6 - text_top) / 16, lines = (box[3] - box[1] - 1) / 2;
    if (hand_line >= lines) return false;
    // The text, on BG2.
    const std::uint16_t cnt = bus_read_u16(0x0400000Cu);
    if (cnt & 0xC080u) return false;   // a 256x256 map, 16 colours
    const std::uint32_t map = 0x06000000u + ((cnt >> 8) & 31u) * 0x800u;
    const std::uint32_t chars = 0x06000000u + ((cnt >> 2) & 3u) * 0x4000u;
    int th = 0, tv = 0;
    bg_scroll(2, &th, &tv);
    auto ink = [&](int c, int r) {
        const std::uint32_t t = bus_read_u16(map + static_cast<std::uint32_t>(((r & 31) * 32 + (c & 31)) * 2)) & 0x3FFu;
        for (std::uint32_t i = 0; i < 32; i += 4)
            if (bus_read_u32(chars + t * 32u + i) != 0u) return true;
        return false;
    };
    const int tc = (hx + 18 + th) >> 3;   // the choice's first column, past the hand's two
    auto choice = [&](int line) {
        const int tr = (text_top + 16 * line + tv) >> 3;
        bool text = false;
        for (int r = tr; r < tr + 2; ++r) {
            if (ink(tc - 2, r) || ink(tc - 1, r)) return false;
            text = text || ink(tc, r) || ink(tc + 1, r);
        }
        return text;
    };
    if (!choice(hand_line)) return false;
    int first = hand_line, last = hand_line;
    while (first > 0 && choice(first - 1)) --first;
    while (last + 1 < lines && choice(last + 1)) ++last;
    if (last == first) return false;   // one line: yes_no_box's (side by side), or not a choice
    int dx = 0, dy = 0;
    kol::ui_sprite_shift(a0, a1, a2, &dx, &dy);
    l->rows = l->shown = last - first + 1;
    l->first = 0;
    l->lit = hand_line - first;
    l->x0 = hx + dx;
    l->x1 = box[2] * 8 - hofs + dx;
    l->y0 = text_top + 16 * first + dy;
    l->row_h = 16;
    l->col_w = 0;
    return true;
}

// A Yes / No box (quest mode's "Explore this stage?"): two choices side by
// side on the line the hand is on, in any of the frames, the hand at the
// game's own place for the first or the second (see kYesNoX); false when
// none is up. Its rows are the two choices, kYesNoStep apart.
bool yes_no_box(ListView* l) {
    std::uint16_t h[8][3];
    const int n = list_hands(h, 8);
    for (int i = 0; i < n; ++i) {
        const int hx = h[i][1] & 0x1FF, hy = h[i][0] & 0xFF;
        for (const FrameTiles* f : {&kWindowFrame, &kDialogFrame, &kMenuFrame}) {
            int box[4];
            if (!frame_round(*f, hx + 16, hy + 4, box)) continue;
            int hofs = 0, vofs = 0;
            bg_scroll(f->bg, &hofs, &vofs);
            const int left = box[0] * 8 - hofs, top = box[1] * 8 - vofs;
            if (hy - top != kYesNoY) continue;
            const int d = hx - left - kYesNoX;
            const int lit = d >= -1 && d <= kYesNoBob ? 0
                            : d >= kYesNoStep - 1 && d <= kYesNoStep + kYesNoBob ? 1 : -1;
            if (lit < 0 || left + kYesNoX + 2 * kYesNoStep > (box[2] + 1) * 8 - hofs) continue;
            int dx = 0, dy = 0;
            kol::ui_sprite_shift(h[i][0], h[i][1], h[i][2], &dx, &dy);
            l->rows = l->shown = 2;
            l->first = 0;
            l->lit = lit;
            l->x0 = left + kYesNoX + dx;
            l->x1 = l->x0 + 2 * kYesNoStep;
            l->y0 = hy - 6 + dy;   // the line's top
            l->row_h = 16;
            l->col_w = kYesNoStep;
            return true;
        }
    }
    return false;
}

// A small box of choices over the rest (Switch / Quantity over the SUPPLY
// list, 2026-12-08, asked: "I have a window open to switch or sort by
// quantity. This also needs to work with the mouse"): the innermost framed
// box (either frame) round a hand, when that hand is the only one inside it
// (a list's marked row keeps a second, still hand: the light is then not
// a hand's to read).
bool framed_box(ListView* l) {
    std::uint16_t h[8][3];
    const int n = list_hands(h, 8);
    int best_area = 1 << 30, best_in[4] = {}, best_bg = 3, best_hand = -1;
    bool found = false;
    for (int i = 0; i < n; ++i)
        for (const FrameTiles* f : {&kDialogFrame, &kWindowFrame, &kMenuFrame, &kShopFrame}) {
            ListView v;
            int in[4];
            if (!box_round_hand(*f, h[i][0], h[i][1], h[i][2], &v, in)) continue;
            const int area = (in[2] - in[0] + 1) * (in[3] - in[1] + 1);
            if (area >= best_area) continue;
            best_area = area;
            best_bg = f->bg;
            best_hand = i;
            std::memcpy(best_in, in, sizeof in);
            *l = v;
            found = true;
        }
    if (!found) return false;
    int hofs = 0, vofs = 0;
    bg_scroll(best_bg, &hofs, &vofs);
    int inside = 0;
    for (int i = 0; i < n; ++i) {
        const int c = ((h[i][1] & 0x1FF) + 16 + hofs) >> 3, r = ((h[i][0] & 0xFF) + 4 + vofs) >> 3;
        if (c >= best_in[0] - 1 && c <= best_in[2] + 1 && r >= best_in[1] && r <= best_in[3]) ++inside;
    }
    if (inside != 1) return false;
    // A shop's Hire list (CLASS: Soldier, Fairy, ...; T_shop_hire_list): rows
    // 32 apart, a class's portrait (16x16) 24 to 27 right of the hand and 12 above.
    if (best_bg == 0) {
        const int hx = h[best_hand][1] & 0x1FF, hy = h[best_hand][0] & 0xFF;
        for (int k = 0; k < 128; ++k) {
            const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
            const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2);
            if ((a0 & 0x0300u) == 0x0200u || (a0 >> 14) != 0u || (a1 >> 14) != 1u) continue;
            const int px = static_cast<int>(a1 & 0x1FF) - hx;   // the hand bobs 3 sideways
            if (px < 24 || px > 27 || (a0 & 0xFF) != hy - 12) continue;
            l->rows = l->shown = l->rows / 2;
            l->row_h = 32;
            int sx = 0, sy = 0;
            kol::ui_sprite_shift(h[best_hand][0], h[best_hand][1], h[best_hand][2], &sx, &sy);
            l->lit = std::clamp((hy + sy - 12 - l->y0 + 16) / 32, 0, std::max(l->rows - 1, 0));
            break;
        }
    }
    return true;
}

// One of the window block's small boxes of choices (kCheckFrame) round its
// hand; false when none is up.
bool window_box(ListView* l) {
    for (int k = 0; k < 128; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u || (a2 & 0x3FFu) != kEquipHandTile) continue;
        if ((a0 >> 14) != 1u || (a1 >> 14) != 0u) continue;   // 16x8
        int in[4];
        if (box_round_hand(kCheckFrame, a0, a1, a2, l, in)) return true;
    }
    return false;
}

// The row of the list under the pointer (of all its rows), or -1.
int row_under_pointer(const ListView& l) {
    float fx = 0.0f, fy = 0.0f;
    if (!pointer_view(&fx, &fy)) return -1;
    const int fw = gbarecomp::g_present_frame_view[2], fh = gbarecomp::g_present_frame_view[3];
    if (fw < 240 || fh < 160) return -1;
    const int nx = static_cast<int>(std::floor(fx)) - (fw - 240) / 2;
    const int ny = static_cast<int>(std::floor(fy)) - (fh - 160) / 2;
    if (nx < l.x0 || nx >= l.x1 || ny < l.y0) return -1;
    if (l.col_w > 0) {   // side by side, one line
        if (ny >= l.y0 + l.row_h) return -1;
        const int k = (nx - l.x0) / l.col_w;
        return k < l.shown ? l.first + k : -1;
    }
    const int k = (ny - l.y0) / l.row_h;
    return k < l.shown ? l.first + k : -1;
}

// While a list is up: the mouse over a row lights it (the game's Up / Down),
// the wheel steps the light (the list scrolls past its ends). A click on a
// row is A once the light is on it, a click elsewhere does nothing; or, with
// `click_anywhere` (the confirmation), a click anywhere is A on the row lit
// once the light rests, the one the wheel or the pointer chose. `hold`: the
// polls a key is held (a screen that runs every second frame needs 4).
std::uint16_t list_keys(std::uint16_t keys, const ListView& l, bool pressed, bool click_anywhere, int hold = kNavHold) {
    int over = row_under_pointer(l);
    const bool over_skipped = over >= 0 && over < 32 && ((g_list_skipped >> over) & 1u);
    if (over_skipped) over = -1;
    const unsigned moves = g_moves.load();
    if (moves != g_menu_seen_moves) {
        g_menu_seen_moves = moves;
        if (over >= 0) g_list_target = over;
    }
    if (pressed && over_skipped) {
        // A row the game will not light: nothing.
    } else if (pressed && click_anywhere) {
        g_list_a_lit = true;
    } else if (pressed && over >= 0) {
        g_list_target = over;
        g_list_a = true;
    }
    if (pressed && g_trace) std::printf("mouse: call=%ld list click on row %d\n", g_calls, over);
    const int lit = l.first + l.lit;
    if (g_nav_polls > 0) {
        --g_nav_polls;
        if (g_nav_polls == 0) g_nav_wait = kNavWait;
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    if (g_nav_wait > 0) {
        --g_nav_wait;
        if (lit == g_nav_from) {
            // The light did not move: three times, and the choice is dropped
            // (a box read wrong must not have its keys pressed forever).
            if (g_nav_wait == 0 && ++g_nav_fails >= 3) {
                g_nav_fails = 0;
                g_list_target = -1;
                g_list_a = false;
                if (g_trace) std::printf("mouse: list light stuck on %d, choice dropped\n", lit);
            }
            return keys;
        }
        // The light went past the row chosen: the game will not light it.
        // Back to where it was, and that row is left alone from now on.
        if (g_list_target >= 0 && (g_list_target - g_nav_from) * (g_list_target - lit) < 0) {
            if (g_list_target < 32) g_list_skipped |= 1u << g_list_target;
            if (g_trace) std::printf("mouse: list row %d skipped by the game\n", g_list_target);
            g_list_target = g_nav_from;
            g_list_a = false;
        }
        g_nav_fails = 0;
        g_nav_wait = 0;
        return keys;
    }
    const int wheel = g_wheel.exchange(0);
    int step = 0;
    if (wheel != 0) {   // the wheel takes over from the pointer
        g_list_target = -1;
        g_list_a = false;
        step = wheel > 0 ? -1 : 1;
        // The rest later, one step at a time (a trackpad's flick keeps 8 at most).
        g_wheel.fetch_add(std::clamp(wheel > 0 ? wheel - 1 : wheel + 1, -8, 8));
    } else if (g_list_target >= 0 && g_list_target < l.rows && g_list_target != lit) {
        step = g_list_target > lit ? 1 : -1;
    } else {
        if ((g_list_target == lit && g_list_a) || g_list_a_lit) {
            g_a_polls = std::max(kClickPolls, hold);
            if (g_trace) std::printf("mouse: list A on row %d\n", lit);
        }
        g_list_target = -1;
        g_list_a = false;
        g_list_a_lit = false;
        return keys;
    }
    g_nav_key = l.col_w > 0 ? (step > 0 ? kKeyRight : kKeyLeft) : step > 0 ? kKeyDown : kKeyUp;
    g_nav_from = lit;
    g_nav_polls = hold - 1;
    if (g_trace)
        std::printf("mouse: list %d rows (%d shown from %d), light on %d, %s\n", l.rows, l.shown, l.first, lit,
                    l.col_w > 0 ? (step > 0 ? "right" : "left") : step > 0 ? "down" : "up");
    return static_cast<std::uint16_t>(keys & ~g_nav_key);
}

// The facing choice up now, with the acting unit's place and facing; false
// when the chevrons are not shown.
bool facing_choice(Facing* f) {
    const std::uint32_t obj = bus_read_u32(kActingObject);
    if (!in_ewram(obj) || !in_ewram(obj + 0x50u)) return false;
    const int facing = bus_read_u8(obj + kObjFacing);
    if (facing > 3) return false;
    int tx[8], ty[8];
    bool top[8];
    int n = 0;
    for (int k = 0; k < 128 && n < 8; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u) continue;   // shown
        const unsigned t = a2 & 0x3FFu;
        if (t != kChevronTop && t != kChevronTopLit && t != kChevronBottom && t != kChevronBottomLit) continue;
        tx[n] = a1 & 0x1FF;
        ty[n] = a0 & 0xFF;
        top[n] = t == kChevronTop || t == kChevronTopLit;
        ++n;
    }
    // Three of the four in their places at least: the lit one blinks (every
    // other few frames it is not there).
    for (int i = 0; i < n; ++i) {
        for (int side = 0; side < 2; ++side) {
            const int ox = (tx[i] - 24 * side) & 0x1FF, oy = (ty[i] - (top[i] ? 0 : 8)) & 0xFF;
            int found = 0;
            for (int at = 0; at < 4; ++at) {
                const int x = (ox + (at & 1) * 24) & 0x1FF, y = (oy + (at >> 1) * 8) & 0xFF;
                const bool want_top = at < 2;
                for (int j = 0; j < n; ++j)
                    if (top[j] == want_top && tx[j] == x && ty[j] == y) {
                        ++found;
                        break;
                    }
            }
            if (found >= 3) {
                f->facing = facing;
                f->X = static_cast<float>(s16(obj + kObjX));
                f->Y = static_cast<float>(s16(obj + kObjY));
                f->Z = static_cast<float>(s16(obj + kObjZ));
                return true;
            }
        }
    }
    return false;
}

// The facing toward the pointer from the unit's feet, as the picture shows
// them (the warp's camera too): of the four ways along the grid, the one
// nearest in angle on the screen (with the plain view: the quarter of the
// screen round the feet, up-right Up, down-right Right, ...); -1 when the
// pointer is off the picture or on the feet.
int facing_under_pointer(const Facing& f) {
    float fx = 0.0f, fy = 0.0f;
    if (!pointer_view(&fx, &fy)) return -1;
    Projection p;
    if (!projection(&p)) return -1;
    float c[2];
    p.at(f.X, f.Y, f.Z, c);
    const float ux = fx - c[0], uy = fy - c[1];
    const float ul = std::sqrt(ux * ux + uy * uy);
    if (ul < kFacingDead) return -1;
    static constexpr int kDx[4] = {1, 0, -1, 0}, kDz[4] = {0, 1, 0, -1};
    int best = -1;
    float best_cos = -2.0f;
    for (int d = 0; d < 4; ++d) {
        float q[2];
        p.at(f.X + 32.0f * static_cast<float>(kDx[d]), f.Y, f.Z + 32.0f * static_cast<float>(kDz[d]), q);
        const float vx = q[0] - c[0], vy = q[1] - c[1];
        const float vl = std::sqrt(vx * vx + vy * vy);
        if (vl < 0.001f) continue;
        const float cs = (ux * vx + uy * vy) / (ul * vl);
        if (cs > best_cos) {
            best_cos = cs;
            best = d;
        }
    }
    return best;
}

// While the facing is chosen: the unit turns toward the pointer as it moves
// (through the game's own D-pad, held 2 polls, the next once the facing
// changed); a click anywhere turns it toward the click, then is A.
std::uint16_t facing_keys(std::uint16_t keys, const Facing& f, bool pressed) {
    const unsigned moves = g_moves.load();
    if (moves != g_menu_seen_moves) {
        g_menu_seen_moves = moves;
        const int d = facing_under_pointer(f);
        if (d >= 0) g_face_target = d;
    }
    if (pressed) {
        const int d = facing_under_pointer(f);
        if (d >= 0) g_face_target = d;
        g_face_a = true;
        if (g_trace) std::printf("mouse: call=%ld facing click toward %d\n", g_calls, d);
    }
    if (g_nav_polls > 0) {
        --g_nav_polls;
        if (g_nav_polls == 0) g_nav_wait = kNavWait;
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    if (g_nav_wait > 0) {
        --g_nav_wait;
        if (f.facing == g_nav_from) return keys;
        g_nav_wait = 0;
        return keys;
    }
    if (g_face_target >= 0 && g_face_target != f.facing) {
        g_nav_key = kFacingKeys[g_face_target];
        g_nav_from = f.facing;
        g_nav_polls = kNavHold - 1;
        if (g_trace) std::printf("mouse: facing %d, to %d\n", f.facing, g_face_target);
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    if (g_face_a) {
        g_a_polls = kClickPolls;
        if (g_trace) std::printf("mouse: facing A on %d\n", f.facing);
    }
    g_face_target = -1;
    g_face_a = false;
    return keys;
}

// A right click while browsing the map, on a cell of the field no unit
// stands on: R there (the game's battle menu), not B.
bool right_click_is_r() {
    if (bus_read_u8(kMoveTaskState) != kBrowsing || bus_read_u8(kCursor + kMode) != kModeFree) return false;
    float fx = 0.0f, fy = 0.0f;
    if (!pointer_view(&fx, &fy)) return false;
    const Map m = map_now();
    Projection p;
    int cx = -1, cz = -1;
    if (!m.ok() || !projection(&p) || !pick(m, p, fx, fy, &cx, &cz)) return false;
    const bool unit = kol::unit_on_cell(cx, cz);
    if (g_trace) std::printf("mouse: right click on cell (%d,%d), %s\n", cx, cz, unit ? "a unit: B" : "empty: R");
    return !unit;
}

// The army's grid up now, with its cursor and the first row shown.
bool unit_grid(UnitGrid* g) {
    const std::uint32_t ctl = bus_read_u32(kWinCtlPtr);
    if (!in_ewram(ctl) || !in_ewram(ctl + 0x6200u)) return false;
    if (bus_read_u8(ctl + kGridScreen) != 0u) return false;
    // One byte a cell, 0xFF for an empty one: in a battle's list the
    // player's side and the enemy's are apart by an empty cell or more
    // (states/0331_unit_box_start_data), so count to the last filled cell.
    int count = 0;
    for (int i = 0; i < 32; ++i)
        if (bus_read_u8(ctl + kGridList + static_cast<std::uint32_t>(i)) != 0xFFu) count = i + 1;
    const int pos = bus_read_u8(ctl + kGridPos);
    if (count < 1 || pos >= count) return false;
    int fx = 1 << 20, fy = 1 << 20, pieces = 0;
    for (int k = 0; k < 128; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u) continue;   // shown
        const unsigned t = a2 & 0x3FFu;
        if (t == kGridTab && (a0 >> 14) == 1u && (a1 >> 14) == 1u) {   // 32x8, its left half
            g->tab_x = a1 & 0x1FFu;
            g->tab_y = a0 & 0xFFu;
            continue;
        }
        if (t != kGridFrameA && t != kGridFrameB) continue;
        if ((a0 >> 14) != 0u || (a1 >> 14) != 0u) continue;   // 8x8
        fx = std::min(fx, static_cast<int>(a1 & 0x1FFu));
        fy = std::min(fy, static_cast<int>(a0 & 0xFFu));
        ++pieces;
    }
    if (pieces < 4) return false;
    g->pos = pos;
    g->count = count;
    g->first_row = bus_read_u8(ctl + kGridFirstRow);
    const int shown = pos / kGridCols - g->first_row;
    g->moving = shown < 0 || shown >= kGridRowsShown || fx != kGridX + (pos % kGridCols) * kGridStep ||
                fy != kGridY + shown * kGridStep;
    return true;
}

// The unit under the pointer in the grid (its position), or -1.
int grid_under_pointer(const UnitGrid& g) {
    float fx = 0.0f, fy = 0.0f;
    if (!pointer_view(&fx, &fy)) return -1;
    const int fw = gbarecomp::g_present_frame_view[2], fh = gbarecomp::g_present_frame_view[3];
    if (fw < 240 || fh < 160) return -1;
    // Each cell's box: from 2 pixels left of and above its frame, 48 across.
    const int nx = static_cast<int>(std::floor(fx)) - (fw - 240) / 2 - (kGridX - 2);
    const int ny = static_cast<int>(std::floor(fy)) - (fh - 160) / 2 - (kGridY - 2);
    if (nx < 0 || ny < 0 || nx >= kGridCols * kGridStep || ny >= kGridRowsShown * kGridStep) return -1;
    const int p = (g.first_row + ny / kGridStep) * kGridCols + nx / kGridStep;
    if (p >= g.count) return -1;
    const std::uint32_t ctl = bus_read_u32(kWinCtlPtr);
    return bus_read_u8(ctl + kGridList + static_cast<std::uint32_t>(p)) != 0xFFu ? p : -1;   // an empty cell: none
}

// While the grid is up: the pointer over a unit moves the cursor there
// (through the game's D-pad: going down the columns first, so the last,
// shorter row is never stepped into past its end; going up the rows first),
// a click on a unit is A once the cursor is on it, the wheel steps a row.
std::uint16_t help_key(std::uint16_t keys, std::uint16_t key);

// The pointer on the grid's "START:DATA" tab.
bool grid_on_tab(const UnitGrid& g) {
    int nx = 0, ny = 0;
    return g.tab_x >= 0 && pointer_native(&nx, &ny) && nx >= g.tab_x && nx < g.tab_x + kGridTabW && ny >= g.tab_y &&
           ny < g.tab_y + kGridTabH;
}

std::uint16_t grid_keys(std::uint16_t keys, const UnitGrid& g, bool pressed) {
    const bool on_tab = grid_on_tab(g);
    const int over = g.moving || on_tab ? -1 : grid_under_pointer(g);
    const unsigned moves = g_moves.load();
    if (moves != g_menu_seen_moves) {
        g_menu_seen_moves = moves;
        if (over >= 0) g_grid_target = over;
    }
    if (pressed && over >= 0) {
        g_grid_target = over;
        g_grid_a = true;
    }
    if (pressed && on_tab && g_nav_polls == 0) {   // the tab: Start, as its label says
        g_grid_target = -1;
        g_grid_a = false;
        if (g_trace) std::printf("mouse: grid START:DATA tab at (%d,%d): Start\n", g.tab_x, g.tab_y);
        return help_key(keys, kKeyStart);
    }
    if (pressed && g_trace) {
        int nx = -1, ny = -1;
        pointer_native(&nx, &ny);
        std::printf("mouse: call=%ld grid click on %d at (%d,%d), tab (%d,%d)\n", g_calls, over, nx, ny, g.tab_x, g.tab_y);
    }
    if (g_nav_polls > 0) {
        --g_nav_polls;
        if (g_nav_polls == 0) g_nav_wait = kNavWait;
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    if (g_nav_wait > 0) {
        --g_nav_wait;
        if (g.pos == g_nav_from) {
            if (g_nav_wait == 0 && ++g_nav_fails >= 3) {
                g_nav_fails = 0;
                g_grid_target = -1;
                g_grid_a = false;
                if (g_trace) std::printf("mouse: grid cursor stuck on %d, choice dropped\n", g.pos);
            }
            return keys;
        }
        g_nav_fails = 0;
        g_nav_wait = 0;
        return keys;
    }
    if (g.moving) return keys;
    const int wheel = g_wheel.exchange(0);
    std::uint16_t key = 0;
    if (wheel != 0) {   // the wheel takes over from the pointer
        g_grid_target = -1;
        g_grid_a = false;
        key = wheel > 0 ? kKeyUp : kKeyDown;
        g_wheel.fetch_add(std::clamp(wheel > 0 ? wheel - 1 : wheel + 1, -8, 8));
    } else if (g_grid_target >= 0 && g_grid_target < g.count && g_grid_target != g.pos) {
        const int r = g.pos / kGridCols, c = g.pos % kGridCols;
        const int tr = g_grid_target / kGridCols, tc = g_grid_target % kGridCols;
        if (tr < r)
            key = kKeyUp;
        else if (tc != c)
            key = tc > c ? kKeyRight : kKeyLeft;
        else
            key = tr > r ? kKeyDown : kKeyUp;
    } else {
        if (g_grid_target == g.pos && g_grid_a) {
            g_a_polls = kClickPolls;
            if (g_trace) std::printf("mouse: grid A on %d\n", g.pos);
        }
        g_grid_target = -1;
        g_grid_a = false;
        return keys;
    }
    g_nav_key = key;
    g_nav_from = g.pos;
    g_nav_polls = kNavHold - 1;
    if (g_trace)
        std::printf("mouse: grid %d units, cursor on %d (rows from %d), key %04x\n", g.count, g.pos, g.first_row, key);
    return static_cast<std::uint16_t>(keys & ~key);
}

// The army roster up now (battle preparation, its frame and portraits shown).
bool roster_view(Roster* ro) {
    if (!kol::battle_preparation()) return false;
    const int lit = bus_read_u8(kRosterLit);
    int corners = 0, tl_x = -1, tl_y = -1;
    std::uint16_t tl[3] = {};
    unsigned cells = 0;
    for (int k = 0; k < 128; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u || (a0 >> 14) != 0u || ((a2 >> 10) & 3u) != 0u) continue;   // shown, square, priority 0
        const int x = a1 & 0x1FF, y = a0 & 0xFF;
        if ((a2 & 0x3FFu) == kRosterCorner && (a1 >> 14) == 0u) {
            ++corners;
            if ((a1 & 0x3000u) == 0u) {   // no flip: the top left
                tl_x = x;
                tl_y = y;
                tl[0] = a0;
                tl[1] = a1;
                tl[2] = a2;
            }
        } else if ((a1 >> 14) == 1u && x >= 16 && (x - 16) % kRosterStep == 0 && y < 160 &&
                   (y - 4) % kRosterStep == 0) {   // a portrait's top half
            const int c = (x - 16) / kRosterStep, r = (y - 4) / kRosterStep;
            if (c < kRosterCols && r < kRosterRows) cells |= 1u << (r * kRosterCols + c);
        }
    }
    if (corners < 4 || tl_x < 0 || cells == 0u) return false;
    ro->lit = lit;
    ro->cells = cells;
    ro->dx = ro->dy = 0;
    kol::ui_sprite_shift(tl[0], tl[1], tl[2], &ro->dx, &ro->dy);
    // The frame at rest on a cell (within its bob), else moving.
    const int c = (tl_x - kRosterX + kRosterStep / 2) / kRosterStep, r = (tl_y - kRosterY + kRosterStep / 2) / kRosterStep;
    ro->place = -1;
    if (c >= 0 && c < kRosterCols && r >= 0 && r < kRosterRows && std::abs(tl_x - (kRosterX + c * kRosterStep)) <= 3 &&
        std::abs(tl_y - (kRosterY + r * kRosterStep)) <= 3)
        ro->place = r * kRosterCols + c;
    return true;
}

// The cell under the pointer on the roster's panel (only one with a unit), or -1.
int roster_under_pointer(const Roster& ro) {
    int nx = 0, ny = 0;
    if (!pointer_native(&nx, &ny)) return -1;
    nx -= ro.dx;
    ny -= ro.dy;
    // Each cell's box: 40 by 40 round its frame (from 2 pixels left of and above it).
    const int x = nx - (kRosterX - 2), y = ny - (kRosterY - 2);
    if (x < 0 || y < 0 || x >= kRosterCols * kRosterStep || y >= kRosterRows * kRosterStep) return -1;
    const int p = (y / kRosterStep) * kRosterCols + x / kRosterStep;
    return (ro.cells >> p) & 1u ? p : -1;
}

// While the roster is up: the pointer over a unit moves the frame there
// (through the game's D-pad; down: across first, then down the column, so
// the last, shorter row is never stepped into past its end; up: the rows
// first), a click on a unit is A once the frame is on it, the wheel steps a
// row (the list scrolls past the panel's ends).
std::uint16_t roster_keys(std::uint16_t keys, const Roster& ro, bool pressed) {
    if (ro.place >= 0 && ro.place == g_roster_rest_place) {
        ++g_roster_rest;
    } else {
        g_roster_rest = 0;
        g_roster_rest_place = ro.place;
    }
    const int over = roster_under_pointer(ro);
    const unsigned moves = g_moves.load();
    if (moves != g_menu_seen_moves) {
        g_menu_seen_moves = moves;
        if (over >= 0) g_roster_target = over;
    }
    if (pressed && over >= 0) {
        g_roster_target = over;
        g_roster_a = true;
    }
    if (pressed && g_trace) std::printf("mouse: call=%ld roster click on %d\n", g_calls, over);
    if (g_nav_polls > 0) {
        --g_nav_polls;
        if (g_nav_polls == 0) g_nav_wait = kNavWait;
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    if (g_nav_wait > 0) {
        --g_nav_wait;
        if (ro.lit == g_nav_from) {
            if (g_nav_wait == 0 && ++g_nav_fails >= 3) {
                g_nav_fails = 0;
                g_roster_target = -1;
                g_roster_a = false;
                if (g_trace) std::printf("mouse: roster frame stuck on %d, choice dropped\n", ro.lit);
            }
            return keys;
        }
        g_nav_fails = 0;
        g_nav_wait = 0;
        g_roster_rest = 0;   // the frame may still be at the old cell for a frame
        return keys;
    }
    if (g_roster_rest < 2) return keys;   // wait for the frame to stand on its cell
    const int wheel = g_wheel.exchange(0);
    std::uint16_t key = 0;
    if (wheel != 0) {   // the wheel takes over from the pointer
        g_roster_target = -1;
        g_roster_a = false;
        key = wheel > 0 ? kKeyUp : kKeyDown;
        g_wheel.fetch_add(std::clamp(wheel > 0 ? wheel - 1 : wheel + 1, -8, 8));
    } else if (g_roster_target >= 0 && g_roster_target != ro.place) {
        const int r = ro.place / kRosterCols, c = ro.place % kRosterCols;
        const int tr = g_roster_target / kRosterCols, tc = g_roster_target % kRosterCols;
        if (tr < r)
            key = kKeyUp;
        else if (tc != c)
            key = tc > c ? kKeyRight : kKeyLeft;
        else
            key = kKeyDown;
    } else {
        if (g_roster_target == ro.place && g_roster_a) {
            g_a_polls = kStockHold;
            if (g_trace) std::printf("mouse: roster A on %d (unit %d)\n", ro.place, ro.lit);
        }
        g_roster_target = -1;
        g_roster_a = false;
        return keys;
    }
    g_nav_key = key;
    g_nav_from = ro.lit;
    g_nav_polls = kStockHold - 1;
    if (g_trace)
        std::printf("mouse: roster unit %d on cell %d (shift %d,%d), key %04x\n", ro.lit, ro.place, ro.dx, ro.dy, key);
    return static_cast<std::uint16_t>(keys & ~key);
}

// A shop's screen up now (its layers' layout).
bool shop_scene_now() {
    return (bus_read_u16(0x04000000u) & 7u) == 0u && bus_read_u16(0x04000008u) == 0x2E03u &&
           bus_read_u16(0x0400000Au) == 0x2D0Au && bus_read_u16(0x0400000Cu) == 0x2B08u &&
           bus_read_u16(0x0400000Eu) == 0x2A09u;
}

// The Buy / Sell list's state byte, -1 when there is no block.
int shop_state() {
    const std::uint32_t b = bus_read_u32(kShopBlock);
    if (!in_ewram(b) || !in_ewram(b + 0x4C0u)) return -1;
    return bus_read_u8(b + 0x49Cu);
}

// The game's hand (tile 0x118) out over everything (priority 0): a choice
// in a box of its own (Yes / No) is taking the keys.
bool choice_hand_up() {
    for (int k = 0; k < 128; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) != 0x0200u && (a2 & 0x3FFu) == 0x118u && ((a2 >> 10) & 3u) == 0u) return true;
    }
    return false;
}

// A NAVI line over a shop's screen (BG3's window frame from the top left:
// "Use the + Control Pad to select the amount", "Select class of character
// you want to hire."): the list under it waits for A. Not when the game's
// hand is out over everything (priority 0): the same window then asks
// ("Is the name "A" OK?", its Yes / No beside it), a framed box's. Or the
// shopkeeper's
// words over the Buy / Sell list, whose box is not BG3's (the list's own
// frame and hand show round it): the block's state 5 ("That item is
// equipped or out of stock.", and the NAVI line's too), 0xB while the
// price question is still typing (its hand not out yet), 0xC and 0xD
// ("Thank you. Do you want to sell anything else?"). The block outlives
// the list, so its state counts only straight after the list's own boxes.
bool shop_navi_up() {
    if (!shop_scene_now()) return false;
    const std::uint32_t map = 0x06000000u + ((bus_read_u16(0x0400000Eu) >> 8) & 31u) * 0x800u;
    if ((bus_read_u16(map + (2u * 32u + 1u) * 2u) & 0x3FFu) == 0x11u) return !choice_hand_up();
    if (g_nav_kind < 18 || g_nav_kind > 21) return false;
    const int st = shop_state();
    return st == 5 || (st >= 0xB && st <= 0xD);
}

// The Buy or Sell list taking keys now (its state 3 and its hand beside the
// lit row).
bool shop_list(ShopList* s) {
    if (!shop_scene_now() || shop_state() != 3) return false;
    const std::uint32_t b = bus_read_u32(kShopBlock);
    s->tab = bus_read_u8(b + 0x498u);
    s->tabs = bus_read_u8(b + 0x499u);
    s->count = bus_read_u8(b + 0x49Au);
    if (s->tab >= 8 || s->tabs < 1 || s->tabs > 8 || s->count < 1 || s->count > 0x80) return false;
    s->lit = bus_read_u8(b + 0x1F0u + static_cast<std::uint32_t>(s->tab));
    s->scroll = bus_read_u8(b + 0x1F8u + static_cast<std::uint32_t>(s->tab));
    if (s->lit >= kShopRowsShown || s->scroll + s->lit >= s->count) return false;
    s->shown = std::min(kShopRowsShown, s->count - s->scroll);
    // The open tab's sprite at its place (the block outlives the list).
    bool tab_shown = false;
    for (int k = 0; k < 128 && !tab_shown; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2);
        tab_shown = (a0 & 0x0300u) != 0x0200u && (a0 >> 14) == 0u && (a1 >> 14) == 1u &&
                    (a1 & 0x1FF) == kShopTabX + 16 * s->tab && (a0 & 0xFF) == kShopTabY;
    }
    if (!tab_shown) return false;
    std::uint16_t h[8][3];
    const int n = list_hands(h, 8);
    for (int i = 0; i < n; ++i) {
        int hx = h[i][1] & 0x1FF;
        if (hx >= 256) hx -= 512;
        const int hy = h[i][0] & 0xFF;
        if (hx < -8 || hx > 4 || std::abs(hy - (kShopRowY + 4 + 16 * s->lit)) > 2) continue;
        kol::ui_sprite_shift(h[i][0], h[i][1], h[i][2], &s->dx, &s->dy);
        return true;
    }
    return false;
}

// While the Buy or Sell list is up: the pointer over an item lights it (Up /
// Down), a click on it is A once lit (the quantity), a click on a tab turns
// to it (Left / Right), the wheel steps the light (the list scrolls).
std::uint16_t shop_list_keys(std::uint16_t keys, const ShopList& s, bool pressed) {
    int nx = 0, ny = 0, row = -1, tab = -1;
    if (pointer_native(&nx, &ny)) {
        nx -= s.dx;
        ny -= s.dy;
        if (nx >= 0 && nx < kShopListRight && ny >= kShopRowY && ny < kShopRowY + 16 * s.shown)
            row = s.scroll + (ny - kShopRowY) / 16;
        if (ny >= kShopTabY - 2 && ny < kShopRowY && nx >= kShopTabX && nx < kShopTabX + 16 * s.tabs)
            tab = (nx - kShopTabX) / 16;
    }
    const int item = s.scroll + s.lit;
    const unsigned moves = g_moves.load();
    if (moves != g_menu_seen_moves) {
        g_menu_seen_moves = moves;
        if (row >= 0) g_list_target = row;
    }
    if (pressed && row >= 0) {
        g_list_target = row;
        g_list_a = true;
        g_shop_tab_target = -1;
    } else if (pressed && tab >= 0) {
        g_shop_tab_target = tab;
        g_list_target = -1;
        g_list_a = false;
    }
    if (pressed && g_trace) std::printf("mouse: call=%ld shop click on item %d, tab %d\n", g_calls, row, tab);
    const int at = s.tab * 256 + item;
    if (g_nav_polls > 0) {
        --g_nav_polls;
        if (g_nav_polls == 0) g_nav_wait = kNavWait;
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    if (g_nav_wait > 0) {
        --g_nav_wait;
        if (at == g_nav_from) {
            if (g_nav_wait == 0 && ++g_nav_fails >= 3) {
                g_nav_fails = 0;
                g_list_target = g_shop_tab_target = -1;
                g_list_a = false;
                if (g_trace) std::printf("mouse: shop light stuck on %d, choice dropped\n", item);
            }
            return keys;
        }
        g_nav_fails = 0;
        g_nav_wait = 0;
        if (g_nav_key == kKeyLeft || g_nav_key == kKeyRight) g_shop_settle = 2;
        return keys;
    }
    if (g_shop_settle > 0) {
        --g_shop_settle;
        return keys;
    }
    const int wheel = g_wheel.exchange(0);
    std::uint16_t key = 0;
    if (wheel != 0) {   // the wheel takes over from the pointer
        g_list_target = g_shop_tab_target = -1;
        g_list_a = false;
        key = wheel > 0 ? kKeyUp : kKeyDown;
        g_wheel.fetch_add(std::clamp(wheel > 0 ? wheel - 1 : wheel + 1, -8, 8));
    } else if (g_shop_tab_target >= 0 && g_shop_tab_target < s.tabs && g_shop_tab_target != s.tab) {
        key = g_shop_tab_target > s.tab ? kKeyRight : kKeyLeft;
    } else if (g_shop_tab_target >= 0) {
        g_shop_tab_target = -1;
        return keys;
    } else if (g_list_target >= 0 && g_list_target < s.count && g_list_target != item) {
        key = g_list_target > item ? kKeyDown : kKeyUp;
    } else {
        if (g_list_target == item && g_list_a) {
            g_a_polls = kClickPolls;
            if (g_trace) std::printf("mouse: shop A on item %d (tab %d)\n", item, s.tab);
        }
        g_list_target = -1;
        g_list_a = false;
        return keys;
    }
    g_nav_key = key;
    g_nav_from = at;
    g_nav_polls = kNavHold - 1;
    if (g_trace)
        std::printf("mouse: call=%ld shop tab %d/%d (to %d), item %d of %d (row %d, to %d), key %04x\n", g_calls, s.tab,
                    s.tabs, g_shop_tab_target, item, s.count, s.lit, g_list_target, key);
    return static_cast<std::uint16_t>(keys & ~key);
}

// Hire's element picker ("Select character's element.", once its NAVI is
// closed): four icons in two rows of two, 16 apart (Wind, Fire / Earth,
// Water), the lit one inside four corner brackets (tile 0x11F) pulsing by
// 2 px. The first icon's top-left bracket rests at (182, 86). The arrows
// do not wrap.
constexpr std::uint16_t kElementCorner = 0x11Fu;
constexpr int kElementX = 182, kElementY = 86, kElementStep = 16;

struct ElementPick {
    int col = 0, row = 0;
    int dx = 0, dy = 0;
};

bool element_picker(ElementPick* e) {
    if (!shop_scene_now()) return false;
    for (int k = 0; k < 128; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u || (a2 & 0x3FFu) != kElementCorner || (a0 >> 14) != 0u || (a1 >> 14) != 0u)
            continue;
        if ((a1 & 0x3000u) != 0u) continue;   // the top-left bracket: neither flip
        const int x = a1 & 0x1FF, y = a0 & 0xFF;
        const int c = (x - kElementX + kElementStep / 2) / kElementStep;
        const int r = (y - kElementY + kElementStep / 2) / kElementStep;
        if (x < kElementX - 4 || y < kElementY - 4 || c > 1 || r > 1) continue;
        if (std::abs(x - (kElementX + kElementStep * c)) > 3 || std::abs(y - (kElementY + kElementStep * r)) > 3)
            continue;
        e->col = c;
        e->row = r;
        kol::ui_sprite_shift(a0, a1, a2, &e->dx, &e->dy);
        return true;
    }
    return false;
}

// While the element picker is up: the pointer over an icon lights it (the
// arrows, across first), a click on it is A once lit, the wheel steps
// through the four in reading order. A click elsewhere does nothing.
std::uint16_t element_keys(std::uint16_t keys, const ElementPick& e, bool pressed) {
    int nx = 0, ny = 0, cell = -1;
    if (pointer_native(&nx, &ny)) {
        nx -= e.dx + kElementX + 2;   // the icons: 16 x 16, 2 inside the brackets
        ny -= e.dy + kElementY + 2;
        if (nx >= 0 && nx < 2 * kElementStep && ny >= 0 && ny < 2 * kElementStep)
            cell = (ny / kElementStep) * 2 + nx / kElementStep;
    }
    const int lit = e.row * 2 + e.col;
    const unsigned moves = g_moves.load();
    if (moves != g_menu_seen_moves) {
        g_menu_seen_moves = moves;
        if (cell >= 0) g_list_target = cell;
    }
    if (pressed && cell >= 0) {
        g_list_target = cell;
        g_list_a = true;
    }
    if (pressed && g_trace) std::printf("mouse: call=%ld element click on %d\n", g_calls, cell);
    if (g_nav_polls > 0) {
        --g_nav_polls;
        if (g_nav_polls == 0) g_nav_wait = kNavWait;
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    if (g_nav_wait > 0) {
        --g_nav_wait;
        if (lit == g_nav_from) {
            if (g_nav_wait == 0 && ++g_nav_fails >= 3) {
                g_nav_fails = 0;
                g_list_target = -1;
                g_list_a = false;
                if (g_trace) std::printf("mouse: element light stuck on %d, choice dropped\n", lit);
            }
            return keys;
        }
        g_nav_fails = 0;
        g_nav_wait = 0;
        return keys;
    }
    if (const int wheel = g_wheel.exchange(0); wheel != 0) {
        g_list_target = std::clamp(lit - wheel, 0, 3);   // up: the one before
        g_list_a = false;
    }
    std::uint16_t key = 0;
    if (g_list_target >= 0 && g_list_target <= 3 && g_list_target != lit) {
        const int tc = g_list_target % 2, tr = g_list_target / 2;
        key = tc != e.col ? (tc > e.col ? kKeyRight : kKeyLeft) : (tr > e.row ? kKeyDown : kKeyUp);
    } else {
        if (g_list_target == lit && g_list_a) {
            g_a_polls = kClickPolls;
            if (g_trace) std::printf("mouse: element A on %d\n", lit);
        }
        g_list_target = -1;
        g_list_a = false;
        return keys;
    }
    g_nav_key = key;
    g_nav_from = lit;
    g_nav_polls = kNavHold - 1;
    if (g_trace) std::printf("mouse: call=%ld element %d (to %d), key %04x\n", g_calls, lit, g_list_target, key);
    return static_cast<std::uint16_t>(keys & ~key);
}

// Hire's name entry ("Enter name.", once its NAVI is closed): ten columns
// of characters on BG1 inside a frame (corner tiles 0x11, 0x12, 0x13, 0x14
// at map (4,7), (25,7), (4,18), (25,18)), five rows shown of ten, a
// pointing hand (tile 0x114, 16 x 16) over the lit one, bobbing 2 px. The
// rows scroll when the hand goes past the top or the bottom one. Each
// character has its own pair of tiles (the text is drawn into them), so a
// cell with nothing drawn is blank (after Z and z, in the punctuation
// rows). The last row's END spans the two right columns, the hand between
// them (x 184). B is backspace (the right button's B).
constexpr std::uint16_t kNameHand = 0x114u;
constexpr int kNameRows = 5;
constexpr int kNameHandY = 54;   // the hand's rest over the first row
constexpr int kNameRowY = 64;    // the first row's characters (8 x 16)
constexpr int kNameEndX = 184;

int name_col_x(int c) { return c < 5 ? 40 + 16 * c : 128 + 16 * (c - 5); }

std::uint32_t bg_map(int bg) {
    return 0x06000000u + ((bus_read_u16(0x04000008u + 2u * static_cast<std::uint32_t>(bg)) >> 8) & 31u) * 0x800u;
}

// The shop's Hire and New Game's name (by the candle, states/0332_name_entry)
// draw the same grid in the same frame.
bool name_frame() {
    const std::uint32_t m = bg_map(1);
    auto tile = [m](int c, int r) { return bus_read_u16(m + static_cast<std::uint32_t>(r * 32 + c) * 2u) & 0x3FFu; };
    return tile(4, 7) == 0x11u && tile(25, 7) == 0x12u && tile(4, 18) == 0x13u && tile(25, 18) == 0x14u;
}

// Something drawn in a cell (column 0..9, shown row 0..4).
bool name_cell_inked(int c, int r) {
    const std::uint16_t cnt = bus_read_u16(0x0400000Au);
    const std::uint32_t m = bg_map(1), chars = 0x06000000u + ((cnt >> 2) & 3u) * 0x4000u;
    const int mc = c < 5 ? 5 + 2 * c : 16 + 2 * (c - 5);
    for (int h = 0; h < 2; ++h) {
        const std::uint32_t t = bus_read_u16(m + static_cast<std::uint32_t>((8 + 2 * r + h) * 32 + mc) * 2u) & 0x3FFu;
        for (std::uint32_t i = 0; i < 32; i += 4)
            if (bus_read_u32(chars + t * 32u + i) != 0u) return true;
    }
    return false;
}

struct NameGrid {
    int col = 0, row = 0;
    bool end = false;   // on END (columns 8 and 9 of the last row)
    int dx = 0, dy = 0;
};

bool name_grid(NameGrid* g) {
    if (!name_frame() || choice_hand_up()) return false;   // "Is the name ... OK?" over it
    for (int k = 0; k < 128; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u || (a2 & 0x3FFu) != kNameHand || (a0 >> 14) != 0u || (a1 >> 14) != 1u ||
            (a1 & 0x3000u) != 0u)
            continue;
        const int x = a1 & 0x1FF, y = a0 & 0xFF;
        const int r = (y - kNameHandY + 8) / 16;
        if (y < kNameHandY - 4 || r >= kNameRows || std::abs(y - (kNameHandY + 16 * r)) > 3) continue;
        int c = -1;
        for (int i = 0; i < 10; ++i)
            if (name_col_x(i) == x) c = i;
        g->end = x == kNameEndX;
        if (g->end) c = 8;
        if (c < 0) continue;
        g->col = c;
        g->row = r;
        kol::ui_sprite_shift(a0, a1, a2, &g->dx, &g->dy);
        return true;
    }
    return false;
}

// While the name is being entered: the pointer over a character puts the
// hand on it (up or down first, then across: the rows have blanks to
// cross), a click on it is A once the hand is there (the character typed,
// or END), the wheel is Up / Down (past the rows shown, they scroll). A
// click on no character does nothing.
std::uint16_t name_keys(std::uint16_t keys, const NameGrid& g, bool pressed) {
    int nx = 0, ny = 0, cell = -1;
    if (pointer_native(&nx, &ny)) {
        nx -= g.dx;
        ny -= g.dy;
        const int r = (ny - (kNameRowY - 2)) / 16;
        if (ny >= kNameRowY - 2 && r < kNameRows)
            for (int c = 0; c < 10; ++c)
                if (std::abs(nx - (name_col_x(c) + 4)) <= 8 && name_cell_inked(c, r)) cell = r * 10 + c;
    }
    const auto at_cell = [&g](int t) { return t / 10 == g.row && (t % 10 == g.col || (g.end && t % 10 >= 8)); };
    const int here = g.row * 16 + (g.end ? 15 : g.col);
    const unsigned moves = g_moves.load();
    if (moves != g_menu_seen_moves) {
        g_menu_seen_moves = moves;
        if (cell >= 0) g_list_target = cell;
    }
    if (pressed && cell >= 0) {
        g_list_target = cell;
        g_list_a = true;
    }
    if (pressed && g_trace) std::printf("mouse: call=%ld name click on %d\n", g_calls, cell);
    if (g_nav_polls > 0) {
        --g_nav_polls;
        if (g_nav_polls == 0) g_nav_wait = kNavWait;
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    if (g_nav_wait > 0) {
        --g_nav_wait;
        if (here == g_nav_from) {
            if (g_nav_wait == 0 && ++g_nav_fails >= 3) {
                g_nav_fails = 0;
                g_list_target = -1;
                g_list_a = false;
                if (g_trace) std::printf("mouse: name hand stuck, choice dropped\n");
            }
            return keys;
        }
        if (g_nav_from < 0) g_name_settle = 4;   // a wheel step: released a while, the rows redrawn
        g_nav_fails = 0;
        g_nav_wait = 0;
        return keys;
    }
    if (g_name_settle > 0) {
        --g_name_settle;
        return keys;
    }
    std::uint16_t key = 0;
    bool wheel_step = false;
    if (const int wheel = g_wheel.exchange(0); wheel != 0) {   // the wheel takes over from the pointer
        g_list_target = -1;
        g_list_a = false;
        key = wheel > 0 ? kKeyUp : kKeyDown;
        wheel_step = true;
        g_wheel.fetch_add(std::clamp(wheel > 0 ? wheel - 1 : wheel + 1, -8, 8));
    } else if (g_list_target >= 0 && !at_cell(g_list_target)) {
        const int tr = g_list_target / 10, tc = g_list_target % 10;
        if (tr != g.row)
            key = tr > g.row ? kKeyDown : kKeyUp;
        else
            key = g.end ? kKeyLeft : tc > g.col ? kKeyRight : kKeyLeft;
    } else {
        if (g_list_target >= 0 && g_list_a) {
            g_a_polls = kClickPolls;
            if (g_trace) std::printf("mouse: name A on %d\n", g_list_target);
        }
        g_list_target = -1;
        g_list_a = false;
        return keys;
    }
    g_nav_key = key;
    g_nav_from = wheel_step ? -1 : here;   // past the top or bottom row the rows scroll, the hand stays
    g_nav_polls = kNavHold - 1;
    if (g_trace)
        std::printf("mouse: call=%ld name hand row %d col %d%s (to %d), key %04x\n", g_calls, g.row, g.col,
                    g.end ? " END" : "", g_list_target, key);
    return static_cast<std::uint16_t>(keys & ~key);
}

// Typing a name on the keyboard (desktop, USA game only: the Japanese grid is
// kana, and its keyboards are not ours to guess). While the name grid is up,
// the keyboard presses no game key (the host's text mode): a character typed
// walks the hand to it and presses A, Backspace is B, Enter goes to END and
// presses A, the arrows still step the hand. Escape and the F keys stay the
// host's (kol_desktop key_hook). Off with a controller in player mode (the
// Deck types its buttons as keys). The hand's place is the game's own:
// column, rows scrolled and row shown (one name entry routine for both
// screens; the grid is 10 rows of 10, the last one shorter, see kNameEndCell).
constexpr int kNameAllRows = 10;
// The last row's places are its four characters, a blank, then END: the
// game counts END as column 5 there (Right from it goes back to column 0).
constexpr int kNameEndCell = 9 * 10 + 5;
constexpr int kNameTypeGrace = 30;   // polls the grid may be unseen (the hand moving) and typing go on
// The grid as the game draws it, row by row (a space: no character there).
// 〈 〉 【 】 are typed as < > [ ]; the last row's other two and the tenth
// of row 8 have no key.
constexpr const char* kNameChars[kNameAllRows] = {
    "ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ    ", "abcdefghij", "klmnopqrst",
    "uvwxyz    ", "0123456789", "!?., :&_%'", "()<>+-*/= ", "\"         ",
};
int name_char_cell(char ch) {
    if (ch == '[') return 9 * 10 + 2;   // 【
    if (ch == ']') return 9 * 10 + 3;   // 】
    if (ch == ' ') return -1;
    for (int r = 0; r < kNameAllRows; ++r)
        for (int c = 0; c < 10; ++c)
            if (kNameChars[r][c] == ch) return r * 10 + c;
    return -1;
}

enum : int { kTypeB = -2, kTypeEnd = -3, kTypeUp = -4, kTypeDown = -5, kTypeLeft = -6, kTypeRight = -7 };
std::mutex g_type_mutex;
std::deque<int> g_type_queue;              // cells to type, or the kType* steps
std::atomic<bool> g_type_up{false};        // the keyboard types into the name grid now
bool (*g_type_keyboard_live)() = nullptr;  // kol_desktop: the keyboard is the player's
int g_type_op = 0, g_type_key_polls = 0, g_type_wait = 0, g_type_steps = 0, g_type_from = -1;
bool g_type_busy = false;
std::uint16_t g_type_key = 0;

// Typing a character straight in (the default; KOL_NAME_TYPE_WALK=1 walks
// the hand instead): while its A is pressed, the grid's handler 0x08147300
// is given the character's cell as the hand's place (the hooks below), so
// the game's own A adds that character (or takes END), and the name box's
// redraw 0x08147A00 after it puts the place back. The hand never moves.
// Two copies of the routine: New Game's (block [0x0202DFF0]) and the shop's
// Hire (block [0x02029CA4], states/0334_hire_name), the same code with every
// field of the block 4 bytes lower. The screen is the one whose handler ran
// last.
struct NameScreen {
    std::uint32_t block_ptr, handler, redraw, shift;
    const char* handler_id;
    const char* redraw_id;
};
constexpr NameScreen kNameScreens[] = {
    {usa_only(0x0202DFF0u), usa_only(0x08147300u), usa_only(0x08147A00u), 0u, "kol.name-type-cell",
     "kol.name-type-back"},
    {usa_only(0x02029CA4u), usa_only(0x0812F054u), usa_only(0x0812F820u), 4u, "kol.hire-type-cell",
     "kol.hire-type-back"},
};
constexpr std::uint32_t kNameBlockState = 0x3Cu;   // the handler's state (its jump table's index), New Game's
constexpr std::uint16_t kNameInputState = 4u;
constexpr std::uint32_t kNameBlockCol = 0x60u, kNameBlockScroll = 0x64u + 0x16u, kNameBlockShown = 0x64u + 0x1Au;
std::atomic<int> g_name_screen{0};   // the screen whose handler ran last
const NameScreen& name_screen() { return kNameScreens[g_name_screen.load()]; }
std::uint32_t name_block() {   // its block, 0 when none
    const NameScreen& n = name_screen();
    const std::uint32_t b = n.block_ptr ? bus_read_u32(n.block_ptr) : 0u;
    return in_ewram(b) && in_ewram(b + 0x80u) ? b - n.shift : 0u;   // (as New Game's offsets)
}
std::atomic<int> g_type_cell{-1};   // the cell the next A types, -1 none
bool g_type_moved = false;          // the hand's place given over, to put back
std::uint16_t g_type_saved[3] = {};

bool name_type_walk() {
    static const bool walk = [] {
        const char* v = std::getenv("KOL_NAME_TYPE_WALK");
        return v && v[0] && v[0] != '0';
    }();
    return walk;
}

void name_place_back(std::uint32_t block) {
    if (!g_type_moved) return;
    bus_write_u16(block + kNameBlockCol, g_type_saved[0]);
    bus_write_u16(block + kNameBlockScroll, g_type_saved[1]);
    bus_write_u16(block + kNameBlockShown, g_type_saved[2]);
    g_type_moved = false;
}

int on_name_handler_of(int screen) {
    if (g_name_screen.load() != screen) {
        if (g_type_moved) {
            const std::uint32_t was = name_block();
            if (was) name_place_back(was);
            g_type_moved = false;
        }
        g_name_screen.store(screen);
    }
    const std::uint32_t block = name_block();
    if (!block) return 0;
    const int cell = g_type_cell.load();
    if (cell < 0) {
        name_place_back(block);   // its A came to nothing (the name full): the hand back
        return 0;
    }
    if (!g_type_moved) {
        g_type_saved[0] = bus_read_u16(block + kNameBlockCol);
        g_type_saved[1] = bus_read_u16(block + kNameBlockScroll);
        g_type_saved[2] = bus_read_u16(block + kNameBlockShown);
        g_type_moved = true;
    }
    bus_write_u16(block + kNameBlockCol, static_cast<std::uint16_t>(cell % 10));
    bus_write_u16(block + kNameBlockScroll, static_cast<std::uint16_t>(cell / 10));
    bus_write_u16(block + kNameBlockShown, 0);
    return 0;
}

int on_name_handler(std::uint32_t, int, ArmCpuState*) { return on_name_handler_of(0); }
int on_hire_handler(std::uint32_t, int, ArmCpuState*) { return on_name_handler_of(1); }

int on_name_redraw(std::uint32_t, int, ArmCpuState*) {
    const std::uint32_t block = name_block();
    if (g_type_moved && block) {
        name_place_back(block);
        g_type_cell.store(-1);   // typed
    }
    return 0;
}

void type_push(int op) {
    std::lock_guard<std::mutex> lock(g_type_mutex);
    if (g_type_queue.size() < 64) g_type_queue.push_back(op);
}

int name_hand_cell() {   // the hand's place in the whole grid
    const std::uint32_t b = name_block();
    if (!b) return 0;
    const int row = bus_read_u8(b + kNameBlockScroll) + bus_read_u8(b + kNameBlockShown),
              col = bus_read_u8(b + kNameBlockCol);
    return row * 10 + std::min(col, 9);
}

// Runs before the mouse's own filter, mouse control or not; true while it
// takes the keys.
bool name_typing(std::uint16_t* keys) {
    NameGrid g;
    // Only once the name is truly being entered: the grid's handler in its
    // input state (4; 6 while the NAVI's "Enter name." is over the grid,
    // states/0333_name_dialog), so the keyboard is the game's until then.
    const std::uint32_t block = name_block();
    const bool allowed = block != 0u && g_type_keyboard_live && g_type_keyboard_live() && !menu_is_open() &&
                         bus_read_u16(block + kNameBlockState) == kNameInputState;
    // The grid seen with the hand at rest on a cell; while the hand slides
    // between rows (or the rows scroll) it is not, for a few polls.
    const bool seen = allowed && name_grid(&g) && bus_read_u8(block + kNameBlockShown) == g.row &&
                      bus_read_u8(block + kNameBlockScroll) + bus_read_u8(block + kNameBlockShown) < kNameAllRows;
    static int gone = 0;
    gone = seen ? 0 : gone + 1;
    const bool up = seen || (allowed && g_type_up.load() && gone <= kNameTypeGrace);
    if (up != g_type_up.load()) {
        g_type_up.store(up);
        gbarecomp::g_host_text_input = up ? 1 : 0;
        if (!up) {
            std::lock_guard<std::mutex> lock(g_type_mutex);
            g_type_queue.clear();
        }
        g_type_busy = false;
        g_type_key_polls = g_type_wait = 0;
        if (g_trace) std::printf("mouse: name typing %s\n", up ? "on" : "off");
    }
    if (!up) return false;
    if (!seen) {   // the hand on its way: a key held stays held, nothing new
        if (g_type_key_polls > 0) {
            --g_type_key_polls;
            *keys = static_cast<std::uint16_t>(*keys & ~g_type_key);
        }
        return true;
    }
    if (g_type_key_polls > 0) {   // a key held
        --g_type_key_polls;
        *keys = static_cast<std::uint16_t>(*keys & ~g_type_key);
        return true;
    }
    g_type_cell.store(-1);   // its A let go: typed or refused, the hand's place goes back
    const int here = name_hand_cell();
    if (g_type_wait > 0) {   // released: the hand to move (or the character in)
        --g_type_wait;
        // A or B: let go a few polls (the game takes a new press only after a
        // release); a step: until the hand has moved.
        if (g_type_wait > 0 && (g_type_key == kKeyA || g_type_key == kKeyB || here == g_type_from)) return true;
        g_type_wait = 0;
    }
    if (!g_type_busy) {
        std::lock_guard<std::mutex> lock(g_type_mutex);
        if (g_type_queue.empty()) return false;
        g_type_op = g_type_queue.front();
        g_type_queue.pop_front();
        g_type_busy = true;
        g_type_steps = 0;
    }
    std::uint16_t key = 0;
    bool last = true;   // the op's final key
    const int op = g_type_op;
    if (op == kTypeB) key = kKeyB;
    else if (op == kTypeUp) key = kKeyUp;
    else if (op == kTypeDown) key = kKeyDown;
    else if (op == kTypeLeft) key = kKeyLeft;
    else if (op == kTypeRight) key = kKeyRight;
    else if (!name_type_walk()) {
        // Straight in: A, with the cell given to the game's handler while it
        // is held (on_name_handler); the place goes back at the redraw, or at
        // the first handler call after the A (the name full: no redraw).
        key = kKeyA;
        g_type_cell.store(op == kTypeEnd ? kNameEndCell : op);
    } else {
        const int target = op == kTypeEnd ? kNameEndCell : op;
        const int tr = target / 10, tc = target % 10, r = here / 10, c = here % 10;
        const bool there = r == tr && c == tc;
        if (there) {
            key = kKeyA;
        } else {
            last = false;
            key = r != tr ? (tr > r ? kKeyDown : kKeyUp) : tc > c ? kKeyRight : kKeyLeft;
            if (++g_type_steps > 40) {   // the hand does not get there: drop it
                if (g_trace) std::printf("mouse: name typing gave up on %d (hand on %d)\n", target, here);
                g_type_busy = false;
                return true;
            }
        }
    }
    if (last) g_type_busy = false;
    g_type_key = key;
    g_type_from = here;
    g_type_key_polls = kNavHold;
    g_type_wait = key == kKeyA || key == kKeyB ? 4 : 8;
    if (g_trace) std::printf("mouse: name typing op %d, hand on %d, key %04x\n", op, here, key);
    *keys = static_cast<std::uint16_t>(*keys & ~key);
    --g_type_key_polls;
    return true;
}


// A number being set in a shop (the quantity to buy or sell, Hire's level):
// its digit's arrow shown.
bool shop_number() {
    if (!shop_scene_now() || name_frame()) return false;   // the keyboard's scroll arrow sits there
    for (int k = 0; k < 128; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u || (a2 & 0x3FFu) != kNumberArrow || (a0 >> 14) != 0u || (a1 >> 14) != 0u)
            continue;
        if ((a1 & 0x3000u) != 0u) continue;   // the lists' scroll arrows are flipped or left of x 180
        const int x = a1 & 0x1FF, y = a0 & 0xFF;
        if (x >= 180 && x < 240 && y >= 60 && y <= 76) return true;
    }
    return false;
}

// While a number is set: the wheel is Up / Down (the lit digit), a click is A.
std::uint16_t shop_number_keys(std::uint16_t keys, bool pressed) {
    if (pressed) {
        g_a_polls = kStockHold;
        if (g_trace) std::printf("mouse: call=%ld shop number A\n", g_calls);
    }
    if (g_nav_polls > 0) {
        --g_nav_polls;
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    if (g_nav_wait > 0) {   // let go a few polls between two steps
        --g_nav_wait;
        return keys;
    }
    const int wheel = g_wheel.exchange(0);
    if (wheel == 0) return keys;
    g_wheel.fetch_add(std::clamp(wheel > 0 ? wheel - 1 : wheel + 1, -8, 8));
    g_nav_key = wheel > 0 ? kKeyUp : kKeyDown;
    g_nav_polls = kNavHold - 1;
    g_nav_wait = 2;
    if (g_trace) std::printf("mouse: shop number %s\n", wheel > 0 ? "up" : "down");
    return static_cast<std::uint16_t>(keys & ~g_nav_key);
}

// The shop's "1 Leather Hat for 180 Goth?" box (state 0x0B): Yes and No
// side by side.
bool shop_yes_no(ListView* l) {
    if (!shop_scene_now() || shop_state() != 0x0B) return false;
    std::uint16_t h[8][3];
    const int n = list_hands(h, 8);
    for (int i = 0; i < n; ++i) {
        if (((h[i][2] >> 10) & 3u) != 0u) continue;   // priority 0 (the list's hand is 2)
        const int hx = h[i][1] & 0x1FF, hy = h[i][0] & 0xFF;
        if (std::abs(hy - kShopYesNoY) > 2) continue;
        const int lit = std::abs(hx - kShopYesX - 1) <= 3 ? 0 : std::abs(hx - kShopYesX - kShopNoStep - 1) <= 3 ? 1 : -1;
        if (lit < 0) continue;
        int dx = 0, dy = 0;
        kol::ui_sprite_shift(h[i][0], h[i][1], h[i][2], &dx, &dy);
        l->rows = l->shown = 2;
        l->first = 0;
        l->lit = lit;
        l->x0 = kShopYesX + dx;
        l->x1 = l->x0 + 2 * kShopNoStep;
        l->y0 = kShopYesNoY - 6 + dy;
        l->row_h = 16;
        l->col_w = kShopNoStep;
        return true;
    }
    return false;
}

// The title's menu up now, as a list of its four rows (8 pixels apart).
bool title_menu(ListView* l) {
    if (bus_read_u8(kTitleCursor) >= static_cast<unsigned>(kTitleRows)) return false;
    int ya = -1, yb = -1;
    for (int k = 0; k < 128; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u || (a0 >> 14) != 0u) continue;   // shown, square
        const unsigned t = a2 & 0x3FFu, size = a1 >> 14;
        const int x = a1 & 0x1FF, y = a0 & 0xFF;
        if (t == kTitleSwordA && size == 1u && x == kTitleSwordX) ya = y;
        if (t == kTitleSwordB && size == 0u && x == kTitleSwordX + 16) yb = y;
    }
    const int d = ya - kTitleSwordY;
    if (ya < 0 || ya != yb || d < 0 || d > (kTitleRows - 1) * 8) return false;
    l->rows = l->shown = kTitleRows;
    l->first = 0;
    l->lit = (d + 4) / 8;   // the sword's row (it may be on its way)
    l->row_h = 8;
    l->x0 = kTitleSwordX;
    l->x1 = 176;
    l->y0 = kTitleSwordY + 1;
    return true;
}

// The save slots up now (three framed boxes on one row of BG3, one lit).
bool save_slots(SaveSlots* sl) {
    const unsigned cnt = bus_read_u16(0x0400000Eu);
    if (cnt & 0xC000u) return false;   // a 256x256 map only
    const std::uint32_t map = 0x06000000u + ((cnt >> 8) & 31u) * 0x800u;
    const int hofs = bus_read_u16(0x0400001Cu) & 0x1FF, vofs = bus_read_u16(0x0400001Eu) & 0x1FF;
    auto entry = [&](int c, int r) {
        return bus_read_u16(map + static_cast<std::uint32_t>(((r & 31) * 32 + (c & 31)) * 2));
    };
    for (int r = 0; r < 31; ++r) {
        int cols[4], n = 0;
        for (int c = 0; c < 32 && n < 4; ++c)
            if ((entry(c, r) & 0x3FFu) == kFrameTopLeft) cols[n++] = c;
        if (n != 3) continue;
        int right[3], bottom[3], pal[3];
        bool ok = true;
        for (int i = 0; i < 3 && ok; ++i) {
            int c1 = cols[i] + 1, r1 = r + 1;
            while (c1 < 32 && (entry(c1, r) & 0x3FFu) != kFrameTopRight) ++c1;
            while (r1 < 32 && (entry(cols[i], r1) & 0x3FFu) != kFrameBottomLeft) ++r1;
            ok = c1 < 32 && r1 < 32 && (entry(c1, r1) & 0x3FFu) == kFrameBottomRight;
            right[i] = c1;
            bottom[i] = r1;
            pal[i] = entry(cols[i], r) >> 12;
        }
        if (!ok) continue;
        const int w = right[0] - cols[0];
        if (right[1] - cols[1] != w || right[2] - cols[2] != w || bottom[1] != bottom[0] || bottom[2] != bottom[0] ||
            w < 3 || bottom[0] - r < 3)
            continue;
        // One lit: its palette the odd one out.
        const int lit = pal[0] == pal[1] && pal[2] != pal[0]   ? 2
                        : pal[0] == pal[2] && pal[1] != pal[0] ? 1
                        : pal[1] == pal[2] && pal[0] != pal[1] ? 0
                                                               : -1;
        if (lit < 0) continue;
        sl->lit = lit;
        for (int i = 0; i < 3; ++i) {
            sl->x0[i] = cols[i] * 8 - hofs;
            sl->x1[i] = (right[i] + 1) * 8 - hofs;
        }
        sl->y0 = r * 8 - vofs;
        sl->y1 = (bottom[0] + 1) * 8 - vofs;
        return true;
    }
    return false;
}

int slot_under_pointer(const SaveSlots& sl) {
    float fx = 0.0f, fy = 0.0f;
    if (!pointer_view(&fx, &fy)) return -1;
    const int fw = gbarecomp::g_present_frame_view[2], fh = gbarecomp::g_present_frame_view[3];
    if (fw < 240 || fh < 160) return -1;
    const int nx = static_cast<int>(std::floor(fx)) - (fw - 240) / 2;
    const int ny = static_cast<int>(std::floor(fy)) - (fh - 160) / 2;
    if (ny < sl.y0 || ny >= sl.y1) return -1;
    for (int i = 0; i < 3; ++i)
        if (nx >= sl.x0[i] && nx < sl.x1[i]) return i;
    return -1;
}

// While the save slots are up: the pointer over a slot lights it (the
// game's Right / Left), a click on one is A once it is lit, a click elsewhere
// is A on the slot lit (as it was before; after a load or a save the game
// waits for A with the slots still up), the wheel steps the light.
std::uint16_t slots_keys(std::uint16_t keys, const SaveSlots& sl, bool pressed) {
    const int over = slot_under_pointer(sl);
    const unsigned moves = g_moves.load();
    if (moves != g_menu_seen_moves) {
        g_menu_seen_moves = moves;
        if (over >= 0) g_slot_target = over;
    }
    if (pressed && over >= 0) {
        g_slot_target = over;
        g_slot_a = true;
    } else if (pressed) {
        g_slot_a_lit = true;
    }
    if (pressed && g_trace) std::printf("mouse: call=%ld slot click on %d\n", g_calls, over);
    if (g_nav_polls > 0) {
        --g_nav_polls;
        if (g_nav_polls == 0) g_nav_wait = kNavWait;
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    if (g_nav_wait > 0) {
        --g_nav_wait;
        if (sl.lit == g_nav_from) {
            if (g_nav_wait == 0 && ++g_nav_fails >= 3) {
                g_nav_fails = 0;
                g_slot_target = -1;
                g_slot_a = false;
                g_slot_a_lit = false;
                if (g_trace) std::printf("mouse: slot light stuck on %d, choice dropped\n", sl.lit);
            }
            return keys;
        }
        g_nav_fails = 0;
        g_nav_wait = 0;
        return keys;
    }
    const int wheel = g_wheel.exchange(0);
    std::uint16_t key = 0;
    if (wheel != 0) {   // the wheel takes over from the pointer: up is left
        g_slot_target = -1;
        g_slot_a = g_slot_a_lit = false;
        key = wheel > 0 ? kKeyLeft : kKeyRight;
        g_wheel.fetch_add(std::clamp(wheel > 0 ? wheel - 1 : wheel + 1, -8, 8));
    } else if (g_slot_target >= 0 && g_slot_target != sl.lit) {
        key = g_slot_target > sl.lit ? kKeyRight : kKeyLeft;
    } else {
        if ((g_slot_target == sl.lit && g_slot_a) || g_slot_a_lit) {
            g_a_polls = kClickPolls;
            if (g_trace) std::printf("mouse: slot A on %d\n", sl.lit);
        }
        g_slot_target = -1;
        g_slot_a = g_slot_a_lit = false;
        return keys;
    }
    g_nav_key = key;
    g_nav_from = sl.lit;
    g_nav_polls = kNavHold - 1;
    if (g_trace) std::printf("mouse: slots, light on %d, key %04x\n", sl.lit, key);
    return static_cast<std::uint16_t>(keys & ~key);
}

// A left click over the picture is A (KEYINPUT is active low: bit 0 clear).
// The game's paging arrows, as last seen: both up now (the left one flipped,
// left of the other, on the same line), or seen less than kArrowHold polls
// ago (they blink).
void page_arrows_tick() {
    int lx = -1, rx = -1, ly = -1, ry = -2;
    for (int k = 0; k < 128; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u || (a2 & 0x3FFu) != kPageArrowTile) continue;
        if ((a0 >> 14) != 0u || (a1 >> 14) != 0u) continue;   // 8x8
        if (a1 & 0x1000u) {
            lx = a1 & 0x1FF;
            ly = a0 & 0xFF;
        } else {
            rx = a1 & 0x1FF;
            ry = a0 & 0xFF;
        }
    }
    g_arrows_now = lx >= 0 && rx > lx && ly == ry;
    if (g_arrows_now) {
        g_arrows.lx = lx;
        g_arrows.rx = rx;
        g_arrows.y = ly;
        g_arrows.hold = kArrowHold;
    } else if (g_arrows.hold > 0) {
        --g_arrows.hold;
    }
}

// The arrow under the pointer: -1 the left one, 1 the right one, 0 neither.
int arrow_under_pointer() {
    float fx = 0.0f, fy = 0.0f;
    if (!pointer_view(&fx, &fy)) return 0;
    const int fw = gbarecomp::g_present_frame_view[2], fh = gbarecomp::g_present_frame_view[3];
    if (fw < 240 || fh < 160) return 0;
    const int nx = static_cast<int>(std::floor(fx)) - (fw - 240) / 2;
    const int ny = static_cast<int>(std::floor(fy)) - (fh - 160) / 2;
    if (std::abs(ny - (g_arrows.y + 4)) > kArrowReach) return 0;
    if (std::abs(nx - (g_arrows.lx + 4)) <= kArrowReach) return -1;
    if (std::abs(nx - (g_arrows.rx + 4)) <= kArrowReach) return 1;
    return 0;
}

// While the arrows are up (choosing a book): the wheel and a click on an
// arrow page (the game's Left / Right), one step at a time.
// A unit's status window up, with no row of icons over it: its control
// block, else 0. A HELP box changes the screen's layers: while a long
// press's HELP is under way, the block alone says it.
std::uint32_t status_window() {
    if (!kol::is_status_scene() && g_help == HelpStep::Idle) return 0u;
    const std::uint32_t ctl = bus_read_u32(kWinCtlPtr);
    if (ctl < 0x02000000u || ctl >= 0x02040000u - 0x6200u) return 0u;
    if (bus_read_u8(ctl + kGridScreen) != kStatusScreen) return 0u;
    return ctl;
}

// The HELP row whose subject is under the native point (x, y), or -1. A row
// reaches from just left of its x to just left of the next row's on its
// line (or the screen's edge), and from 4 over its y down to 4 over the
// next row's below it (12 under its y at most); of the rows holding the
// point, the one starting the furthest right.
int help_row_at(std::uint32_t ctl, int x, int y) {
    // The portrait (on both pages; 0319) is no row's, though the rows' lines
    // run across it.
    if (x >= 96 && x < 145 && y >= 7 && y < 58) return -1;
    const std::uint32_t rows = bus_read_u32(ctl + kHelpRows);
    const bool rom = rows >= 0x08000000u && rows < 0x0A000000u;
    if (!rom && (rows < 0x02000000u || rows >= 0x02040000u)) return -1;
    struct Row { int x, y; };
    Row r[kHelpRowsMax];
    bool have[kHelpRowsMax] = {};
    int todo[kHelpRowsMax], n_todo = 0;
    todo[n_todo++] = 0;
    have[0] = true;
    while (n_todo > 0) {   // every row the hand can reach from the first
        const int i = todo[--n_todo];
        const std::uint32_t e = rows + static_cast<std::uint32_t>(i) * 12u;
        r[i] = Row{bus_read_u16(e + 4u), bus_read_u16(e + 6u)};
        for (std::uint32_t k = 8; k < 12; ++k) {
            const int j = bus_read_u8(e + k);
            if (j < kHelpRowsMax && !have[j]) {
                have[j] = true;
                todo[n_todo++] = j;
            }
        }
    }
    constexpr int kLead = 4;   // the zone starts this far left of x and over y
    int best = -1, best_x0 = 0;
    for (int i = 0; i < kHelpRowsMax; ++i) {
        if (!have[i]) continue;
        const int x0 = r[i].x - kLead, y0 = r[i].y - kLead;
        int x1 = 240, y1 = r[i].y + 12;
        for (int j = 0; j < kHelpRowsMax; ++j) {
            if (!have[j] || j == i) continue;
            if (std::abs(r[j].y - r[i].y) <= kLead && r[j].x > r[i].x) x1 = std::min(x1, r[j].x - kLead);
            if (r[j].y > r[i].y + kLead && std::abs(r[j].x - r[i].x) < 16) y1 = std::min(y1, r[j].y - kLead);
        }
        if (x < x0 || x >= x1 || y < y0 || y >= y1) continue;
        if (best < 0 || x0 > best_x0) {
            best = i;
            best_x0 = x0;
        }
    }
    return best;
}

// A key the HELP needs: held kNavHold polls, then a poll let go.
std::uint16_t help_key(std::uint16_t keys, std::uint16_t key) {
    g_nav_key = key;
    g_nav_polls = kNavHold - 1;
    return static_cast<std::uint16_t>(keys & ~key);
}

// The long press and the HELP it brings up; true while it takes the keys.
bool help_keys(std::uint16_t* keys, std::uint32_t ctl, bool pressed) {
    const std::uint8_t help = bus_read_u8(ctl + kStatusHelp);
    if (pressed) {   // a press: a long press may begin; with a box up it is A
        int nx = 0, ny = 0;
        g_hold_polls = pointer_native(&nx, &ny) ? 0 : -1;
        g_hold_x = nx;
        g_hold_y = ny;
        if (help == kHelpBox) {
            *keys = help_key(*keys, kKeyA);
            return true;
        }
    }
    if (g_hold_polls >= 0) {
        int nx = 0, ny = 0;
        if (!pointer_native(&nx, &ny) || std::abs(nx - g_hold_x) > kLongSlack ||
            std::abs(ny - g_hold_y) > kLongSlack) {
            g_hold_polls = -1;   // moved: neither a long press nor a click
        } else if (!g_left.load()) {
            // Let go before a long press: a click. R, the window's row of
            // icons (asked: "Can we make it so a click opens the R menu?").
            g_hold_polls = -1;
            // On the "START:DATA" tab at the top right (0329_status_start_data:
            // native 177..231 x 0..7), Start instead: the talents' MP / POW
            // (asked: a click there does what Start does).
            if (help == 0u && g_help == HelpStep::Idle && g_hold_x >= kStartTabX0 && g_hold_x < kStartTabX1 &&
                g_hold_y >= 0 && g_hold_y < kStartTabY1) {
                if (g_trace) std::printf("mouse: call=%ld status click: Start\n", g_calls);
                *keys = help_key(*keys, kKeyStart);
                return true;
            }
            if (help == 0u && g_help == HelpStep::Idle) {
                if (g_trace) std::printf("mouse: call=%ld status click: R at (%d,%d)\n", g_calls, g_hold_x, g_hold_y);
                *keys = help_key(*keys, kKeyR);
                return true;
            }
        } else if (++g_hold_polls >= kLongPress) {
            g_hold_polls = -1;
            const int row = help != kHelpBox ? help_row_at(ctl, g_hold_x, g_hold_y) : -1;
            if (g_trace) std::printf("mouse: call=%ld long press at (%d,%d): help row %d\n", g_calls, g_hold_x, g_hold_y, row);
            if (row >= 0) {
                g_help_row = row;
                g_help_box_seen = false;
                g_help_polls = kHelpWait;
                if (help == 0u) {
                    g_help_ours = true;
                    g_help = HelpStep::Entering;
                    *keys = help_key(*keys, kKeySelect);
                } else {
                    g_help = HelpStep::Opening;
                }
                return true;
            }
        }
    }
    switch (g_help) {
    case HelpStep::Idle:
        return help != 0u;   // the player's own HELP: no pages turned under it
    case HelpStep::Entering:   // Select in: the hand up
        if (help == kHelpHand) g_help = HelpStep::Opening;
        else if (--g_help_polls <= 0) g_help = HelpStep::Idle;
        return true;
    case HelpStep::Opening:    // the hand to the row, A
        if (g_trace) std::printf("mouse: call=%ld help hand to row %d, A\n", g_calls, g_help_row);
        bus_write_u16(ctl + kHelpRow, static_cast<std::uint16_t>(g_help_row));
        g_help = HelpStep::Shown;
        g_help_polls = kHelpWait;
        *keys = help_key(*keys, kKeyA);
        return true;
    case HelpStep::Shown:      // the box: its pages are the player's
        if (help == kHelpBox) {
            g_help_box_seen = true;
        } else if (g_help_box_seen || --g_help_polls <= 0) {
            if (g_trace) std::printf("mouse: call=%ld help box closed (help %u)\n", g_calls, help);
            if (help == kHelpHand && g_help_ours) {   // closed: leave the HELP as it was
                g_help = HelpStep::Leaving;
                g_help_polls = kHelpWait;
                *keys = help_key(*keys, kKeyB);
            } else {
                g_help = HelpStep::Idle;
                g_help_ours = false;
            }
        }
        return true;
    case HelpStep::Leaving:
        if (help == 0u || --g_help_polls <= 0) {
            if (g_trace) std::printf("mouse: call=%ld help left (help %u)\n", g_calls, help);
            g_help = HelpStep::Idle;
            g_help_ours = false;
        }
        return true;
    }
    return true;
}

// Its pages: the wheel down or a swipe to the left (the next page) asks for
// the EMBLEM page, the wheel up or a swipe to the right for the stats; with
// two pages, more of the same asks nothing more. Turned through the game's
// own Right / Left, once the page drawn last is done.
std::uint16_t status_keys(std::uint16_t keys, std::uint32_t ctl, bool pressed) {
    const int wheel = g_wheel.exchange(0);   // + up
    const int swipe = g_swipe.exchange(0);   // + the next page
    if (wheel != 0) g_page_target = wheel < 0 ? 1 : 0;
    if (swipe != 0) g_page_target = swipe > 0 ? 1 : 0;
    if (g_nav_polls > 0) {   // a key going in
        --g_nav_polls;
        if (g_nav_polls == 0) g_nav_wait = 2;
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    if (g_nav_wait > 0) {    // let go a poll or two: the game has it
        --g_nav_wait;
        return keys;
    }
    if (help_keys(&keys, ctl, pressed)) {
        g_page_target = -1;
        return keys;
    }
    const int page = bus_read_u8(ctl + kStatusPage);
    if (g_page_target < 0 || bus_read_u8(ctl + kStatusTurning) != 0u) return keys;
    if (page == g_page_target) {
        g_page_target = -1;
        return keys;
    }
    g_nav_key = g_page_target == 1 ? kKeyRight : kKeyLeft;
    g_nav_polls = kNavHold - 1;
    if (g_trace) std::printf("mouse: call=%ld status page %d -> %d\n", g_calls, page, g_page_target);
    return static_cast<std::uint16_t>(keys & ~g_nav_key);
}

// The equipment screen (28) or its stock (29), the spells' (30, 31), the
// classes (33), with the block; 0 when none is up (the hand drawn: the
// block's screen is not one left behind).
std::uint8_t equip_screen(std::uint32_t* ctl_out) {
    const std::uint32_t ctl = bus_read_u32(kWinCtlPtr);
    if (ctl < 0x02000000u || ctl >= 0x02040000u - 0x6200u) return 0u;
    const std::uint8_t screen = bus_read_u8(ctl + kGridScreen);
    if ((screen < kEquipScreen || screen > kSpellStockScreen) && screen != kClassScreen) return 0u;
    const unsigned tile = screen == kClassScreen ? kClassCornerTile : kEquipHandTile;
    bool hand = false;
    for (int k = 0; k < 128 && !hand; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        hand = (bus_read_u16(o) & 0x0300u) != 0x0200u && (bus_read_u16(o + 4) & 0x3FFu) == tile;
    }
    if (!hand) return 0u;
    *ctl_out = ctl;
    return screen;
}

// The slots screen's place at a native point: a slot 0..3, a button 4..,
// kEquipRelease, or -1.
int equip_place_at(int x, int y, int buttons) {
    if (x >= 184 && x < 232 && y >= 136 && y < 152) return kEquipRelease;
    if (y < 88 || y >= 88 + 16 * kEquipSlots) return -1;
    const int r = (y - 88) / 16;
    if (x >= 0 && x < 140) return r;
    if (x >= 152 && x < 200 && r < buttons) return kEquipSlots + r;
    return -1;
}

// The direction from the hand's place to another.
std::uint16_t equip_key(int lit, int target, int buttons) {
    const bool lit_slot = lit < kEquipSlots;
    if (lit_slot != (target < kEquipSlots)) return lit_slot ? kKeyRight : kKeyLeft;
    const int n = lit_slot ? kEquipSlots : buttons;
    const int down = (target - lit + n) % n;
    return 2 * down <= n ? kKeyDown : kKeyUp;
}

// The stock's place at a native point: a row shown with an item 0..3, a tab
// kStockTabFirst + t, an arrow with more past it (kStockUp, kStockDown), or
// -1.
int stock_tabs(std::uint32_t ctl) {
    return std::clamp<int>(bus_read_u8(ctl + kStockTabCount), 1, kStockTabsMax);
}
int stock_place_at(std::uint32_t ctl, int x, int y) {
    const int tabs = stock_tabs(ctl);
    const std::uint32_t tab = std::min<std::uint32_t>(bus_read_u8(ctl + kStockTab), tabs - 1);
    const int count = bus_read_u8(ctl + kStockCount), top = bus_read_u8(ctl + kStockTop + tab);
    if (y >= 72 && y < 86 && x >= 64 && x < 64 + 16 * tabs) return kStockTabFirst + (x - 64) / 16;
    if (x < 56 || x >= 240 || y < 88 || y >= 88 + 16 * kStockShown) return -1;
    const int k = (y - 88) / 16;
    if (x >= 228 && k == 0 && y < 100 && top > 0) return kStockUp;
    if (x >= 228 && k == kStockShown - 1 && y >= 140 && top + kStockShown < count) return kStockDown;
    return top + k < count ? k : -1;
}

// A step of the hand under way: the direction held, then the hand waited
// for. True while it is (the keys set). `lit` changes when the hand moves;
// three steps it does not follow drop the choice.
bool equip_step_busy(std::uint16_t* keys, int lit) {
    if (g_nav_polls > 0) {
        --g_nav_polls;
        if (g_nav_polls == 0) g_nav_wait = kNavWait;
        *keys = static_cast<std::uint16_t>(*keys & ~g_nav_key);
        return true;
    }
    if (g_nav_wait <= 0) return false;
    --g_nav_wait;
    if (lit != g_nav_from) {
        g_nav_fails = 0;
        g_nav_wait = 0;
    } else if (g_nav_wait == 0 && ++g_nav_fails >= 3) {
        g_nav_fails = 0;
        g_eq_target = g_eq_tab = g_eq_help_at = -1;
        g_eq_a = g_eq_unpick = false;
        g_eq_scroll = 0;
        if (g_trace) std::printf("mouse: call=%ld equipment hand stuck at %d, choice dropped\n", g_calls, lit);
    }
    return true;
}

std::uint16_t equip_step(std::uint16_t keys, int lit, std::uint16_t key, int hold = kNavHold) {
    g_nav_key = key;
    g_nav_from = lit;
    g_nav_polls = hold - 1;
    if (g_trace) std::printf("mouse: call=%ld equipment, hand at %d, key %04x\n", g_calls, lit, key);
    return static_cast<std::uint16_t>(keys & ~key);
}

// The left button on these screens (asked: "Can you make everything in
// both of those menus (equipment and spells) work on click release? That
// way we can have the click hold for the help info"): a press only holds;
// let go before kLongPress polls without moving, a click; held still that
// long, a long press (its release does nothing); moved past kLongSlack, a
// drag (from its start to its release).
enum class Hold { None, Click, Long, DragStart, DragEnd };
Hold eq_hold(bool pressed, int place) {
    int nx = 0, ny = 0;
    const bool in = pointer_native(&nx, &ny);
    if (pressed) {
        g_hold_polls = in ? 0 : -1;
        g_hold_x = nx;
        g_hold_y = ny;
        g_eq_press_place = place;
        g_eq_hold_drag = g_eq_hold_long = false;
    }
    if (g_hold_polls < 0) return Hold::None;
    if (!g_left.load()) {   // let go
        g_hold_polls = -1;
        if (g_eq_hold_long) return Hold::None;
        return g_eq_hold_drag ? Hold::DragEnd : Hold::Click;
    }
    if (g_eq_hold_long || g_eq_hold_drag) return Hold::None;
    if (!in || std::abs(nx - g_hold_x) > kLongSlack || std::abs(ny - g_hold_y) > kLongSlack) {
        g_eq_hold_drag = true;
        return Hold::DragStart;
    }
    if (++g_hold_polls >= kLongPress) {
        g_eq_hold_long = true;
        return Hold::Long;
    }
    return Hold::None;
}

// The ITEM / EQUIP. lists (see kItemTab): which is up (1 ITEM, 0 EQUIP.),
// -1 when the open list is not one of them.
int item_list_tab() {
    const std::uint32_t b = bus_read_u32(kWorkBlock);
    if (!in_ewram(b) || !in_ewram(b + 0x2100u) || bus_read_u8(b + kListMode) != kListItems) return -1;
    const unsigned tab = bus_read_u8(b + kItemTab);
    return tab <= 1u ? static_cast<int>(tab) : -1;
}
// An item's HELP box up over them.
bool item_help_up() {
    if (item_list_tab() < 0) return false;
    return bus_read_u8(bus_read_u32(kWorkBlock) + kItemState) == kItemHelpUp;
}
std::uint16_t item_press(std::uint16_t keys, std::uint16_t key) {
    g_item_key = key;
    g_item_polls = kNavHold - 1;
    return static_cast<std::uint16_t>(keys & ~key);
}
// The ITEM and EQUIP. lists: a press only holds (as on the equipment
// screen); let go, a click: on the tab, Right (to EQUIP.) or Left (back to
// ITEM); on a row, as in the other lists. Held still, a long press: the
// light to that row, then Select.
std::uint16_t item_list_keys(std::uint16_t keys, const ListView& l, int tab, bool pressed) {
    if (g_item_polls > 0) {
        --g_item_polls;
        return static_cast<std::uint16_t>(keys & ~g_item_key);
    }
    int nx = 0, ny = 0;
    const bool on_tab = pointer_native(&nx, &ny) && nx >= l.x1 - kItemTabW && nx < l.x1 &&
                        ny >= l.y0 - kItemTabH && ny < l.y0;
    const int row = row_under_pointer(l);
    const Hold hold = eq_hold(pressed, on_tab ? -2 : row);
    bool click = false;
    if (hold == Hold::Click || hold == Hold::DragEnd) {
        if (g_eq_press_place == -2 && on_tab) {
            g_list_target = -1;
            g_list_a = false;
            g_item_help = -1;
            if (g_trace) std::printf("mouse: call=%ld item list tab -> %s\n", g_calls, tab ? "EQUIP" : "ITEM");
            return item_press(keys, tab ? kKeyRight : kKeyLeft);
        }
        click = g_eq_press_place == row;
    } else if (hold == Hold::Long && row >= 0 && tab == 1) {
        // (ITEM only: Select on EQUIP. breaks the picture for good, the keys
        // alone too, 0328_item_list Right then Select; not understood yet.)
        g_list_target = row;
        g_list_a = false;
        g_item_help = row;
        if (g_trace) std::printf("mouse: call=%ld item list long press on row %d\n", g_calls, row);
    }
    if (g_item_help >= 0 && g_nav_polls == 0 && g_nav_wait == 0 && l.first + l.lit == g_item_help) {
        g_item_help = -1;
        return item_press(keys, kKeySelect);
    }
    return list_keys(keys, l, click, false);
}

// A box over either screen (+0x61A6: the NAVI and WARNING boxes and a
// button's or a row's HELP 3, a slot's HELP 131): the player's; a click is
// A on it (the next page, the last closes it). True while one is up.
bool equip_box(std::uint32_t ctl, Hold hold) {
    const std::uint8_t help = bus_read_u8(ctl + kStatusHelp);
    if (help == 0u) return false;
    // A key still held (the Select that opened it: the stock holds 4 polls)
    // ends here; left, it pressed again once the box closed and reopened it.
    g_nav_polls = 0;
    g_nav_wait = 0;
    g_eq_target = g_eq_tab = g_eq_second = g_eq_dragged = g_eq_help_at = -1;
    g_eq_a = g_eq_release = g_eq_unpick = false;
    g_eq_scroll = 0;
    g_wheel.store(0);
    if (hold == Hold::Click || hold == Hold::DragEnd) {
        g_a_polls = kClickPolls;
        if (g_trace) std::printf("mouse: call=%ld equipment box %u: A\n", g_calls, help);
    }
    return true;
}

// The slot a pick is under way on (the game's second hand, still, beside
// it at y 96 + 16 s; the moving hand is at 92 + 16 r), or -1.
int equip_picked() {
    for (int k = 0; k < 128; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u || (a2 & 0x3FFu) != kEquipHandTile) continue;
        const int y = a0 & 0xFF;
        if (y >= 96 && y < 96 + 16 * kEquipSlots && (y - 96) % 16 == 0) return (y - 96) / 16;
    }
    return -1;
}

// A click on the slots screen's place `at`: RELEASE is L; a slot or a
// button A once the hand is on it (a second click on a slot whose pick has
// not shown yet, a double click: A again once it shows, the stock).
void equip_click(int at, int picked) {
    if (g_trace) std::printf("mouse: call=%ld equipment click on %d (picked %d)\n", g_calls, at, picked);
    if (at == kEquipRelease) {
        g_eq_release = true;
    } else if (at >= 0 && at < kEquipSlots && picked < 0 && ((g_eq_a && g_eq_target == at) || g_eq_pending == at)) {
        g_eq_second = at;
        g_eq_wait = kHelpWait;
    } else if (at >= 0) {
        g_eq_target = at;
        g_eq_a = true;
        g_eq_second = -1;
    }
}

// The equipment screen (and the spells'): the pointer over a slot or a
// button puts the hand there. A click (at the release) on one is A once the
// hand is on it, as the game has it: on a slot it picks it; on the slot
// picked, the stock (a double click: A again once the pick shows); on
// another, the two swapped. A slot dragged onto another: picked as the drag
// starts, A on the other at the release (swapped); let go anywhere else,
// unpicked (B). A long press on a slot or a button: the hand there, then
// Select (the game's HELP box for it). A click on RELEASE is L (with the
// hand on a slot). The wheel steps the hand in its column.
std::uint16_t equip_keys(std::uint16_t keys, std::uint32_t ctl, bool pressed, int buttons) {
    int nx = 0, ny = 0;
    const int over = pointer_native(&nx, &ny) ? equip_place_at(nx, ny, buttons) : -1;
    const Hold hold = eq_hold(pressed, over);
    if (equip_box(ctl, hold)) return keys;
    const int picked = equip_picked();
    if (g_eq_pending >= 0 && (picked >= 0 || --g_eq_pending_polls <= 0)) g_eq_pending = -1;
    const int at = g_eq_press_place;
    switch (hold) {
    case Hold::Click:
        equip_click(at, picked);
        break;
    case Hold::DragStart:   // a slot taken along: picked now
        if (at >= 0 && at < kEquipSlots && picked < 0) {
            if (g_trace) std::printf("mouse: call=%ld equipment drag from slot %d\n", g_calls, at);
            g_eq_target = at;
            g_eq_a = true;
            g_eq_second = -1;
            g_eq_dragged = at;
        }
        break;
    case Hold::DragEnd:
        if (g_eq_dragged >= 0) {
            if (g_trace) std::printf("mouse: call=%ld equipment let go over %d (dragged %d)\n", g_calls, over, g_eq_dragged);
            if (over >= 0 && over < kEquipSlots && over != g_eq_dragged)
                g_eq_second = over;
            else
                g_eq_unpick = true;
            g_eq_wait = kHelpWait;
            g_eq_dragged = -1;
        } else if (over == at) {   // let go over the place pressed: a click
            equip_click(at, picked);
        }
        break;
    case Hold::Long:
        if (at >= 0 && at < kEquipRelease) {
            if (g_trace) std::printf("mouse: call=%ld equipment long press on %d: its HELP\n", g_calls, at);
            g_eq_help_at = at;
            g_eq_target = at;
            g_eq_a = false;
        }
        break;
    case Hold::None:
        break;
    }
    const unsigned moves = g_moves.load();
    if (moves != g_menu_seen_moves) {
        g_menu_seen_moves = moves;
        // Not while a key is owed somewhere (a drag must not take an A along).
        if (over >= 0 && over < kEquipRelease && !g_eq_a && g_eq_second < 0 && g_eq_help_at < 0 && !g_eq_unpick)
            g_eq_target = over;
    }
    if (g_eq_pause > 0) {
        --g_eq_pause;
        return keys;
    }
    const int lit = bus_read_u16(ctl + kHelpRow);
    if (equip_step_busy(&keys, lit)) return keys;
    if (lit >= kEquipSlots + buttons) return keys;
    if ((g_eq_second >= 0 || g_eq_unpick) && !g_eq_a) {   // A again (or B), once the pick shows
        if (picked >= 0 && g_eq_unpick) {
            g_eq_unpick = false;
            if (g_trace) std::printf("mouse: call=%ld equipment: unpicked (B)\n", g_calls);
            return equip_step(keys, kNoIcon, kKeyB);
        }
        if (picked >= 0) {
            g_eq_target = g_eq_second;
            g_eq_a = true;
            g_eq_second = -1;
        } else if (--g_eq_wait <= 0) {
            if (g_trace) std::printf("mouse: call=%ld equipment: no pick showed\n", g_calls);
            g_eq_second = -1;
            g_eq_unpick = false;
        } else {
            return keys;
        }
    }
    if (g_eq_release) {
        g_eq_release = false;
        if (lit < kEquipSlots) return equip_step(keys, kNoIcon, kKeyL);
    }
    const bool owed = g_eq_a || g_eq_second >= 0 || g_eq_help_at >= 0;
    const int wheel = owed ? 0 : g_wheel.exchange(0);   // + up (taken between steps)
    if (wheel != 0) {   // the wheel takes over from the pointer
        g_eq_target = -1;
        g_wheel.fetch_add(std::clamp(wheel > 0 ? wheel - 1 : wheel + 1, -8, 8));
        return equip_step(keys, lit, wheel > 0 ? kKeyUp : kKeyDown);
    }
    if (g_eq_target >= 0 && g_eq_target != lit) return equip_step(keys, lit, equip_key(lit, g_eq_target, buttons));
    if (g_eq_help_at >= 0 && g_eq_help_at == lit) {
        g_eq_help_at = -1;
        if (g_trace) std::printf("mouse: call=%ld equipment HELP on %d: Select\n", g_calls, lit);
        return equip_step(keys, kNoIcon, kKeySelect);
    }
    if (g_eq_target == lit && g_eq_a) {
        g_a_polls = kClickPolls;
        g_eq_pause = kClickPolls + 1;
        if (lit < kEquipSlots && picked < 0) {   // a pick to come
            g_eq_pending = lit;
            g_eq_pending_polls = kHelpWait;
        }
        if (g_trace) std::printf("mouse: call=%ld equipment A on %d\n", g_calls, lit);
    }
    g_eq_a = false;
    return keys;
}

// A click on the stock's place `at`: a tab turns to it, an arrow pages, a
// row is A once the hand is on it.
void stock_click(int at) {
    if (g_trace) std::printf("mouse: call=%ld stock click on %d\n", g_calls, at);
    if (at >= kStockTabFirst) {
        g_eq_tab = at - kStockTabFirst;
        g_eq_target = -1;
        g_eq_a = false;
    } else if (at == kStockUp || at == kStockDown) {
        g_eq_scroll = at == kStockUp ? -1 : 1;
        g_eq_target = -1;
        g_eq_a = false;
    } else if (at >= 0) {
        g_eq_target = at;
        g_eq_a = true;
    }
}

// The stock: the pointer over a row puts the hand there, a click (at the
// release) on one is A once it is; a click on a tab turns to it (Right or
// Left), on an arrow pages (R or L); a long press on a row: the hand there,
// then Select (its HELP box); the wheel steps the hand (the list scrolls
// past the rows shown).
std::uint16_t stock_keys(std::uint16_t keys, std::uint32_t ctl, bool pressed) {
    int nx = 0, ny = 0;
    const int over = pointer_native(&nx, &ny) ? stock_place_at(ctl, nx, ny) : -1;
    const Hold hold = eq_hold(pressed, over);
    if (equip_box(ctl, hold)) return keys;
    const int at = g_eq_press_place;
    if (hold == Hold::Click || (hold == Hold::DragEnd && over == at)) {
        stock_click(at);
    } else if (hold == Hold::Long && at >= 0 && at < kStockShown) {
        if (g_trace) std::printf("mouse: call=%ld stock long press on row %d: its HELP\n", g_calls, at);
        g_eq_help_at = at;
        g_eq_target = at;
        g_eq_a = false;
    }
    const unsigned moves = g_moves.load();
    if (moves != g_menu_seen_moves) {
        g_menu_seen_moves = moves;
        if (over >= 0 && over < kStockShown && !g_eq_a && g_eq_help_at < 0) g_eq_target = over;
    }
    const int tab = bus_read_u8(ctl + kStockTab), tabs = stock_tabs(ctl);
    if (tab >= tabs) return keys;
    const int hand = bus_read_u8(ctl + kStockHand + tab), top = bus_read_u8(ctl + kStockTop + tab);
    const int count = bus_read_u8(ctl + kStockCount);
    const int lit = tab * 4096 + top * 8 + hand;
    if (equip_step_busy(&keys, lit)) return keys;
    if (hand >= kStockShown) return keys;
    if (g_eq_tab >= 0) {
        if (g_eq_tab != tab)
            return equip_step(keys, lit, (g_eq_tab - tab + tabs) % tabs <= tabs / 2 ? kKeyRight : kKeyLeft, kStockHold);
        g_eq_tab = -1;
    }
    const int wheel = g_eq_help_at >= 0 ? 0 : g_wheel.exchange(0);   // + up (taken between steps)
    if (wheel != 0) {   // the wheel takes over from the pointer; nothing past the ends
        g_eq_target = -1;
        g_eq_a = false;
        g_eq_scroll = 0;
        if ((wheel > 0 && top + hand == 0) || (wheel < 0 && top + hand + 1 >= count)) return keys;
        g_wheel.fetch_add(std::clamp(wheel > 0 ? wheel - 1 : wheel + 1, -8, 8));
        return equip_step(keys, lit, wheel > 0 ? kKeyUp : kKeyDown, kStockHold);
    }
    if (g_eq_scroll != 0) {   // an arrow: a page (R or L)
        const int step = g_eq_scroll;
        g_eq_scroll = 0;
        return equip_step(keys, lit, step < 0 ? kKeyL : kKeyR, kStockHold);
    }
    if (g_eq_target >= 0 && g_eq_target != hand)
        return equip_step(keys, lit, g_eq_target > hand ? kKeyDown : kKeyUp, kStockHold);
    if (g_eq_help_at >= 0 && g_eq_help_at == hand) {
        g_eq_help_at = -1;
        if (g_trace) std::printf("mouse: call=%ld stock HELP on row %d: Select\n", g_calls, hand);
        return equip_step(keys, kNoIcon, kKeySelect, kStockHold);
    }
    if (g_eq_target == hand && g_eq_a) {
        g_a_polls = kClickPolls;
        if (g_trace) std::printf("mouse: call=%ld stock A on row %d (item %d)\n", g_calls, hand, top + hand);
    }
    g_eq_a = false;
    return keys;
}

// The class grid's place at a native point: a class shown, column * 2 +
// row among the columns shown (the gaps between the pictures go to the
// nearer one), an arrow with more past it (kStockUp the left one,
// kStockDown the right one), or -1.
int class_place_at(std::uint32_t ctl, int x, int y) {
    const int count = bus_read_u8(ctl + kStockCount), top = bus_read_u8(ctl + kStockTop);
    const int cols = (count + 1) / 2;
    if (y >= 150 && y < 160) {
        if (x < 10 && top > 0) return kStockUp;
        if (x >= 230 && top + kClassCols < cols) return kStockDown;
    }
    if (x < 12 || x >= 12 + 56 * kClassCols || y < 84 || y >= 160) return -1;
    const int place = (x - 12) / 56 * 2 + (y < 124 ? 0 : 1);
    return top * 2 + place < count ? place : -1;
}

// The class grid at rest: its corners on the hand's picture (17 + 56 c,
// 89 + 40 r, a pixel either way as they bob) and no picture sliding (at x 28
// + 56 c; a scroll slides them 8 a frame). The grid takes no key until then:
// after a step the corners slide over ~9 frames, a scroll ~7 (measured: a
// Down 8 frames after a Right was lost, 10 frames after taken).
bool class_settled(int hand) {
    int cx = -1, cy = 0;
    for (int k = 0; k < 128; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u) continue;
        const unsigned tile = a2 & 0x3FFu;
        const int x = a1 & 0x1FF, y = a0 & 0xFF;
        if (tile == kClassCornerTile) {
            if (cx < 0 || x + y < cx + cy) {
                cx = x;
                cy = y;
            }
        } else if (tile >= 0x200u && tile < 0x280u && (x + 512 - 28) % 512 % 56 != 0) {
            return false;
        }
    }
    return cx >= 0 && std::abs(cx - (17 + 56 * (hand / 2))) <= 2 && std::abs(cy - (89 + 40 * (hand % 2))) <= 2;
}

// The class grid: the pointer over a class puts the hand there, a click (at
// the release) on it is A once it is (the game's CHECK box, whose Yes / No
// the boxes' code takes); a long press, the hand there then Select (its
// HELP box); a click on an arrow or the wheel, a column that way (the hand
// along, as Left and Right take it); a trackpad's sideways swipe (asked: "In
// the class change, swipe left and right should also work"), the view a
// column as an arrow does, the fingers' way: to the left, the columns on the
// left (the books' way round felt inverted to the user here).
std::uint16_t class_keys(std::uint16_t keys, std::uint32_t ctl, bool pressed) {
    int nx = 0, ny = 0;
    const int over = pointer_native(&nx, &ny) ? class_place_at(ctl, nx, ny) : -1;
    const Hold hold = eq_hold(pressed, over);
    if (equip_box(ctl, hold)) return keys;
    const int count = bus_read_u8(ctl + kStockCount), top = bus_read_u8(ctl + kStockTop);
    const int hand = bus_read_u8(ctl + kStockHand);
    const int cols = (count + 1) / 2;
    const int at = g_eq_press_place;
    if (hold == Hold::Click || (hold == Hold::DragEnd && over == at)) {
        if (g_trace) std::printf("mouse: call=%ld class click on %d\n", g_calls, at);
        if (at == kStockUp || at == kStockDown) {
            g_eq_scroll = at == kStockUp ? -1 : 1;
            g_eq_target = -1;
            g_eq_a = false;
        } else if (at >= 0) {
            g_eq_target = top * 2 + at;
            g_eq_a = true;
        }
    } else if (hold == Hold::Long && at >= 0) {
        if (g_trace) std::printf("mouse: call=%ld class long press on %d: its HELP\n", g_calls, top * 2 + at);
        g_eq_help_at = g_eq_target = top * 2 + at;
        g_eq_a = false;
    }
    const unsigned moves = g_moves.load();
    if (moves != g_menu_seen_moves) {
        g_menu_seen_moves = moves;
        if (over >= 0 && !g_eq_a && g_eq_help_at < 0) g_eq_target = top * 2 + over;
    }
    const int lit = top * 2 + hand;   // the class under the hand
    if (g_nav_polls <= 0) {   // still moving, or not long at rest: wait (the wait for the step too)
        g_class_still = class_settled(hand) ? g_class_still + 1 : 0;
        if (g_class_still < kClassStill) {
            if (g_nav_wait > 0 && lit != g_nav_from) {
                g_nav_wait = 0;
                g_nav_fails = 0;
            }
            return keys;
        }
    }
    if (equip_step_busy(&keys, lit)) return keys;
    if (hand >= 2 * kClassCols || lit >= count) return keys;
    int step = 0;   // a column: -1 left, +1 right
    if (g_eq_scroll != 0) {   // an arrow: the column past it (the view scrolls one)
        step = g_eq_scroll;
        g_eq_scroll = 0;
        g_eq_scroll_view = true;
    } else if (const int wheel = g_eq_a || g_eq_help_at >= 0 ? 0 : g_wheel.exchange(0); wheel != 0) {   // + up: left
        step = wheel > 0 ? -1 : 1;
        g_wheel.fetch_add(std::clamp(wheel > 0 ? wheel - 1 : wheel + 1, -8, 8));
    } else if (const int swipe = g_eq_a || g_eq_help_at >= 0 ? 0 : g_swipe.exchange(0); swipe != 0) {
        step = -swipe;   // g_swipe's + (the fingers to the left) is a column to the left here
        g_eq_scroll_view = true;
        if (g_trace) std::printf("mouse: call=%ld class swipe, a column %s\n", g_calls, step > 0 ? "right" : "left");
    }
    if (step != 0) {
        const int col = g_eq_scroll_view ? (step < 0 ? top - 1 : top + kClassCols) : lit / 2 + step;
        g_eq_scroll_view = false;
        g_eq_a = false;
        if (col < 0 || col >= cols) {
            g_eq_target = -1;
            return keys;
        }
        g_eq_target = std::min(col * 2 + lit % 2, count - 1);
    }
    if (g_eq_target >= 0 && g_eq_target != lit) {
        const int tc = g_eq_target / 2, lc = lit / 2;
        const std::uint16_t key = tc != lc ? (tc > lc ? kKeyRight : kKeyLeft) : (g_eq_target > lit ? kKeyDown : kKeyUp);
        return equip_step(keys, lit, key, kClassHold);
    }
    if (g_eq_help_at >= 0 && g_eq_help_at == lit) {
        g_eq_help_at = -1;
        if (g_trace) std::printf("mouse: call=%ld class HELP on %d: Select\n", g_calls, lit);
        return equip_step(keys, kNoIcon, kKeySelect, kStockHold);
    }
    if (g_eq_target == lit && g_eq_a) {
        g_a_polls = kStockHold;
        if (g_trace) std::printf("mouse: call=%ld class A on %d\n", g_calls, lit);
    }
    g_eq_a = false;
    return keys;
}

std::uint16_t arrows_keys(std::uint16_t keys) {
    if (g_nav_polls > 0) {
        --g_nav_polls;
        if (g_nav_polls == 0) g_nav_wait = kArrowWait;
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    if (g_nav_wait > 0) {
        --g_nav_wait;
        if (!g_arrows_now || g_nav_wait > kArrowWait - kArrowGone) return keys;
        g_nav_wait = 0;   // the page is turned
    }
    int step = 0;
    const int wheel = g_wheel.exchange(0);
    if (wheel != 0) {   // + up: back a page
        step = wheel > 0 ? -1 : 1;
        g_wheel.fetch_add(std::clamp(wheel > 0 ? wheel - 1 : wheel + 1, -8, 8));
    } else if (const int page = g_swipe.exchange(0); page != 0) {
        step = page;
    } else if (g_arrow_step != 0) {
        step = g_arrow_step;
    }
    g_arrow_step = 0;
    if (step == 0) return keys;
    g_nav_key = step > 0 ? kKeyRight : kKeyLeft;
    g_nav_polls = kNavHold - 1;
    if (g_trace) std::printf("mouse: call=%ld arrows, page %s\n", g_calls, step > 0 ? "right" : "left");
    return static_cast<std::uint16_t>(keys & ~g_nav_key);
}

// The fields up now (the winning condition), the focused one where the
// game's yellow arrows are; false when none are.
bool fields(Fields* fl) {
    int ax = -1, ay = -1;
    std::uint16_t a[3] = {};
    for (int k = 0; k < 128 && ax < 0; ++k) {
        const std::uint32_t o = 0x07000000u + static_cast<std::uint32_t>(k) * 8u;
        const std::uint16_t a0 = bus_read_u16(o), a1 = bus_read_u16(o + 2), a2 = bus_read_u16(o + 4);
        if ((a0 & 0x0300u) == 0x0200u || (a2 & 0x3FFu) != kSpinArrowTile) continue;
        if ((a0 >> 14) != 0u || (a1 >> 14) != 0u) continue;   // 8x8
        ax = (a1 & 0x1FF) + 4;
        ay = (a0 & 0xFF) + 4;
        a[0] = a0;
        a[1] = a1;
        a[2] = a2;
    }
    if (ax < 0) return false;
    const int hofs = bus_read_u16(0x0400001Cu) & 0x1FF, vofs = bus_read_u16(0x0400001Eu) & 0x1FF;
    for (const FrameTiles* f : {&kDialogFrame, &kWindowFrame, &kMenuFrame}) {
        int box[4];
        if (!frame_round(*f, ax, ay, box)) continue;
        // Its neighbours: the boxes of the same frame on the same rows.
        const int mid = (box[1] + box[3]) / 2;
        const unsigned cnt = bus_read_u16(0x0400000Eu);
        const std::uint32_t map = 0x06000000u + ((cnt >> 8) & 31u) * 0x800u;
        int dx = 0, dy = 0;
        kol::ui_sprite_shift(a[0], a[1], a[2], &dx, &dy);
        fl->n = 0;
        fl->focus = -1;
        for (int c = 0; c < 32 && fl->n < 4; ++c) {
            const unsigned t = bus_read_u16(map + static_cast<std::uint32_t>(((mid & 31) * 32 + c) * 2)) & 0x3FFu;
            if (t != f->left) continue;
            int b[4];
            if (!frame_round(*f, (c + 1) * 8 - hofs, mid * 8 - vofs, b) || b[0] != c || b[1] != box[1] ||
                b[3] != box[3])
                continue;
            if (b[0] == box[0]) fl->focus = fl->n;
            fl->x0[fl->n] = b[0] * 8 - hofs + dx;
            fl->x1[fl->n] = (b[2] + 1) * 8 - hofs + dx;
            ++fl->n;
        }
        if (fl->focus < 0) return false;
        fl->y0 = box[1] * 8 - vofs + dy;
        fl->y1 = (box[3] + 1) * 8 - vofs + dy;
        return true;
    }
    return false;
}

// The field under the pointer, or -1; *arrow -1 over the focused one's arrows
// up, 1 down, 0 elsewhere.
int field_under_pointer(const Fields& fl, int* arrow) {
    *arrow = 0;
    float fx = 0.0f, fy = 0.0f;
    if (!pointer_view(&fx, &fy)) return -1;
    const int fw = gbarecomp::g_present_frame_view[2], fh = gbarecomp::g_present_frame_view[3];
    if (fw < 240 || fh < 160) return -1;
    const int nx = static_cast<int>(std::floor(fx)) - (fw - 240) / 2;
    const int ny = static_cast<int>(std::floor(fy)) - (fh - 160) / 2;
    if (ny < fl.y0 || ny >= fl.y1) return -1;
    for (int i = 0; i < fl.n; ++i) {
        if (nx < fl.x0[i] || nx >= fl.x1[i]) continue;
        if (i == fl.focus && nx >= fl.x1[i] - kSpinEdge) *arrow = ny < (fl.y0 + fl.y1) / 2 ? -1 : 1;
        return i;
    }
    return -1;
}

// While the fields are up: the pointer over a field focuses it (the game's
// Left / Right), a click on the focused one's arrows is Up / Down, the wheel
// is Up / Down, a click anywhere else is A.
std::uint16_t fields_keys(std::uint16_t keys, const Fields& fl, bool pressed) {
    int arrow = 0;
    const int over = field_under_pointer(fl, &arrow);
    const unsigned moves = g_moves.load();
    if (moves != g_menu_seen_moves) {
        g_menu_seen_moves = moves;
        if (over >= 0) g_field_target = over;
    }
    if (pressed) {
        if (over >= 0 && arrow != 0) {
            g_spin_step = arrow;
        } else if (over >= 0 && over != fl.focus) {
            g_field_target = over;
        } else {
            g_a_polls = kClickPolls;
            g_field_target = -1;
        }
        if (g_trace) std::printf("mouse: call=%ld fields click on %d (arrow %d)\n", g_calls, over, arrow);
    }
    if (g_nav_polls > 0) {
        --g_nav_polls;
        if (g_nav_polls == 0) g_nav_wait = kNavWait;
        return static_cast<std::uint16_t>(keys & ~g_nav_key);
    }
    if (g_nav_wait > 0) {
        --g_nav_wait;
        if (g_nav_from < 0) return keys;   // a value changed: no way to see it
        if (fl.focus == g_nav_from) {
            if (g_nav_wait == 0 && ++g_nav_fails >= 3) {
                g_nav_fails = 0;
                g_field_target = -1;
                if (g_trace) std::printf("mouse: fields focus stuck on %d, choice dropped\n", fl.focus);
            }
            return keys;
        }
        g_nav_fails = 0;
        g_nav_wait = 0;
        return keys;
    }
    const int wheel = g_wheel.exchange(0);
    int spin = 0;
    if (wheel != 0) {   // + up
        spin = wheel > 0 ? -1 : 1;
        g_wheel.fetch_add(std::clamp(wheel > 0 ? wheel - 1 : wheel + 1, -8, 8));
    } else if (g_spin_step != 0) {
        spin = g_spin_step;
    }
    g_spin_step = 0;
    if (spin != 0) {
        g_nav_key = spin > 0 ? kKeyDown : kKeyUp;
        g_nav_from = -1;
    } else if (g_field_target >= 0 && g_field_target < fl.n && g_field_target != fl.focus) {
        g_nav_key = g_field_target > fl.focus ? kKeyRight : kKeyLeft;
        g_nav_from = fl.focus;
    } else {
        g_field_target = -1;
        return keys;
    }
    g_nav_polls = kNavHold - 1;
    if (g_trace)
        std::printf("mouse: fields %d, focus on %d, %s\n", fl.n, fl.focus,
                    g_nav_key == kKeyUp ? "up" : g_nav_key == kKeyDown ? "down" : g_nav_key == kKeyRight ? "right" : "left");
    return static_cast<std::uint16_t>(keys & ~g_nav_key);
}


// The roaming task's first word (kol_stick_cursor): the sword under the
// pointer while it moves, or at a click until it rests. True when the sword
// was written.
// Whether place i's box holds the point (x, y).
bool place_box_holds(int i, int x, int y) {
    const std::uint32_t r = kPlaces + static_cast<std::uint32_t>(i) * kPlaceStride;
    const int px = bus_read_u8(r + 0x11u) * 8, py = bus_read_u8(r + 0x12u) * 8;
    return x >= px && x <= px + kPlaceBox && y >= py && y <= py + kPlaceBox;
}

// The place that pulls a sword at (x, y), as the game chooses it, or -1.
int pulling_place(int x, int y) {
    int best = -1, best_d = 0;
    for (int i = 0; i < kPlaceCount; ++i) {
        if (!place_box_holds(i, x, y)) continue;
        const std::uint32_t r = kPlaces + static_cast<std::uint32_t>(i) * kPlaceStride;
        const int d = std::abs(bus_read_u8(r + 0x11u) * 8 + kPlaceMiddle - x) +
                      std::abs(bus_read_u8(r + 0x12u) * 8 + kPlaceMiddle - y);
        if (best < 0 || d < best_d) {
            best = i;
            best_d = d;
        }
    }
    if (best >= 0 && bus_read_u8(kPlaceKnownBytes + static_cast<std::uint32_t>(best)) == 0u) return -1;
    return best;
}

bool on_world_task(std::uint32_t wm) {
    if (!setting_on(Setting::MouseControl) || menu_is_open()) return false;
    // Back from a menu (or a load): the pointer's moves meanwhile were not
    // the sword's.
    const bool back = g_world_live == 0;
    g_world_live = kWorldLive;
    g_world_wm = wm;
    if (back) g_world_warp = true;
    const unsigned moves = g_moves.load();
    const bool moved = !back && moves != g_world_moves;
    g_world_moves = moves;
    const bool pad_keys = (bus_read_u16(kWorldKeysHeld) & 0x00F0u) != 0u;
    if (pad_keys || std::abs(gbarecomp::g_host_pad_left_stick[0]) > 0.25f ||
        std::abs(gbarecomp::g_host_pad_left_stick[1]) > 0.25f)
        g_world_mouse = false;
    else if (moved || g_world_click)
        g_world_mouse = true;
    if (pad_keys) return false;   // the pad moves it
    // Put the sword's tip at (x, y), unless the place pulling the sword
    // has the new point in its box too: then it stays with the place. True
    // when it was moved.
    auto put = [&](int x, int y) {
        x = std::clamp(x + kSwordTip, 8, 232);
        y = std::clamp(y + kSwordTip, 8, 152);
        const int sx = bus_read_u8(wm + kSwordX), sy = bus_read_u8(wm + kSwordY);
        const int held = pulling_place(sx, sy);
        g_world_still = 0;
        if (held >= 0 && place_box_holds(held, x, y)) {
            g_world_lx = sx;
            g_world_ly = sy;
            if (g_trace) std::printf("mouse: call=%ld world (%d,%d) in place %d's box: kept\n", g_calls, x, y, held);
            return false;
        }
        if (g_trace) std::printf("mouse: call=%ld world sword to (%d,%d)\n", g_calls, x, y);
        bus_write_u8(wm + kSwordX, static_cast<std::uint8_t>(x));
        bus_write_u8(wm + kSwordY, static_cast<std::uint8_t>(y));
        g_world_lx = x;
        g_world_ly = y;
        return true;
    };
    if (g_world_click) {
        if (!g_world_placed) {
            g_world_placed = true;
            const bool moved_it = put(g_world_cx, g_world_cy);
            if (g_trace)
                std::printf("mouse: call=%ld world click at (%d,%d)%s\n", g_calls, g_world_cx, g_world_cy,
                            moved_it ? "" : ", the sword kept by its place");
            return moved_it;
        }
        // The game's pull onto a town: A once the sword stays put.
        const int sx = bus_read_u8(wm + kSwordX), sy = bus_read_u8(wm + kSwordY);
        if (sx == g_world_lx && sy == g_world_ly) {
            if (++g_world_still >= 2) {
                g_world_click = false;
                g_world_a = true;
                if (g_trace) std::printf("mouse: call=%ld world A at (%d,%d)\n", g_calls, sx, sy);
            }
        } else {
            g_world_still = 0;
        }
        g_world_lx = sx;
        g_world_ly = sy;
        return false;
    }
    int nx = 0, ny = 0;
    if (!moved || !pointer_native(&nx, &ny) || nx < 0 || nx >= 240 || ny < 0 || ny >= 160) return false;
    return put(nx, ny);
}

// ---------------------------------------------------------------------------
// The pointer: the world map's sword (asked 2026-12-08: "outside of battle and
// of the world map, the cursor is the world map sword"; then the world map,
// whose own sword is hidden while the mouse moves it; then "Even in battle,
// show the cursor": everywhere, with mouse control on, the game's hand
// following it on the battle map as before). The pointer is the sword, at the game's pixel size, held by its tip as the world
// map's is (kSwordTip: the art's pixel (1, 1)), and turning as the game turns
// it.
// - Its picture is the cartridge's: the world map's sprite archive
//   0x086DE118, entries 82-90 (two tiles each, loaded from tile 0x1C6 on), so
//   the sword's four frames, tiles 0x1C7-0x1D6, are bytes 32..544 of them;
//   OBJ palette 0 at 0x0861E288. The Japanese ROM has the same bytes. Not
//   readable (a mod moved it): the arrow everywhere.
// - The turn (measured on DO_overworld, OAM 0 each frame): frames 0-3 shown
//   13, 7, 13, 7 frames of the game's 40 (tilted, turning, edge on, turning
//   back), so 2/6, 1/6, 2/6, 1/6 of 2/3 s.
// - Under a shader preset the sword is drawn into the picture the preset runs
//   on (gbarecomp g_present_pointer_provider), so the CRT's mask and curve
//   fall on it as on the game; the system's pointer is hidden over the
//   picture. Off the picture, over our options menu (drawn after the preset)
//   and with no preset, the cursor.
// SDL cursors are the main thread's: this runs in the key filter, which the
// window's event pump calls there (and the window presents there too).
constexpr std::uint32_t kSwordArchive = usa(0x086DE118u);
constexpr std::uint32_t kSwordPalette = usa(0x0861E288u);
constexpr int kSwordFirstEntry = 82, kSwordEntries = 9, kSwordSkip = 32;   // bytes before tile 0x1C7
constexpr int kSwordFrames = 4;
constexpr int kSwordTipPixel = 8 - kSwordTip;   // the tip in the 16x16 sprite: (1, 1)
constexpr std::uint32_t kSwordTurnMs = 667;                                  // 40 frames
constexpr std::uint32_t kSwordFrameEnd[kSwordFrames] = {222, 333, 556, 667};  // ms into the turn
constexpr int kPointerMaxScale = 8;
SDL_Cursor* g_sword_cursors[kSwordFrames] = {};
int g_sword_scale = 0;                       // the scale they were made at (0: none)
bool g_sword_unreadable = false;
int g_pointer_shown = 0;                     // 0 the system's, 1 the sword
bool g_pointer_hidden = false;               // SDL_ShowCursor off (the sword drawn in the picture)
int g_pointer_frame = -1;                    // the sword's frame set
std::atomic<bool> g_pointer_in_picture{false};      // the sword drawn in the picture (a shader preset)
std::atomic<std::uint64_t> g_preset_present_at{0};  // the last present through a preset, + 1 (0: none yet)

// The sword's four frames as 16x16 colour indices, from the ROM; false if not there.
bool sword_art(std::uint8_t pix[kSwordFrames][16][16], std::uint32_t pal[16]) {
    std::uint32_t size = 0;
    const std::uint8_t* rom = unit_data_rom(&size);
    if (!rom) return false;
    std::vector<std::uint8_t> tiles;
    for (int i = 0; i < kSwordEntries; ++i) {
        std::vector<std::uint8_t> e;
        if (!a7_entry(rom, size, kSwordArchive, kSwordFirstEntry + i, &e) || e.size() != 64u) return false;
        tiles.insert(tiles.end(), e.begin(), e.end());
    }
    if (tiles.size() < static_cast<std::size_t>(kSwordSkip + kSwordFrames * 4 * 32)) return false;
    const std::uint32_t po = kSwordPalette - 0x08000000u;
    if (po + 32u > size) return false;
    for (int i = 0; i < 16; ++i) {
        const std::uint16_t c = static_cast<std::uint16_t>(rom[po + 2u * i] | (rom[po + 2u * i + 1u] << 8));
        const std::uint32_t r = (c & 0x1Fu) << 3, g = ((c >> 5) & 0x1Fu) << 3, b = ((c >> 10) & 0x1Fu) << 3;
        pal[i] = 0xFF000000u | ((r | (r >> 5)) << 16) | ((g | (g >> 5)) << 8) | (b | (b >> 5));
    }
    for (int f = 0; f < kSwordFrames; ++f)
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < 16; ++x) {
                const int t = f * 4 + (y / 8) * 2 + x / 8;   // 16x16 in 1D: TL TR BL BR
                const std::uint8_t b = tiles[kSwordSkip + t * 32 + (y % 8) * 4 + (x % 8) / 2];
                pix[f][y][x] = (x & 1) ? (b >> 4) : (b & 0x0Fu);
            }
    // The tip where the world map's pointer holds it.
    return pix[0][kSwordTipPixel][kSwordTipPixel] != 0u;
}

// The game's pixel in the window's units (points on a Mac, as cursors are
// made), rounded; 0 while nothing is presented.
int pointer_scale() {
    const int* r = gbarecomp::g_present_picture_rect;   // output pixels
    const int fw = gbarecomp::g_present_frame_view[2];
    if (r[2] <= 0 || fw <= 0) return 0;
    float points_per_out = 1.0f;
    SDL_Window* w = SDL_GetWindowFromID(g_window_id.load());
    if (!w) w = SDL_GetKeyboardFocus();
    if (w) {
        int ww = 0, wh = 0, ow = 0, oh = 0;
        SDL_GetWindowSize(w, &ww, &wh);
        SDL_Renderer* rd = SDL_GetRenderer(w);
        if (rd && ww > 0 && SDL_GetRendererOutputSize(rd, &ow, &oh) == 0 && ow > 0)
            points_per_out = static_cast<float>(ww) / static_cast<float>(ow);
    }
    const float s = static_cast<float>(r[2]) / static_cast<float>(fw) * points_per_out;
    return std::clamp(static_cast<int>(std::lround(s)), 1, kPointerMaxScale);
}

void free_sword_cursors() {
    for (SDL_Cursor*& c : g_sword_cursors) {
        if (c) SDL_FreeCursor(c);
        c = nullptr;
    }
    g_sword_scale = 0;
}

std::uint8_t g_sword_pix[kSwordFrames][16][16];
std::uint32_t g_sword_pal[16];
std::uint32_t g_sword_argb[kSwordFrames][16 * 16];   // the frames as pixels (0: see-through)

// The art, read once; false if it is not there.
bool sword_loaded() {
    static bool read = false;
    if (!read) {
        read = true;
        g_sword_unreadable = !sword_art(g_sword_pix, g_sword_pal);
        if (g_sword_unreadable) std::fprintf(stderr, "mouse: the sword's art is not where it is read: the system pointer stays\n");
        else
            for (int f = 0; f < kSwordFrames; ++f)
                for (int i = 0; i < 16 * 16; ++i) {
                    const std::uint8_t c = g_sword_pix[f][i / 16][i % 16];
                    g_sword_argb[f][i] = c ? g_sword_pal[c] : 0u;
                }
    }
    return !g_sword_unreadable;
}

// The sword's frame for the time: the game's turn.
int sword_frame_now() {
    const std::uint32_t t = SDL_GetTicks() % kSwordTurnMs;
    int f = 0;
    while (f < kSwordFrames - 1 && t >= kSwordFrameEnd[f]) ++f;
    return f;
}

// The four cursors at `scale`; false if the art or a cursor could not be made.
bool make_sword_cursors(int scale) {
    if (!sword_loaded()) return false;
    const auto& pix = g_sword_pix;
    const auto& pal = g_sword_pal;
    SDL_Cursor* made[kSwordFrames] = {};
    const int n = 16 * scale;
    for (int f = 0; f < kSwordFrames; ++f) {
        SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, n, n, 32, SDL_PIXELFORMAT_ARGB8888);
        if (!s) break;
        for (int y = 0; y < n; ++y) {
            auto* row = reinterpret_cast<std::uint32_t*>(static_cast<std::uint8_t*>(s->pixels) + y * s->pitch);
            for (int x = 0; x < n; ++x) {
                const std::uint8_t i = pix[f][y / scale][x / scale];
                row[x] = i ? pal[i] : 0u;
            }
        }
        if (const char* dump = std::getenv("KOL_MOUSE_POINTER_DUMP")) {   // tests: frame f's picture
            char path[512];
            std::snprintf(path, sizeof path, "%s%d.bmp", dump, f);
            SDL_SaveBMP(s, path);
        }
        const int hot = kSwordTipPixel * scale;
        made[f] = SDL_CreateColorCursor(s, hot, hot);
        SDL_FreeSurface(s);
        if (!made[f]) break;
    }
    if (!made[kSwordFrames - 1]) {
        for (SDL_Cursor* c : made)
            if (c) SDL_FreeCursor(c);
        if (g_trace) std::printf("mouse: pointer: no cursor (%s)\n", SDL_GetError());
        return false;
    }
    std::copy_n(made, kSwordFrames, g_sword_cursors);
    g_sword_scale = scale;
    return true;
}

void warp_to_world_sword();

// Once a poll: the pointer the screen wants, the sword's frame for the time.
void pointer_tick() {
    const bool on = setting_on(Setting::MouseControl);
    int shown = on ? 1 : 0;   // the sword everywhere (the battle map too, asked 2026-12-08)
    if (shown == 1) {
        const int scale = pointer_scale();
        if (scale <= 0) return;
        if (scale != g_sword_scale) {
            SDL_Cursor* was[kSwordFrames];
            std::copy_n(g_sword_cursors, kSwordFrames, was);
            const int had = g_sword_scale;
            std::fill_n(g_sword_cursors, kSwordFrames, nullptr);
            if (!make_sword_cursors(scale)) {
                std::copy_n(was, kSwordFrames, g_sword_cursors);
                g_sword_scale = had;
                if (!had) shown = 0;
            } else {
                if (g_pointer_shown == 1) SDL_SetCursor(g_sword_cursors[std::max(g_pointer_frame, 0)]);
                for (SDL_Cursor* c : was)
                    if (c) SDL_FreeCursor(c);
                g_pointer_frame = -1;
            }
        }
    }
    if (shown == 1) {
        const int f = sword_frame_now();
        if (f != g_pointer_frame || g_pointer_shown != 1) {
            SDL_SetCursor(g_sword_cursors[f]);
            g_pointer_frame = f;
        }
    } else if (g_pointer_shown == 1) {
        SDL_SetCursor(SDL_GetDefaultCursor());
        g_pointer_frame = -1;
    }
    if (g_trace && shown != g_pointer_shown)
        std::printf("mouse: pointer %s (scale %d)\n", shown ? "the sword" : "the system's", g_sword_scale);
    g_pointer_shown = shown;
    // Under a shader preset the sword is drawn into the picture instead
    // (pointer_provider; asked: "the cursor should be affected by the
    // shader"), and the system's pointer is hidden over the picture. Off the
    // picture, over our options menu (drawn after the preset) and with no
    // preset, the cursor above.
    float fx = 0.0f, fy = 0.0f;
    const bool over = pointer_view(&fx, &fy);
    const std::uint64_t at = g_preset_present_at.load();
    const bool preset = at != 0u && gbarecomp::g_runtime_presented_frame < at + 3u;
    const bool idle = g_pointer_idle.load();
    const bool in_picture = shown == 1 && preset && !menu_is_open() && over && sword_loaded() && !idle;
    if (in_picture != g_pointer_in_picture.load()) {
        g_pointer_in_picture.store(in_picture);
        if (g_trace) std::printf("mouse: pointer %s\n", in_picture ? "in the picture (a shader preset)" : "a cursor again");
    }
    const bool hide = in_picture || idle;
    if (hide != g_pointer_hidden) {
        SDL_ShowCursor(hide ? SDL_DISABLE : SDL_ENABLE);
        g_pointer_hidden = hide;
    }
    if (g_pointer_back_warp.exchange(false)) g_world_warp = true;
    if (g_world_warp) {
        g_world_warp = false;
        warp_to_world_sword();
    }
    // The world map's own sword: hidden while the mouse moves it and the
    // pointer (the sword) is over the picture.
    const bool hide_sword = shown == 1 && g_world_mouse && over && world_map_scene() && !idle;
    if (g_trace && hide_sword != g_world_sword_hide)
        std::printf("mouse: call=%ld the world map's sword %s\n", g_calls, hide_sword ? "hidden" : "shown");
    g_world_sword_hide = hide_sword;
}

// The pointer to the game's sword (g_world_warp), only while the pointer is
// in the window and the window has the keyboard: never pulled in from
// another application. Its tip on the sword's tip, a native pixel's middle,
// so the pointer's next move puts the sword where it is.
void warp_to_world_sword() {
    if (g_trace) std::printf("mouse: call=%ld back on the world map%s\n", g_calls, g_inside.load() ? "" : " (the pointer is not in the window)");
    if (!setting_on(Setting::MouseControl) || menu_is_open() || !g_inside.load() || g_world_wm == 0u) return;
    SDL_Window* w = SDL_GetWindowFromID(g_window_id.load());
    for (Uint32 id = 1; !w && !g_test.empty() && id < 16; ++id) w = SDL_GetWindowFromID(id);   // (tests' events name none)
    if (!w || (!(SDL_GetWindowFlags(w) & SDL_WINDOW_INPUT_FOCUS) && g_test.empty())) {   // (tests: no focus headless)
        if (g_trace) std::printf("mouse: call=%ld   (the window does not have the keyboard: the pointer stays)\n", g_calls);
        return;
    }
    const int* r = gbarecomp::g_present_picture_rect;   // output pixels
    const int fw = gbarecomp::g_present_frame_view[2], fh = gbarecomp::g_present_frame_view[3];
    if (fw < 240 || fh < 160 || r[2] <= 0 || r[3] <= 0) return;
    const int tx = bus_read_u8(g_world_wm + kSwordX) - kSwordTip, ty = bus_read_u8(g_world_wm + kSwordY) - kSwordTip;
    const float ox = static_cast<float>(r[0]) + (static_cast<float>(tx + (fw - 240) / 2) + 0.5f) * r[2] / fw;
    const float oy = static_cast<float>(r[1]) + (static_cast<float>(ty + (fh - 160) / 2) + 0.5f) * r[3] / fh;
    int ww = 0, wh = 0, ow = 0, oh = 0;
    SDL_GetWindowSize(w, &ww, &wh);
    SDL_Renderer* rd = SDL_GetRenderer(w);
    if (!rd || SDL_GetRendererOutputSize(rd, &ow, &oh) != 0 || ow <= 0 || oh <= 0) return;
    const int px = static_cast<int>(ox * ww / ow), py = static_cast<int>(oy * wh / oh);
    SDL_WarpMouseInWindow(w, px, py);
    if (g_trace) std::printf("mouse: call=%ld   the pointer to the sword (%d,%d), window point %d,%d\n",
                             g_calls, tx, ty, px, py);
}

// gbarecomp's g_ppu_obj_hidden: the world map's sword (OAM 0 there: 16x16,
// palette 0, one of its four frames' tiles) while the mouse moves it is left
// undrawn, by the native renderer and the widened one alike (the world map is
// often the native one's: the Japanese build's, Original's 240x160).
int world_sword_hidden(int oam_index, std::uint16_t attr0, std::uint16_t attr1, std::uint16_t attr2) {
    if (!g_world_sword_hide || oam_index != 0) return 0;
    if ((attr0 >> 14) != 0u || (attr1 >> 14) != 1u || (attr2 >> 12) != 0u) return 0;
    const unsigned tile = attr2 & 0x3FFu;
    return std::find(std::begin(kWorldSwordTiles), std::end(kWorldSwordTiles), tile) != std::end(kWorldSwordTiles);
}

// gbarecomp's g_present_pointer_provider, at each present through a shader
// preset: the sword with its tip on the pointer's pixel of the view, so the
// preset draws it as it draws the game.
int pointer_provider(gbarecomp::PresentPointer* out) {
    g_preset_present_at.store(gbarecomp::g_runtime_presented_frame + 1u);
    float fx = 0.0f, fy = 0.0f;
    if (!g_pointer_in_picture.load() || !pointer_view(&fx, &fy)) return 0;
    const int f = sword_frame_now();
    out->argb = g_sword_argb[f];
    out->w = out->h = 16;
    out->x = static_cast<int>(std::floor(fx)) - kSwordTipPixel;
    out->y = static_cast<int>(std::floor(fy)) - kSwordTipPixel;
    out->version = static_cast<unsigned>(f) + 1u;
    return 1;
}

std::uint16_t filter(std::uint16_t keys) {
    if (g_prev_filter) keys = g_prev_filter(keys);
    pointer_tick();
    if (!g_test.empty()) {
        // Tests count the cursor task's calls; where it does not run (a list
        // is open), the input polls go on counting.
        static long seen = -1;
        forget_on_state_load();
        if (g_calls == seen) {
            ++g_calls;
            test_tick();
        }
        seen = g_calls;
    }
    const unsigned presses = g_presses.load();
    const bool fresh = presses != g_seen_presses;
    g_seen_presses = presses;
    const unsigned clicks = g_clicks.load();
    const bool clicked = clicks != g_seen_clicks;
    g_seen_clicks = clicks;
    const unsigned rights = g_right_presses.load();
    const bool right = rights != g_seen_right;
    g_seen_right = rights;
    const unsigned middles = g_middle_presses.load();
    const bool middle = middles != g_seen_middle;
    g_seen_middle = middles;
    // Test: KOL_NAME_TYPE_AT="<poll>:<text>" types the text at that poll
    // (\b Backspace, \n Enter).
    if (static const char* t = std::getenv("KOL_NAME_TYPE_AT"); t) {
        static long polls = 0;
        if (++polls == std::atol(t)) {
            for (const char* p = std::strchr(t, ':'); p && *++p;) {
                if (p[0] == '\\' && p[1] == 'b') { type_push(kTypeB); ++p; }
                else if (p[0] == '\\' && p[1] == 'n') { type_push(kTypeEnd); ++p; }
                else if (const int cell = name_char_cell(*p); cell >= 0) type_push(cell);
            }
        }
    }
    if (name_typing(&keys)) {
        nav_forget();
        g_a_polls = 0;
        return keys;
    }
    if (!setting_on(Setting::MouseControl) || menu_is_open()) {
        g_a_polls = g_b_polls = g_r_polls = g_l_polls = 0;
        g_chord_polls = g_chord_rest = g_chord_queued = 0;
        g_a_hold = false;
        g_key_pan_x.store(0);
        g_key_pan_y.store(0);
        nav_forget();
        g_wheel.store(0);
        return keys;
    }
    keys = key_pan(keys);
    page_arrows_tick();
    const bool world = g_world_live > 0;   // the roaming task ran lately
    if (g_world_live > 0) --g_world_live;
    g_list_shown = false;
    MenuRow row;
    ListView list;
    bool plain = false;   // none of the boxes the mouse knows is up
    bool paging = false;  // the paging arrows took the input (a swipe is theirs)
    bool roaming = false; // the world map's sword took it (a right click is R)
    bool on_roster = false; // the army roster took it (a right click is R)
    if (command_menu(&row)) {
        g_nav_gone = 0;
        nav_kind(1);
        keys = menu_keys(keys, row, fresh || clicked);
        g_a_hold = false;
        g_wheel.store(0);
    } else if (std::uint32_t eq_ctl = 0; const std::uint8_t eq = equip_screen(&eq_ctl)) {
        g_nav_gone = 0;
        g_list_shown = true;
        // The slots (28 items, 30 spells) or their stock (29, 31).
        const bool slots = eq == kEquipScreen || eq == kSpellScreen;
        nav_kind(slots ? 14 : eq == kClassScreen ? 16 : 15);
        keys = slots                ? equip_keys(keys, eq_ctl, fresh || clicked, eq == kEquipScreen ? 3 : 2)
               : eq == kClassScreen ? class_keys(keys, eq_ctl, fresh || clicked)
                                    : stock_keys(keys, eq_ctl, fresh || clicked);
        paging = eq == kClassScreen;   // a swipe waits for the grid to come to rest
        g_a_hold = false;
    } else if (ShopList shop; shop_list(&shop)) {
        g_shop_list_gone = 0;
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(18);
        keys = shop_list_keys(keys, shop, fresh || clicked);
        g_a_hold = false;
    } else if (const int st = shop_state();
               g_nav_kind == 18 && (st == 2 || (st == 3 && ++g_shop_list_gone <= kShopListGrace))) {
        // A tab turning (the block's state 2 meanwhile), the list redrawn:
        // no other box's.
        g_list_shown = true;
        g_a_hold = false;
    } else if (shop_yes_no(&list)) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(19);
        keys = list_keys(keys, list, fresh || clicked, false, kStockHold);
        g_a_hold = false;
    } else if (shop_navi_up()) {
        // A NAVI line or the shopkeeper's words: A goes on (a click
        // anywhere). Before the number: the NAVI comes over it, and the
        // number takes no key until it closes.
        g_nav_gone = 0;
        nav_kind(21);
        g_wheel.store(0);
        if (fresh || clicked) g_a_polls = kStockHold;
        g_a_hold = false;
    } else if (NameGrid name; name_grid(&name)) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(23);
        keys = name_keys(keys, name, fresh || clicked);
        g_a_hold = false;
    } else if (shop_number()) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(20);
        keys = shop_number_keys(keys, fresh || clicked);
        g_a_hold = false;
    } else if (ElementPick el; element_picker(&el)) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(22);
        keys = element_keys(keys, el, fresh || clicked);
        g_a_hold = false;
    } else if (item_help_up()) {
        // An item's HELP box (a long press brought it, or Select): a click
        // is A (it closes it).
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(25);
        if (g_item_polls > 0 && g_item_key != kKeySelect) {
            --g_item_polls;
            keys = static_cast<std::uint16_t>(keys & ~g_item_key);
        } else {
            g_item_polls = 0;   // (the Select that opened it: not held over the box)
            if (eq_hold(fresh || clicked, 0) == Hold::Click) keys = item_press(keys, kKeyA);
        }
        g_a_hold = false;
    } else if (battle_list(&list)) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(2);
        if (const int tab = item_list_tab(); tab >= 0)
            keys = item_list_keys(keys, list, tab, fresh || clicked);
        else
            keys = list_keys(keys, list, fresh || clicked, false);
        g_a_hold = false;
    } else if (confirm_box(&list)) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(3);
        // The wheel steps the light; a click anywhere is A on the row lit.
        keys = list_keys(keys, list, fresh || clicked, true);
        g_a_hold = false;
    } else if (dialog_choices(&list)) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(24);
        // A click on a choice takes it; elsewhere nothing (a stray click is
        // not Yes to spending).
        keys = list_keys(keys, list, fresh || clicked, false);
        g_a_hold = false;
    } else if (yes_no_box(&list)) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(9);
        // As a framed box: a click on a choice takes it, elsewhere is A on
        // the one lit.
        keys = list_keys(keys, list, fresh || clicked, true);
        g_a_hold = false;
    } else if (framed_box(&list)) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(5);
        // A click anywhere is A on the row lit, as in the confirmation (and
        // as a click was in these boxes before they took the pointer).
        keys = list_keys(keys, list, fresh || clicked, true);
        g_a_hold = false;
    } else if (window_box(&list)) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(5);
        // A click on a choice is A once the hand is on it; elsewhere nothing
        // (a stray click is not Yes to a class change).
        // Held 4 polls: the class grid's box runs every second frame.
        keys = list_keys(keys, list, fresh || clicked, false, kStockHold);
        g_a_hold = false;
    } else if (Facing face; facing_choice(&face)) {
        g_nav_gone = 0;
        nav_kind(4);
        g_wheel.store(0);
        keys = facing_keys(keys, face, fresh || clicked);
        g_a_hold = false;
    } else if (Roster ro; roster_view(&ro)) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(17);
        keys = roster_keys(keys, ro, fresh || clicked);
        g_a_hold = false;
        on_roster = true;
    } else if (UnitGrid grid; unit_grid(&grid)) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(6);
        keys = grid_keys(keys, grid, fresh || clicked);
        g_a_hold = false;
    } else if (title_menu(&list)) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(7);
        // A click anywhere is A on the row lit (as it was before), once the
        // light is on the row the pointer chose.
        keys = list_keys(keys, list, fresh || clicked, true);
        g_a_hold = false;
    } else if (SaveSlots slots; save_slots(&slots)) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(8);
        keys = slots_keys(keys, slots, fresh || clicked);
        g_a_hold = false;
    } else if (Fields fl; fields(&fl)) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(11);
        keys = fields_keys(keys, fl, fresh || clicked);
        g_a_hold = false;
    } else if (g_arrows.hold > 0) {
        g_nav_gone = 0;
        g_list_shown = true;
        nav_kind(10);
        // A click on an arrow pages; elsewhere it is A, as on any screen.
        if (fresh || clicked) {
            const int a = arrow_under_pointer();
            float fx = 0.0f, fy = 0.0f;
            if (a != 0) {
                g_arrow_step = a;
            } else if (pointer_view(&fx, &fy)) {
                g_a_polls = kClickPolls;
                g_a_hold = fresh;
            }
        }
        keys = arrows_keys(keys);
        paging = true;
    } else if (const std::uint32_t sw = status_window(); sw != 0u) {
        g_nav_gone = 0;
        nav_kind(13);
        keys = status_keys(keys, sw, fresh || clicked);
        paging = true;
    } else if (world) {
        roaming = true;
        g_nav_gone = 0;
        nav_kind(12);
        if (fresh || clicked) {
            int nx = 0, ny = 0;
            if (pointer_native(&nx, &ny) && nx >= 0 && nx < 240 && ny >= 0 && ny < 160) {
                g_world_click = true;
                g_world_placed = false;
                g_world_cx = nx;
                g_world_cy = ny;
            }
        }
        if (g_world_a) {
            g_world_a = false;
            g_a_polls = kClickPolls;
        }
        g_wheel.store(0);
    } else {
        // Gone: forgotten after a few polls (a hand between two places, a
        // frame of the window being redrawn, must not lose the choice).
        if (++g_nav_gone >= kNavGone) nav_forget();
        if (const int wheel = g_wheel.exchange(0); wheel != 0 && bus_read_u8(kMoveTaskState) == kBrowsing &&
                                                    bus_read_u8(kCursor + kMode) == kModeFree)
            g_chord_queued = wheel > 0 ? 1 : -1;   // + up: the unit before
        if (g_chord_queued != 0 && g_chord_polls == 0 && g_chord_rest == 0) {
            g_chord_key = g_chord_queued > 0 ? kKeyB : kKeyA;
            g_chord_polls = kChordPolls;
            g_chord_queued = 0;
            if (g_trace) std::printf("mouse: call=%ld wheel on the map: L + %s\n", g_calls, g_chord_key == kKeyA ? "A" : "B");
        }
        plain = true;
        if (clicked) g_a_polls = kClickPolls;   // let go without a drag: A now
        if (fresh) {
            float fx = 0.0f, fy = 0.0f;
            if (pointer_view(&fx, &fy)) {
                g_a_polls = kClickPolls;
                g_a_hold = true;
            }
        }
    }
    if (!paging) g_swipe.store(0);
    if (!g_left.load()) g_a_hold = false;
    if (g_a_hold || g_a_polls > 0) keys = static_cast<std::uint16_t>(keys & ~1u);
    if (g_a_polls > 0) --g_a_polls;
    // The right button: B, anywhere (backs out of a menu, as the pad's B);
    // R on an empty cell while browsing the map.
    if (right) {
        if (on_roster)
            g_r_polls = kStockHold;   // the roster misses a key held one frame
        else if (roaming || (plain && right_click_is_r()))
            g_r_polls = kClickPolls;
        else
            g_b_polls = kClickPolls;
    }
    if (g_b_polls > 0) {
        keys = static_cast<std::uint16_t>(keys & ~2u);
        --g_b_polls;
    }
    if (g_r_polls > 0) {
        keys = static_cast<std::uint16_t>(keys & ~0x100u);
        --g_r_polls;
    }
    // The middle button: the top view on or off in a battle (asked 2026-12-16), as the
    // right stick's click; L anywhere else (the roster's VIEW MODE and back).
    if (middle && (battle_preparation() || !perspective_top_toggle())) g_l_polls = kStockHold;
    if (g_l_polls > 0) {
        keys = static_cast<std::uint16_t>(keys & ~kKeyL);
        --g_l_polls;
    }
    if (g_chord_polls > 0) {
        keys = static_cast<std::uint16_t>(keys & ~kKeyL);
        if (g_chord_polls > 2 && g_chord_polls <= kChordPolls - 2) keys = static_cast<std::uint16_t>(keys & ~g_chord_key);
        if (--g_chord_polls == 0) g_chord_rest = kChordRest;
    } else if (g_chord_rest > 0) {
        --g_chord_rest;
    }
    keys = static_cast<std::uint16_t>(keys & ~g_test_gba);   // a test's pad keys (an input replay would override the mouse's)
    return keys;
}

void parse_test() {
    const char* e = std::getenv("KOL_MOUSE_TEST");
    while (e && *e) {
        TestStep t{};
        long n = 0;
        if (std::sscanf(e, "%ld-%ld:pan,%f,%f", &t.a, &t.b, &t.x, &t.y) == 4) {
            t.kind = TestKind::Pan;
            g_test.push_back(t);
        } else if (std::sscanf(e, "%ld-%ld:look,%f,%f", &t.a, &t.b, &t.x, &t.y) == 4) {
            t.kind = TestKind::Look;
            g_test.push_back(t);
        } else if (std::sscanf(e, "%ld-%ld:pad,%f,%f", &t.a, &t.b, &t.x, &t.y) == 4) {
            t.kind = TestKind::PadScroll;
            g_test.push_back(t);
        } else if (unsigned mask = 0; std::sscanf(e, "%ld-%ld:gba,%x", &t.a, &t.b, &mask) == 3) {
            t.kind = TestKind::Gba;   // GBA pad bits held from poll a to b (A 1, B 2, Right 0x10, ...)
            t.x = static_cast<float>(mask);
            g_test.push_back(t);
        } else if (std::sscanf(e, "%ld-%ld:keys,%f,%f", &t.a, &t.b, &t.x, &t.y) == 4) {
            t.kind = TestKind::Keys;
            g_test.push_back(t);
        } else if (std::sscanf(e, "%ld-%ld:%f,%f", &t.a, &t.b, &t.x, &t.y) == 4) {
            t.kind = TestKind::Pointer;
            g_test.push_back(t);
        } else if (std::sscanf(e, "%ld:down,%f,%f", &t.a, &t.x, &t.y) == 3) {
            t.b = t.a;
            t.kind = TestKind::Down;
            g_test.push_back(t);
        } else if (std::sscanf(e, "%ld:wheel,%f", &t.a, &t.y) == 2) {
            t.b = t.a;
            t.kind = TestKind::Wheel;
            g_test.push_back(t);
        } else if (std::sscanf(e, "%ld:swheel,%f", &t.a, &t.y) == 2) {
            t.b = t.a;
            t.kind = TestKind::SWheel;
            g_test.push_back(t);
        } else if (std::sscanf(e, "%ld:move,%f,%f", &t.a, &t.x, &t.y) == 3) {
            t.b = t.a;
            t.kind = TestKind::Move;
            g_test.push_back(t);
        } else if (std::sscanf(e, "%ld:up,%f,%f", &t.a, &t.x, &t.y) == 3) {
            t.b = t.a;
            t.kind = TestKind::Up;
            g_test.push_back(t);
        } else if (std::sscanf(e, "%ld:rdown,%f,%f", &t.a, &t.x, &t.y) == 3) {
            t.b = t.a;
            t.kind = TestKind::RDown;
            g_test.push_back(t);
        } else if (std::sscanf(e, "%ld:mid,%f,%f", &t.a, &t.x, &t.y) == 3) {
            t.b = t.a;
            t.kind = TestKind::Mid;
            g_test.push_back(t);
        } else if (std::sscanf(e, "%ld:rup,%f,%f", &t.a, &t.x, &t.y) == 3) {
            t.b = t.a;
            t.kind = TestKind::RUp;
            g_test.push_back(t);
        } else if (int at = 0; std::sscanf(e, "%ld:%n", &n, &at) == 1 && at > 0 &&
                               (std::strncmp(e + at, "click", 5) == 0 || std::strncmp(e + at, "right", 5) == 0)) {
            t.a = t.b = n;
            t.kind = e[at] == 'c' ? TestKind::Click : TestKind::Right;
            g_test.push_back(t);
        }
        while (*e && *e != ';') ++e;
        if (*e == ';') ++e;
    }
    const char* tr = std::getenv("KOL_MOUSE_TRACE");
    g_trace = tr && tr[0] && tr[0] != '0';
    const char* nh = std::getenv("KOL_MOUSE_NO_HOLD");
    g_no_hold = nh && nh[0] && nh[0] != '0';
}

}  // namespace

bool mouse_holds_view() {
    if (!g_owns || !setting_on(Setting::MouseControl)) g_view_held = false;
    const std::uint32_t cam = bus_read_u32(kCamPos);
    if (g_pan_settle > 0) --g_pan_settle;
    else if (cam != g_view_cam) g_view_held = false;
    g_view_cam = cam;
    return g_view_held;
}

bool mouse_keys_pan() { return setting_on(Setting::MouseControl) && pan_ok_now(); }

bool mouse_look(float* x, float* y) {
    static float lx = 0.0f, ly = 0.0f;
    int dx = g_look_dx.exchange(0) * 16, dy = g_look_dy.exchange(0) * 16;   // x16
    {   // a trackpad's scrolling, not where a list takes it
        const int sx = g_scroll_dx16.exchange(0), sy = g_scroll_dy16.exchange(0);
        if (!g_list_shown) {
            dx += sx;
            dy += sy;
        }
    }
    const float tx = g_test_look_x, ty = g_test_look_y;
    g_test_look_x = g_test_look_y = 0.0f;
    if (!setting_on(Setting::MouseControl) || menu_is_open()) {
        lx = ly = 0.0f;
        *x = *y = 0.0f;
        return false;
    }
    const int ph = gbarecomp::g_present_picture_rect[3], fh = gbarecomp::g_present_frame_view[3];
    if (ph > 0) {
        lx += static_cast<float>(dx) / (16.0f * static_cast<float>(ph) * kLookDrag);
        ly += static_cast<float>(dy) / (16.0f * static_cast<float>(ph) * kLookDrag);
    }
    if (fh > 0) {   // tests drag in view pixels
        lx += tx / (static_cast<float>(fh) * kLookDrag);
        ly += ty / (static_cast<float>(fh) * kLookDrag);
    }
    lx = std::clamp(lx, -1.0f, 1.0f);
    ly = std::clamp(ly, -1.0f, 1.0f);
    const std::uint32_t at = g_precise_at.load();
    const bool pad = g_pad_seen.load() ? g_pad_fingers.load() >= 2
                                       : at != 0u && SDL_GetTicks() + 1u - at < kPreciseHold;
    const bool held = g_right_drag.load() || g_test_drag || pad;
    bool choosing = false;
    if (!held && (lx != 0.0f || ly != 0.0f) && bus_read_u8(kCursorOut) == 1u) {
        const std::uint8_t st = bus_read_u8(kMoveTaskState);
        for (const std::uint8_t c : kTileChoices) choosing = choosing || st == c;
    }
    if (!held && !choosing) lx = ly = 0.0f;
    if (g_trace) {
        static int seen = -1;
        const int now = held ? 1 : choosing ? 2 : lx != 0.0f || ly != 0.0f ? 3 : 0;
        static float px = 0.0f, py = 0.0f;
        if (now != seen || (held && (std::abs(lx - px) > 0.1f || std::abs(ly - py) > 0.1f))) {
            std::printf("mouse: call=%ld look %.2f,%.2f %s\n", g_calls, lx, ly,
                        now == 1 ? "held" : now == 2 ? "kept (a tile is chosen)" : "at rest");
            seen = now;
            px = lx;
            py = ly;
        }
    }
    *x = lx;
    *y = ly;
    return lx != 0.0f || ly != 0.0f;
}

bool name_typing_up() { return g_type_up.load(); }

void name_type_text(const char* utf8) {
    for (const char* p = utf8; *p; ++p) {
        if (static_cast<unsigned char>(*p) >= 0x80) continue;   // no such character in the grid
        const int cell = name_char_cell(*p);
        if (cell >= 0) type_push(cell);
    }
}

void name_type_key(NameKey k) {
    switch (k) {
        case NameKey::Backspace: type_push(kTypeB); break;
        case NameKey::Enter: type_push(kTypeEnd); break;
        case NameKey::Up: type_push(kTypeUp); break;
        case NameKey::Down: type_push(kTypeDown); break;
        case NameKey::Left: type_push(kTypeLeft); break;
        case NameKey::Right: type_push(kTypeRight); break;
    }
}

void name_typing_keyboard(bool (*live)()) { g_type_keyboard_live = live; }

void mouse_install() {
    static bool done = false;
    if (done) return;
    done = true;
    parse_test();
    SDL_AddEventWatch(&on_event, nullptr);
    g_prev_filter = gbarecomp::g_host_keyinput_filter;
    gbarecomp::g_host_keyinput_filter = &filter;
    gbarecomp::g_present_pointer_provider = &pointer_provider;
    g_ppu_obj_hidden = &world_sword_hidden;
    g_cursor_task_first = &on_task;
    g_world_task_first = &on_world_task;
    if (!gba_mod_register_function_entry_plugin(kGlideId, kGlideStart, 1, &on_glide) ||
        !gba_mod_set_function_hook_enabled(kGlideId, 1))
        std::fprintf(stderr, "mouse: camera hold hook NOT installed\n");
    for (int i = 0; i < 2; ++i) {
        const NameScreen& n = kNameScreens[i];
        if (n.handler == 0u) continue;
        if (!gba_mod_register_function_entry_plugin(n.handler_id, n.handler, 1, i ? &on_hire_handler : &on_name_handler) ||
            !gba_mod_set_function_hook_enabled(n.handler_id, 1) ||
            !gba_mod_register_function_entry_plugin(n.redraw_id, n.redraw, 1, &on_name_redraw) ||
            !gba_mod_set_function_hook_enabled(n.redraw_id, 1))
            std::fprintf(stderr, "mouse: name typing hooks NOT installed (%s)\n", i ? "Hire" : "New Game");
    }
}

}  // namespace kol
