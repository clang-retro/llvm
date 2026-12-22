//===- ExeFile.cpp --------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "ExeFile.h"
#include "Config.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/Support/MemoryBuffer.h"

using namespace llvm;
using namespace llvm::support;
using namespace lld;
using namespace lld::omf;

/// The default stub: a DOS program that prints a message and exits.
static std::vector<uint8_t> defaultStub(StringRef msg) {
  Buffer b;
  b.u16(0x5a4d); // MZ
  b.u16(0);      // Bytes in the last page: patched below.
  b.u16(0);      // Pages: patched below.
  b.u16(0);      // Relocations.
  b.u16(4);      // Header paragraphs.
  b.u16(0);      // Minimum extra paragraphs.
  b.u16(0xffff); // Maximum extra paragraphs.
  b.u16(0);      // SS.
  b.u16(0xb8);   // SP.
  b.u16(0);      // Checksum.
  b.u16(0);      // IP.
  b.u16(0);      // CS.
  b.u16(0x40);   // The relocations start at 40h: an NE file follows.
  b.pad(0x40);
  // push cs; pop ds; mov dx, msg; mov ah, 9; int 21h; mov ax, 4c01h; int 21h
  const uint8_t code[] = {0x0e, 0x1f, 0xba, 0x0e, 0x00, 0xb4, 0x09,
                          0xcd, 0x21, 0xb8, 0x01, 0x4c, 0xcd, 0x21};
  b.bytes(code);
  b.bytes(arrayRefFromStringRef(msg));
  b.pad(16);
  b.patch16(2, b.size() % 512);
  b.patch16(4, divideCeil(b.size(), 512));
  return b.data;
}

/// Read a DOS program to use as the stub. Its header is rewritten so that
/// it has room for the offset of the NE header at 3Ch.
static std::vector<uint8_t> readStub(StringRef path) {
  ErrorOr<std::unique_ptr<MemoryBuffer>> mb = MemoryBuffer::getFile(path);
  if (!mb) {
    error("cannot open stub " + path + ": " + mb.getError().message());
    return {};
  }
  ArrayRef<uint8_t> d = arrayRefFromStringRef((*mb)->getBuffer());
  if (d.size() < 0x1c || d[0] != 'M' || d[1] != 'Z') {
    error(path + ": the stub is not a DOS MZ program");
    return {};
  }
  uint16_t lastPage = endian::read16le(&d[2]), pages = endian::read16le(&d[4]);
  uint16_t nrelocs = endian::read16le(&d[6]),
           hdrParas = endian::read16le(&d[8]);
  uint16_t relocAt = endian::read16le(&d[0x18]);
  uint32_t fileSize = pages * 512 - (lastPage ? 512 - lastPage : 0);
  uint32_t codeStart = hdrParas * 16;
  if (fileSize > d.size() || codeStart > fileSize ||
      relocAt + nrelocs * 4u > d.size()) {
    error(path + ": the stub is not a valid DOS MZ program");
    return {};
  }
  Buffer b;
  b.bytes(d.take_front(0x1c));
  b.pad(0x40);
  b.patch16(0x18, 0x40);
  b.bytes(d.slice(relocAt, nrelocs * 4));
  b.pad(16);
  b.patch16(8, b.size() / 16);
  b.bytes(d.slice(codeStart, fileSize - codeStart));
  b.patch16(2, b.size() % 512);
  b.patch16(4, divideCeil(b.size(), 512));
  b.pad(16);
  return b.data;
}

std::vector<uint8_t> lld::omf::makeStub(StringRef message) {
  return ctx.arg.stub.empty() ? defaultStub(message) : readStub(ctx.arg.stub);
}
