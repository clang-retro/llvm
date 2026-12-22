//===- LXWriter.cpp -------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Links i386 ELF objects into an LE file (DOS extenders such as DOS/32A) or
// an LX file (OS/2 2.x and later), as JWlink does with "format os2 le" and
// "format os2 lx".
//
// The link has two steps:
//
//  1. lld's ELF linker links the objects into a static ELF executable, with
//     a linker script that this file writes. It keeps the relocations in
//     the output (--emit-relocs). Code and read-only data go in one PT_LOAD
//     segment at 10000h, and the data, the BSS and the stack in a second
//     one at the next 64 KiB boundary. Each imported symbol is defined, if
//     the program uses it and nothing else defines it, as an absolute
//     symbol (PROVIDE), so that the ELF linker can resolve it.
//  2. This file writes each PT_LOAD segment as an object of the LE or LX
//     file, in pages of 4 KiB. The relocations of the output become the
//     fixups of the pages:
//      - An R_386_32 relocation to an imported symbol is a 32-bit offset
//        fixup to the import. An R_386_PC32 or R_386_PLT32 relocation to it
//        is a self-relative fixup.
//      - An R_386_32 relocation to a symbol in an object is a 32-bit offset
//        fixup to that object. An R_386_PC32 relocation to a different
//        object is a self-relative fixup. The loader of an LX program
//        always puts its objects at their base addresses, so an LX program
//        (not a DLL) gets no internal fixups, as with JWlink.
//      - A relocation to an absolute symbol needs no fixup.
//     A fixup that crosses the end of a page is in both pages.
//
// Exports come from --export and from the .drectve sections of the objects
// (" -export:NAME", which clang writes for dllexport symbols). The exports of
// the object files are found before the link, so that --gc-sections keeps
// them.
//
//===----------------------------------------------------------------------===//

#include "Config.h"
#include "ExeFile.h"
#include "LX.h"
#include "lld/Common/CommonLinkerContext.h"
#include "lld/Common/Driver.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/MapVector.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/BinaryFormat/OMF.h"
#include "llvm/Object/Archive.h"
#include "llvm/Object/ArchiveWriter.h"
#include "llvm/Object/ELF.h"
#include "llvm/Object/ELFObjectFile.h"
#include "llvm/Object/OMFObjectFile.h"
#include "llvm/Support/FileOutputBuffer.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FileUtilities.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"

LLD_HAS_DRIVER(elf)

using namespace llvm;
using namespace llvm::ELF;
using namespace llvm::object;
using namespace llvm::support;
using namespace lld;
using namespace lld::omf;

namespace {
constexpr uint32_t pageSize = 4096;
/// The size of the LE and LX headers that JWlink writes.
constexpr uint32_t headerSize = 0xc4;
/// The base address of the first object.
constexpr uint32_t imageBase = 0x10000;

// Object flags.
constexpr uint32_t objRead = 0x0001, objWrite = 0x0002, objExec = 0x0004,
                   objShared = 0x0020, objAlias16 = 0x1000, objBig = 0x2000;

// Module flags.
constexpr uint32_t modInitInstance = 0x00000004,
                   modNoInternalFixups = 0x00000010,
                   modNotWindowCompat = 0x00000100,
                   modWindowCompat = 0x00000200, modWindowApi = 0x00000300,
                   modLibrary = 0x00008000, modTermInstance = 0x40000000;

// Fixup source types and target flags.
constexpr uint8_t srcSel16 = 0x02, srcFar16 = 0x03, srcOffset16 = 0x05,
                  srcOffset32 = 0x07, srcRel32 = 0x08;
constexpr uint8_t tgtInternal = 0x00, tgtImportOrdinal = 0x01,
                  tgtImportName = 0x02, tgtAdditive = 0x04, tgtOffset32 = 0x10,
                  tgtAdditive32 = 0x20, tgtObject16 = 0x40, tgtOrdinal8 = 0x80;

/// An object of the output: one PT_LOAD segment of the ELF executable.
struct LXObject {
  uint32_t addr;    ///< The base address.
  uint32_t memSize; ///< The size in memory.
  uint32_t flags;
  ArrayRef<uint8_t> data; ///< The bytes in the file.
  uint32_t firstPage = 0; ///< The number of its first page, from 1.
  uint32_t pages = 0;
};

/// A fixup, before it is written as a record.
struct Fixup {
  uint32_t addr;  ///< The address of the location.
  uint8_t source; ///< srcOffset32, srcRel32, srcOffset16, srcSel16 or srcFar16.
  /// Internal: the object, from 1. Import: the module, from 1.
  uint16_t target;
  /// Internal: the offset in the object. Import: the ordinal, or the offset
  /// of the name in the import procedure table.
  uint32_t value;
  const Import *import = nullptr;
  int32_t additive = 0; ///< Import: the value to add to the address.
};

/// An entry of the entry table: an export.
struct LXExport {
  StringRef name;
  uint16_t ordinal;
  uint16_t object;
  uint32_t offset;
  bool resident;
  bool isPrivate;
};

/// The 16-bit code of OMF objects in the inputs: in the OS/2 SDK, the
/// members of libos2.a that call the 16-bit Vio, Kbd and Mou functions.
/// They are laid out in a 16-bit object (alias16) before the 32-bit code;
/// the members that the program uses are written.
struct Code16 {
  struct Member {
    std::unique_ptr<OMFObjectFile> obj;
    std::string name;              ///< For messages.
    std::vector<uint32_t> segAddr; ///< The address of each segment.
    bool needed = false;
  };

  /// Read an OMF object and give its segments their addresses.
  ///
  /// \param mb   The object. Its buffer must live until the end of the link.
  /// \param name The object's name in messages.
  void add(MemoryBufferRef mb, StringRef name);
  bool empty() const { return members.empty(); }
  /// The address of the 32-bit code: after the 16-bit code, at a 64 KiB
  /// boundary.
  uint32_t codeBase() const {
    return empty() ? imageBase : imageBase + alignTo(size, 0x10000);
  }

  std::vector<Member> members;
  /// The public symbols: the member and the address of each.
  StringMap<std::pair<uint32_t, uint32_t>> publics;
  uint32_t size = 0; ///< From imageBase to the end of the last segment.
};

void Code16::add(MemoryBufferRef mb, StringRef name) {
  Expected<std::unique_ptr<OMFObjectFile>> obj = OMFObjectFile::create(mb);
  if (!obj) {
    error(name + ": " + toString(obj.takeError()));
    return;
  }
  Member m;
  m.name = name.str();
  for (const OMFObjectFile::Segment &seg : (*obj)->segments()) {
    if (seg.Use32 || seg.Absolute) {
      error(name + ": segment " + seg.Name +
            ": only 16-bit segments of OMF objects can be linked into LE/LX "
            "output");
      return;
    }
    uint32_t addr = alignTo(size, seg.Align ? seg.Align : 1);
    m.segAddr.push_back(imageBase + addr);
    size = addr + seg.Size;
  }
  if (size > 0x10000) {
    error(name + ": the 16-bit code of the OMF objects is larger than 64 KiB");
    return;
  }
  uint32_t index = members.size();
  for (const OMFObjectFile::Symbol &sym : (*obj)->symbols_list())
    if (sym.Kind == OMFObjectFile::SK_Defined && !sym.Local && sym.Segment >= 0)
      publics.try_emplace(sym.Name, index, m.segAddr[sym.Segment] + sym.Value);
  m.obj = std::move(*obj);
  members.push_back(std::move(m));
}

/// Reads the ELF executable that the ELF linker wrote and writes it as an
/// LE or LX file.
class LXWriter {
public:
  LXWriter(const ELF32LEFile &elf, ArrayRef<Import> imports,
           ArrayRef<StringRef> drectveExports, Code16 &code16)
      : elf(elf), drectveExports(drectveExports), code16(code16) {
    for (const Import &imp : imports)
      importMap.try_emplace(imp.name, &imp);
  }
  void run();

private:
  bool isLX() const { return ctx.arg.format == OutputFormat::LX; }
  uint16_t objectOf(uint32_t addr) const;
  void readObjects();
  void readSymbols();
  void readFixups();
  void addFixup(uint32_t type, uint32_t addr, uint32_t symIndex);
  void readExports();
  void readOutputDrectve();
  void markCode16();
  void addCode16Fixups();
  uint16_t moduleIndex(const Import &imp);
  void write();

  const ELF32LEFile &elf;
  ArrayRef<StringRef> drectveExports;
  Code16 &code16;
  /// The bytes of the 16-bit object.
  std::vector<uint8_t> code16Data;
  /// The exports in the .drectve section of the output, which has the ones
  /// of the archive members too.
  std::vector<std::string> outputExports;
  StringMap<const Import *> importMap;
  std::vector<LXObject> objects;
  /// The symbols of the output: name, value, section index.
  std::vector<std::tuple<StringRef, uint32_t, uint16_t>> symbols;
  StringMap<uint32_t> symbolIndex;
  std::vector<Fixup> fixups;
  std::vector<LXExport> exports;
  /// The modules of the imports that the program uses, in order of use.
  MapVector<StringRef, uint16_t> modules;
  /// The import procedure table: the names of imports by name.
  Buffer procNames;
  StringMap<uint32_t> procNameOffsets;
};
} // namespace

/// The object that holds an address, from 1, or 0 if none does. An address
/// at the end of an object is in it, so that a symbol at the end of the
/// data (such as the top of the stack) has an object.
uint16_t LXWriter::objectOf(uint32_t addr) const {
  for (auto [i, obj] : llvm::enumerate(objects))
    if (addr >= obj.addr && addr < obj.addr + obj.memSize)
      return i + 1;
  for (auto [i, obj] : llvm::enumerate(objects))
    if (addr == obj.addr + obj.memSize)
      return i + 1;
  return 0;
}

/// Make an object of each PT_LOAD segment.
void LXWriter::readObjects() {
  Expected<ArrayRef<ELF32LE::Phdr>> phdrs = elf.program_headers();
  if (!phdrs) {
    error("cannot read the ELF output: " + toString(phdrs.takeError()));
    return;
  }
  ArrayRef<uint8_t> file(elf.base(), elf.getBufSize());
  // The 16-bit object: the segments of the members that the program uses.
  uint32_t end16 = 0;
  for (const Code16::Member &m : code16.members)
    if (m.needed)
      for (auto [i, seg] : llvm::enumerate(m.obj->segments()))
        end16 = std::max(end16, m.segAddr[i] + seg.Size - imageBase);
  if (end16) {
    code16Data.assign(end16, 0);
    for (const Code16::Member &m : code16.members)
      if (m.needed)
        for (auto [i, seg] : llvm::enumerate(m.obj->segments()))
          llvm::copy(seg.Data, code16Data.begin() + (m.segAddr[i] - imageBase));
    LXObject obj;
    obj.addr = imageBase;
    obj.memSize = end16;
    obj.flags = objRead | objExec | objAlias16;
    obj.data = code16Data;
    obj.pages = divideCeil(end16, pageSize);
    objects.push_back(obj);
  }
  for (const ELF32LE::Phdr &p : *phdrs) {
    if (p.p_type != PT_LOAD || p.p_memsz == 0)
      continue;
    LXObject obj;
    obj.addr = p.p_vaddr;
    obj.memSize = p.p_memsz;
    obj.flags = objRead | objBig;
    if (p.p_flags & PF_W)
      obj.flags |= objWrite;
    if (p.p_flags & PF_X)
      obj.flags |= objExec;
    obj.data = file.slice(p.p_offset, p.p_filesz);
    obj.pages = divideCeil(p.p_filesz, pageSize);
    objects.push_back(obj);
  }
  // The data of a DLL is shared by the processes that use it, unless a
  // segment directive for data clears "shared".
  if (ctx.arg.dll) {
    bool shared = true;
    for (const SegmentRule &r : ctx.arg.segmentRules)
      if (r.kind == SegmentRule::Data)
        shared = (shared && !(r.clear & 0x20)) || (r.set & 0x20);
    if (shared)
      for (LXObject &obj : objects)
        if (obj.flags & objWrite)
          obj.flags |= objShared;
  }
  uint32_t page = 1;
  for (LXObject &obj : objects) {
    obj.firstPage = page;
    page += obj.pages;
  }
}

/// Read the symbol table of the output.
void LXWriter::readSymbols() {
  Expected<ELF32LEFile::Elf_Shdr_Range> sections = elf.sections();
  if (!sections)
    return;
  for (const ELF32LE::Shdr &sec : *sections) {
    if (sec.sh_type != SHT_SYMTAB)
      continue;
    Expected<ELF32LEFile::Elf_Sym_Range> syms = elf.symbols(&sec);
    Expected<StringRef> strtab = elf.getStringTableForSymtab(sec);
    if (!syms || !strtab) {
      error("cannot read the symbols of the ELF output");
      return;
    }
    for (const ELF32LE::Sym &sym : *syms) {
      StringRef name = cantFail(sym.getName(*strtab));
      symbols.emplace_back(name, sym.st_value, sym.st_shndx);
      if (sym.getBinding() != STB_LOCAL && !name.empty())
        symbolIndex[name] = symbols.size() - 1;
    }
    return;
  }
}

/// The index of the module of an import in the import module table, from
/// 1. The first use of a module adds it.
uint16_t LXWriter::moduleIndex(const Import &imp) {
  auto [it, inserted] = modules.insert({imp.module, modules.size() + 1});
  return it->second;
}

/// Turn a relocation of the output into a fixup, if it needs one.
///
/// \param type     The relocation type.
/// \param addr     The address of the location.
/// \param symIndex The symbol of the relocation.
void LXWriter::addFixup(uint32_t type, uint32_t addr, uint32_t symIndex) {
  if (type == R_386_NONE)
    return;
  bool pcrel = type == R_386_PC32 || type == R_386_PLT32;
  if (!pcrel && type != R_386_32) {
    error("unsupported relocation type " + Twine(type) + " at 0x" +
          utohexstr(addr) + " in LE/LX output");
    return;
  }
  if (symIndex >= symbols.size())
    return;
  auto [name, symValue, shndx] = symbols[symIndex];
  uint16_t locObject = objectOf(addr);
  if (!locObject) {
    error("relocation at 0x" + utohexstr(addr) + " is outside the objects");
    return;
  }
  const LXObject &loc = objects[locObject - 1];
  uint32_t off = addr - loc.addr;
  if (off + 4 > loc.data.size()) {
    error("relocation at 0x" + utohexstr(addr) + " is in the BSS");
    return;
  }
  // The value in place: S + A, or S + A - P.
  uint32_t v = endian::read32le(&loc.data[off]);

  if (shndx == SHN_ABS) {
    auto it = importMap.find(name);
    if (it == importMap.end()) {
      // A symbol of the 16-bit code: in an LX program, at a fixed address.
      if (!code16.publics.count(name) || (isLX() && !ctx.arg.dll))
        return;
      uint16_t target = objectOf(imageBase);
      if (pcrel && target == locObject)
        return;
      fixups.push_back({addr, pcrel ? srcRel32 : srcOffset32, target,
                        pcrel ? v + addr + 4 - imageBase : v - imageBase});
      return;
    }
    const Import &imp = *it->second;
    Fixup f{addr, pcrel ? srcRel32 : srcOffset32, moduleIndex(imp),
            imp.ordinal};
    f.import = &imp;
    // For a self-relative fixup, the loader stores the import's address
    // minus the end of the location: S + A - P is that, plus A + 4.
    int32_t addend =
        pcrel ? int32_t(v - symValue + addr) : int32_t(v - symValue);
    f.additive = pcrel ? addend + 4 : addend;
    if (!imp.ordinal) {
      auto [pit, inserted] =
          procNameOffsets.try_emplace(imp.entry, procNames.size());
      if (inserted)
        procNames.pstr(imp.entry);
      f.value = pit->second;
    }
    fixups.push_back(f);
    return;
  }
  if (shndx == SHN_UNDEF || shndx >= SHN_LORESERVE)
    return;

  // The object of the symbol: the one that holds the start of its section.
  Expected<const ELF32LE::Shdr *> sec = elf.getSection(shndx);
  if (!sec || !((*sec)->sh_flags & SHF_ALLOC))
    return;
  uint16_t target = objectOf((*sec)->sh_addr);
  if (!target)
    return;
  // An LX program is always at its base addresses.
  if (isLX() && !ctx.arg.dll)
    return;
  if (pcrel && target == locObject)
    return;
  const LXObject &tobj = objects[target - 1];
  // Self-relative: the loader subtracts the end of the location.
  uint32_t targetOffset = pcrel ? v + addr + 4 - tobj.addr : v - tobj.addr;
  fixups.push_back(
      {addr, pcrel ? srcRel32 : srcOffset32, target, targetOffset});
}

/// Read the relocations of the allocated sections of the output.
void LXWriter::readFixups() {
  // The import procedure table starts with an empty name.
  procNames.u8(0);
  Expected<ELF32LEFile::Elf_Shdr_Range> sections = elf.sections();
  if (!sections)
    return;
  for (const ELF32LE::Shdr &sec : *sections) {
    if (sec.sh_type == SHT_RELA) {
      error("RELA relocations are not supported in LE/LX output");
      return;
    }
    if (sec.sh_type != SHT_REL)
      continue;
    Expected<const ELF32LE::Shdr *> target = elf.getSection(sec.sh_info);
    if (!target || !((*target)->sh_flags & SHF_ALLOC))
      continue;
    Expected<ELF32LEFile::Elf_Rel_Range> rels = elf.rels(sec);
    if (!rels) {
      error("cannot read the relocations of the ELF output");
      return;
    }
    for (const ELF32LE::Rel &r : *rels)
      addFixup(r.getType(false), r.r_offset, r.getSymbol(false));
  }
  llvm::stable_sort(
      fixups, [](const Fixup &a, const Fixup &b) { return a.addr < b.addr; });
}

/// Find the symbol of each export, and give the exports without an ordinal
/// the smallest free ones, as for NE output.
void LXWriter::readExports() {
  // --export first, then the .drectve exports that it does not name.
  std::vector<ExportSpec> specs = ctx.exports;
  StringSet<> seen;
  for (const ExportSpec &e : specs)
    seen.insert(e.name);
  std::vector<StringRef> names(drectveExports.begin(), drectveExports.end());
  names.insert(names.end(), outputExports.begin(), outputExports.end());
  for (StringRef name : names)
    if (seen.insert(name).second) {
      ExportSpec e;
      e.name = name;
      specs.push_back(e);
    }

  DenseSet<uint16_t> used;
  for (const ExportSpec &e : specs)
    if (e.ordinal)
      used.insert(e.ordinal);
  uint16_t next = 1;
  for (const ExportSpec &e : specs) {
    StringRef symName = e.internal.empty() ? e.name : e.internal;
    auto it = symbolIndex.find(symName);
    uint16_t object = 0;
    uint32_t value = 0;
    if (it != symbolIndex.end()) {
      auto [name, v, shndx] = symbols[it->second];
      value = v;
      if (shndx != SHN_UNDEF && shndx < SHN_LORESERVE)
        object = objectOf(value);
    }
    if (!object) {
      error("cannot export " + e.name + ": " + symName + " is not defined");
      continue;
    }
    uint16_t ordinal = e.ordinal;
    if (!ordinal) {
      while (used.count(next))
        ++next;
      ordinal = next;
      used.insert(ordinal);
    }
    exports.push_back({e.name, ordinal, object,
                       value - objects[object - 1].addr,
                       e.resident || !e.ordinal, e.isPrivate});
  }
  llvm::sort(exports, [](const LXExport &a, const LXExport &b) {
    return a.ordinal < b.ordinal;
  });
}

static void readDrectveExports(const ELF32LEFile &elf,
                               std::vector<std::string> &out);

/// Find the members of the 16-bit code that the program uses: the ones
/// whose symbols the ELF linker defined (PROVIDE defines only the symbols
/// that are used), and the ones that those use.
void LXWriter::markCode16() {
  SmallVector<uint32_t, 16> worklist;
  auto mark = [&](StringRef name) {
    auto it = code16.publics.find(name);
    if (it == code16.publics.end())
      return;
    Code16::Member &m = code16.members[it->second.first];
    if (!m.needed) {
      m.needed = true;
      worklist.push_back(it->second.first);
    }
  };
  for (auto &[name, value, shndx] : symbols)
    if (shndx == SHN_ABS)
      mark(name);
  while (!worklist.empty()) {
    Code16::Member &m = code16.members[worklist.pop_back_val()];
    for (const OMFObjectFile::Segment &seg : m.obj->segments())
      for (const OMFObjectFile::Relocation &r : seg.Relocs)
        if ((r.TargetMethod & 3) == OMF::T_External)
          mark(r.TargetName);
  }
}

/// Apply the fixups of the 16-bit code. Offsets in the 16-bit object are
/// known; selectors and imports are fixups for the loader.
void LXWriter::addCode16Fixups() {
  uint16_t object = objectOf(imageBase);
  for (const Code16::Member &m : code16.members) {
    if (!m.needed)
      continue;
    for (auto [si, seg] : llvm::enumerate(m.obj->segments()))
      for (const OMFObjectFile::Relocation &r : seg.Relocs) {
        uint32_t loc = m.segAddr[si] + r.Offset;
        uint8_t *p = code16Data.data() + (loc - imageBase);
        auto where = [&]() -> std::string {
          return (m.name + ":" + seg.Name + "+0x" + utohexstr(r.Offset) +
                  " (to " + r.TargetName + ")")
              .str();
        };
        // The target: an import, or an address.
        const Import *imp = nullptr;
        uint32_t target = 0;
        uint8_t method = r.TargetMethod & 3;
        if (method == OMF::T_Segment) {
          target = m.segAddr[r.TargetIndex];
        } else if (method == OMF::T_External) {
          if (auto it = importMap.find(r.TargetName); it != importMap.end())
            imp = it->second;
          else if (auto it = code16.publics.find(r.TargetName);
                   it != code16.publics.end())
            target = it->second.second;
          else {
            error(where() + ": undefined symbol");
            continue;
          }
        } else {
          error(where() + ": unsupported fixup target in 16-bit code");
          continue;
        }
        if (r.LocType != OMF::LT_Offset16 && r.LocType != OMF::LT_Base16 &&
            r.LocType != OMF::LT_Pointer32) {
          error(where() + ": unsupported fixup type in 16-bit code");
          continue;
        }
        int32_t addend = r.LocType == OMF::LT_Base16
                             ? 0
                             : int16_t(endian::read16le(p)) + r.Displacement;
        if (!r.SegRelative) {
          if (imp || r.LocType != OMF::LT_Offset16) {
            error(where() + ": unsupported self-relative fixup in 16-bit code");
            continue;
          }
          endian::write16le(p, target + addend - (loc + 2));
          continue;
        }
        if (imp) {
          uint8_t src = r.LocType == OMF::LT_Offset16 ? srcOffset16
                        : r.LocType == OMF::LT_Base16 ? srcSel16
                                                      : srcFar16;
          Fixup f{loc, src, moduleIndex(*imp), imp->ordinal};
          f.import = imp;
          f.additive = addend;
          if (!imp->ordinal) {
            auto [pit, inserted] =
                procNameOffsets.try_emplace(imp->entry, procNames.size());
            if (inserted)
              procNames.pstr(imp->entry);
            f.value = pit->second;
          }
          endian::write16le(p, 0);
          fixups.push_back(f);
          continue;
        }
        // The selector of the 16-bit object maps it from its base.
        uint32_t offset = target + addend - imageBase;
        if (r.LocType == OMF::LT_Offset16) {
          endian::write16le(p, offset);
        } else if (r.LocType == OMF::LT_Base16) {
          fixups.push_back({loc, srcSel16, object, 0});
        } else {
          endian::write16le(p, offset);
          fixups.push_back({loc, srcFar16, object, offset});
        }
      }
  }
  llvm::stable_sort(
      fixups, [](const Fixup &a, const Fixup &b) { return a.addr < b.addr; });
}

/// Read the exports of the .drectve section of the output.
void LXWriter::readOutputDrectve() { readDrectveExports(elf, outputExports); }

void LXWriter::run() {
  readSymbols();
  markCode16();
  readObjects();
  readOutputDrectve();
  readFixups();
  addCode16Fixups();
  readExports();
  if (errorCount())
    return;
  write();
}

/// Write the LE or LX file.
void LXWriter::write() {
  bool lx = isLX();
  std::vector<uint8_t> stub =
      makeStub(lx ? "This program cannot be run in DOS mode.\r\n$"
                  : "This program needs a DOS extender.\r\n$");
  if (errorCount())
    return;

  // The name tables: the module name and the description (ordinal 0),
  // then the exports.
  StringRef out = ctx.arg.outputFile;
  std::string moduleName = ctx.arg.moduleName.empty()
                               ? sys::path::stem(out).str()
                               : ctx.arg.moduleName;
  Buffer resNames, nonresNames;
  resNames.pstr(moduleName);
  resNames.u16(0);
  if (!ctx.arg.description.empty()) {
    nonresNames.pstr(ctx.arg.description);
    nonresNames.u16(0);
  }
  for (const LXExport &e : exports) {
    if (e.isPrivate)
      continue;
    Buffer &b = e.resident ? resNames : nonresNames;
    b.pstr(e.name);
    b.u16(e.ordinal);
  }
  resNames.u8(0);
  if (nonresNames.size())
    nonresNames.u8(0);

  // The entry table: bundles of 32-bit entries of one object, and empty
  // bundles for the ordinals between them.
  Buffer entries;
  uint16_t nextOrdinal = 1;
  for (size_t i = 0; i < exports.size();) {
    for (uint16_t gap = exports[i].ordinal - nextOrdinal; gap;) {
      uint8_t n = std::min<uint16_t>(gap, 255);
      entries.u8(n);
      entries.u8(0);
      gap -= n;
    }
    size_t j = i + 1;
    while (j < exports.size() && j - i < 255 &&
           exports[j].ordinal == exports[j - 1].ordinal + 1 &&
           exports[j].object == exports[i].object)
      ++j;
    entries.u8(j - i);
    entries.u8(3); // 32-bit entries.
    entries.u16(exports[i].object);
    for (size_t k = i; k < j; ++k) {
      entries.u8(0x01); // Exported.
      entries.u32(exports[k].offset);
    }
    nextOrdinal = exports[j - 1].ordinal + 1;
    i = j;
  }
  entries.u8(0);

  // The fixup records of each page. A fixup that crosses the end of a page
  // is in the next page too, at a negative offset.
  uint32_t numPages =
      objects.empty() ? 0 : objects.back().firstPage + objects.back().pages - 1;
  std::vector<Buffer> pageFixups(numPages);
  auto writeRecord = [&](Buffer &b, const Fixup &f, int16_t srcOff) {
    b.u8(f.source);
    if (!f.import) {
      uint8_t flags = tgtInternal;
      if (f.value > 0xffff)
        flags |= tgtOffset32;
      if (f.target > 0xff)
        flags |= tgtObject16;
      b.u8(flags);
      b.u16(uint16_t(srcOff));
      f.target > 0xff ? b.u16(f.target) : b.u8(f.target);
      // A selector fixup to an object has no offset.
      if (f.source != srcSel16)
        f.value > 0xffff ? b.u32(f.value) : b.u16(f.value);
      return;
    }
    uint8_t flags = f.import->ordinal ? tgtImportOrdinal : tgtImportName;
    if (f.target > 0xff)
      flags |= tgtObject16;
    if (f.import->ordinal && f.value <= 0xff)
      flags |= tgtOrdinal8;
    else if (f.value > 0xffff)
      flags |= tgtOffset32;
    if (f.additive) {
      flags |= tgtAdditive;
      if (f.additive < -0x8000 || f.additive > 0xffff)
        flags |= tgtAdditive32;
    }
    b.u8(flags);
    b.u16(uint16_t(srcOff));
    f.target > 0xff ? b.u16(f.target) : b.u8(f.target);
    if (flags & tgtOrdinal8)
      b.u8(f.value);
    else if (flags & tgtOffset32)
      b.u32(f.value);
    else
      b.u16(f.value);
    if (flags & tgtAdditive)
      (flags & tgtAdditive32) ? b.u32(f.additive) : b.u16(f.additive);
  };
  for (const Fixup &f : fixups) {
    const LXObject &obj = objects[objectOf(f.addr) - 1];
    uint32_t off = f.addr - obj.addr;
    uint32_t page = obj.firstPage + off / pageSize;
    writeRecord(pageFixups[page - 1], f, off % pageSize);
    uint32_t size = f.source == srcSel16 || f.source == srcOffset16 ? 2 : 4;
    if (off % pageSize + size > pageSize &&
        page < obj.firstPage + obj.pages - 1)
      writeRecord(pageFixups[page], f, int16_t(off % pageSize) - pageSize);
  }

  // The tables after the header, in JWlink's order: objects, pages,
  // resources (none), resident names, entries, then the fixup pages, the
  // fixup records, the import modules and the import procedures.
  Buffer t;
  uint32_t objTable = headerSize;
  t.data.resize(headerSize);
  for (const LXObject &obj : objects) {
    t.u32(obj.memSize);
    t.u32(obj.addr);
    t.u32(obj.flags);
    t.u32(obj.pages ? obj.firstPage : 0);
    t.u32(obj.pages);
    t.u32(0);
  }
  uint32_t pageTable = t.size();
  // LX: the offset of each page from the start of the data pages, its size
  // and its flags. LE: the page number, from 1, in 3 bytes (big endian),
  // and its flags.
  uint32_t dataOffset = 0;
  uint32_t lastPageSize = 0;
  for (const LXObject &obj : objects)
    for (uint32_t i = 0; i < obj.pages; ++i) {
      uint32_t size =
          std::min<uint32_t>(pageSize, obj.data.size() - i * pageSize);
      if (lx) {
        t.u32(dataOffset);
        t.u16(size);
        t.u16(0);
        dataOffset += size;
      } else {
        uint32_t n = obj.firstPage + i;
        t.u8(n >> 16);
        t.u8(n >> 8);
        t.u8(n);
        t.u8(0);
      }
      lastPageSize = size;
    }
  uint32_t resourceTable = t.size();
  uint32_t resNamesAt = t.size();
  t.bytes(resNames.data);
  uint32_t entryTable = t.size();
  t.bytes(entries.data);
  uint32_t fixupPageTable = t.size();
  uint32_t recordOffset = 0;
  for (const Buffer &b : pageFixups) {
    t.u32(recordOffset);
    recordOffset += b.size();
  }
  t.u32(recordOffset);
  uint32_t fixupRecords = t.size();
  for (const Buffer &b : pageFixups)
    t.bytes(b.data);
  uint32_t importModules = t.size();
  for (auto &[name, index] : modules)
    t.pstr(name);
  uint32_t importProcs = t.size();
  t.bytes(procNames.data);
  uint32_t tablesEnd = t.size();
  t.pad(4);

  // The data pages. In an LE file every page but the last is full.
  uint32_t dataPages = stub.size() + t.size();
  Buffer pages;
  for (const LXObject &obj : objects)
    for (uint32_t i = 0; i < obj.pages; ++i) {
      ArrayRef<uint8_t> page = obj.data.slice(i * pageSize);
      page = page.take_front(pageSize);
      pages.bytes(page);
      if (!lx && page.size() < pageSize && obj.firstPage + i < numPages)
        pages.data.resize(pages.size() + pageSize - page.size(), 0);
    }
  uint32_t nonresAt = nonresNames.size() ? dataPages + pages.size() : 0;

  // The start address and the stack: the end of the .stack section.
  uint16_t eipObject = 0, espObject = 0;
  uint32_t eip = 0, esp = 0;
  if (uint32_t entry = elf.getHeader().e_entry) {
    eipObject = objectOf(entry);
    if (eipObject)
      eip = entry - objects[eipObject - 1].addr;
  }
  if (!ctx.arg.dll)
    if (Expected<ELF32LEFile::Elf_Shdr_Range> secs = elf.sections())
      for (const ELF32LE::Shdr &sec : *secs) {
        Expected<StringRef> name = elf.getSectionName(sec);
        if (name && *name == ".stack") {
          uint32_t top = sec.sh_addr + sec.sh_size;
          espObject = objectOf(top);
          if (espObject)
            esp = top - objects[espObject - 1].addr;
        }
      }
  uint16_t autoData = 0;
  for (auto [i, obj] : llvm::enumerate(objects))
    if (!autoData && (obj.flags & objWrite))
      autoData = i + 1;

  uint32_t flags;
  if (ctx.arg.dll) {
    flags = modLibrary | modNoInternalFixups;
    if (ctx.arg.initInstance)
      flags |= modInitInstance;
    if (ctx.arg.termInstance)
      flags |= modTermInstance;
  } else {
    switch (ctx.arg.appType) {
    case AppType::FullScreen:
      flags = modNotWindowCompat;
      break;
    case AppType::PM:
      flags = modWindowApi;
      break;
    default:
      flags = modWindowCompat;
      break;
    }
  }

  // The header.
  uint8_t *h = t.data.data();
  auto w16 = [&](uint32_t at, uint16_t v) { endian::write16le(h + at, v); };
  auto w32 = [&](uint32_t at, uint32_t v) { endian::write32le(h + at, v); };
  h[0] = 'L';
  h[1] = lx ? 'X' : 'E';
  w16(0x08, 2); // An 80386.
  w16(0x0a, 1); // OS/2.
  w32(0x10, flags);
  w32(0x14, numPages);
  w32(0x18, eipObject);
  w32(0x1c, eip);
  w32(0x20, espObject);
  w32(0x24, esp);
  w32(0x28, pageSize);
  w32(0x2c, lx ? 0 : lastPageSize); // LX: the page offset shift.
  w32(0x30, tablesEnd - fixupPageTable);
  w32(0x38, fixupPageTable - objTable);
  w32(0x40, objTable);
  w32(0x44, objects.size());
  w32(0x48, pageTable);
  w32(0x50, resourceTable);
  w32(0x58, resNamesAt);
  w32(0x5c, entryTable);
  w32(0x68, fixupPageTable);
  w32(0x6c, fixupRecords);
  w32(0x70, importModules);
  w32(0x74, modules.size());
  w32(0x78, importProcs);
  w32(0x80, dataPages);
  w32(0x88, nonresAt);
  w32(0x8c, nonresNames.size());
  w32(0x94, autoData);
  w32(0xa8, ctx.arg.heapSize);
  w32(0xac, ctx.arg.dll ? 0 : ctx.arg.stackSize);

  uint64_t fileSize = dataPages + pages.size() + nonresNames.size();
  Expected<std::unique_ptr<FileOutputBuffer>> buf = FileOutputBuffer::create(
      ctx.arg.outputFile, fileSize, FileOutputBuffer::F_executable);
  if (!buf) {
    error("cannot open output file " + ctx.arg.outputFile + ": " +
          toString(buf.takeError()));
    return;
  }
  uint8_t *p = (*buf)->getBufferStart();
  endian::write32le(stub.data() + 0x3c, stub.size());
  memcpy(p, stub.data(), stub.size());
  p += stub.size();
  memcpy(p, t.data.data(), t.size());
  p += t.size();
  memcpy(p, pages.data.data(), pages.size());
  p += pages.size();
  memcpy(p, nonresNames.data.data(), nonresNames.size());
  if (Error e = (*buf)->commit())
    error("cannot write output file " + ctx.arg.outputFile + ": " +
          toString(std::move(e)));
}

/// The exports in the .drectve sections of an ELF file: the names after
/// " -export:".
///
/// \param elf The file.
/// \param out The names, added at the end.
static void readDrectveExports(const ELF32LEFile &elf,
                               std::vector<std::string> &out) {
  Expected<ELF32LEFile::Elf_Shdr_Range> sections = elf.sections();
  if (!sections) {
    consumeError(sections.takeError());
    return;
  }
  for (const ELF32LE::Shdr &sec : *sections) {
    Expected<StringRef> name = elf.getSectionName(sec);
    if (!name || *name != ".drectve") {
      if (!name)
        consumeError(name.takeError());
      continue;
    }
    Expected<ArrayRef<uint8_t>> data = elf.getSectionContents(sec);
    if (!data) {
      consumeError(data.takeError());
      continue;
    }
    SmallVector<StringRef, 16> words;
    toStringRef(*data).split(words, ' ', -1, false);
    for (StringRef w : words)
      if (w.consume_front("-export:") && !w.empty())
        out.push_back(w.split(',').first.str());
  }
}

/// The linker script of the ELF link.
///
/// \param imports The symbols that the program can import.
/// \param code16  The 16-bit code, before the 32-bit code.
static std::string makeScript(ArrayRef<Import> imports, const Code16 &code16) {
  std::string s;
  raw_string_ostream os(s);
  os << "PHDRS { text PT_LOAD FLAGS(5); data PT_LOAD FLAGS(6); }\n"
        "SECTIONS {\n"
        "  . = "
     << format("0x%x", code16.codeBase())
     << ";\n"
        "  .text : { *(.text.unlikely .text.unlikely.*) *(.text .text.*) "
        "*(.gnu.linkonce.t.*) } :text\n"
        "  .rodata : { *(.rodata .rodata.* .gnu.linkonce.r.*) } :text\n"
        "  . = ALIGN(0x10000);\n"
        "  .data : {\n"
        // The startup code marks the start of each table in .init_array.a
        // and its end in .init_array.z. Constructors with a priority run
        // first, in order of priority.
        "    KEEP(*(.init_array.a))\n"
        "    KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.[0-9]*)))\n"
        "    KEEP(*(.init_array .ctors))\n"
        "    KEEP(*(.init_array.z))\n"
        "    KEEP(*(.fini_array.a))\n"
        "    KEEP(*(SORT_BY_INIT_PRIORITY(.fini_array.[0-9]*)))\n"
        "    KEEP(*(.fini_array .dtors))\n"
        "    KEEP(*(.fini_array.z))\n"
        "    *(.data .data.* .gnu.linkonce.d.*)\n"
        "  } :data\n"
        "  .bss : { *(.bss .bss.* .gnu.linkonce.b.* COMMON) } :data\n";
  // The stack, at the end of the data: the .stack sections of the objects,
  // made as large as --stack.
  if (!ctx.arg.dll)
    os << "  .stack (NOLOAD) : { __lx_stack_start = .; *(.stack) "
          ". = MAX(., __lx_stack_start + "
       << ctx.arg.stackSize << "); } :data\n";
  os << "}\n";
  // An import is defined only if the program uses it and nothing else
  // defines it. Its value is not used.
  for (const Import &imp : imports)
    os << "PROVIDE(\"" << imp.name << "\" = 0);\n";
  // The symbols of the 16-bit code, at their addresses.
  for (const auto &e : code16.publics)
    os << "PROVIDE(\"" << e.getKey()
       << "\" = " << format("0x%x", e.getValue().second) << ");\n";
  return s;
}

/// True for the data of an OMF object: it starts with a THEADR record.
static bool isOMF(StringRef data) { return data.starts_with("\x80"); }

/// Write a copy of an archive without its OMF members, which the ELF linker
/// cannot read.
///
/// \param archive The archive.
/// \param path    Set to the path of the copy, a temporary file.
/// \return False after an error.
static bool writeELFArchive(const Archive &archive, SmallString<128> &path) {
  std::vector<NewArchiveMember> members;
  Error err = Error::success();
  for (const Archive::Child &c : archive.children(err)) {
    Expected<MemoryBufferRef> mb = c.getMemoryBufferRef();
    if (!mb) {
      error(toString(mb.takeError()));
      return false;
    }
    if (isOMF(mb->getBuffer()))
      continue;
    Expected<NewArchiveMember> m = NewArchiveMember::getOldMember(c, true);
    if (!m) {
      error(toString(m.takeError()));
      return false;
    }
    members.push_back(std::move(*m));
  }
  if (err) {
    error(toString(std::move(err)));
    return false;
  }
  if (std::error_code ec = sys::fs::createTemporaryFile("omf-ld", "a", path)) {
    error("cannot create a temporary file: " + ec.message());
    return false;
  }
  if (Error e = writeArchive(path, members, SymtabWritingMode::NormalSymtab,
                             archive.kind(), true, false)) {
    error("cannot write " + path + ": " + toString(std::move(e)));
    return false;
  }
  return true;
}

void lld::omf::linkLX(ArrayRef<std::string> inArgs, ArrayRef<Import> imports) {
  // Read the inputs: the exports of the ELF object files, which
  // --gc-sections must keep, and the 16-bit OMF objects, alone or in
  // archives. The ELF linker gets the rest.
  std::vector<std::string> drectve, elfArgs;
  std::vector<std::unique_ptr<MemoryBuffer>> buffers;
  std::vector<std::unique_ptr<FileRemover>> removers;
  Code16 code16;
  for (const std::string &a : inArgs) {
    if (a.empty() || a[0] == '-' || !sys::fs::is_regular_file(a)) {
      elfArgs.push_back(a);
      continue;
    }
    ErrorOr<std::unique_ptr<MemoryBuffer>> mb =
        MemoryBuffer::getFile(a, false, false);
    if (!mb) {
      elfArgs.push_back(a);
      continue;
    }
    MemoryBufferRef ref = (*mb)->getMemBufferRef();
    file_magic magic = identify_magic(ref.getBuffer());
    if (isOMF(ref.getBuffer())) {
      code16.add(ref, a);
      buffers.push_back(std::move(*mb));
      continue;
    }
    elfArgs.push_back(a);
    if (magic == file_magic::elf_relocatable) {
      if (Expected<ELF32LEFile> elf = ELF32LEFile::create(ref.getBuffer()))
        readDrectveExports(*elf, drectve);
      else
        consumeError(elf.takeError());
      continue;
    }
    if (magic != file_magic::archive)
      continue;
    Expected<std::unique_ptr<Archive>> archive = Archive::create(ref);
    if (!archive) {
      consumeError(archive.takeError());
      continue;
    }
    bool hasOMF = false;
    Error err = Error::success();
    for (const Archive::Child &c : (*archive)->children(err)) {
      Expected<MemoryBufferRef> member = c.getMemoryBufferRef();
      if (!member) {
        consumeError(member.takeError());
        continue;
      }
      if (isOMF(member->getBuffer())) {
        hasOMF = true;
        Expected<StringRef> name = c.getName();
        code16.add(*member, (a + "(" + (name ? *name : "?") + ")").str());
        if (!name)
          consumeError(name.takeError());
      }
    }
    if (err)
      consumeError(std::move(err));
    if (hasOMF) {
      SmallString<128> path;
      if (!writeELFArchive(**archive, path))
        return;
      removers.push_back(std::make_unique<FileRemover>(path));
      elfArgs.back() = std::string(path);
    }
    buffers.push_back(std::move(*mb));
  }
  if (errorCount())
    return;

  SmallString<128> scriptPath, elfPath;
  if (std::error_code ec =
          sys::fs::createTemporaryFile("omf-ld", "ld", scriptPath)) {
    error("cannot create a temporary file: " + ec.message());
    return;
  }
  FileRemover scriptRemover(scriptPath);
  if (std::error_code ec =
          sys::fs::createTemporaryFile("omf-ld", "elf", elfPath)) {
    error("cannot create a temporary file: " + ec.message());
    return;
  }
  FileRemover elfRemover(elfPath);
  {
    std::error_code ec;
    raw_fd_ostream os(scriptPath, ec);
    if (ec) {
      error("cannot write " + scriptPath + ": " + ec.message());
      return;
    }
    os << makeScript(imports, code16);
  }

  // The ELF link.
  std::vector<std::string> args = {"omf-ld",
                                   "-m",
                                   "elf_i386",
                                   "-static",
                                   "--emit-relocs",
                                   "--build-id=none",
                                   "--no-dependent-libraries",
                                   "-z",
                                   "norelro",
                                   "-z",
                                   "max-page-size=4096",
                                   "-T",
                                   std::string(scriptPath),
                                   "-o",
                                   std::string(elfPath)};
  // A DLL needs no start address: 0 is none.
  if (!ctx.arg.entry.empty())
    args.push_back("--entry=" + ctx.arg.entry);
  else if (ctx.arg.dll)
    args.push_back("--entry=0");
  if (ctx.arg.gcSections)
    args.push_back("--gc-sections");
  if (ctx.arg.printGcSections)
    args.push_back("--print-gc-sections");
  if (!ctx.arg.mapFile.empty())
    args.push_back("-Map=" + ctx.arg.mapFile);
  if (ctx.arg.verbose)
    args.push_back("--verbose");
  if (!ctx.arg.allowMultipleDefinition)
    args.push_back("--no-allow-multiple-definition");
  else
    args.push_back("--allow-multiple-definition");
  args.push_back("--error-limit=" + std::to_string(errorHandler().errorLimit));
  for (const ExportSpec &e : ctx.exports)
    args.push_back("--undefined=" +
                   (e.internal.empty() ? e.name : e.internal).str());
  for (const std::string &name : drectve)
    args.push_back("--undefined=" + name);
  llvm::append_range(args, elfArgs);

  std::vector<const char *> argv;
  for (const std::string &a : args)
    argv.push_back(a.c_str());
  if (!elf::link(argv, errorHandler().outs(), errorHandler().errs(),
                 /*exitEarly=*/false,
                 /*disableOutput=*/false)) {
    errorHandler().errorCount++;
    return;
  }

  ErrorOr<std::unique_ptr<MemoryBuffer>> mb =
      MemoryBuffer::getFile(elfPath, false, false);
  if (!mb) {
    error("cannot read the ELF output: " + mb.getError().message());
    return;
  }
  Expected<ELF32LEFile> elf = ELF32LEFile::create((*mb)->getBuffer());
  if (!elf) {
    error("cannot read the ELF output: " + toString(elf.takeError()));
    return;
  }
  std::vector<StringRef> drectveRefs(drectve.begin(), drectve.end());
  LXWriter(*elf, imports, drectveRefs, code16).run();
}
