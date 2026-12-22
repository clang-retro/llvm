"""Print the fields of a DOS MZ executable, its relocations and its image,
or the bytes of a .COM program, for FileCheck."""

import struct
import sys


def dump_bytes(data, base):
    for i in range(0, len(data), 16):
        line = " ".join("%02x" % b for b in data[i : i + 16])
        print("%05x: %s" % (base + i, line))


def main():
    data = open(sys.argv[1], "rb").read()
    if data[:2] != b"MZ":
        print("COM size=%d" % len(data))
        dump_bytes(data, 0x100)
        return
    fields = struct.unpack("<13H", data[2:28])
    (cblp, cp, crlc, cparhdr, minalloc, maxalloc, ss, sp, csum, ip, cs,
     lfarlc, ovno) = fields
    size = cp * 512 - (512 - cblp if cblp else 0)
    print("MZ size=%d header=%d relocs=%d minalloc=%d maxalloc=%d"
          % (size, cparhdr * 16, crlc, minalloc, maxalloc))
    print("SS:SP=%04x:%04x CS:IP=%04x:%04x" % (ss, sp, cs, ip))
    for i in range(crlc):
        off, seg = struct.unpack_from("<HH", data, lfarlc + 4 * i)
        print("reloc %04x:%04x" % (seg, off))
    dump_bytes(data[cparhdr * 16 : size], 0)


main()
