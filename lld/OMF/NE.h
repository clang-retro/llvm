//===- NE.h -----------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The NE ("new executable") output of 16-bit Windows and OS/2 1.x programs
// and DLLs. The layout of the program (Writer.cpp) gives each NE segment a
// frame of its own: a group, or segments that the linker packs together.
//
//===----------------------------------------------------------------------===//

#ifndef LLD_OMF_NE_H
#define LLD_OMF_NE_H

#include "lld/Common/LLVM.h"
#include "llvm/ADT/DenseMap.h"
#include <cstdint>
#include <vector>

namespace lld::omf {
class Symbol;
struct Layout;

namespace ne {
// The flags of an NE segment.
constexpr uint16_t segData = 0x0001;
constexpr uint16_t segMovable = 0x0010;
constexpr uint16_t segPure = 0x0020;
constexpr uint16_t segPreload = 0x0040;
constexpr uint16_t segReadOnly = 0x0080;
constexpr uint16_t segRelocs = 0x0100;
constexpr uint16_t segConforming = 0x0200;
constexpr uint16_t segLevel3 = 0x0c00;
constexpr uint16_t segDiscard = 0x1000;

// The address types of NE relocations.
constexpr uint8_t addrLowByte = 0;
constexpr uint8_t addrSegment = 2;
constexpr uint8_t addrFarPointer = 3;
constexpr uint8_t addrOffset = 5;
} // namespace ne

/// A relocation in an NE segment, which the loader applies.
struct NERelocation {
  enum Kind : uint8_t { Internal, Import };
  uint8_t addrType; ///< ne::addrSegment, addrFarPointer or addrOffset.
  Kind kind;
  bool additive;   ///< The loader adds to the value in place.
  uint16_t offset; ///< The location in the segment.
  /// Internal: the segment number (1-based), or 0xff for an entry of a
  /// moveable segment; then target is its ordinal, else the offset.
  uint8_t segment = 0;
  uint16_t target = 0;
  const Symbol *import = nullptr; ///< Import: the imported symbol.
};

/// An NE segment: one frame of the layout.
struct NESegment {
  uint16_t frame;    ///< The frame of the layout.
  uint32_t addr;     ///< The address of its first byte in the image.
  uint32_t memSize;  ///< Its size in memory.
  uint32_t fileSize; ///< The size of its data in the file.
  uint16_t flags;
  bool isCode;
  std::vector<NERelocation> relocs;
};

/// An entry point in the entry table.
struct NEEntry {
  uint16_t ordinal;
  uint8_t segment; ///< 1-based.
  uint16_t offset;
  bool exported;
  llvm::StringRef name; ///< Exported entries: the name.
  bool resident;        ///< The name goes in the resident name table.
  bool inNameTable;     ///< False for a private export.
};

/// The NE program: its segments, entries and header values.
struct NEImage {
  std::vector<NESegment> segments;
  llvm::DenseMap<uint16_t, uint8_t> segmentOfFrame; ///< Frame -> 1-based.
  std::vector<NEEntry> entries; ///< By ordinal.
  llvm::DenseMap<std::pair<uint8_t, uint16_t>, uint16_t> movableEntries;
  uint8_t autoData = 0;      ///< The segment of DGROUP, or 0.
  uint8_t entrySegment = 0;  ///< CS of the start address.
  uint16_t entryOffset = 0;  ///< IP.
  uint8_t stackSegment = 0;  ///< SS: the segment of DGROUP, or 0 (DLL).
  uint32_t stackSize = 0;
};

/// Give the frames of the layout their NE segments and flags.
///
/// \param layout The layout, with its frames.
/// \param ne     Set to the segments.
void createNESegments(const Layout &layout, NEImage &ne);

/// Add the exports to the entry table and give them ordinals.
///
/// \param ne       The segments; entries are added.
/// \param location Gives the segment (1-based, 0 if none) and the offset of
///                 a symbol, or reports it as an error.
void addNEExports(NEImage &ne,
                  llvm::function_ref<bool(const Symbol *, uint8_t &,
                                          uint16_t &)>
                      location);

/// Get the ordinal of a moveable entry for a location in a moveable
/// segment, adding the entry if there is none.
uint16_t getMovableEntry(NEImage &ne, uint8_t segment, uint16_t offset);

/// Write the NE file.
///
/// \param ne    The program.
/// \param image The image of the program: the data of the segments.
/// \returns The size of the file, or 0 after an error.
uint32_t writeNE(NEImage &ne, ArrayRef<uint8_t> image);
} // namespace lld::omf

#endif
