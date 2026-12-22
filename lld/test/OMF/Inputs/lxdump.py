#!/usr/bin/env python3
"""Print the parts of a 32-bit LE or LX executable (DOS extenders, OS/2
2.x) as text, for the tests of lld's LE and LX writer.

    lxdump.py FILE [--data] [--fixups]

Prints the header, the object table with the pages of each object, the
entry table, the name tables and the import modules. With --fixups, also
prints the fixups of each page. With --data, also prints the bytes of
each page in hexadecimal.
"""
import struct
import sys

OBJ_FLAGS = [(0x0001, "read"), (0x0002, "write"), (0x0004, "exec"),
             (0x0008, "resource"), (0x0010, "discardable"),
             (0x0020, "shared"), (0x0040, "preload"), (0x0080, "invalid"),
             (0x0100, "zerofill"), (0x0200, "resident"),
             (0x1000, "alias16"), (0x2000, "big"), (0x4000, "conforming"),
             (0x8000, "iopl")]
SRC = {0x00: "byte", 0x02: "selector", 0x03: "far16", 0x05: "offset16",
       0x06: "far32", 0x07: "offset32", 0x08: "rel32"}


def u8(d, o):
    return d[o]


def u16(d, o):
    return struct.unpack_from("<H", d, o)[0]


def u32(d, o):
    return struct.unpack_from("<I", d, o)[0]


def pstr(d, o):
    """A string with a length byte, at o."""
    return d[o + 1:o + 1 + d[o]].decode("latin-1")


def names(d, o, end=None):
    """The (name, ordinal) entries of a name table at o."""
    out = []
    while (end is None or o < end) and d[o]:
        n = d[o]
        out.append((pstr(d, o), u16(d, o + 1 + n)))
        o += 3 + n
    return out


def fixups(d, o, end, imports):
    """The fixup records from o to end, as text."""
    out = []
    while o < end:
        src, flags = d[o], d[o + 1]
        o += 2
        if src & 0x20:
            raise SystemExit("source lists are not supported")
        srcoff = struct.unpack_from("<h", d, o)[0]
        o += 2
        kind = flags & 3
        wide = flags & 0x40
        if kind in (0, 3):
            obj = u16(d, o) if wide else d[o]
            o += 2 if wide else 1
            if kind == 0:
                if (src & 0x0F) == 0x02:
                    target = f"obj {obj}"
                else:
                    off = u32(d, o) if flags & 0x10 else u16(d, o)
                    o += 4 if flags & 0x10 else 2
                    target = f"obj {obj}:{off:x}"
            else:
                target = f"entry {obj}"
        else:
            mod = u16(d, o) if wide else d[o]
            o += 2 if wide else 1
            if kind == 1:
                if flags & 0x80:
                    proc = d[o]
                    o += 1
                elif flags & 0x10:
                    proc = u32(d, o)
                    o += 4
                else:
                    proc = u16(d, o)
                    o += 2
                target = f"import {imports[mod - 1]}.{proc}"
            else:
                noff = u32(d, o) if flags & 0x10 else u16(d, o)
                o += 4 if flags & 0x10 else 2
                target = f"import {imports[mod - 1]}.@{noff:x}"
        if flags & 0x04:
            add = u32(d, o) if flags & 0x20 else u16(d, o)
            o += 4 if flags & 0x20 else 2
            target += f" + {add:#x}"
        out.append(f"{SRC.get(src & 0x0F, hex(src))} at {srcoff & 0xffff:03x}"
                   f" -> {target}")
    return out


def main():
    path = sys.argv[1]
    show_data = "--data" in sys.argv[2:]
    show_fixups = "--fixups" in sys.argv[2:] or show_data
    d = open(path, "rb").read()
    assert d[:2] == b"MZ", "not an MZ file"
    base = u32(d, 0x3C)
    sig = d[base:base + 2].decode("latin-1")
    assert sig in ("LE", "LX"), "not an LE or LX file"
    lx = sig == "LX"
    h = lambda o: u32(d, base + o)
    hw = lambda o: u16(d, base + o)
    print(f"{sig} stub={base} cpu={hw(0x08)} os={hw(0x0A)} "
          f"flags={h(0x10):08x}")
    print(f"pages={h(0x14)} pagesize={h(0x28)} "
          f"{'shift' if lx else 'lastpage'}={h(0x2C)}")
    print(f"EIP={h(0x18)}:{h(0x1C):x} ESP={h(0x20)}:{h(0x24):x} "
          f"autodata={h(0x94)} heap={h(0xA8):#x}"
          + (f" stack={h(0xAC):#x}" if lx else ""))
    print(f"objects={h(0x44)} imports={h(0x74)} preload={h(0x84)} "
          f"resources={h(0x54)}")
    shift = h(0x2C) if lx else 0
    pages_at = h(0x80)
    page_size = h(0x28)
    imports = []
    o = base + h(0x70)
    for _ in range(h(0x74)):
        imports.append(pstr(d, o))
        o += 1 + d[o]
    fpt = base + h(0x68)
    frt = base + h(0x6C)
    for i in range(h(0x44)):
        e = base + h(0x40) + 24 * i
        vsize, reloc, flags, first, count = struct.unpack_from("<5I", d, e)
        fl = " ".join(n for b, n in OBJ_FLAGS if flags & b)
        print(f"object {i + 1}: size={vsize:#x} base={reloc:#x} "
              f"pages={count} {fl}")
        for p in range(first, first + count):
            if lx:
                po, psize, pflags = struct.unpack_from(
                    "<IHH", d, base + h(0x48) + 8 * (p - 1))
                at = pages_at + (po << shift)
                print(f"  page {p}: file={at:#x} size={psize:#x} "
                      f"flags={pflags}")
            else:
                e2 = base + h(0x48) + 4 * (p - 1)
                num = (d[e2] << 16) | (d[e2 + 1] << 8) | d[e2 + 2]
                at = pages_at + (num - 1) * page_size
                psize = page_size if num < h(0x14) else h(0x2C)
                # Pages are full but for the last; show the object's bytes.
                psize = min(psize, vsize - (p - first) * page_size)
                print(f"  page {p}: file={at:#x} size={psize:#x} "
                      f"flags={d[e2 + 3]}")
            if show_fixups:
                start, end = u32(d, fpt + 4 * (p - 1)), u32(d, fpt + 4 * p)
                for line in fixups(d, frt + start, frt + end, imports):
                    print("    " + line)
            if show_data:
                for j in range(0, psize, 16):
                    row = d[at + j:at + min(j + 16, psize)]
                    print(f"    {j:04x}: {row.hex(' ')}")
    # The entry table: bundles of a count, a type and an object number.
    o = base + h(0x5C)
    ordinal = 1
    while d[o]:
        count, kind = d[o], d[o + 1]
        o += 2
        if kind == 0:
            ordinal += count
            continue
        obj = u16(d, o)
        o += 2
        for _ in range(count):
            if kind == 3:
                flags, off = d[o], u32(d, o + 1)
                o += 5
                print(f"entry {ordinal}: {obj}:{off:x} flags={flags:02x}")
            elif kind == 1:
                flags, off = d[o], u16(d, o + 1)
                o += 3
                print(f"entry {ordinal}: 16-bit {obj}:{off:x} "
                      f"flags={flags:02x}")
            else:
                raise SystemExit(f"entry type {kind} is not supported")
            ordinal += 1
    for name, ordn in names(d, base + h(0x58)):
        print(f"resident {ordn}: {name}")
    if h(0x88):
        for name, ordn in names(d, h(0x88), h(0x88) + h(0x8C)):
            print(f"nonresident {ordn}: {name}")
    for i, m in enumerate(imports):
        print(f"module {i + 1}: {m}")


if __name__ == "__main__":
    main()
