# How it works

## Translation
`tools/recomp.py` follows every call and jump in MAIN.EXE from its entry point and writes one C function per call target, named `f_<segment>_<offset>`. MAIN.EXE is a 16-bit protected-mode program with five code segments. `tools/config.py` lists the few things that can't be found by following calls: functions reached through stored pointers, and one jump table.

Registers (`R`), segment registers (`S_xx`), flags and the stack behave as on a real 386. Memory is one 16 MB array; a selector is an index into `sel_base`.

A call pushes a real return address. A return pops it into `R_cs:R_ip` and returns from the C function. If the address isn't the caller's, the original was using `ret` as a jump, and `redirect` follows it.

## Replacing a function
Add `(segment, offset)` to `HOOKS` in `tools/config.py` and write `void hook_<segment>_<offset>(void)`. It must pop its return address and arguments as the original did. It can call the original as `f_<segment>_<offset>()`.

## Host
`src/host.c` stands in for DOS, the DPMI extender, the BIOS and the VGA card.

- Time: the game counts ticks of a 140 Hz timer owned by the sound driver. When it asks for the time again and nothing has changed, it is waiting, so `host_idle` shows the picture and sleeps until the next tick.
- Keyboard: key events are given to the game's own interrupt handler at safe points.
- Files: the player's files are only read. The game writes `DIGIT.CFG` (settings and saved games) to the save folder. Folder names in DOS paths are ignored.
- `src/data.c` repairs a known damaged copy of DIGIT2.XRS in memory.

## Sound
The original driver was in DIGIT.EXE and was called through interrupt 81h. `src/audio.c` implements the same functions, numbered by SI.

| SI | Function |
|---|---|
| 0, 1 | set, read tick counter BX |
| 10 | play effect BX at volume AX |
| 11 | choose devices |
| 12, 13, 14 | driver, effects, music available |
| 15 | volumes: BX music, AX effects, 0 to 10 |
| 16 | is music playing |
| 17 | play the loaded song |
| 18, 19, 1A | fade out, wait for the end, stop |
| 1B | load a song by name |
| 1C, 1D, 1E | load a song to a slot, choose a slot, play a slot |
