//===- Symbols.h ------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The symbols of the OMF linker, and the groups (such as DGROUP) that give a
// symbol its frame.
//
//===----------------------------------------------------------------------===//

#ifndef LLD_OMF_SYMBOLS_H
#define LLD_OMF_SYMBOLS_H

#include "lld/Common/LLVM.h"
#include "llvm/Object/Archive.h"
#include <optional>
#include <vector>

namespace lld::omf {
class ArchiveFile;
class Chunk;
class ObjFile;
class OutputSegment;

/// A group of segments that share one frame, such as DGROUP.
struct Group {
  llvm::StringRef name;
  std::vector<OutputSegment *> segments; ///< In address order.
  uint32_t addr = 0;  ///< The address of the frame: a multiple of 16.
  uint16_t frame = 0; ///< The paragraph number of the frame.
};

/// A global symbol, or a local symbol of one object (LPUBDEF and LCOMDAT).
class Symbol {
public:
  enum Kind : uint8_t {
    UndefinedKind, ///< Referred to, not defined yet.
    DefinedKind,   ///< Defined in a chunk.
    AbsoluteKind,  ///< Defined as a frame and an offset (PUBDEF segment 0).
    CommonKind,    ///< A communal variable (COMDEF).
    LazyKind,      ///< Defined by an archive member not loaded yet.
    AliasKind,     ///< Another name for aliasTarget (ALIAS).
    ImportKind,    ///< Imported from a DLL (NE output only).
  };

  llvm::StringRef name;
  Kind kind = UndefinedKind;
  /// The object that defines the symbol, or the first one that refers to it.
  ObjFile *file = nullptr;

  /// DefinedKind: the chunk and the offset in it. AbsoluteKind: the offset.
  Chunk *chunk = nullptr;
  uint32_t value = 0;
  /// The group of the PUBDEF or COMDAT: then the frame of the symbol is the
  /// frame of the group, not of its segment.
  Group *group = nullptr;
  uint16_t frame = 0;      ///< AbsoluteKind: the frame number.
  uint32_t commonSize = 0; ///< CommonKind: the size in bytes.

  /// Defined by a "pick any" COMDAT: another definition replaces it.
  bool pickAny = false;
  /// A reference that is not weak was seen: the symbol must be defined.
  bool used = false;
  /// A weak external (WKEXT) resolves to this when nothing defines it.
  Symbol *weakDefault = nullptr;
  /// AliasKind: the symbol that the name stands for.
  Symbol *aliasTarget = nullptr;

  /// ImportKind: the DLL, and the name or ordinal of the entry in it.
  llvm::StringRef importModule;
  llvm::StringRef importName;
  uint16_t importOrdinal = 0;
  /// ImportKind: a live fixup refers to it, so its module is needed.
  bool importUsed = false;

  /// LazyKind: the archive and its symbol table entry.
  ArchiveFile *archive = nullptr;
  std::optional<llvm::object::Archive::Symbol> archiveSymbol;

  bool isDefined() const {
    return kind == DefinedKind || kind == AbsoluteKind || kind == CommonKind ||
           kind == ImportKind;
  }
  bool isUndefined() const { return kind == UndefinedKind; }

  /// Follow aliases and the default of a weak external to the symbol that
  /// defines the name. Returns the symbol itself if nothing else does.
  Symbol *resolve();
};
} // namespace lld::omf

#endif
