//===- SymbolTable.cpp ----------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Symbol resolution follows the DOS linkers:
//
//  - Two definitions of a name are an error, except that a "pick any" COMDAT
//    gives way to any other definition. Of two "pick any" COMDATs, the first
//    is kept. A COMDAT that is not kept is dropped with its data.
//  - A definition replaces a communal variable. Two communal variables of
//    one name are one variable, of the larger size.
//  - An archive member is loaded when it defines a name that a reference
//    which is not weak needs. A weak external (WKEXT) does not load members,
//    and resolves to its default when nothing defines the name.
//  - An alias (ALIAS) stands for its target when nothing defines the name.
//  - An import (NE output) defines a name, as the Watcom linkers do: an
//    archive member is not loaded for it, but a definition in an object
//    replaces it. Of two imports of one name, the first is kept.
//
//===----------------------------------------------------------------------===//

#include "SymbolTable.h"
#include "Config.h"
#include "InputFiles.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"

using namespace llvm;
using namespace lld;
using namespace lld::omf;

Symbol *Symbol::resolve() {
  Symbol *sym = this;
  // A chain of aliases ends in a few steps; the limit stops a loop.
  for (int i = 0; i < 16; ++i) {
    if (sym->kind == AliasKind && sym->aliasTarget)
      sym = sym->aliasTarget;
    else if (!sym->isDefined() && sym->weakDefault)
      sym = sym->weakDefault;
    else
      break;
  }
  return sym;
}

Symbol *SymbolTable::find(StringRef name) const {
  auto it = map.find(name);
  return it == map.end() ? nullptr : it->second;
}

Symbol *SymbolTable::insert(StringRef name, ObjFile *file) {
  auto [it, inserted] = map.try_emplace(name, nullptr);
  if (inserted) {
    Symbol *sym = make<Symbol>();
    sym->name = it->first();
    sym->file = file;
    it->second = sym;
    symbols.push_back(sym);
  }
  return it->second;
}

void SymbolTable::markUsed(Symbol *sym) {
  while (sym && !sym->used) {
    sym->used = true;
    if (sym->kind == Symbol::LazyKind) {
      // Loading the member defines the symbol, or reports nothing more.
      sym->kind = Symbol::UndefinedKind;
      sym->archive->fetch(*sym->archiveSymbol);
    }
    sym = sym->kind == Symbol::AliasKind ? sym->aliasTarget : nullptr;
  }
}

Symbol *SymbolTable::addUndefined(StringRef name, ObjFile *file, bool weak) {
  Symbol *sym = insert(name, file);
  if (!weak)
    markUsed(sym);
  return sym;
}

void SymbolTable::reportDuplicate(Symbol *sym, ObjFile *newFile) {
  if (ctx.arg.allowMultipleDefinition)
    return;
  error("duplicate symbol: " + sym->name + "\n>>> defined in " +
        toString(sym->file) + "\n>>> defined in " + toString(newFile));
}

/// Drop a COMDAT that the linker does not keep.
static void discard(Chunk *chunk) {
  if (chunk && chunk->isComdat) {
    chunk->live = false;
    chunk->discarded = true;
  }
}

Symbol *SymbolTable::addDefined(StringRef name, ObjFile *file, Chunk *chunk,
                                uint32_t value, Group *group, bool pickAny) {
  Symbol *sym = insert(name, file);
  switch (sym->kind) {
  case Symbol::DefinedKind:
  case Symbol::AbsoluteKind:
    if (pickAny) {
      // Keep the definition that the linker has.
      discard(chunk);
      return sym;
    }
    if (!sym->pickAny) {
      // The first definition stays (--allow-multiple-definition).
      reportDuplicate(sym, file);
      discard(chunk);
      return sym;
    }
    // This definition replaces a "pick any" COMDAT.
    discard(sym->chunk);
    break;
  case Symbol::UndefinedKind:
  case Symbol::LazyKind:
  case Symbol::CommonKind:
  case Symbol::AliasKind:
  case Symbol::ImportKind:
    break;
  }
  sym->kind = Symbol::DefinedKind;
  sym->file = file;
  sym->chunk = chunk;
  sym->value = value;
  sym->group = group;
  sym->pickAny = pickAny;
  sym->archiveSymbol.reset();
  return sym;
}

Symbol *SymbolTable::addAbsolute(StringRef name, ObjFile *file, uint16_t frame,
                                 uint32_t value) {
  Symbol *sym = insert(name, file);
  if (sym->kind == Symbol::DefinedKind || sym->kind == Symbol::AbsoluteKind) {
    if (!sym->pickAny) {
      reportDuplicate(sym, file);
      return sym;
    }
    discard(sym->chunk);
  }
  sym->kind = Symbol::AbsoluteKind;
  sym->file = file;
  sym->chunk = nullptr;
  sym->frame = frame;
  sym->value = value;
  sym->group = nullptr;
  sym->pickAny = false;
  return sym;
}

Symbol *SymbolTable::addCommon(StringRef name, ObjFile *file, uint32_t size) {
  Symbol *sym = insert(name, file);
  switch (sym->kind) {
  case Symbol::DefinedKind:
  case Symbol::AbsoluteKind:
    // A definition replaces a communal variable.
    return sym;
  case Symbol::CommonKind:
    sym->commonSize = std::max(sym->commonSize, size);
    return sym;
  case Symbol::UndefinedKind:
  case Symbol::LazyKind:
  case Symbol::AliasKind:
  case Symbol::ImportKind:
    break;
  }
  sym->kind = Symbol::CommonKind;
  sym->file = file;
  sym->commonSize = size;
  return sym;
}

void SymbolTable::addLazy(StringRef name, ArchiveFile *archive,
                          const object::Archive::Symbol &archiveSym) {
  Symbol *sym = insert(name, nullptr);
  if (sym->kind != Symbol::UndefinedKind)
    return;
  sym->kind = Symbol::LazyKind;
  sym->archive = archive;
  sym->archiveSymbol = archiveSym;
  // A symbol needed before the archive was read loads the member now.
  if (sym->used) {
    sym->used = false;
    markUsed(sym);
  }
}

void SymbolTable::addAlias(StringRef name, ObjFile *file, StringRef target) {
  Symbol *sym = insert(name, file);
  if (sym->kind != Symbol::UndefinedKind && sym->kind != Symbol::LazyKind)
    return;
  sym->kind = Symbol::AliasKind;
  sym->file = file;
  sym->aliasTarget = insert(target, file);
  if (sym->used) {
    sym->used = false;
    markUsed(sym);
  }
}

void SymbolTable::addImport(StringRef name, StringRef module, StringRef entry,
                            uint16_t ordinal) {
  Symbol *sym = insert(name, nullptr);
  if (sym->kind != Symbol::UndefinedKind && sym->kind != Symbol::LazyKind)
    return;
  sym->kind = Symbol::ImportKind;
  sym->importModule = module;
  sym->importName = ordinal ? StringRef() : (entry.empty() ? name : entry);
  sym->importOrdinal = ordinal;
  sym->archiveSymbol.reset();
}

bool SymbolTable::resolveWeakDefaults() {
  bool loaded = false;
  // Loading a member can add symbols: iterate by index.
  for (size_t i = 0; i < symbols.size(); ++i) {
    Symbol *sym = symbols[i];
    if (sym->isDefined() || sym->kind == Symbol::AliasKind ||
        !sym->weakDefault || sym->weakDefault->used)
      continue;
    markUsed(sym->weakDefault);
    loaded = true;
  }
  return loaded;
}

Group *SymbolTable::getGroup(StringRef name) {
  Group *&g = groupMap[name];
  if (!g) {
    g = make<Group>();
    g->name = groupMap.find(name)->first();
    groups.push_back(g);
  }
  return g;
}
