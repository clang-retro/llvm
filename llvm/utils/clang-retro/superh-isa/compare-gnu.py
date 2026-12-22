#!/usr/bin/env python3
"""Compare the SuperH assembler and disassembler of LLVM with GNU binutils.

Usage: compare-gnu.py [--bin DIR] [--out DIR] GNU-MACH LLVM-CPU big|little MODE

GNU-MACH is the name for "objdump -m" and "as -isa" (sh, sh2, sh2a, sh4a,
...). LLVM-CPU is the name for -mcpu (sh1, sh2, sh2a, sh4a, ...). MODE is:

  half  every 16-bit word, each one followed by a nop word. A 32-bit SH-2A
        instruction takes the nop word as its second half.
  w32   a set of first words of 32-bit SH-2A instructions, each one with all
        65,536 second words.
  dsp32 the SH-DSP parallel instructions: a set of first words (the moves),
        each one with all 65,536 second words (the DSP operation), and all
        1,024 first words with a set of second words.
  media the SH-5 SHmedia instructions (32-bit words). All values of the
        opcode bits (31-26, 19-16 and 3-0), each one with a set of values
        in the operand fields. Use GNU-MACH sh5 and LLVM-CPU sh5.

For the SH-5, GNU_PREFIX must give a binutils 2.30 or older for the target
sh64-elf (configure it with --enable-obsolete). Binutils 2.33 removed the
SH-5. GNU-MACH sh5 with MODE half checks the SHcompact instructions.

The script makes an object with the words, and disassembles it with GNU
objdump and with llvm-objdump. The text at each address must be the same.
Then it assembles the GNU text with GNU as and with llvm-mc. The bytes must
be the same. The exit status is 1 if there is a difference.

The script needs sh4-linux-gnu-as and sh4-linux-gnu-objdump (package
binutils-sh4-linux-gnu). The environment variable GNU_PREFIX can give
another prefix, for example a binutils with the J2 instructions.
"""
import argparse
import os
import random
import re
import struct
import subprocess
import sys
import tempfile

GNU = os.environ.get('GNU_PREFIX', 'sh4-linux-gnu-')
# The first words of the 32-bit SH-2A instructions for the w32 mode: the
# moves with a 12-bit displacement (3nm1), the bit operations (3n?9, with a
# valid and a not valid bit 7), movi20 and movi20s (0n?0, 0n?1).
FIRST_WORDS = [0x3121, 0x3FE1, 0x3001, 0x3129, 0x3F79, 0x31A9, 0x3009,
               0x0120, 0x0F80, 0x0121, 0x0FF1, 0x3011]
# The SH-DSP parallel instructions for the dsp32 mode: the first words
# (nopx nopy, two moves, the single SH4AL-DSP moves, and moves that are not
# valid), and the second words for all the first words.
DSP_FIRST = [0xF800, 0xF80A, 0xF9FF, 0xF8C4, 0xF931, 0xF8A1, 0xF83C, 0xF8C0]
DSP_SECOND = [0xB107, 0x4000, 0x8D17, 0x0009, 0x7FFF]
# The operand fields of the media mode: (bits 25-20, bits 15-10, bits 9-4).
# The values include all zeros, all ones, small values and register numbers
# that are not valid for dr, fp, fv and mtrx.
MEDIA_FIELDS = [(0, 0, 0), (63, 63, 63), (1, 2, 3), (4, 8, 12), (16, 32, 48),
                (2, 4, 62), (5, 9, 13), (62, 1, 60), (32, 0, 16), (8, 63, 0),
                (48, 16, 32), (12, 44, 7), (31, 33, 2), (20, 6, 40),
                (0, 61, 63), (60, 28, 8), (5, 63, 9), (7, 63, 63),
                (2, 63, 40), (3, 17, 25), (63, 5, 33), (63, 40, 2)]


def media_fields():
    """Return the operand field values of the media mode.

    The list is MEDIA_FIELDS and 44 pseudo-random values, the same at each
    run. A value of the first field from 0 to 7 is more frequent, because
    some instructions have a 3-bit field there (tr) and fixed bits above it.
    """
    rnd = random.Random(5)
    res = list(MEDIA_FIELDS)
    for _ in range(44):
        a = rnd.randrange(8) if rnd.random() < 0.5 else rnd.randrange(64)
        res.append((a, rnd.randrange(64), rnd.randrange(64)))
    return res
# GNU objdump prints an SHmedia word as 8 digits, other code as bytes.
LINE = re.compile(r'^\s*([0-9a-f]+):\s((?:[0-9a-f]{2} )+|[0-9a-f]{8} )\s*\t?'
                  r'(.*)$')
PCREL = re.compile(r'^(bt|bf|bt\.s|bf\.s|bra|bsr|mov\.w|mov\.l|mova|ldrs|'
                   r'ldre) '
                   r'0x([0-9a-f]+)(.*)$')
# pta and ptb. GNU objdump prints the target without "0x".
MEDIA_PCREL = re.compile(r'^(pt[ab](?:/[lu])?) (?:0x)?([0-9a-f]+) ?,(tr[0-7])$')
# The SHmedia register names with a number. The number must be a multiple
# of the register size: GNU objdump also prints dr3, fp1, fv5 and mtrx8,
# which are not registers.
MEDIA_REG = re.compile(r'\b(dr|fp|fv|mtrx)(\d+)\b')
MEDIA_REG_SIZE = {'dr': 2, 'fp': 2, 'fv': 4, 'mtrx': 16}


def run(cmd, **kw):
    """Run cmd. Stop the script if it fails."""
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode != 0:
        sys.exit('command failed: %s\n%s' % (' '.join(cmd), r.stderr[:2000]))
    return r


def make_words(mode):
    """Return the 16-bit words of the test object."""
    words = []
    if mode == 'media':
        fields = media_fields()
        for op in range(64):
            for mid in range(16):
                for low in range(16):
                    base = (op << 26) | (mid << 16) | low
                    for a, b, c in fields:
                        words.append(base | (a << 20) | (b << 10) | (c << 4))
        return words
    if mode == 'half':
        for h in range(65536):
            words += [h, 0x0009]
    elif mode == 'dsp32':
        for f in DSP_FIRST:
            for s in range(65536):
                words += [f, s]
        for f in range(0xF800, 0xFC00):
            for s in DSP_SECOND:
                words += [f, s]
    else:
        for f in FIRST_WORDS:
            for s in range(65536):
                words += [f, s, 0x0009]
    return words


def gnu_dsp_bug(word):
    """Return True if GNU objdump prints a wrong name for the SH-DSP word.

    In a double data transfer (0xf000-0xf3ff, and the first word of a
    parallel instruction), a direction bit without an address mode is not
    valid. GNU objdump 2.42 does not see this, and prints the name of an
    unrelated instruction. LLVM rejects these words.
    """
    if (word & 0xF000) != 0xF000 or (word & 0x0400):
        return False
    d = word & 0x3FF
    xa, ya = d & 0xC, d & 3
    if (ya and not xa and d & 0x2A0) or (xa and not ya and d & 0x150):
        return False
    return bool((not xa and d & 0x20) or (not ya and d & 0x10))


# The SH-1 instructions with an unsigned 8-bit immediate. GNU objdump 2.30
# prints 128 to 255 as -128 to -1. Newer releases and LLVM print 128 to 255.
UIMM8 = re.compile(r'^(trapa|tst|and|xor|or|tst\.b|and\.b|xor\.b|or\.b) '
                   r'#(-\d+)(.*)$')


def old_gnu_text(text):
    """Return the text of a newer GNU objdump for the text of GNU 2.30."""
    m = UIMM8.match(text)
    if m:
        return '%s #%d%s' % (m.group(1), int(m.group(2)) & 0xFF, m.group(3))
    return text


def gnu_sh5_bank_bug(mach, word):
    """Return True if GNU objdump 2.30 prints a wrong name for the word.

    For the SH-5 (SHcompact), GNU objdump 2.30 prints stc, stc.l, ldc and
    ldc.l with r5_bank to r7_bank also when bit 7 is 0. These words are not
    valid. Newer releases and LLVM reject them.
    """
    return (mach == 'sh5' and (word & 0xF08F) in (0x0002, 0x4003, 0x4007,
                                                  0x400E) and
            ((word >> 4) & 0xF) in (5, 6, 7))


def gnu_invalid(text, dsp):
    """Return True if the GNU text shows a word that is not valid.

    For the SH-DSP, GNU objdump prints a DSP register number that is not a
    register as 0x<number>. For SHmedia, GNU objdump prints register numbers
    that are not registers (dr3, fv5).
    """
    if '.word' in text or '.long' in text:
        return True
    if any(int(n) % MEDIA_REG_SIZE[r] for r, n in MEDIA_REG.findall(text)):
        return True
    return dsp and '0x' in text and not PCREL.match(text)


def normalize(text):
    """Remove the comment, the symbol names and extra white space."""
    text = text.split('!')[0]
    text = re.sub(r'<[^>]*>', '', text)
    text = re.sub(r'\s+', ' ', text.replace('\t', ' ')).strip()
    m = MEDIA_PCREL.match(text)
    if m:
        text = '%s 0x%s,%s' % (m.group(1), m.group(2), m.group(3))
    return text


def disassemble(cmd):
    """Return a map from each address to its normalized instruction text."""
    res = {}
    for line in run(cmd).stdout.splitlines():
        m = LINE.match(line)
        if m:
            res[int(m.group(1), 16)] = normalize(m.group(3))
    return res


def text_bytes(obj, out):
    """Return the bytes of the .text section of the ELF32 object obj.

    The script reads the section itself, so that a GNU objcopy that does not
    know the e_flags value of the object (for example the J2) is not needed.
    out is not used.
    """
    with open(obj, 'rb') as f:
        data = f.read()
    end = '<' if data[5] == 1 else '>'
    shoff, = struct.unpack_from(end + 'I', data, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from(end + 'HHH', data, 0x2e)

    def section(i):
        """Return (name offset, file offset, size) of section i."""
        h = struct.unpack_from(end + 'IIIIII', data, shoff + i * shentsize)
        return h[0], h[4], h[5]

    _, stroff, _ = section(shstrndx)
    for i in range(shnum):
        name, off, size = section(i)
        if data[stroff + name:stroff + name + 6] == b'.text\0':
            return data[off:off + size]
    return b''


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--bin', default='build/bin',
                    help='the folder of llvm-mc and llvm-objdump')
    ap.add_argument('--out', default=None, help='the folder for the files')
    ap.add_argument('mach')
    ap.add_argument('cpu')
    ap.add_argument('endian', choices=['big', 'little'])
    ap.add_argument('mode', choices=['half', 'w32', 'dsp32', 'media'])
    a = ap.parse_args()
    out = a.out or tempfile.mkdtemp()
    big = a.endian == 'big'
    tag = '%s.%s.%s' % (a.mach, a.endian, a.mode)

    def p(name):
        """Return the path of the file of this run with the suffix name."""
        return os.path.join(out, tag + '.' + name)

    media = a.mode == 'media'
    words = make_words(a.mode)
    # GNU objdump disassembles SHmedia code only after a label that GNU as
    # makes in SHmedia mode.
    head = '\t.text\n'
    isa = ['-isa=' + a.mach]
    llvm_attr = []
    if media:
        head += '\t.mode SHmedia\nstart:\n'
        isa = ['--isa=shmedia', '--abi=32']
        llvm_attr = ['--mattr=+shmedia']
    elif a.mach == 'sh5':
        isa = ['--isa=shcompact', '--abi=32']
    unit = '\t.long %d\n' if media else '\t.short %d\n'
    with open(p('s'), 'w') as f:
        f.write(head + ''.join(unit % w for w in words))
    obj = p('o')
    run([GNU + 'as', '-big' if big else '-little'] + (isa if media else []) +
        [p('s'), '-o', obj])

    # 1. Disassemble with both tools.
    gnu = disassemble([GNU + 'objdump', '-d', '-m', a.mach, obj])
    llvm = disassemble([os.path.join(a.bin, 'llvm-objdump'), '-d',
                        '--mcpu=' + a.cpu, '--no-print-imm-hex', obj] +
                       llvm_attr)
    dsp = a.mach.endswith('dsp')
    diffs = []
    count = 0
    skipped = set()
    # When GNU reads 4 bytes of a word that is not valid, LLVM reads 2 bytes
    # and then decodes the second word. The script does not compare that.
    second = set()
    for addr in sorted(set(gnu) | set(llvm)):
        g, l = gnu.get(addr), llvm.get(addr)
        if addr in second and g is None:
            continue
        if g is not None:
            g = gnu[addr] = old_gnu_text(g)
        if not media and addr % 2 == 0 and gnu_sh5_bank_bug(
                a.mach, words[addr // 2]):
            skipped.add(addr)
            if l not in ('<unknown>', ''):
                diffs.append((addr, 'not valid', l))
            continue
        if dsp and addr % 2 == 0 and gnu_dsp_bug(words[addr // 2]):
            skipped.add(addr)
            second.add(addr + 2)
            if l not in ('<unknown>', ''):
                diffs.append((addr, 'not valid', l))
            continue
        if g is not None and gnu_invalid(g, dsp) and l in ('<unknown>', ''):
            second.add(addr + 2)
            continue
        count += 1
        if g != l:
            diffs.append((addr, g, l))
    print('%s: disassembled %d instructions, %d differences, %d GNU errors '
          'skipped' % (tag, count, len(diffs), len(skipped)))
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
        if gnu_invalid(t, dsp) or not t or addr in skipped:
            continue
        m = PCREL.match(t)
        if m:
            t = '%s .%+d%s' % (m.group(1), int(m.group(2), 16) - addr,
                               m.group(3))
        m = MEDIA_PCREL.match(t)
        if m:
            # GNU as refuses a ptb to an SHmedia label, and "." is one. The
            # disassembly step checks ptb.
            if m.group(1).startswith('ptb'):
                continue
            t = '%s .%+d,%s' % (m.group(1), int(m.group(2), 16) - addr,
                                m.group(3))
        lines.append((addr, t))
    # GNU objdump prints some instructions of other CPUs (for example the
    # SH4AL-DSP forms on the SH-DSP). Both assemblers must refuse the same
    # lines. The script then removes these lines and assembles again.
    triple = 'sheb-unknown-elf' if big else 'shel-unknown-elf'
    llvm_mc = [os.path.join(a.bin, 'llvm-mc'), '-triple=' + triple,
               '-mcpu=' + a.cpu, '-filetype=obj', '-o', p('rt.o'),
               p('rt.s')] + llvm_attr
    gnu_as = [GNU + 'as', '-big'] + isa + [p('rt.s'), '-o', p('rtg.o')]
    rt_head = '\t.text\n\t.mode SHmedia\n' if media else '\t.text\n'
    first_line = rt_head.count('\n') + 2
    refused = set()
    for attempt in range(2):
        with open(p('rt.s'), 'w') as f:
            f.write(rt_head)
            for i, (addr, t) in enumerate(lines):
                if i not in refused:
                    f.write('\t.org %d\n\t%s\n' % (addr, t))
                else:
                    f.write('\t.org %d\n\n' % addr)
        r = subprocess.run(llvm_mc, capture_output=True, text=True)
        g = subprocess.run(gnu_as, capture_output=True, text=True)
        llvm_bad = {int(m) for m in re.findall(r'rt\.s:(\d+):\d+: error:',
                                               r.stderr)}
        gnu_bad = {int(m) for m in re.findall(r'rt\.s:(\d+): Error:',
                                              g.stderr)}
        if attempt == 0:
            first = (llvm_bad, gnu_bad)
        if not llvm_bad and not gnu_bad:
            break
        # Line 2 * i + first_line of the file is the instruction of line i.
        refused |= {(n - first_line) // 2 for n in llvm_bad | gnu_bad}
    mismatch = first[0] ^ first[1]
    errors = len(mismatch) + len(llvm_bad | gnu_bad)
    if mismatch:
        print('  the assemblers refuse different lines:')
        for n in sorted(mismatch)[:15]:
            print('    %s: llvm %s, gnu %s' % (lines[(n - first_line) // 2][1],
                                              n in first[0], n in first[1]))
    lines = [x for i, x in enumerate(lines) if i not in refused]
    got = text_bytes(p('rt.o'), p('rt.bin'))
    want = text_bytes(p('rtg.o'), p('rtg.bin'))
    if not big:
        # An SHmedia word is one 32-bit value; other code is 16-bit words.
        size = 4 if media else 2
        want = b''.join(want[i:i + size][::-1]
                        for i in range(0, len(want), size))
    bad = 0
    for addr, t in lines:
        n = 4 if media or addr + 2 not in gnu else 2
        if got[addr:addr + n] != want[addr:addr + n]:
            bad += 1
            if bad <= 15:
                print('  %06x %s: llvm %s, gnu %s' %
                      (addr, t, got[addr:addr + n].hex(),
                       want[addr:addr + n].hex()))
    print('%s: assembled %d instructions, %d refused by both, %d errors, '
          '%d byte differences' % (tag, len(lines), len(refused), errors,
                                   bad))
    return 1 if diffs or errors or bad else 0


if __name__ == '__main__':
    sys.exit(main())
