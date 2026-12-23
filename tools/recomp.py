#!/usr/bin/env python3
"""Translates the 16-bit x86 code in MAIN.EXE to C.

Usage: recomp.py MAIN.EXE OUTPUT_DIR

Every call target becomes one C function named f_<segment>_<offset>. Registers,
flags and the stack are kept exactly as the original code expects them, so the
translated functions can call each other freely. See docs/ARCHITECTURE.md.
"""
import os
import sys

import capstone
from capstone import x86 as X

from ne import Exe, SEL, IMPORT_SEL
from config import EXTRA_ENTRIES, HOOKS, JUMP_TABLES, PATCHES

JCC = {
    'je': '!zr', 'jne': 'zr', 'jb': 'cf', 'jae': '!cf', 'jbe': '(cf||!zr)', 'ja': '(!cf&&zr)',
    'jl': '(SF!=of)', 'jge': '(SF==of)', 'jle': '(!zr||SF!=of)', 'jg': '(zr&&SF==of)',
    'js': 'SF', 'jns': '!SF', 'jo': 'of', 'jno': '!of',
}
WRITES_ALL = {'add', 'sub', 'cmp', 'and', 'or', 'xor', 'test', 'neg'}
NO_FLAGS = {'mov', 'push', 'pop', 'lea', 'les', 'lds', 'lfs', 'lgs', 'lss', 'nop', 'xchg', 'cbw', 'cwde', 'cwd', 'cdq',
            'leave', 'enter', 'pushaw', 'popaw', 'pushal', 'popal', 'not', 'cld', 'std', 'in', 'out', 'bswap', 'movzx',
            'movsx', 'lodsb', 'lodsw', 'lodsd', 'stosb', 'stosw', 'stosd', 'movsb', 'movsw', 'movsd', 'cli', 'sti'}
ALU = {'add', 'sub', 'adc', 'sbb', 'and', 'or', 'xor'}
SHIFTS = {'shl', 'shr', 'sar', 'rol', 'ror', 'rcl', 'rcr'}
STRING = {'movs', 'stos', 'lods', 'scas', 'cmps', 'outs'}
SEGREG = {'es', 'cs', 'ss', 'ds', 'fs', 'gs'}


class Translator:
    def __init__(self, exe):
        self.exe = exe
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_16)
        self.md.detail = True
        self.cache = {}
        self.entries = {(exe.cs, exe.ip)} | set(EXTRA_ENTRIES)
        self.funcs = {}
        self.patched = set()

    def decode(self, seg, off):
        key = (seg, off)
        if key not in self.cache:
            self.cache[key] = next(self.md.disasm(bytes(self.exe.segs[seg][off:off + 16]), off, 1), None)
        return self.cache[key]

    def run(self):
        todo = list(self.entries)
        while todo:
            fn = todo.pop()
            if fn in self.funcs:
                continue
            self.funcs[fn], calls = self.trace(fn)
            for c in calls:
                if c not in self.funcs:
                    todo.append(c)

    def trace(self, fn):
        """Finds every instruction reachable from fn without following calls."""
        seg, start = fn
        code, calls, work = {}, set(), [start]
        while work:
            off = work.pop()
            while off not in code:
                i = self.decode(seg, off)
                if i is None:
                    code[off] = None
                    break
                code[off] = i
                m, nxt = i.mnemonic, (off + i.size) & 0xFFFF
                imm = i.operands and i.operands[0].type == X.X86_OP_IMM
                if (seg, off) in JUMP_TABLES:
                    work += JUMP_TABLES[(seg, off)](self.exe.segs[seg])
                    break
                if m == 'lcall' and imm:
                    t = self.exe.relocs[seg].get(off + 1)
                    if t and t[1][0] != 'import':
                        calls.add(t[1])
                elif m == 'call' and imm:
                    calls.add((seg, i.operands[0].imm & 0xFFFF))
                elif m in JCC or m in ('loop', 'loope', 'loopne', 'jcxz'):
                    work.append(i.operands[0].imm & 0xFFFF)
                elif m == 'jmp' and imm:
                    work.append(i.operands[0].imm & 0xFFFF)
                    break
                elif m in ('jmp', 'ljmp', 'ret', 'retf', 'iret', 'hlt'):
                    break
                off = nxt
        return code, calls

    # Operands
    def reg(self, r):
        n = self.md.reg_name(r)
        return 'R.%s' % n if n not in SEGREG else 'S_%s.sel' % n

    def ea(self, op):
        m = op.mem
        parts = [self.reg(r) for r in (m.base, m.index) if r]
        if any(p.startswith('R.e') for p in parts) or m.scale != 1:
            raise ValueError('32-bit address')
        if m.disp or not parts:
            parts.append('0x%x' % (m.disp & 0xFFFF))
        seg = self.md.reg_name(m.segment) if m.segment else ('ss' if m.base and self.md.reg_name(m.base) == 'bp' else 'ds')
        return 'S_%s.base' % seg, '(u16)(%s)' % '+'.join(parts)

    def get(self, op, size=None):
        n = (size or op.size) * 8
        if op.type == X.X86_OP_REG:
            return self.reg(op.reg)
        if op.type == X.X86_OP_IMM:
            return '0x%xu' % (op.imm & ((1 << n) - 1))
        return 'r%d(%s,%s)' % ((n,) + self.ea(op))

    def put(self, op, v):
        if op.type == X.X86_OP_REG:
            n = self.md.reg_name(op.reg)
            return 'setseg(&S_%s,%s);' % (n, v) if n in SEGREG else 'R.%s=%s;' % (n, v)
        return 'w%d(%s,%s,%s);' % ((op.size * 8,) + self.ea(op) + (v,))

    def flags_live(self, code, off):
        """True unless the flags set at off are certainly overwritten before use."""
        i = code[off]
        for _ in range(12):
            off = (off + i.size) & 0xFFFF
            i = code.get(off)
            if i is None:
                return True
            m = i.mnemonic.split()[-1]
            if m in WRITES_ALL:
                return False
            if m not in NO_FLAGS or i.mnemonic.startswith('rep'):
                return True
        return True

    def emit(self, fn):
        seg, start = fn
        code = self.funcs[fn]
        order = sorted(code)
        out = ['void f_%d_%04x(void){' % fn]
        if order[0] != start:
            out.append('goto L%04x;' % start)
        for k, off in enumerate(order):
            i = code[off]
            out.append('L%04x:;' % off)
            if (seg, off) in PATCHES:
                self.patched.add((seg, off))
                out.append(PATCHES[(seg, off)])
            if i is None:
                out.append('bad_code(%d,0x%x);return;' % (seg, off))
                continue
            try:
                s = self.one(seg, off, i, code)
            except ValueError as e:
                s = 'bad_code(%d,0x%x);return;/* %s: %s %s */' % (seg, off, e, i.mnemonic, i.op_str)
            nxt = (off + i.size) & 0xFFFF
            if nxt in code and (k + 1 == len(order) or order[k + 1] != nxt):
                s += 'goto L%04x;' % nxt
            out.append(s)
        out.append('}')
        # A function's code segment never changes, so cs is a constant.
        return '\n'.join(out).replace('S_cs.sel', '0x%x' % SEL(seg)).replace('S_cs.base', 'sel_base[%d]' % (SEL(seg) >> 3))

    def after_call(self, seg, nxt):
        return 'if(R_ip!=0x%x||R_cs!=0x%x)redirect(0x%x,0x%x);' % (nxt, SEL(seg), SEL(seg), nxt)

    def one(self, seg, off, i, code):
        m, ops, nxt = i.mnemonic, i.operands, (off + i.size) & 0xFFFF
        big = 0x66 in i.prefix
        n = ops[0].size * 8 if ops else 0
        if (seg, off) in JUMP_TABLES:
            sreg, addr = self.ea(ops[0])
            cases = ''.join('case 0x%x:goto L%04x;' % (t, t) for t in sorted(set(JUMP_TABLES[(seg, off)](self.exe.segs[seg]))))
            return 'switch(r16(%s,%s)){%s}bad_code(%d,0x%x);return;' % (sreg, addr, cases, seg, off)
        if m in JCC or m in ('jmp', 'jcxz', 'loop', 'loope', 'loopne') and ops[0].type == X.X86_OP_IMM:
            t = ops[0].imm & 0xFFFF
            go = ('{POLL();goto L%04x;}' if t <= off else 'goto L%04x;') % t
            cond = JCC.get(m) or {'jmp': '', 'jcxz': 'R.cx==0', 'loop': '--R.cx', 'loope': '--R.cx&&!zr', 'loopne': '--R.cx&&zr'}[m]
            return 'if(%s)%s' % (cond, go) if cond else go
        if m == 'mov':
            return self.put(ops[0], self.get(ops[1]))
        if m == 'push':
            if ops[0].type == X.X86_OP_IMM:
                return ('push32(0x%xu);' % (ops[0].imm & 0xFFFFFFFF)) if big else 'push16(0x%x);' % (ops[0].imm & 0xFFFF)
            return 'push%d(%s);' % (32 if ops[0].size == 4 else 16, self.get(ops[0]))
        if m == 'pop':
            return '{u%d t=pop%d();%s}' % (n, n, self.put(ops[0], 't'))
        if m == 'lea':
            return self.put(ops[0], self.ea(ops[1])[1])
        if m in ('les', 'lds', 'lfs', 'lgs', 'lss'):
            b, o = self.ea(ops[1])
            return '{u16 a=%s;u32 b=%s;u16 v=r16(b,a),s=r16(b,(u16)(a+2));%s setseg(&S_%s,s);}' % (o, b, self.put(ops[0], 'v'), m[1:])
        if m in ALU or m in ('cmp', 'test'):
            a, b = self.get(ops[0]), self.get(ops[1], ops[0].size)
            if m == 'xor' and a == b:
                return self.put(ops[0], '0') + 'cf=of=0;zr=0;sg=0;'
            if m in ('cmp', 'test'):
                return '%s%d(%s,%s);' % ('sub' if m == 'cmp' else 'and', n, a, b)
            if m not in ('adc', 'sbb') and not self.flags_live(code, off):
                c = {'add': '+', 'sub': '-', 'and': '&', 'or': '|', 'xor': '^'}[m]
                return self.put(ops[0], '(u%d)(%s%s%s)' % (n, a, c, b))
            return self.put(ops[0], '%s%d(%s,%s)' % (m, n, a, b))
        if m in ('inc', 'dec', 'neg'):
            return self.put(ops[0], '%s%d(%s)' % (m, n, self.get(ops[0])))
        if m == 'not':
            return self.put(ops[0], '(u%d)~%s' % (n, self.get(ops[0])))
        if m in SHIFTS:
            c = self.get(ops[1]) if len(ops) > 1 else '1'
            return self.put(ops[0], '%s%d(%s,%s)' % (m, n, self.get(ops[0]), c))
        if m in ('shld', 'shrd'):
            return self.put(ops[0], '%s%d(%s,%s,%s)' % (m, n, self.get(ops[0]), self.get(ops[1]), self.get(ops[2])))
        if m == 'imul' and len(ops) > 1:
            a, b = (ops[1], ops[2]) if len(ops) == 3 else (ops[0], ops[1])
            return self.put(ops[0], 'imul%d(%s,%s)' % (n, self.get(a), self.get(b, ops[0].size)))
        if m in ('mul', 'imul', 'div', 'idiv'):
            return '%s_a%d(%s);' % (m, n, self.get(ops[0]))
        if m == 'xchg':
            return '{u%d t=%s;%s%s}' % (n, self.get(ops[0]), self.put(ops[0], self.get(ops[1])), self.put(ops[1], 't'))
        if m in ('movzx', 'movsx'):
            c = 'u' if m == 'movzx' else 's'
            return self.put(ops[0], '(u%d)(%s%d)%s' % (n, c, ops[1].size * 8, self.get(ops[1])))
        if m == 'bswap':
            return self.put(ops[0], '__builtin_bswap32(%s)' % self.get(ops[0]))
        op = i.bytes[len([b for b in i.bytes if b in (0x66, 0xF2, 0xF3, 0x26, 0x2E, 0x36, 0x3E, 0x64, 0x65)])] if m in ('cbw', 'cwde', 'cwd', 'cdq') else 0
        if op == 0x98:
            return 'R.eax=(s16)R.ax;' if big else 'R.ax=(s8)R.al;'
        if op == 0x99:
            return 'R.edx=(s32)R.eax>>31;' if big else 'R.dx=(s16)R.ax>>15;'
        if m == 'enter':
            if ops[1].imm:
                raise ValueError('nested enter')
            return 'push16(R.bp);R.bp=R.sp;R.sp-=0x%x;' % ops[0].imm
        simple = {
            'leave': 'R.sp=R.bp;R.bp=pop16();', 'nop': '', 'cld': 'df=0;', 'std': 'df=1;', 'clc': 'cf=0;', 'stc': 'cf=1;',
            'cmc': 'cf=!cf;', 'cli': '', 'sti': '', 'pushaw': 'pusha16();', 'popaw': 'popa16();', 'pushal': 'pusha32();',
            'popal': 'popa32();', 'pushf': 'push16(getflags());', 'popf': 'setflags(pop16());', 'sahf': 'setflags(R.ah);',
        }
        if m in simple:
            return simple[m]
        parts = m.split()
        base = parts[-1]
        if base[:-1] in STRING and base[-1] in 'bwd':
            sz = {'b': 8, 'w': 16, 'd': 32}[base[-1]]
            src = next((o for o in ops if o.type == X.X86_OP_MEM and self.md.reg_name(o.mem.base) == 'si'), None)
            args = ['S_%s.base' % (self.md.reg_name(src.mem.segment) if src.mem.segment else 'ds')] if src and base[:4] in ('movs', 'lods', 'cmps') else []
            rep = {'rep': 1, 'repe': 1, 'repne': 2}.get(parts[0], 0) if len(parts) > 1 else 0
            return '%s%d(%s);' % (base[:-1], sz, ','.join(args + [str(rep)]))
        if m == 'in':
            return self.put(ops[0], 'port_in%d(%s)' % (n, self.get(ops[1])))
        if m == 'out':
            return 'port_out%d(%s,%s);' % (ops[1].size * 8, self.get(ops[0]), self.get(ops[1]))
        if m == 'verr':
            return 'zr=!sel_valid(%s);' % self.get(ops[0])
        if m == 'int':
            return 'host_int(0x%x);' % ops[0].imm
        if m == 'ret':
            return 'R_ip=pop16();R_cs=0x%x;R.sp+=%d;return;' % (SEL(seg), ops[0].imm if ops else 0)
        if m == 'retf':
            return 'R_ip=pop16();R_cs=pop16();R.sp+=%d;return;' % (ops[0].imm if ops else 0)
        if m == 'iret':
            return 'R_ip=pop16();R_cs=pop16();setflags(pop16());return;'
        if m == 'call' and ops[0].type == X.X86_OP_IMM:
            return 'push16(0x%x);%s();%s' % (nxt, self.name((seg, ops[0].imm & 0xFFFF)), self.after_call(seg, nxt))
        if m == 'lcall':
            push = 'push16(0x%x);push16(0x%x);' % (SEL(seg), nxt)
            if ops[0].type == X.X86_OP_IMM:
                t = self.exe.relocs[seg].get(off + 1)
                if not t:
                    raise ValueError('unrelocated far call')
                if t[1][0] == 'import':
                    return 'host_import(%d,%d);' % t[1][1:]
                return push + self.name(t[1]) + '();' + self.after_call(seg, nxt)
            b, o = self.ea(ops[0])
            return '{u16 a=%s;u32 b=%s;u16 o=r16(b,a),s=r16(b,(u16)(a+2));%sdispatch(s,o);}%s' % (o, b, push, self.after_call(seg, nxt))
        raise ValueError('unsupported')

    def name(self, fn):
        return ('hook_%d_%04x' if fn in HOOKS else 'f_%d_%04x') % fn


def main():
    exe = Exe(sys.argv[1])
    out = sys.argv[2]
    os.makedirs(out, exist_ok=True)
    t = Translator(exe)
    t.run()
    fns = sorted(t.funcs)
    with open(os.path.join(out, 'game.h'), 'w') as f:
        f.write('#include "x86.h"\n#include "enhance.h"\n')
        for fn in fns:
            f.write('void f_%d_%04x(void);\n' % fn)
        for fn in sorted(HOOKS):
            f.write('void hook_%d_%04x(void);\n' % fn)
    files = 8
    total = sum(len(t.funcs[f]) for f in fns)
    chunks, size = [[]], 0
    for fn in fns:
        if size > total / files:
            chunks.append([])
            size = 0
        chunks[-1].append(fn)
        size += len(t.funcs[fn])
    chunks += [[] for _ in range(files - len(chunks))]
    for k, c in enumerate(chunks):
        with open(os.path.join(out, 'game%d.c' % k), 'w') as f:
            f.write('#include "game.h"\n' + '\n'.join(t.emit(fn) for fn in c) + '\n')
    if t.patched != set(PATCHES):
        sys.exit('patches never reached: %s' % sorted(set(PATCHES) - t.patched))
    with open(os.path.join(out, 'table.c'), 'w') as f:
        f.write('#include "game.h"\nconst GameFunc game_funcs[]={\n')
        for fn in fns:
            f.write('{0x%x,0x%x,%s},\n' % (SEL(fn[0]), fn[1], t.name(fn)))
        f.write('};\nconst int game_func_count=%d;\n' % len(fns))
        f.write('const u16 game_entry[5]={0x%x,0x%x,0x%x,0x%x,0x%x};\n' % (SEL(exe.cs), exe.ip, SEL(exe.ss), exe.sp, SEL(exe.ds)))
        for n, body in exe.segs.items():
            end = len(bytes(body).rstrip(b'\0'))
            f.write('static const u8 seg%d[]={%s};\n' % (n, ','.join(map(str, body[:end])) or '0'))
        f.write('const GameSeg game_segs[]={\n')
        for n, body in exe.segs.items():
            f.write('{0x%x,seg%d,sizeof seg%d,0x%x},\n' % (SEL(n), n, n, len(body)))
        f.write('};\nconst int game_seg_count=%d;\n' % len(exe.segs))
    print('%d functions, %d instructions' % (len(fns), total))


main()
