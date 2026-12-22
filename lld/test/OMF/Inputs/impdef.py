#!/usr/bin/env python3
"""Add IMPDEF comments to an OMF object, for the tests of imports from
objects (import libraries of the OMF kind put them in their members).

    impdef.py IN OUT NAME=MODULE.ORDINAL|NAME=MODULE.ENTRY ...

Each IMPDEF goes before the MODEND record, which ends the object.
"""
import struct
import sys


def pstr(s):
    """A string with a length byte."""
    return bytes([len(s)]) + s.encode()


def impdef(spec):
    """The COMENT record (class A0h, subtype 1) of one import."""
    name, target = spec.split("=")
    module, entry = target.split(".")
    if entry.isdigit():
        body = b"\x01" + pstr(name) + pstr(module) + struct.pack("<H",
                                                                  int(entry))
    else:
        body = b"\x00" + pstr(name) + pstr(module) + pstr(entry)
    data = b"\x00\xa0\x01" + body
    # The length counts the data and the checksum byte (0: not checked).
    return b"\x88" + struct.pack("<H", len(data) + 1) + data + b"\x00"


def main():
    d = open(sys.argv[1], "rb").read()
    pos = 0
    out = b""
    while pos < len(d):
        kind = d[pos]
        size = struct.unpack_from("<H", d, pos + 1)[0]
        if kind in (0x8A, 0x8B):
            out += b"".join(impdef(s) for s in sys.argv[3:])
        out += d[pos:pos + 3 + size]
        pos += 3 + size
    open(sys.argv[2], "wb").write(out)


if __name__ == "__main__":
    main()
