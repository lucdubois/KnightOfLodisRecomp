On a computer you can now play with the mouse, and type names on the keyboard. Three more maps are lit in the dark, and there are fixes for a crash on Windows and a freeze in VS Mode. As always, the game is not included: you need your own ROM of *Tactics Ogre: The Knight of Lodis (USA)* or *Tactics Ogre Gaiden: The Knight of Lodis (Japan)*.

## Downloads

| You play on | Download |
|---|---|
| Android | `KnightOfLodisRecomp.apk` |
| Linux, Steam Deck | `KnightOfLodisRecomp-1.4.0-x86_64.AppImage` |
| macOS (Apple Silicon, macOS 15 or newer) | `KnightOfLodisRecomp-1.4.0-macos-arm64.zip` |
| Windows (64-bit, Windows 10 or newer) | `KnightOfLodisRecomp-1.4.0-windows-x64.zip` |

**On Android, install this APK over the one you have. Do not uninstall first:** uninstalling deletes your save and save states. Your save, save states, ROM and settings are kept.

On a computer, replace the old AppImage, app or folder with the new one. Your save, save states and settings are in their own folder and are kept.

## What's new

### Play with the mouse (Windows, macOS, Linux)

**Options > Enhancements > Controls > Mouse Control**, on by default.

- **The battle map:** the cursor follows the pointer, and a left click is A. A right click is B, or R on an empty cell. The camera stays still while you point. To pan the map, click and hold, then drag: the map follows the pointer. To tilt the 3D view, drag with the right button or with two fingers on a trackpad.
- **Menus and lists:** click to choose, right click to go back. This covers the battle's menus, the ARMS, TALENT and ITEM lists, the confirmation boxes, the army roster and grid, unit status pages, equipment, spells, class change, the shop (Buy, Sell, Hire), the title menu, the save slots and our own options menu.
- **HELP:** a long press on an item, spell or slot shows its HELP.
- **The world map:** the game's sword is the pointer: point at a place and click, as you would press A.
- **The wheel:** in lists it scrolls. On the battle map, with no unit picked, it moves to the next or previous unit.
- **The pointer disappears** while you play with a controller or the arrow keys, and comes back when you move the mouse.

### Type names on the keyboard (computers, USA game)

On the name screen (the hero's name in a new game, and a new member's name in the shop's Hire):
- type a letter, number or symbol and it goes straight into the name;
- Backspace erases;
- Enter finishes the name;
- the arrow keys still move the hand.

Escape still opens the options menu.

The Japanese game keeps the mouse and the game's buttons on that screen.

### The keyboard and a controller together

On Windows, macOS and Linux desktops, the keyboard now works while a controller is connected. Before, plugging in a controller turned the keyboard's game keys off. On the Steam Deck nothing changes.

### Options > Enhancements > Controls

A new page with Swap Face Buttons, Analog Cursor, Mouse Control (computers only) and Rumble. They used to be in Gameplay.

### Three more maps lit in the dark

Three maps from Quest mode are now correctly lit. Each of these is now lit by its own fire and a hanging light, with light coming in at the doors.

## Fixes

- **A crash on Windows** during a battle, when a unit used a talent, reported by a player on 1.3. Fixed.
- **A freeze in VS Mode:** loading a save state during a match against the computer froze the game for good. During any VS or Exchange session, save states (saving and loading) and Rewind are now turned off, and the game shows a notice if you try.
- **The move range after loading a state:** with **Clear Move Range** on, a state saved with the move range open showed the range opaque until it was cancelled once. It is see-through at once now.
- **The last enemies in the army grid:** during a battle the grid would not reach the last enemy units. They can be reached now.
- **All of the game's code compiled:** the last bits that ran through a slower fallback, the save routines among them, are now compiled like the rest.

## The view size

If your view was at its largest size (480x270, or 432x270 on the Steam Deck), 1.4.0 moves it back once to the Enhanced size: 384x216, or 320x200 on the Deck. The maps were not made for the largest size. If you want it back, choose it again in **Options > Enhancements > Graphics > View Size**. The game keeps it from then on. This is to make sure players see the warning about it.

## Known limits

- Mouse control is new. A few screens may still ignore the mouse. Please tell us where.
- Mouse control is not on Android.

Everything in the 1.3 and 1.3.1 notes still applies. Saves and save states from 1.0 to 1.3.1 work in 1.4.0.
