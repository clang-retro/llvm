#!/usr/bin/env python3
"""Compare the SuperH assembler and disassembler of LLVM with GNU binutils.

Usage: compare-gnu.py [--bin DIR] [--out DIR] GNU-MACH LLVM-CPU big|little MODE

GNU-MACH is the name for "objdump -m" and "as -isa" (sh, sh2, sh2a, sh4a,
...). LLVM-CPU is the name for -mcpu (sh1, sh2, sh2a, sh4a, ...). MODE is:

  half  every 16-bit word, each one followed by a nop word. A 32-bit SH-2A
        instruction takes the nop word as its second half.
  w32   a set of first words of 32-bit SH-2A instructions, each one with all
        65,536 second words.

The script makes an object with the words, and disassembles it with GNU
objdump and with llvm-objdump. The text at each address must be the same.
Then it assembles the GNU text with GNU as and with llvm-mc. The bytes must
be the same. The exit status is 1 if there is a difference.

The script needs sh4-linux-gnu-as, sh4-linux-gnu-objdump and
sh4-linux-gnu-objcopy (package binutils-sh4-linux-gnu).
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile

GNU = 'sh4-linux-gnu-'
# The first words of the 32-bit SH-2A instructions for the w32 mode: the
# moves with a 12-bit displacement (3nm1), the bit operations (3n?9, with a
# valid and a not valid bit 7), movi20 and movi20s (0n?0, 0n?1).
FIRST_WORDS = [0x3121, 0x3FE1, 0x3001, 0x3129, 0x3F79, 0x31A9, 0x3009,
               0x0120, 0x0F80, 0x0121, 0x0FF1, 0x3011]
LINE = re.compile(r'^\s*([0-9a-f]+):\s((?:[0-9a-f]{2} )+)\s*\t?(.*)$')
PCREL = re.compile(r'^(bt|bf|bt\.s|bf\.s|bra|bsr|mov\.w|mov\.l|mova) '
                   r'0x([0-9a-f]+)(.*)$')


def run(cmd, **kw):
    """Run cmd. Stop the script if it fails."""
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode != 0:
        sys.exit('command failed: %s\n%s' % (' '.join(cmd), r.stderr[:2000]))
    return r


def make_words(mode):
    """Return the 16-bit words of the test object."""
    words = []
    if mode == 'half':
        for h in range(65536):
            words += [h, 0x0009]
    else:
        for f in FIRST_WORDS:
            for s in range(65536):
                words += [f, s, 0x0009]
    return words


def normalize(text):
    """Remove the comment, the symbol names and extra white space."""
    text = text.split('!')[0]
    text = re.sub(r'<[^>]*>', '', text)
    return re.sub(r'\s+', ' ', text.replace('\t', ' ')).strip()


def disassemble(cmd):
    """Return a map from each address to its normalized instruction text."""
    res = {}
    for line in run(cmd).stdout.splitlines():
        m = LINE.match(line)
        if m:
            res[int(m.group(1), 16)] = normalize(m.group(3))
    return res


def text_bytes(obj, out):
    """Return the bytes of the .text section of obj."""
    run([GNU + 'objcopy', '-O', 'binary', '-j', '.text', obj, out])
    with open(out, 'rb') as f:
        return f.read()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--bin', default='build/bin',
                    help='the folder of llvm-mc and llvm-objdump')
    ap.add_argument('--out', default=None, help='the folder for the files')
    ap.add_argument('mach')
    ap.add_argument('cpu')
    ap.add_argument('endian', choices=['big', 'little'])
    ap.add_argument('mode', choices=['half', 'w32'])
    a = ap.parse_args()
    out = a.out or tempfile.mkdtemp()
    big = a.endian == 'big'
    tag = '%s.%s.%s' % (a.mach, a.endian, a.mode)

    def p(name):
        """Return the path of the file of this run with the suffix name."""
        return os.path.join(out, tag + '.' + name)

    words = make_words(a.mode)
    with open(p('s'), 'w') as f:
        f.write('\t.text\n' + ''.join('\t.short %d\n' % w for w in words))
    obj = p('o')
    run([GNU + 'as', '-big' if big else '-little', p('s'), '-o', obj])

    # 1. Disassemble with both tools.
    gnu = disassemble([GNU + 'objdump', '-d', '-m', a.mach, obj])
    llvm = disassemble([os.path.join(a.bin, 'llvm-objdump'), '-d',
                        '--mcpu=' + a.cpu, '--no-print-imm-hex', obj])
    diffs = []
    count = 0
    for addr in sorted(set(gnu) | set(llvm)):
        g, l = gnu.get(addr), llvm.get(addr)
        if g is not None and g.startswith('.word') and l in ('<unknown>', ''):
            continue
        count += 1
        if g != l:
            diffs.append((addr, g, l))
    print('%s: disassembled %d instructions, %d differences' %
          (tag, count, len(diffs)))
    for addr, g, l in diffs[:15]:
        print('  %06x gnu=%r llvm=%r' % (addr, g, l))

    # 2. Assemble the GNU text with both tools, each instruction at its
    # address. A PC-relative operand becomes ". + offset". GNU as 2.42 fails
    # on movi20 in little-endian mode, so the reference is always the
    # big-endian output; for little endian, the script swaps the bytes of
    # each 16-bit word.
    lines = []
    for addr in sorted(gnu):
        t = gnu[addr]
        if t.startswith('.word') or not t:
            continue
        m = PCREL.match(t)
        if m:
            t = '%s .%+d%s' % (m.group(1), int(m.group(2), 16) - addr,
                               m.group(3))
        lines.append((addr, t))
    with open(p('rt.s'), 'w') as f:
        f.write('\t.text\n')
        for addr, t in lines:
            f.write('\t.org %d\n\t%s\n' % (addr, t))
    triple = 'sheb-unknown-elf' if big else 'shel-unknown-elf'
    r = subprocess.run([os.path.join(a.bin, 'llvm-mc'), '-triple=' + triple,
                        '-mcpu=' + a.cpu, '-filetype=obj', '-o', p('rt.o'),
                        p('rt.s')], capture_output=True, text=True)
    errors = r.stderr.count('error:')
    if errors:
        print(r.stderr[:2000])
    run([GNU + 'as', '-big', '-isa=' + a.mach, p('rt.s'), '-o', p('rtg.o')])
    got = text_bytes(p('rt.o'), p('rt.bin'))
    want = text_bytes(p('rtg.o'), p('rtg.bin'))
    if not big:
        want = b''.join(want[i:i + 2][::-1] for i in range(0, len(want), 2))
    bad = 0
    for addr, t in lines:
        n = 2 if addr + 2 in gnu else 4
        if got[addr:addr + n] != want[addr:addr + n]:
            bad += 1
            if bad <= 15:
                print('  %06x %s: llvm %s, gnu %s' %
                      (addr, t, got[addr:addr + n].hex(),
                       want[addr:addr + n].hex()))
    print('%s: assembled %d instructions, %d errors, %d byte differences' %
          (tag, len(lines), errors, bad))
    return 1 if diffs or errors or bad else 0


if __name__ == '__main__':
    sys.exit(main())
