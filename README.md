# Dig It! Recomp

Runs the 1996 DOS game *Dig It!* (Pixel Painters) natively on Windows and Linux.

The original program is translated from machine code to C, so the gameplay is the original's. The DOS, VGA, keyboard and Sound Blaster parts are new.

This repository holds no game files and no code translated from the game. You need your own copy.

## Build

You need CMake, a C compiler (GCC, Clang or MinGW), Python 3 and `pip install capstone`. SDL3 is downloaded if it isn't installed.

    cmake -B build -DMAIN_EXE=/path/to/MAIN.EXE
    cmake --build build

For Windows, from Linux with MinGW installed, add `-DCMAKE_TOOLCHAIN_FILE=cmake-mingw.cmake`.

## Play

Start `digit`. The launcher asks for the original files the first time. **Get the game** opens a download page in the browser, then watches the Downloads folder for half an hour and unpacks the game's ZIP when it arrives. Or choose a ZIP or a folder that holds `DIGIT0.XRS` to `DIGIT4.XRS` and `DIGITX.XRS`, or drag it onto the window. A folder named `game` next to the program is found by itself.

The launcher has every option, the keyboard and gamepad controls and the soundtrack. Quitting the game comes back to it.

| Option | Key while playing | |
|---|---|---|
| Widescreen | F5 | 16:9, or the original 4:3 |
| Smooth motion | F6 | The original 23 FPS, 60, 120, or as fast as the display |
| CRT screen | F7 | Curved glass, scan lines, glow |
| Full screen | F11 or Alt+Enter | |
| Country jump | F8 | Jumps at once instead of after a crouch. Let go early for a short hop, and jump just after leaving a ledge |
| Country ropes | F12 | Up takes hold of a rope and Jump lets go, with a leap if you also hold Left or Right. Off: hold Jump to hang on, as in the original |
| Autofire | F9 | Keeps shooting while the button is held, a little slower than the rapid fire found in the game |
| Save every level | F4 | After each finished level |
| Skip cutscenes | F3 | The menu's Intro still plays them |
| Cleaner sound | F2 | Less hiss, no clicks |

Settings are kept in `settings.ini` in the save folder, which the launcher can open. Keys are SDL scancodes and buttons are SDL gamepad buttons (100 and 101 are the triggers).

`digit --play` skips the launcher. `digit GAME_FOLDER SAVE_FOLDER` uses other folders.

## Tests

`digit-headless DATA_DIR SAVE_DIR < script` plays without a window on a simulated clock. The script format is at the top of `src/platform_headless.c`.

## Third-party code

- `third_party/stb/stb_truetype.h` by Sean Barrett, public domain or MIT
- `third_party/fonts`: Lilita One by Juan Montoreano and Nunito by the Nunito Project Authors, SIL Open Font License 1.1
- `third_party/nuked`: Nuked OPL3 by Nuke.YKT, LGPL 2.1 or later
- `src/music.c`: based on AdPlug's LOUDNESS player by Simon Peter, LGPL 2.1 or later
