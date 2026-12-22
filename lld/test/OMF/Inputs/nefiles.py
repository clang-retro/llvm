#!/usr/bin/env python3
"""Write the input files of ne-options.s.

    nefiles.py DIR

DIR/r.res is a 16-bit resource file: two menus (type 4) with numbers and
a resource of type MYTYPE named HELLO. DIR/stub.exe is a DOS program of
80 bytes: a 64-byte MZ header and the code that ends the program.
"""
import os
import struct
import sys


def resource(rtype, name, data):
    """One resource of a 16-bit .res file: its type, its name, its flags
    (moveable, pure) and its size, then the data."""

    def ident(x):
        if isinstance(x, int):
            return b"\xff" + struct.pack("<H", x)
        return x.encode() + b"\0"

    return ident(rtype) + ident(name) + struct.pack("<HI", 0x30,
                                                     len(data)) + data


def main():
    out = sys.argv[1]
    with open(os.path.join(out, "r.res"), "wb") as f:
        f.write(resource(4, 1, b"MENU") + resource("MYTYPE", "HELLO", b"abc")
                + resource(4, 2, b"M2"))
    header = bytearray(64)
    header[0:2] = b"MZ"
    # Bytes in the last page, pages, relocations, header paragraphs,
    # minalloc, maxalloc, SS, SP, checksum, IP, CS, relocation table.
    struct.pack_into("<12H", header, 2, 0x50, 1, 0, 4, 0, 0xFFFF, 0, 0xB8,
                     0, 0, 0, 0x40)
    with open(os.path.join(out, "stub.exe"), "wb") as f:
        f.write(bytes(header) + b"\xb4\x4c\xcd\x21" + bytes(12))


if __name__ == "__main__":
    main()
