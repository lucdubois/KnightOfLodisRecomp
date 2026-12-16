You can now look at a battle from straight above. Three fan translations also play: Chinese for the Japanese game, Vietnamese and Brazilian Portuguese for the USA game. As always, the game is not included: you need your own ROM of *Tactics Ogre: The Knight of Lodis (USA)* or *Tactics Ogre Gaiden: The Knight of Lodis (Japan)*. The translations are not included either: get each patch from its translators (see Credits below).

## Downloads

| You play on | Download |
|---|---|
| Android | `KnightOfLodisRecomp.apk` |
| Linux, Steam Deck | `KnightOfLodisRecomp-1.5.0-x86_64.AppImage` |
| macOS (Apple Silicon, macOS 15 or newer) | `KnightOfLodisRecomp-1.5.0-macos-arm64.zip` |
| Windows (64-bit, Windows 10 or newer) | `KnightOfLodisRecomp-1.5.0-windows-x64.zip` |

**On Android, install this APK over the one you have. Do not uninstall first:** uninstalling deletes your save and save states. Your save, save states, ROM and settings are kept.

On a computer, replace the old AppImage, app or folder with the new one. Your save, save states and settings are in their own folder and are kept.

## What's new

### Battles from above

In a battle, the camera can now tilt up until it looks straight down on the map. Cells hidden behind walls and houses come into view, and you can move, pick targets and use the menus as usual. It is especially useful for mouse mode where some tiles were hard to reach.

| You play with | To switch the view |
|---|---|
| A controller | Click the right stick (R3) |
| A keyboard | T |
| A mouse | Click the wheel |

It is also in **Options > Enhancements > Graphics > Top View**. It needs Perspective.

- The game never drew the ground behind a step or the far side of a roof, so we fill those places with matching art from around them. Some will look approximate, dormer windows most of all.
- Depth of Field is off while you look from above, and rain does not show.

It has not yet been tested on every map. If you find some glitches caused by this, please let us know with a screenshot.

### The options menu has a new button

The right stick's click used to open our options menu. It now switches the view, so:

- **Android:** press BACK.
- **Steam Deck and computers:** click the left stick (L3), or press Esc. L3 + R still saves a state and L3 + L still loads one.
- **The game's own OPTION command** now opens the whole menu, not only the game's options.

### If the mouse does not work somewhere

On a computer, some scenes may still ignore the mouse. You can carry on with the normal keyboard controls: the arrows move, X confirms (A), Z goes back (B), Return is Start and Right Shift is Select.

On the battle map, the arrows pan the map while Mouse Control is on. To move the cursor with them, press Esc and turn off **Options > Enhancements > Controls > Mouse Control**. You can turn it back on at any time.

If you find a scene like this, please tell us which one.

### Three translations that change the game's code

Most mods only change the game's data, and those have always worked. These three also change some of the game's code, which we run compiled, so they could not play before. This release carries that code for the patch versions named below. A later version of a patch would need a later release.

To play one, pick the patch in **Options > Enhancements > Mod** (on a computer, the setup screen's Mod box does the same), then restart when asked. The game applies the patch when it starts; your ROM file is never changed.

**A patched game has its own save file and its own save states**, kept beside the unpatched game's. On its first start CONTINUE is grey: start a new game, or play from a save state you make in it. Your usual save is not touched, and removing the mod brings it back as it was.

#### Chinese (Japanese game)

The patch is `Tactics Ogre Gaiden - The Knight of Lodis (chs_Ver1.1).bps`, a translation into Simplified Chinese made for the Japanese ROM. Choose the Japanese game first.

- The game's text, menus, help and names are in Chinese, and so are our own help cards and the second screen's sheet.
- The patched game starts with the translators' title card: press A to go on.
- Our own menu rows stay in English, as in the Japanese game.

#### Vietnamese (USA game)

The patch is `Tactics Ogre The Knight of Lodis - Vietnamese.ips`, made for the USA ROM.

- The game's text is in Vietnamese, with its accents.
- Our own menu rows stay in English.

#### Brazilian Portuguese (USA game)

The patch is `totkol_pt-br_2024_denim_e_ajkmetiuk.ips` (the 2024 version), made for the USA ROM.

- The game's text, names and help are in Portuguese. The second screen's sheet and help cards now read the translation's own item and class names and its own descriptions, so they match what the game shows.
- **After NOVO JOGO the screen stays black for about 35 seconds.** This is the patch's own intro, which waits on the screen in a way our runtime does not show. Wait it out: the game goes on by itself.
- Our own menu rows stay in English.

## Better

- **Lifted Walls:** when the camera moves, the space behind a house or a pier shows the ground the game drew there, instead of a stretched wall.
- **Speed:** maps with many roofs need less work.
- **Smoother on fast Android screens** (above 100 Hz): pictures are shown at even intervals.

## Fixes

- **A finished unit's END plate** no longer shows in the reflections in ice, water and puddles.
- **The move range on one map** is see-through like everywhere else.
- **The facing arrows over the acting unit's head** now stay with the unit when the camera tilts, instead of drifting off.
- **The cursor's square** stays on its cell at the bottom of a tall view when the camera tilts.

## Credits

The translations are the work of their translators. Thanks to them, and please get the patches from them:

- **Brazilian Portuguese:** denim ([romhacking.net](https://www.romhacking.net/community/2943/)) and ajkmetiuk
- **Vietnamese:** NáNì ([romhacking.net](https://www.romhacking.net/community/4553/))
- **Italian:** Locke ([romhacking.net](https://www.romhacking.net/community/4547/)). This one changes only the game's data, so it plays in this version and earlier ones without any compiled code.
- **Chinese:** the translators credited on the patch's title card.

Everything in the 1.3, 1.3.1 and 1.4.0 notes still applies. Saves and save states from 1.0 to 1.4.0 work in 1.5.0.
