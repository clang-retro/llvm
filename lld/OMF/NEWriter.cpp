//===- NEWriter.cpp -------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Writes a 16-bit Windows or OS/2 1.x NE program or DLL, as the Watcom
// linkers do:
//
//  - A DOS stub, then the NE header and its tables: segments, resources,
//    resident names, module references, imported names, entries and
//    nonresident names. Then the segments, each with its relocations, then
//    the resources. Segments and resources are aligned to 1 << shift bytes,
//    where shift is the smallest that the file size allows.
//  - Each frame of the layout is a segment. A segment is code if one of its
//    output segments is of a class that ends in CODE, else data.
//  - The flags of a segment start from the defaults: DPL 3, moveable and
//    shared in a Windows DLL, and preload for Windows data. A segment
//    directive (--segment-flags) for code or data, then for a class, then
//    for a segment, replaces them. The flags of a frame with more than one
//    segment are moveable, shared, read-only, conforming and discardable
//    only if all of its segments are, and preload if one of them is.
//  - An export without an ordinal gets the smallest free one, and its name
//    goes in the resident name table. Its entry is moveable if its segment
//    is. A relocation to code in a moveable segment goes through a moveable
//    entry, which is added if the code is not an export.
//  - The module reference table names only the DLLs of the imports that the
//    program uses: the loader loads all modules in it.
//
//===----------------------------------------------------------------------===//

#include "NE.h"
#include "Config.h"
#include "InputFiles.h"
#include "SymbolTable.h"
#include "Writer.h"
#include "lld/Common/CommonLinkerContext.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/MapVector.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/BinaryFormat/OMF.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileOutputBuffer.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"

using namespace llvm;
using namespace llvm::support;
using namespace lld;
using namespace lld::omf;
using namespace lld::omf::ne;

namespace {
/// The flags that a frame of several segments keeps only if all of them
/// have them, and the flags that it gets if one of them has them.
constexpr uint16_t allSegmentsFlags =
    segPure | segReadOnly | segConforming | segMovable | segDiscard;
constexpr uint16_t anySegmentFlags = segPreload;

/// The size of the NE header.
constexpr uint32_t neHeaderSize = 0x40;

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
  void bytes(ArrayRef<uint8_t> b) { llvm::append_range(data, b); }
  /// A string with a length byte.
  void pstr(StringRef s) {
    u8(s.size());
    bytes(arrayRefFromStringRef(s));
  }
  void pad(size_t align) { data.resize(alignTo(data.size(), align), 0); }
  void patch16(size_t at, uint16_t v) { endian::write16le(&data[at], v); }
  void patch32(size_t at, uint32_t v) { endian::write32le(&data[at], v); }
  size_t size() const { return data.size(); }

  std::vector<uint8_t> data;
};

/// A resource of the .res file.
struct Resource {
  uint16_t typeId; ///< 0x8000 | id, or 0 if typeName is set.
  StringRef typeName;
  uint16_t nameId;
  StringRef name;
  uint16_t flags;
  ArrayRef<uint8_t> data;
};
} // namespace

/// True for the output segments of code.
static bool isCodeClass(StringRef className) {
  return className.ends_with_insensitive("CODE");
}

/// The default flags of a segment: DPL 3, and moveable and shared for the
/// segments of a Windows DLL. Windows data is also preloaded.
static uint16_t defaultFlags(bool code, bool forDirective) {
  uint16_t flags = segLevel3;
  bool windows = ctx.arg.format == OutputFormat::Windows;
  if (windows && ctx.arg.dll)
    flags |= segPure | segMovable;
  if (windows && !code && !forDirective)
    flags |= segPreload;
  return flags;
}

/// The flags of one output segment, with the segment directives applied.
static uint16_t segmentFlags(const OutputSegment *seg) {
  bool code = isCodeClass(seg->className);
  uint16_t flags = defaultFlags(code, false);
  // apply: a directive replaces the flags with its own, which start from
  // the defaults.
  auto apply = [&](const SegmentRule &r) {
    flags = (defaultFlags(code, true) | r.set) & ~r.clear;
  };
  for (const SegmentRule &r : ctx.arg.segmentRules)
    if ((r.kind == SegmentRule::Code && code) ||
        (r.kind == SegmentRule::Data && !code))
      apply(r);
  for (const SegmentRule &r : ctx.arg.segmentRules)
    if (r.kind == SegmentRule::Class && r.name.equals_insensitive(seg->className))
      apply(r);
  for (const SegmentRule &r : ctx.arg.segmentRules)
    if (r.kind == SegmentRule::Segment && r.name == seg->name)
      apply(r);
  return flags;
}

void lld::omf::createNESegments(const Layout &layout, NEImage &ne) {
  // The output segments of each frame, in address order.
  MapVector<uint16_t, std::vector<const OutputSegment *>> frames;
  for (const OutputSegment *seg : layout.segments)
    frames[seg->frame].push_back(seg);
  // A frame with nothing in it is not a segment, as in the Watcom linkers.
  frames.remove_if([](const auto &f) {
    return llvm::all_of(f.second,
                        [](const OutputSegment *s) { return s->size == 0; });
  });

  for (auto &[frame, segs] : frames) {
    NESegment s;
    s.frame = frame;
    s.addr = uint32_t(frame) * 16;
    uint32_t end = s.addr, dataEnd = s.addr;
    s.isCode = false;
    uint16_t flags = segLevel3 | allSegmentsFlags;
    bool level2 = false;
    for (const OutputSegment *seg : segs) {
      end = std::max(end, seg->addr + seg->size);
      for (const Chunk *c : seg->chunks) {
        auto dataOf = [&](const Chunk *x) {
          if (x->live && x->hasData && x->size)
            dataEnd = std::max(dataEnd, x->addr + x->size);
        };
        dataOf(c);
        for (const Chunk *cd : c->comdats)
          dataOf(cd);
      }
      bool code = isCodeClass(seg->className);
      s.isCode |= code;
      uint16_t f = segmentFlags(seg);
      flags |= f & anySegmentFlags;
      flags &= (f & allSegmentsFlags) | ~allSegmentsFlags;
      level2 |= (f & segLevel3) == 0x0800;
    }
    // Code at IOPL (level 2) must be moveable.
    if (level2)
      flags = (flags & ~segLevel3) | 0x0800 | segMovable;
    if (!s.isCode)
      flags |= segData;
    s.flags = flags;
    s.memSize = end - s.addr;
    s.fileSize = dataEnd - s.addr;
    if (s.memSize > 0x10000)
      error("NE segment " + Twine(ne.segments.size() + 1) +
            " is larger than 64 KiB");
    if (ne.segments.size() == 254)
      error("too many NE segments: the limit is 254");
    ne.segmentOfFrame[frame] = ne.segments.size() + 1;
    ne.segments.push_back(std::move(s));
  }
}

void lld::omf::addNEExports(
    NEImage &ne,
    function_ref<bool(const Symbol *, uint8_t &, uint16_t &)> location) {
  // The first export of a name is kept.
  StringMap<bool> seen;
  std::vector<NEEntry> exports;
  DenseMap<uint16_t, StringRef> ordinals;
  for (const ExportSpec &e : ctx.exports) {
    if (!seen.insert({e.name, true}).second)
      continue;
    StringRef symName = e.internal.empty() ? e.name : e.internal;
    Symbol *sym = ctx.symtab->find(symName);
    if (sym)
      sym = sym->resolve();
    if (!sym || sym->kind != Symbol::DefinedKind) {
      error("cannot export " + e.name + ": " + symName +
            (sym && sym->isDefined() ? " is not defined in a segment"
                                     : " is not defined"));
      continue;
    }
    NEEntry entry;
    if (!location(sym, entry.segment, entry.offset))
      continue;
    entry.ordinal = e.ordinal;
    entry.exported = true;
    entry.name = e.name;
    // A name without an ordinal must stay resident: a program imports it by
    // name.
    entry.resident = e.resident || e.ordinal == 0;
    entry.inNameTable = !e.isPrivate;
    if (e.ordinal) {
      auto [it, inserted] = ordinals.try_emplace(e.ordinal, e.name);
      if (!inserted)
        error("ordinal " + Twine(e.ordinal) + " is exported twice: " +
              it->second + " and " + e.name);
    }
    exports.push_back(entry);
  }

  // The exports without an ordinal get the smallest free ones, in order.
  uint16_t next = 1;
  for (NEEntry &entry : exports) {
    if (entry.ordinal)
      continue;
    while (ordinals.count(next))
      ++next;
    entry.ordinal = next;
    ordinals[next] = entry.name;
  }
  llvm::sort(exports, [](const NEEntry &a, const NEEntry &b) {
    return a.ordinal < b.ordinal;
  });
  ne.entries = std::move(exports);
  for (const NEEntry &entry : ne.entries)
    if (ne.segments[entry.segment - 1].flags & segMovable)
      ne.movableEntries.try_emplace({entry.segment, entry.offset},
                                    entry.ordinal);
}

uint16_t lld::omf::getMovableEntry(NEImage &ne, uint8_t segment,
                                   uint16_t offset) {
  auto [it, inserted] = ne.movableEntries.try_emplace({segment, offset}, 0);
  if (!inserted)
    return it->second;
  uint16_t ordinal = ne.entries.empty() ? 1 : ne.entries.back().ordinal + 1;
  ne.entries.push_back({ordinal, segment, offset, /*exported=*/false, "",
                        /*resident=*/false, /*inNameTable=*/false});
  it->second = ordinal;
  return ordinal;
}

/// Read the resources of a 16-bit .res file: for each, its type and name
/// (0xff and a number, or a string), flags, size and data.
static std::vector<Resource> readResources(MemoryBufferRef mb) {
  std::vector<Resource> out;
  ArrayRef<uint8_t> d = arrayRefFromStringRef(mb.getBuffer());
  size_t pos = 0;
  bool bad = false;
  // idOrName: read a number (0xff, then 16 bits) or a NUL-terminated name.
  auto idOrName = [&](uint16_t &id, StringRef &name) {
    if (pos < d.size() && d[pos] == 0xff) {
      if (pos + 3 > d.size())
        return void(bad = true);
      id = 0x8000 | endian::read16le(&d[pos + 1]);
      pos += 3;
      return;
    }
    size_t end = pos;
    while (end < d.size() && d[end])
      ++end;
    if (end >= d.size())
      return void(bad = true);
    id = 0;
    name = mb.getBuffer().slice(pos, end);
    pos = end + 1;
  };
  while (pos < d.size() && !bad) {
    Resource r;
    idOrName(r.typeId, r.typeName);
    idOrName(r.nameId, r.name);
    if (bad || pos + 6 > d.size())
      break;
    r.flags = endian::read16le(&d[pos]);
    uint32_t size = endian::read32le(&d[pos + 2]);
    pos += 6;
    if (pos + size > d.size()) {
      bad = true;
      break;
    }
    r.data = d.slice(pos, size);
    pos += size;
    out.push_back(r);
  }
  if (bad)
    error(mb.getBufferIdentifier() + ": not a valid 16-bit resource file");
  return out;
}

/// The default stub: a DOS program that prints a message and exits.
static std::vector<uint8_t> defaultStub() {
  StringRef msg = ctx.arg.format == OutputFormat::Windows
                      ? "This program requires Microsoft Windows.\r\n$"
                      : "This program cannot be run in DOS mode.\r\n$";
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
  const uint8_t code[] = {0x0e, 0x1f, 0xba, 0x0e, 0x00, 0xb4, 0x09, 0xcd,
                          0x21, 0xb8, 0x01, 0x4c, 0xcd, 0x21};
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
  uint16_t nrelocs = endian::read16le(&d[6]), hdrParas = endian::read16le(&d[8]);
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

uint32_t lld::omf::writeNE(NEImage &ne, ArrayRef<uint8_t> image) {
  bool windows = ctx.arg.format == OutputFormat::Windows;
  std::vector<uint8_t> stub =
      ctx.arg.stub.empty() ? defaultStub() : readStub(ctx.arg.stub);
  if (errorCount())
    return 0;

  // The modules of the imports that the program uses, in the order of the
  // imports, and the names of the ones imported by name.
  MapVector<StringRef, uint16_t> modules;
  MapVector<StringRef, uint16_t> importNames;
  for (const Symbol *sym : ctx.symtab->symbols)
    if (sym->kind == Symbol::ImportKind && sym->importUsed) {
      modules.insert({sym->importModule, 0});
      if (!sym->importName.empty())
        importNames.insert({sym->importName, 0});
    }
  // The imported names table: an empty name, the names, then the modules.
  Buffer impNames;
  impNames.u8(0);
  for (auto &[name, off] : importNames) {
    off = impNames.size();
    impNames.pstr(name);
  }
  for (auto &[name, off] : modules) {
    off = impNames.size();
    impNames.pstr(name);
  }
  StringMap<uint16_t> moduleIndex;
  for (auto [i, m] : llvm::enumerate(modules))
    moduleIndex[m.first] = i + 1;

  // The module name and the description.
  StringRef out = ctx.arg.outputFile;
  std::string moduleName = ctx.arg.moduleName.empty()
                               ? sys::path::stem(out).str()
                               : ctx.arg.moduleName;
  std::string description =
      ctx.arg.description.empty() ? out.str() : ctx.arg.description;

  // The resident and nonresident name tables.
  Buffer resNames, nonresNames;
  resNames.pstr(moduleName);
  resNames.u16(0);
  nonresNames.pstr(description);
  nonresNames.u16(0);
  for (const NEEntry &e : ne.entries) {
    if (!e.exported || !e.inNameTable)
      continue;
    Buffer &b = e.resident ? resNames : nonresNames;
    b.pstr(e.name);
    b.u16(e.ordinal);
  }
  resNames.u8(0);
  nonresNames.u8(0);

  // The entry table, in bundles: a run of ordinals in one fixed segment, or
  // of moveable entries. A gap in the ordinals is an empty bundle.
  bool sharedData =
      ne.autoData && (ne.segments[ne.autoData - 1].flags & segPure);
  Buffer entries;
  uint16_t movable = 0;
  for (size_t i = 0, prev = 0; i < ne.entries.size();) {
    const NEEntry &first = ne.entries[i];
    for (size_t gap = first.ordinal - prev - 1; gap;) {
      size_t n = std::min<size_t>(gap, 255);
      entries.u8(n);
      entries.u8(0);
      gap -= n;
    }
    bool isMovable = ne.segments[first.segment - 1].flags & segMovable;
    size_t j = i + 1;
    while (j < ne.entries.size() && j - i < 255 &&
           ne.entries[j].ordinal == ne.entries[j - 1].ordinal + 1) {
      const NEEntry &e = ne.entries[j];
      bool m = ne.segments[e.segment - 1].flags & segMovable;
      if (m != isMovable || (!m && e.segment != first.segment))
        break;
      ++j;
    }
    entries.u8(j - i);
    entries.u8(isMovable ? 0xff : first.segment);
    for (size_t k = i; k < j; ++k) {
      const NEEntry &e = ne.entries[k];
      uint8_t flags = e.exported ? (sharedData ? 0x03 : 0x01) : 0;
      entries.u8(flags);
      if (isMovable) {
        entries.u16(0x3fcd); // INT 3Fh
        entries.u8(e.segment);
        ++movable;
      }
      entries.u16(e.offset);
    }
    prev = ne.entries[j - 1].ordinal;
    i = j;
  }
  entries.u8(0);
  entries.pad(2);

  // The resources, grouped by type in the order of the types in the file.
  std::vector<Resource> resources;
  if (!ctx.arg.resourceFile.empty()) {
    ErrorOr<std::unique_ptr<MemoryBuffer>> mb =
        MemoryBuffer::getFile(ctx.arg.resourceFile);
    if (!mb) {
      error("cannot open " + ctx.arg.resourceFile + ": " +
            mb.getError().message());
      return 0;
    }
    resources = readResources((*mb)->getMemBufferRef());
    // The buffer must live until the file is written.
    ctx.buffers.push_back(std::move(*mb));
    if (errorCount())
      return 0;
  }
  // The key of a resource type: "#id" for a number, the name in upper case
  // for a name (a name cannot start with "#").
  auto typeKey = [](const Resource &r) -> StringRef {
    return saver().save(r.typeId ? "#" + std::to_string(r.typeId)
                                 : r.typeName.upper());
  };
  // The resources go in the file in the order of the table: by type.
  MapVector<StringRef, std::vector<const Resource *>> types;
  for (const Resource &r : resources)
    types[typeKey(r)].push_back(&r);
  {
    std::vector<Resource> ordered;
    for (auto &[key, rs] : types)
      for (const Resource *r : rs)
        ordered.push_back(*r);
    resources = std::move(ordered);
    types.clear();
    for (const Resource &r : resources)
      types[typeKey(r)].push_back(&r);
  }

  // The offsets of the tables from the NE header.
  uint32_t segTab = neHeaderSize;
  uint32_t resTab = segTab + 8 * ne.segments.size();
  uint32_t resTabSize = 0;
  // The resource table: the shift, the types with their resources, a
  // 0 type, then the names with length bytes and a 0.
  Buffer resStrings;
  StringMap<uint16_t> resStringOffset;
  if (!resources.empty()) {
    uint32_t fixedSize = 2 + 2;
    for (auto &[key, rs] : types)
      fixedSize += 8 + 12 * rs.size();
    auto stringId = [&](StringRef s) -> uint16_t {
      auto [it, inserted] =
          resStringOffset.try_emplace(s, fixedSize + resStrings.size());
      if (inserted)
        resStrings.pstr(s);
      return it->second;
    };
    for (auto &[key, rs] : types) {
      if (!rs.front()->typeId)
        stringId(rs.front()->typeName);
      for (const Resource *r : rs)
        if (!r->nameId)
          stringId(r->name);
    }
    resStrings.u8(0);
    resTabSize = fixedSize + resStrings.size();
  }
  uint32_t resNamesOff = resTab + resTabSize;
  uint32_t modTab = resNamesOff + resNames.size();
  uint32_t impTab = modTab + 2 * modules.size();
  uint32_t entTab = impTab + impNames.size();
  uint32_t nonresOff = stub.size() + entTab + entries.size();
  uint32_t tablesEnd = nonresOff + nonresNames.size();

  // The file offsets of the segments and resources for a shift. Returns
  // false if one does not fit in 16 bits.
  std::vector<uint32_t> segOffsets(ne.segments.size()),
      resOffsets(resources.size());
  uint32_t fileEnd = 0;
  auto place = [&](unsigned shift) {
    uint32_t pos = tablesEnd;
    uint32_t align = 1u << shift;
    for (auto [i, s] : llvm::enumerate(ne.segments)) {
      if (!s.fileSize) {
        segOffsets[i] = 0;
        continue;
      }
      pos = alignTo(pos, align);
      segOffsets[i] = pos;
      pos += alignTo(s.fileSize, 2);
      if (!s.relocs.empty())
        pos += 2 + 8 * s.relocs.size();
    }
    for (auto [k, r] : llvm::enumerate(resources)) {
      pos = alignTo(pos, align);
      resOffsets[k] = pos;
      pos += alignTo(r.data.size(), align);
    }
    fileEnd = pos;
    for (uint32_t off : segOffsets)
      if ((off >> shift) > 0xffff)
        return false;
    for (uint32_t off : resOffsets)
      if ((off >> shift) > 0xffff)
        return false;
    return true;
  };
  unsigned shift = ctx.arg.alignShift;
  if (shift) {
    if (!place(shift)) {
      error("--alignment is too small for the size of the file");
      return 0;
    }
  } else {
    for (shift = 1; !place(shift); ++shift)
      if (shift == 15) {
        error("the NE file is too large");
        return 0;
      }
  }

  // The header.
  uint32_t dgroupSize = ne.autoData ? ne.segments[ne.autoData - 1].memSize : 0;
  uint32_t heap = ctx.arg.heapSize;
  if (dgroupSize + heap > 0x10000) {
    warn("DGROUP and the heap are larger than 64 KiB; the heap is made "
         "smaller");
    heap = dgroupSize < 0x10000 ? 0x10000 - dgroupSize : 0;
  }
  uint16_t flags = 0;
  bool multipleData =
      !ctx.arg.dll || (!windows && ctx.arg.multipleData);
  flags |= multipleData ? 0x0002 : 0x0001;
  if (ctx.arg.dll && ctx.arg.initInstance)
    flags |= 0x0004;
  if (ctx.arg.protmode)
    flags |= 0x0008;
  switch (ctx.arg.appType) {
  case AppType::FullScreen:
    flags |= 0x0100;
    break;
  case AppType::Default:
  case AppType::Compatible:
    flags |= 0x0200;
    break;
  case AppType::PM:
    flags |= 0x0300;
    break;
  }
  if (ctx.arg.dll)
    flags |= 0x8000;

  Buffer h;
  h.u16(0x454e);              // NE
  h.u8(5);                    // Linker version.
  h.u8(1);                    // Linker revision.
  h.u16(entTab);              // Entry table offset.
  h.u16(entries.size());      // Entry table size.
  h.u32(0);                   // CRC.
  h.u16(flags);               // Flags.
  h.u16(ne.autoData);         // The segment of DGROUP.
  h.u16(heap);                // Local heap size.
  h.u16(ne.stackSegment ? ne.stackSize : 0); // Stack size.
  h.u16(ne.entryOffset);      // IP.
  h.u16(ne.entrySegment);     // CS.
  h.u16(0);                   // SP: the end of DGROUP and the stack.
  h.u16(ne.stackSegment);     // SS.
  h.u16(ne.segments.size());  // Segments.
  h.u16(modules.size());      // Module references.
  h.u16(nonresNames.size());  // Nonresident name table size.
  h.u16(segTab);              // Segment table offset.
  h.u16(resTab);              // Resource table offset.
  h.u16(resNamesOff);         // Resident name table offset.
  h.u16(modTab);              // Module reference table offset.
  h.u16(impTab);              // Imported names table offset.
  h.u32(nonresOff);           // Nonresident name table file offset.
  h.u16(movable);             // Moveable entries.
  h.u16(shift);               // Alignment shift.
  h.u16(resources.size());    // Resource segments.
  h.u8(windows ? 2 : 1);      // Target OS: Windows or OS/2.
  h.u8(0);                    // Other flags.
  h.u16(0);                   // Gangload area offset.
  h.u16(0);                   // Gangload area size.
  h.u16(0);                   // Minimum code swap area.
  h.u16(windows ? (ctx.arg.windowsVersion ? ctx.arg.windowsVersion : 0x300)
                : 0); // Expected Windows version.

  // The segment table.
  for (auto [i, s] : llvm::enumerate(ne.segments)) {
    uint16_t f = s.flags | (s.relocs.empty() ? 0 : segRelocs);
    h.u16(segOffsets[i] >> shift);
    h.u16(alignTo(s.fileSize, 2) & 0xffff);
    h.u16(f);
    h.u16(alignTo(s.memSize, 2) & 0xffff);
  }

  // The resource table.
  if (!resources.empty()) {
    h.u16(shift);
    size_t k = 0;
    for (auto &[key, rs] : types) {
      const Resource *t = rs.front();
      h.u16(t->typeId ? t->typeId : resStringOffset[t->typeName]);
      h.u16(rs.size());
      h.u32(0);
      for (const Resource *r : rs) {
        h.u16(resOffsets[k] >> shift);
        h.u16(alignTo(r->data.size(), 1u << shift) >> shift);
        h.u16(r->flags);
        h.u16(r->nameId ? r->nameId : resStringOffset[r->name]);
        h.u32(0); // Handle and usage count: used by the loader.
        ++k;
      }
    }
    h.u16(0);
    h.bytes(resStrings.data);
  }

  h.bytes(resNames.data);
  for (auto &[name, off] : modules)
    h.u16(off);
  h.bytes(impNames.data);
  h.bytes(entries.data);
  h.bytes(nonresNames.data);

  // The file.
  Buffer file;
  file.bytes(stub);
  file.patch32(0x3c, stub.size());
  file.bytes(h.data);
  if (file.size() != tablesEnd) {
    error("internal error: wrong size of the NE tables");
    return 0;
  }
  for (auto [i, s] : llvm::enumerate(ne.segments)) {
    if (!s.fileSize)
      continue;
    file.data.resize(segOffsets[i], 0);
    file.bytes(image.slice(s.addr, s.fileSize));
    file.pad(2);
    if (s.relocs.empty())
      continue;
    file.u16(s.relocs.size());
    for (const NERelocation &r : s.relocs) {
      file.u8(r.addrType);
      if (r.kind == NERelocation::Internal) {
        file.u8(r.additive ? 4 : 0);
        file.u16(r.offset);
        file.u8(r.segment);
        file.u8(0);
        file.u16(r.target);
        continue;
      }
      const Symbol *sym = r.import;
      bool byName = !sym->importName.empty();
      file.u8((byName ? 2 : 1) | (r.additive ? 4 : 0));
      file.u16(r.offset);
      file.u16(moduleIndex[sym->importModule]);
      file.u16(byName ? importNames.lookup(sym->importName)
                      : sym->importOrdinal);
    }
  }
  for (auto [k, r] : llvm::enumerate(resources)) {
    file.data.resize(resOffsets[k], 0);
    file.bytes(r.data);
    file.pad(1u << shift);
  }
  if (file.size() != fileEnd) {
    error("internal error: wrong size of the NE file");
    return 0;
  }

  Expected<std::unique_ptr<FileOutputBuffer>> bufOrErr =
      FileOutputBuffer::create(ctx.arg.outputFile, file.size(),
                               FileOutputBuffer::F_executable);
  if (!bufOrErr) {
    error("cannot open " + ctx.arg.outputFile + ": " +
          toString(bufOrErr.takeError()));
    return 0;
  }
  memcpy((*bufOrErr)->getBufferStart(), file.data.data(), file.size());
  if (Error e = (*bufOrErr)->commit())
    error("cannot write " + ctx.arg.outputFile + ": " + toString(std::move(e)));
  return file.size();
}
