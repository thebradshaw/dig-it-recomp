# TinyCC, as bundled here

Upstream: https://github.com/TinyCC/tinycc, commit
32d1c0a5614b9979768b3711726db3d601750ed3 (0.9.28rc). LGPL 2.1, see `COPYING`.

Only the files needed to build libtcc for x86-64 (Linux ELF and Windows PE)
and ARM64 (Android, Linux) are copied. `config.h` is ours, and `tccdefs_.h`
was made from `include/tccdefs.h` with TinyCC's own `c2str`
(`conftest.c -DC2STR`).

One change from upstream, in `tccrun.c`: with `CONFIG_RUNMEM_MMAP` (set by
CMakeLists.txt for Linux), compiled code goes in its own
`mmap`'d pages instead of `malloc` memory, so making it executable never
changes the protection of pages the allocator owns. Android lets apps make
anonymous memory executable (as JIT compilers do), but not files they write.

This copy came from hellfire-saga-pc. Dig It! Recomp uses it to compile, in
memory, the C that `src/recomp.c` writes from the player's MAIN.EXE. It is built
as a separate library (`tinycc` in CMakeLists.txt) and can be swapped for any
other libtcc build.
