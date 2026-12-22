//===- ExeFile.h ------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The parts that the NE, LE and LX writers share: a buffer of
// little-endian values, and the DOS stub at the start of the file.
//
//===----------------------------------------------------------------------===//

#ifndef LLD_OMF_EXEFILE_H
#define LLD_OMF_EXEFILE_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/MathExtras.h"
#include <cstdint>
#include <vector>

namespace lld::omf {
/// A growing buffer of little-endian values.
class Buffer {
public:
  void u8(uint8_t v) { data.push_back(v); }
  void u16(uint16_t v) {
    u8(v);
    u8(v >> 8);
  }
  void u32(uint32_t v) {
    u16(v);
    u16(v >> 16);
  }
  void bytes(llvm::ArrayRef<uint8_t> b) { llvm::append_range(data, b); }
  /// A string with a length byte.
  void pstr(llvm::StringRef s) {
    u8(s.size());
    bytes(llvm::arrayRefFromStringRef(s));
  }
  void pad(size_t align) { data.resize(llvm::alignTo(data.size(), align), 0); }
  void patch16(size_t at, uint16_t v) {
    llvm::support::endian::write16le(&data[at], v);
  }
  void patch32(size_t at, uint32_t v) {
    llvm::support::endian::write32le(&data[at], v);
  }
  size_t size() const { return data.size(); }

  std::vector<uint8_t> data;
};

/// The DOS stub of an NE, LE or LX file: the program of --stub, with its
/// header rewritten so that the offset of the new header fits at 3Ch, or a
/// program that prints a message and exits. Reports an error and returns
/// an empty vector if the --stub file is not a DOS program.
///
/// \param message The message of the default stub, ending in "$".
std::vector<uint8_t> makeStub(llvm::StringRef message);
} // namespace lld::omf

#endif
