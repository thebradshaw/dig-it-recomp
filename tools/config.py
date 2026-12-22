"""Facts about MAIN.EXE that the translator can't discover by itself."""
import struct

# Functions reached only through stored pointers.
EXTRA_ENTRIES = {
    (1, 0x2C06), (1, 0x2A3F),                              # exit procedures
    (1, 0x39CC), (1, 0x303A), (1, 0x306A), (1, 0x308F), (1, 0x30AF),  # text file drivers
    (2, 0x24D9),                                           # keyboard interrupt
    (5, 0x0385), (5, 0x03BD), (5, 0x046A), (5, 0x049B),   # CRT text driver
    (2, 0x26C4), (1, 0x0002), (3, 0xE4BC),               # unit exit procedures
}

# Functions replaced by hand-written code named hook_<segment>_<offset>.
HOOKS = set()

# Indirect jumps: address of the jump -> function returning its targets.
JUMP_TABLES = {
    (4, 0x2A26): lambda seg: list(struct.unpack_from('<8H', seg, 0x29EE)),
}
