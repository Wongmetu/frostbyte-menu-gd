# Frostbyte Menu

A frosted-glass hack menu for Geometry Dash 2.2091 (Windows and Android), built
as a [Geode](https://geode-sdk.org) 6.1.0 mod. On Windows press **Insert** in
game to open it. On Android tap the round button on the left side of the screen.

![Player tab](preview/shots/tab2.png)

## What's in it

Around 84 toggles across seven tabs, plus a macro recorder:

- **Universal**: speedhack (with music sync), FPS unlock, pitch shift, no transitions, keep running in background, lock cursor, safe mode
- **Visual**: hitboxes, hitborders (your hitbox as a dot, everything else grown to match), FPS counter, accurate percentage, no shake / glow / particles / shaders / portal lightning, hide parts of the level UI
- **Player**: noclip, jump hack, autoclicker, auto kill, respawn delay, trail and effect options
- **Level**: auto practice, practice coins, force platformer, freeze attempts, legacy reverse physics
- **Bypass**: unlock icons, shops, vaults and main levels, text limits, comment history, low volume
- **Creator**: copy any level, verify bypass, level edit, free scroll, hide triggers, custom object bypass
- **Macro**: record your inputs in a level and play them back, saved as `.frm` files
- **Menu**: accent color, glass opacity, animations

Safe mode (on by default) stops progress from saving while a cheat is on.
Nothing here has been tested much in game yet.

## Macros

The Macro tab records every jump and left/right press by physics tick, so a
macro plays back the same at any frame rate or speedhack setting.

- **Record**: play the level. Restarting drops everything, and dying at a
  practice checkpoint drops what came after it, so the macro ends up as the
  run you finished.
- **Play**: the macro presses the buttons and your own clicks are ignored.
  Playback counts as a cheat for safe mode.
- **Save / Load**: macros are `.frm` files in the mod's save folder under
  `macros` (the tab's "Open folder" button goes there).

The `.frm` format is documented at the top of `src/macro/Frm.hpp`. Like the
rest of the mod, this hasn't been tested much in game yet.

## Full and Lite

Each release has two files. Install one of them, not both (they share a mod ID).

- **Full** (`frostbyte-menu-full.geode`): everything, with the blurred glass background.
- **Lite** (`frostbyte-menu-lite.geode`): for slower PCs. No background blur,
  animations off by default, and none of the hacks that add work every frame:
  hitboxes, hitboxes on death, hitborders, unlock FPS, music speed sync, pitch shift, solid
  wave trail and practice coins.

## Android

Same menu, drawn bigger so it's easy to use with a finger.

- Tap the round button on the left to open the menu, and the X in the corner to close it
- The menu size fits your screen on its own, and you can change it in the mod's settings
- Drag the wide bar on the right side to scroll a tab
- Lock cursor does nothing on Android, and there is no Open folder button for macros
- Only the Full version is built for Android

Like the rest of the mod, the Android version hasn't been tested much in game yet.

## Building

Needs the [Geode CLI and SDK](https://docs.geode-sdk.org/getting-started/geode-cli).

```
cmake -S . -B build
cmake --build build --config RelWithDebInfo
```

The build packages `chris.hack-panel.geode` and installs it into GD. Add
`-DGEODE_DONT_INSTALL_MODS=ON` to the first command to skip installing.

For Lite, build in a separate folder:

```
cmake -S . -B build-lite -DFROSTBYTE_LITE=ON
cmake --build build-lite --config RelWithDebInfo
```

The Android file is built by GitHub Actions: push to your fork, open the Actions
tab and download the file from the finished run.

### Preview app

`preview/` builds a small Windows app that draws the same menu outside GD, so
the look can be checked without launching the game. It reuses ImGui from the
mod's build, so build the mod first.

```
cmake -S preview -B preview/build
cmake --build preview/build --config RelWithDebInfo
preview/build/RelWithDebInfo/frostbyte-preview.exe
```

`--shot out.png --tab N` renders one frame to a PNG instead of opening a window.
`--macro 1` (or `2`) shows the Macro tab recording (or playing). The Macro tab
in the preview uses made-up data and doesn't touch any files.

## Credits

Feature ideas and which game functions to hook were taken from
[Eclipse Menu](https://github.com/EclipseMenu/EclipseMenu). The code here is
written separately.

## AI disclaimer

This mod was written with heavy help from an AI coding assistant. It's a
personal project and isn't meant to be submitted to the Geode mod index.
