#!/usr/bin/env python3
"""Print the parts of a 16-bit NE executable (Windows or OS/2 1.x) as text,
for the tests of lld's NE writer.

    nedump.py FILE [--data]

Prints the header, the segment table with each segment's relocations, the
entry table, the name tables, the module references and the resources.
With --data, also prints the bytes of each segment in hexadecimal.
"""
import struct
import sys

SEG_FLAGS = [(0x0001, "data"), (0x0010, "moveable"), (0x0020, "shared"),
             (0x0040, "preload"), (0x0080, "readonly"), (0x0100, "relocs"),
             (0x0200, "conforming"), (0x1000, "discardable"),
             (0x2000, "32bit")]
ADDR = {0: "lobyte", 2: "segment", 3: "far", 5: "offset", 11: "far48",
        13: "offset32"}


def u8(d, o):
    return d[o]


def u16(d, o):
    return struct.unpack_from("<H", d, o)[0]


def u32(d, o):
    return struct.unpack_from("<I", d, o)[0]


def pstr(d, o):
    """A string with a length byte, at o."""
    return d[o + 1:o + 1 + d[o]].decode("latin-1")


def names(d, o):
    """The (name, ordinal) entries of a name table at o."""
    out = []
    while d[o]:
        n = d[o]
        out.append((pstr(d, o), u16(d, o + 1 + n)))
        o += 3 + n
    return out


def main():
    path = sys.argv[1]
    show_data = "--data" in sys.argv[2:]
    d = open(path, "rb").read()
    assert d[:2] == b"MZ", "not an MZ file"
    ne = u32(d, 0x3C)
    assert d[ne:ne + 2] == b"NE", "not an NE file"
    h = lambda o: u16(d, ne + o)
    print(f"stub={ne} linker={d[ne + 2]}.{d[ne + 3]}")
    print(f"flags={h(0x0C):04x} autodata={h(0x0E)} heap={h(0x10):#x} "
          f"stack={h(0x12):#x}")
    print(f"CS:IP={h(0x16)}:{h(0x14):04x} SS:SP={h(0x1A)}:{h(0x18):04x}")
    nseg, nmod, align = h(0x1C), h(0x1E), h(0x32) or 9
    print(f"segments={nseg} modules={nmod} movable={h(0x30)} align={align} "
          f"resources={h(0x34)}")
    print(f"os={d[ne + 0x36]} other={d[ne + 0x37]:02x} "
          f"expver={d[ne + 0x3F]}.{d[ne + 0x3E]:02d}")
    segtab, restab, restab_end = ne + h(0x22), ne + h(0x24), ne + h(0x26)
    modtab, imptab, enttab = ne + h(0x28), ne + h(0x2A), ne + h(0x04)
    nonres = u32(d, ne + 0x2C)

    for i in range(nseg):
        off, size, flags, minalloc = struct.unpack_from("<HHHH", d,
                                                        segtab + 8 * i)
        attrs = [n for b, n in SEG_FLAGS if flags & b]
        attrs.append(f"dpl{(flags >> 10) & 3}")
        start = off << align
        length = size or (0x10000 if off else 0)
        print(f"segment {i + 1}: file={start:#x} size={length:#x} "
              f"min={minalloc or 0x10000:#x} {' '.join(attrs)}")
        if show_data and off:
            body = d[start:start + length]
            for j in range(0, len(body), 16):
                print(f"  {j:04x}: " +
                      " ".join(f"{b:02x}" for b in body[j:j + 16]))
        if flags & 0x0100 and off:
            p = start + length
            for j in range(u16(d, p)):
                at, rt, where, a, b = struct.unpack_from("<BBHHH", d,
                                                         p + 2 + 8 * j)
                kind = rt & 3
                add = " additive" if rt & 4 else ""
                if kind == 0:
                    tgt = (f"entry {b}" if a & 0xFF == 0xFF
                           else f"seg {a & 0xFF}:{b:04x}")
                elif kind == 1:
                    tgt = f"import {a}.{b}"
                elif kind == 2:
                    tgt = f"import {a}.{pstr(d, imptab + b)}"
                else:
                    tgt = f"osfixup {a}"
                print(f"  reloc {ADDR.get(at, at)} at {where:04x} -> "
                      f"{tgt}{add}")

    o, ordinal = enttab, 1
    while d[o]:
        count, kind = d[o], d[o + 1]
        o += 2
        if kind == 0:
            ordinal += count
            continue
        for _ in range(count):
            if kind == 0xFF:
                flags, seg, off = d[o], d[o + 3], u16(d, o + 4)
                o += 6
                print(f"entry {ordinal}: moveable {seg}:{off:04x} "
                      f"flags={flags:02x}")
            else:
                flags, off = d[o], u16(d, o + 1)
                o += 3
                print(f"entry {ordinal}: fixed {kind}:{off:04x} "
                      f"flags={flags:02x}")
            ordinal += 1

    for name, ordinal in names(d, ne + h(0x26)):
        print(f"resident {ordinal}: {name}")
    if nonres:
        for name, ordinal in names(d, nonres):
            print(f"nonresident {ordinal}: {name}")
    for i in range(nmod):
        print(f"module {i + 1}: {pstr(d, imptab + u16(d, modtab + 2 * i))}")

    if restab != restab_end:
        shift = u16(d, restab)
        o = restab + 2
        while u16(d, o):
            tid, count = u16(d, o), u16(d, o + 2)
            tname = (str(tid & 0x7FFF) if tid & 0x8000
                     else pstr(d, restab + tid))
            o += 8
            for _ in range(count):
                roff, rlen, rflags, rid = struct.unpack_from("<HHHH", d, o)
                rname = (str(rid & 0x7FFF) if rid & 0x8000
                         else pstr(d, restab + rid))
                print(f"resource {tname}/{rname}: file={roff << shift:#x} "
                      f"size={rlen << shift:#x} flags={rflags:04x}")
                o += 12


if __name__ == "__main__":
    main()
