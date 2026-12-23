"""Loads MAIN.EXE (a 16-bit "New Executable") and applies its relocations.

Segment n is given selector SEL(n). SEL(n) + 8 is a second selector for the same
memory, because the Borland runtime writes to its own code segment that way.
"""
import struct

KERNEL_CONST = {114: 8, 193: 0x0040, 174: 0xA000, 181: 0xB000, 182: 0xB800}


def SEL(n):
    return n * 16 + 7


# Selectors that stand for fixed real-mode memory.
FIXED = {0x0040: 0x207, 0xA000: 0x20F, 0xB000: 0x217, 0xB800: 0x21F}
IMPORT_SEL = 0x3F7


class Exe:
    def __init__(self, path):
        d = self.data = open(path, 'rb').read()
        u16 = lambda o: struct.unpack_from('<H', d, o)[0]
        ne = struct.unpack_from('<I', d, 0x3C)[0]
        if d[ne:ne + 2] != b'NE':
            raise SystemExit('%s is not a 16-bit protected-mode program' % path)
        self.ip, self.cs, self.sp, self.ss = struct.unpack_from('<4H', d, ne + 0x14)
        self.ds = u16(ne + 0x0E)            # automatic data segment
        shift, table = u16(ne + 0x32), ne + u16(ne + 0x22)
        self.segs, self.code, self.relocs, self.imports = {}, set(), {}, {}
        for i in range(1, u16(ne + 0x1C) + 1):
            off, size, flags, alloc = struct.unpack_from('<4H', d, table + 8 * (i - 1))
            off <<= shift
            body = bytearray(d[off:off + size]) if off else bytearray()
            body += bytes((alloc or 0x10000) - len(body))
            if not flags & 1:
                self.code.add(i)
            self.relocs[i] = {}
            if off and flags & 0x100:
                p = off + size
                for r in range(u16(p)):
                    self._reloc(i, body, struct.unpack_from('<BBHHH', d, p + 2 + 8 * r))
            self.segs[i] = body

    def _reloc(self, seg, body, rec):
        kind, flags, at, a, b = rec
        if flags & 3 == 0:
            sel, off = SEL(a & 0xFF), b
            target = (a & 0xFF, b)
        else:
            target = ('import', a, b)
            self.imports[(a, b)] = target
            sel, off = IMPORT_SEL, a << 12 | b
            if a == 1 and b in KERNEL_CONST:
                off = KERNEL_CONST[b]
                off = FIXED.get(off, off)
        while at != 0xFFFF:
            nxt = struct.unpack_from('<H', body, at)[0]
            if kind == 3:
                struct.pack_into('<HH', body, at, off, sel)
            elif kind == 2:
                struct.pack_into('<H', body, at, sel)
            elif kind == 5:
                struct.pack_into('<H', body, at, off)
            else:
                raise SystemExit('unsupported relocation type %d' % kind)
            self.relocs[seg][at] = (kind, target)
            if flags & 4:
                break
            at = nxt
