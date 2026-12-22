//===- SymbolTable.h --------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The global symbol table of the OMF linker. It resolves each name to one
// definition, loads archive members that define needed names, and keeps one
// copy of each COMDAT.
//
//===----------------------------------------------------------------------===//

#ifndef LLD_OMF_SYMBOLTABLE_H
#define LLD_OMF_SYMBOLTABLE_H

#include "Symbols.h"
#include "llvm/ADT/StringMap.h"
#include <vector>

namespace lld::omf {
class SymbolTable {
public:
  /// Get the symbol of a name, or nullptr.
  Symbol *find(llvm::StringRef name) const;

  /// Add a reference to name from file. A reference that is not weak loads
  /// the archive member that defines the name.
  Symbol *addUndefined(llvm::StringRef name, ObjFile *file, bool weak);
  /// Add a definition in a chunk. A COMDAT that loses to another definition
  /// of the name is dropped.
  Symbol *addDefined(llvm::StringRef name, ObjFile *file, Chunk *chunk,
                     uint32_t value, Group *group, bool pickAny);
  Symbol *addAbsolute(llvm::StringRef name, ObjFile *file, uint16_t frame,
                      uint32_t value);
  Symbol *addCommon(llvm::StringRef name, ObjFile *file, uint32_t size);
  void addLazy(llvm::StringRef name, ArchiveFile *archive,
               const llvm::object::Archive::Symbol &sym);
  void addAlias(llvm::StringRef name, ObjFile *file, llvm::StringRef target);
  /// Add an import from a DLL: by ordinal, or by entry name if ordinal is 0.
  /// A definition in an object replaces it, and it keeps archive members
  /// from being loaded for the name.
  void addImport(llvm::StringRef name, llvm::StringRef module,
                 llvm::StringRef entry, uint16_t ordinal);

  /// Mark a symbol as needed: load its archive member, and the target of an
  /// alias.
  void markUsed(Symbol *sym);

  /// Resolve the weak externals that nothing defines to their defaults,
  /// loading the members that define the defaults. Returns true if it
  /// loaded a member, which can add new symbols.
  bool resolveWeakDefaults();

  /// Get the group of a name, creating it.
  Group *getGroup(llvm::StringRef name);

  /// All global symbols, in the order the linker first saw them.
  std::vector<Symbol *> symbols;
  /// The groups, in the order the linker first saw them.
  std::vector<Group *> groups;
  /// The group of each segment name, from the GRPDEF records.
  llvm::StringMap<Group *> segmentGroups;

private:
  Symbol *insert(llvm::StringRef name, ObjFile *file);
  void reportDuplicate(Symbol *sym, ObjFile *newFile);

  llvm::StringMap<Symbol *> map;
  llvm::StringMap<Group *> groupMap;
};
} // namespace lld::omf

#endif
