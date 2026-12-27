//===- InputFiles.cpp -----------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "InputFiles.h"
#include "Config.h"
#include "SymbolTable.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"
#include "llvm/BinaryFormat/Magic.h"

using namespace llvm;
using namespace llvm::object;
using namespace lld;
using namespace lld::omf;

std::string lld::toString(const InputFile *file) {
  if (!file)
    return "<internal>";
  if (const auto *obj = dyn_cast<ObjFile>(file))
    return obj->toString();
  return std::string(file->getName());
}

std::string ObjFile::toString() const {
  if (archiveName.empty())
    return std::string(getName());
  return (archiveName + "(" + getName() + ")").str();
}

std::string Chunk::getDisplayName() const {
  return (lld::toString(file) + ":" + (isComdat ? "COMDAT " : "") + name).str();
}

/// True for the classes whose segments hold no initialized data: BSS (and
/// FAR_BSS and the like) and STACK.
static bool isUninitializedClass(StringRef className) {
  return className.ends_with_insensitive("BSS") ||
         className.equals_insensitive("STACK");
}

ObjFile::ObjFile(MemoryBufferRef m, StringRef archive) : InputFile(ObjKind, m) {
  archiveName = archive.str();
}

void ObjFile::parse() {
  Expected<std::unique_ptr<OMFObjectFile>> objOrErr = OMFObjectFile::create(mb);
  if (!objOrErr) {
    error(toString() + ": " + llvm::toString(objOrErr.takeError()));
    return;
  }
  obj = std::move(*objOrErr);
  SymbolTable &symtab = *ctx.symtab;

  // Groups, and the group of each segment name.
  for (StringRef name : obj->groups())
    groups.push_back(name.empty() ? nullptr : symtab.getGroup(name));

  // A chunk for each segment.
  for (const OMFObjectFile::Segment &seg : obj->segments()) {
    Chunk *c = make<Chunk>();
    c->file = this;
    c->name = seg.Name;
    c->className = seg.Class;
    c->data = seg.Data;
    c->relocs = seg.Relocs;
    c->size = seg.Size;
    c->align = seg.Align ? seg.Align : 256;
    c->combine = seg.Combine;
    c->hasData = seg.HasData;
    c->absolute = seg.Absolute;
    c->frame = seg.Frame;
    if (seg.Absolute && seg.HasData)
      error(toString() + ": data in absolute segment " + seg.Name +
            " is not supported");
    segments.push_back(c);
    if (seg.Group.empty())
      continue;
    Group *&g = symtab.segmentGroups[seg.Name];
    Group *mine = symtab.getGroup(seg.Group);
    if (g && g != mine)
      warn(toString() + ": segment " + seg.Name + " is in group " + mine->name +
           " and in group " + g->name + "; using " + g->name);
    else
      g = mine;
  }

  // A chunk for each COMDAT, placed after the segment chunk that holds it.
  for (const OMFObjectFile::Comdat &cd : obj->comdats()) {
    Chunk *c = make<Chunk>();
    c->file = this;
    c->name = cd.Name;
    c->isComdat = true;
    c->data = cd.Data;
    c->relocs = cd.Relocs;
    c->size = cd.Data.size();
    if (cd.Segment < 0) {
      error(toString() + ": COMDAT " + cd.Name +
            " has no explicit segment, which is not supported");
      c->live = false;
    } else {
      Chunk *base = segments[cd.Segment];
      c->base = base;
      c->className = base->className;
      c->combine = base->combine;
      c->align = cd.Align ? cd.Align : base->align;
      c->hasData = !isUninitializedClass(base->className);
      base->comdats.push_back(c);
    }
    comdats.push_back(c);
  }

  // The IMPDEF comments define names, as import directives do; the EXPDEF
  // comments add exports (NE output).
  for (const OMFObjectFile::Import &imp : obj->imports())
    symtab.addImport(imp.Name, imp.Module, imp.Entry, imp.Ordinal);
  for (const OMFObjectFile::Export &exp : obj->exports())
    ctx.exports.push_back({exp.Name, exp.Internal, exp.Ordinal, exp.Resident,
                           /*isPrivate=*/false, exp.ParamWords});

  // Definitions first, so that local references below find them.
  ArrayRef<OMFObjectFile::Symbol> syms = obj->symbols_list();
  symbols.assign(syms.size(), nullptr);
  for (size_t i = 0, e = syms.size(); i != e; ++i) {
    const OMFObjectFile::Symbol &s = syms[i];
    bool isAlias = !s.AliasOf.empty();
    switch (s.Kind) {
    case OMFObjectFile::SK_Defined: {
      Chunk *c = s.Comdat >= 0 ? comdats[s.Comdat] : segments[s.Segment];
      // A COMDAT of selection 0 ("no match") is unique, like a PUBDEF.
      // An alias of a COMDAT is kept or dropped with it.
      bool pickAny = s.Comdat >= 0 && obj->comdats()[s.Comdat].Selection != 0;
      Group *g = s.Group < groups.size() ? groups[s.Group] : nullptr;
      if (s.Local) {
        Symbol *sym = make<Symbol>();
        sym->name = s.Name;
        sym->kind = Symbol::DefinedKind;
        sym->file = this;
        sym->chunk = c;
        sym->value = s.Value;
        sym->group = g;
        localSymbols[s.Name] = sym;
        symbols[i] = sym;
      } else {
        symbols[i] = symtab.addDefined(s.Name, this, c, s.Value, g, pickAny);
      }
      break;
    }
    case OMFObjectFile::SK_Absolute:
      if (isAlias) {
        symtab.addAlias(s.Name, this, s.AliasOf);
        symbols[i] = symtab.find(s.Name);
      } else if (s.Comdat >= 0) {
        // Reported above: a COMDAT without a segment.
      } else if (s.Local) {
        Symbol *sym = make<Symbol>();
        sym->name = s.Name;
        sym->kind = Symbol::AbsoluteKind;
        sym->file = this;
        sym->frame = s.Frame;
        sym->value = s.Value;
        localSymbols[s.Name] = sym;
        symbols[i] = sym;
      } else {
        symbols[i] = symtab.addAbsolute(s.Name, this, s.Frame, s.Value);
      }
      break;
    case OMFObjectFile::SK_Common:
      if (s.Local)
        error(toString() + ": local communal variable " + s.Name +
              " is not supported");
      symbols[i] = symtab.addCommon(s.Name, this, s.CommonSize);
      break;
    case OMFObjectFile::SK_Undefined:
      break;
    }
  }

  // References. A local one (LEXTDEF) names a local symbol of this object.
  for (size_t i = 0, e = syms.size(); i != e; ++i) {
    const OMFObjectFile::Symbol &s = syms[i];
    if (s.Kind != OMFObjectFile::SK_Undefined)
      continue;
    if (s.Local) {
      auto it = localSymbols.find(s.Name);
      if (it == localSymbols.end()) {
        error(toString() + ": undefined local symbol: " + s.Name);
        symbols[i] = symtab.addUndefined(s.Name, this, /*weak=*/true);
      } else {
        symbols[i] = it->second;
      }
      continue;
    }
    symbols[i] = symtab.addUndefined(s.Name, this, s.WeakDefault >= 0);
  }

  // The defaults of the weak externals.
  for (size_t i = 0, e = syms.size(); i != e; ++i)
    if (syms[i].WeakDefault >= 0 && symbols[i] && !symbols[i]->weakDefault)
      symbols[i]->weakDefault = symbols[syms[i].WeakDefault];
}

void ArchiveFile::parse() {
  Error err = Error::success();
  file = std::make_unique<Archive>(mb, err);
  if (err) {
    error(lld::toString(this) + ": " + llvm::toString(std::move(err)));
    return;
  }
  if (!file->hasSymbolTable()) {
    error(lld::toString(this) +
          ": archive has no symbol table; run llvm-ranlib on it");
    return;
  }
  for (const Archive::Symbol &sym : file->symbols())
    ctx.symtab->addLazy(sym.getName(), this, sym);
}

void ArchiveFile::fetch(const Archive::Symbol &sym) {
  Expected<Archive::Child> c = sym.getMember();
  if (!c) {
    error(lld::toString(this) + ": could not get the member for symbol " +
          sym.getName() + ": " + llvm::toString(c.takeError()));
    return;
  }
  if (!seen.insert(c->getChildOffset()).second)
    return;
  Expected<MemoryBufferRef> mbOrErr = c->getMemoryBufferRef();
  if (!mbOrErr) {
    error(lld::toString(this) + ": " + llvm::toString(mbOrErr.takeError()));
    return;
  }
  auto *obj = make<ObjFile>(*mbOrErr, getName());
  ctx.objects.push_back(obj);
  obj->parse();
}

InputFile *lld::omf::createInputFile(MemoryBufferRef mb) {
  switch (identify_magic(mb.getBuffer())) {
  case file_magic::archive:
    return make<ArchiveFile>(mb);
  case file_magic::omf_object:
    return make<ObjFile>(mb);
  case file_magic::bitcode:
    error(mb.getBufferIdentifier() + ": LLVM bitcode (LTO) needs "
                                     "--format=le or --format=lx");
    return nullptr;
  default:
    error(mb.getBufferIdentifier() + ": unknown file type; the OMF linker "
                                     "takes OMF objects and archives of them");
    return nullptr;
  }
}
