//===- Writer.h -------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_OMF_WRITER_H
#define LLD_OMF_WRITER_H

#include "lld/Common/LLVM.h"
#include "llvm/ADT/DenseMap.h"
#include <cstdint>
#include <vector>

namespace lld::omf {
class Chunk;
struct Group;

/// A segment of the program: the chunks of one name and class from all
/// objects (a public segment), or the chunk of one object (a private one).
class OutputSegment {
public:
  llvm::StringRef name;
  llvm::StringRef className;
  uint8_t combine = 0;
  std::vector<Chunk *> chunks; ///< Segment chunks; each one's COMDATs follow.
  Group *group = nullptr;
  uint32_t addr = 0; ///< The address of the first byte.
  uint32_t size = 0;
  uint16_t frame = 0; ///< The frame: the paragraph of its first byte, or
                      ///< of the first segment packed with it.
  uint32_t align = 1; ///< The alignment of its first chunk.
};

/// The layout of the program, for the map file.
struct Layout {
  std::vector<OutputSegment *> segments; ///< In address order.
  uint16_t entryFrame = 0, entryOffset = 0;
  /// False if the output has no start address (a DLL can have none).
  bool hasEntry = false;
  uint16_t stackFrame = 0, stackOffset = 0;
  uint32_t imageSize = 0; ///< The size of the program in memory.
  uint32_t fileSize = 0;  ///< The size of the output file.
  uint32_t relocations = 0;
  /// NE output: the segment number of each frame, which the map file shows
  /// in place of the frame.
  llvm::DenseMap<uint16_t, uint16_t> frameLabels;
};

/// Lay out the program, apply the fixups and write the output file.
void writeResult();

/// Write the map file.
void writeMapFile(const Layout &layout);
} // namespace lld::omf

#endif
