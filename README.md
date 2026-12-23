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

Put `DIGIT0.XRS` to `DIGIT4.XRS` and `DIGITX.XRS` in a folder named `game` next to the program, or pass the folder:

    build/digit /path/to/game

| Key | Gamepad | Action |
|---|---|---|
| Arrows | D-pad or left stick | Move |
| Ctrl | A | Jump |
| Alt | X or right trigger | Shoot |
| Space | B or Y | Dig |
| Enter | Start | Choose |
| Esc | Back | Back or quit |
| F11 or Alt+Enter | | Full screen |

## Tests

`digit-headless DATA_DIR SAVE_DIR < script` plays without a window on a simulated clock. The script format is at the top of `src/platform_headless.c`.

## Third-party code

- `third_party/nuked`: Nuked OPL3 by Nuke.YKT, LGPL 2.1 or later
- `src/music.c`: based on AdPlug's LOUDNESS player by Simon Peter, LGPL 2.1 or later
