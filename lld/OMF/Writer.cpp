//===- Writer.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Lays out a 16-bit DOS program and writes it as an MZ executable or a .COM
// program. The layout follows the DOS linkers:
//
//  - A public segment holds the chunks of its name and class from all
//    objects, in link order; a private segment holds the chunk of one
//    object. Each chunk is aligned as its SEGDEF says. The COMDATs that an
//    object allocates in a segment follow the object's chunk of it.
//  - Segments are ordered by class, in the order the linker first saw the
//    classes, and in a class in the order it first saw the segments. The
//    startup code, linked first, defines the usual segments to set it.
//  - Communal variables go in segment c_common, of class BSS, in DGROUP.
//  - The frame of a group is the paragraph of the first byte of its lowest
//    segment. Consecutive segments in no group share a frame while they
//    fit in 64 KiB from it (code with code, data with data of the same
//    alignment), as the "AUTO" groups of the Watcom linkers do: then far
//    calls between them can become near (--relax). A segment or group must
//    fit in 64 KiB from its frame.
//  - Chunks without data (BSS) at the end of the program take no room in
//    the file: the MZ header asks DOS for the memory.
//  - Segments of class DWARF (debug information) are not part of the
//    program, and are not written.
//
// NE output (Windows and OS/2) changes the layout so that each frame is one
// NE segment (see NEWriter.cpp): the segments of a group are put together,
// each frame starts at a paragraph and holds no part of another, and the
// loader applies the fixups that need the address of a segment.
//
//===----------------------------------------------------------------------===//

#include "Writer.h"
#include "Config.h"
#include "InputFiles.h"
#include "NE.h"
#include "SymbolTable.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/MapVector.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/BinaryFormat/OMF.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileOutputBuffer.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;
using namespace llvm::support;
using namespace lld;
using namespace lld::omf;

namespace {
/// A frame number, and whether it is absolute: an absolute frame is a fixed
/// paragraph, which the DOS loader does not relocate.
struct Frame {
  uint16_t number = 0;
  bool absolute = false;
};

/// A resolved fixup target: its address from the start of the image (or its
/// physical address, if absolute) and its default frame.
struct Target {
  uint64_t addr = 0;
  Frame frame;
  /// The segment that holds the target, or nullptr (a group, an absolute
  /// symbol).
  const OutputSegment *seg = nullptr;
  /// An imported symbol (NE output), or nullptr.
  Symbol *import = nullptr;
};

/// The size of an MZ header without relocations, and the room for each one.
constexpr uint32_t mzHeaderSize = 0x1c;
/// A .COM program is loaded after the 256-byte PSP, in one segment.
constexpr uint32_t comOrigin = 0x100;
/// DOS programs run in the first megabyte.
constexpr uint32_t maxImageSize = 0x100000;

class Writer {
public:
  void run();

private:
  void allocateCommons();
  void markLive();
  void createSegments();
  void assignAddresses();
  void layOutGroups();
  void packSegments();
  void buildImage();
  void applyRelocations(const Chunk *c);
  bool relaxFarBranch(const Chunk *c, const Relocation &r, const Target &target,
                      Frame frame);
  void findEntry();
  void findStack();
  void writeExe();
  void writeCom();
  void writeNEFile();
  bool isNE() const {
    return ctx.arg.format == OutputFormat::Windows ||
           ctx.arg.format == OutputFormat::OS2;
  }
  bool applyNERelocation(const Chunk *c, const Relocation &r,
                         const Target &target, Frame frame, int64_t addend);
  void writeFile(ArrayRef<uint8_t> header, ArrayRef<uint8_t> body);

  Frame chunkFrame(const Chunk *c) const;
  Frame symbolFrame(const Symbol *sym) const;
  uint64_t symbolAddr(const Symbol *sym) const;
  Symbol *resolveSymbol(ObjFile *file, uint32_t index);
  bool computeTarget(ObjFile *file, uint8_t method, uint32_t index,
                     int64_t disp, Target &out);
  bool computeFrame(ObjFile *file, uint8_t method, uint32_t index,
                    const Chunk *loc, const Target &target, Frame &out);

  Layout layout;
  /// The synthetic chunk of the communal variables, or nullptr.
  Chunk *commonChunk = nullptr;
  std::vector<uint8_t> image;
  /// The MZ relocations: the segment and offset of each base fixup.
  std::vector<std::pair<uint16_t, uint16_t>> relocations;
  /// NE output: the segments, entries and relocations.
  NEImage ne;
  /// The end of the bytes that go in the file.
  uint32_t fileEnd = 0;
  DenseSet<std::pair<Symbol *, ObjFile *>> reportedUndefined;
};
} // namespace

/// A frame and an offset as text, for diagnostics: ffff:oooo.
static std::string frameOffset(uint16_t frame, uint16_t offset) {
  return llvm::formatv("{0:x-4}:{1:x-4}", frame, offset).str();
}

/// True if the segment holds debug information, which is not loaded.
static bool isDebugClass(StringRef className) {
  return className.equals_insensitive("DWARF");
}

/// Give the communal variables room in c_common, a segment of class BSS in
/// DGROUP, and make them defined symbols.
void Writer::allocateCommons() {
  for (Symbol *sym : ctx.symtab->symbols) {
    if (sym->kind != Symbol::CommonKind)
      continue;
    if (!commonChunk) {
      commonChunk = make<Chunk>();
      commonChunk->name = "c_common";
      commonChunk->className = "BSS";
      commonChunk->combine = OMF::SC_Public;
      commonChunk->align = 2;
      ctx.symtab->segmentGroups.try_emplace("c_common",
                                            ctx.symtab->getGroup("DGROUP"));
    }
    // Word-align variables larger than a byte, as the DOS compilers do.
    if (sym->commonSize > 1)
      commonChunk->size = alignTo(commonChunk->size, 2);
    sym->kind = Symbol::DefinedKind;
    sym->chunk = commonChunk;
    sym->value = commonChunk->size;
    sym->group = ctx.symtab->segmentGroups.lookup("c_common");
    commonChunk->size += sym->commonSize;
  }
}

/// --gc-sections: keep only the code segment chunks and COMDATs that the
/// program uses. Data segment chunks are always kept, as DOS linkers do:
/// nothing refers to a constructor table entry, for example. The others
/// are kept when a kept chunk, or the start address, refers to them.
void Writer::markLive() {
  if (!ctx.arg.gcSections)
    return;

  SmallVector<const Chunk *, 256> worklist;
  // enqueue: make a chunk live and visit its fixups later.
  auto enqueue = [&](Chunk *c) {
    if (!c || c->live || c->discarded)
      return;
    c->live = true;
    worklist.push_back(c);
  };
  auto enqueueSymbol = [&](Symbol *sym) {
    if (!sym)
      return;
    sym = sym->resolve();
    if (sym->kind == Symbol::DefinedKind)
      enqueue(sym->chunk);
  };

  // Start with the chunks that are not removable.
  for (ObjFile *file : ctx.objects) {
    for (Chunk *c : file->segments) {
      if (c->isRemovable())
        c->live = false;
      else if (!isDebugClass(c->className))
        worklist.push_back(c);
    }
    for (Chunk *c : file->comdats)
      c->live = false;
  }
  if (commonChunk)
    worklist.push_back(commonChunk);

  // The start address.
  if (!ctx.arg.entry.empty()) {
    enqueueSymbol(ctx.symtab->find(ctx.arg.entry));
  } else {
    for (ObjFile *file : ctx.objects) {
      const auto &start = file->getObj().startAddress();
      if (!start)
        continue;
      if (start->TargetMethod == OMF::T_Segment)
        enqueue(file->segments[start->TargetIndex]);
      else
        enqueueSymbol(file->symbols[start->TargetIndex]);
      break;
    }
  }

  // NE: the exported symbols.
  for (const ExportSpec &e : ctx.exports)
    enqueueSymbol(ctx.symtab->find(e.internal.empty() ? e.name : e.internal));

  while (!worklist.empty()) {
    const Chunk *c = worklist.pop_back_val();
    for (const Relocation &r : c->relocs) {
      if (r.TargetMethod == OMF::T_Segment)
        enqueue(c->file->segments[r.TargetIndex]);
      else if (r.TargetMethod == OMF::T_External)
        enqueueSymbol(c->file->symbols[r.TargetIndex]);
    }
  }

  if (!ctx.arg.printGcSections)
    return;
  for (ObjFile *file : ctx.objects) {
    for (Chunk *c : file->segments)
      if (!c->live && c->size)
        message("removing unused segment " + c->getDisplayName());
    for (Chunk *c : file->comdats)
      if (!c->live && !c->discarded)
        message("removing unused COMDAT " + c->getDisplayName());
  }
}

/// Make the output segments, in the order of the layout: by class in the
/// order first seen, then by segment in the order first seen.
void Writer::createSegments() {
  // The segments of each class, with the classes in the order seen.
  MapVector<StringRef, std::vector<OutputSegment *>> classes;
  // The public segments, by name and class.
  DenseMap<std::pair<StringRef, StringRef>, OutputSegment *> publicSegments;

  // add: put a segment chunk in its output segment, creating that.
  auto add = [&](Chunk *c) {
    if (c->absolute || isDebugClass(c->className))
      return;
    OutputSegment *&os = publicSegments[{c->name, c->className}];
    if (!os || c->combine == OMF::SC_Private) {
      auto *seg = make<OutputSegment>();
      seg->name = c->name;
      seg->className = c->className;
      seg->combine = c->combine;
      seg->group = ctx.symtab->segmentGroups.lookup(c->name);
      classes[c->className].push_back(seg);
      if (c->combine == OMF::SC_Private)
        return seg->chunks.push_back(c);
      os = seg;
    }
    os->chunks.push_back(c);
  };

  for (ObjFile *file : ctx.objects)
    for (Chunk *c : file->segments)
      add(c);
  if (commonChunk)
    add(commonChunk);

  for (auto &[name, segs] : classes)
    llvm::append_range(layout.segments, segs);

  // NE: a group is one NE segment, so its segments go together, where its
  // first one is.
  if (isNE()) {
    std::vector<OutputSegment *> ordered;
    DenseSet<Group *> done;
    for (OutputSegment *seg : layout.segments) {
      if (!seg->group) {
        ordered.push_back(seg);
        continue;
      }
      if (!done.insert(seg->group).second)
        continue;
      for (OutputSegment *s : layout.segments)
        if (s->group == seg->group)
          ordered.push_back(s);
    }
    layout.segments = std::move(ordered);
  }
}

/// Give each live chunk and each segment its address.
///
/// NE: each frame starts at a paragraph. A frame is a group, or segments
/// in no group that the linker packs as packSegments does for DOS.
void Writer::assignAddresses() {
  uint64_t addr = 0;
  // NE: the first segment of the current frame, and its address.
  const OutputSegment *unit = nullptr;
  uint64_t unitAddr = 0;
  for (size_t i = 0; i < layout.segments.size(); ++i) {
    OutputSegment *seg = layout.segments[i];
    uint64_t segStart = addr;
    bool newUnit = false;
    if (isNE()) {
      bool code = seg->className.ends_with_insensitive("CODE");
      newUnit = !unit || seg->group != unit->group ||
                (!seg->group &&
                 (code != unit->className.ends_with_insensitive("CODE") ||
                  (!code && seg->chunks.size() &&
                   seg->chunks.front()->align != unit->align)));
      if (newUnit) {
        addr = alignTo(addr, 16);
        unit = seg;
        unitAddr = addr;
      }
    }
    bool first = true;
    uint64_t end = addr;
    // place: give a chunk its address in this segment.
    auto place = [&](Chunk *c) {
      if (!c->live)
        return;
      // The chunks of a common segment overlay one another.
      uint64_t at = seg->combine == OMF::SC_Common && !first
                        ? alignTo(seg->addr, c->align)
                        : alignTo(addr, c->align);
      if (first) {
        seg->addr = at;
        seg->align = c->align;
      }
      first = false;
      c->addr = at;
      c->osec = seg;
      end = std::max(end, at + c->size);
      addr = end;
    };
    for (Chunk *c : seg->chunks) {
      place(c);
      for (Chunk *cd : c->comdats)
        place(cd);
    }
    if (first)
      seg->addr = addr;
    // --stack makes the stack segment at least that large.
    if (seg->combine == OMF::SC_Stack &&
        end - seg->addr < ctx.arg.stackSize)
      end = seg->addr + ctx.arg.stackSize;
    // NE: segments in no group that do not fit in the frame start a new
    // one.
    if (isNE() && !newUnit && !seg->group && end - unitAddr >= 0xffff) {
      addr = segStart;
      unit = nullptr;
      --i;
      continue;
    }
    addr = end;
    seg->size = end - seg->addr;
    seg->frame = isNE() ? unitAddr >> 4 : seg->addr >> 4;
    if (end - uint64_t(seg->frame) * 16 > 0x10000)
      error("segment " + seg->name + " is larger than 64 KiB");
    if (end > (isNE() ? 0x1000000 : maxImageSize)) {
      error("the program is larger than " +
            Twine(isNE() ? "16 MiB" : "1 MiB"));
      return;
    }
  }
  layout.imageSize = addr;
}

/// Give each group its frame: the paragraph of the first byte of its lowest
/// segment.
void Writer::layOutGroups() {
  for (OutputSegment *seg : layout.segments)
    if (seg->group)
      seg->group->segments.push_back(seg);
  for (Group *g : ctx.symtab->groups) {
    if (g->segments.empty())
      continue;
    uint32_t low = UINT32_MAX;
    for (OutputSegment *seg : g->segments)
      low = std::min(low, seg->addr);
    g->frame = low >> 4;
    g->addr = uint32_t(g->frame) * 16;
    for (OutputSegment *seg : g->segments)
      if (seg->addr + seg->size - g->addr > 0x10000)
        error("group " + g->name + " is larger than 64 KiB: segment " +
              seg->name + " ends at offset 0x" +
              utohexstr(seg->addr + seg->size - g->addr));
  }
}

/// Give the consecutive segments that are in no group a shared frame while
/// they fit in 64 KiB from it. Code packs with code, and data with data of
/// the same alignment, as in the Watcom linkers.
void Writer::packSegments() {
  const OutputSegment *start = nullptr;
  for (OutputSegment *seg : layout.segments) {
    if (seg->group) {
      start = nullptr;
      continue;
    }
    bool code = seg->className.ends_with_insensitive("CODE");
    bool fits = start &&
                code == start->className.ends_with_insensitive("CODE") &&
                (code || seg->align == start->align) &&
                seg->addr + seg->size - uint32_t(start->frame) * 16 < 0xffff;
    if (fits)
      seg->frame = start->frame;
    else
      start = seg;
  }
}

/// Copy the data of the live chunks into the image, and find the end of
/// the data that goes in the file.
void Writer::buildImage() {
  image.assign(layout.imageSize, 0);
  auto copy = [&](const Chunk *c) {
    if (!c->live || c->absolute || !c->osec)
      return;
    if (c->hasData && c->size)
      fileEnd = std::max(fileEnd, c->addr + c->size);
    size_t n = std::min<size_t>(c->data.size(), c->size);
    if (n)
      memcpy(image.data() + c->addr, c->data.data(), n);
  };
  for (OutputSegment *seg : layout.segments)
    for (Chunk *c : seg->chunks) {
      copy(c);
      for (Chunk *cd : c->comdats)
        copy(cd);
    }
}

/// The frame of a chunk: its segment's, or the fixed frame of an absolute
/// segment.
Frame Writer::chunkFrame(const Chunk *c) const {
  if (c->absolute)
    return {c->frame, true};
  return {c->osec ? c->osec->frame : uint16_t(0), false};
}

/// The frame of a symbol: its group's if the PUBDEF names one, else its
/// segment's.
Frame Writer::symbolFrame(const Symbol *sym) const {
  if (sym->kind == Symbol::AbsoluteKind)
    return {sym->frame, true};
  if (sym->group && !sym->group->segments.empty())
    return {sym->group->frame, false};
  return chunkFrame(sym->chunk);
}

/// The address of a defined symbol from the start of the image, or its
/// physical address if it is absolute.
uint64_t Writer::symbolAddr(const Symbol *sym) const {
  if (sym->kind == Symbol::AbsoluteKind)
    return uint64_t(sym->frame) * 16 + sym->value;
  if (sym->chunk->absolute)
    return uint64_t(sym->chunk->frame) * 16 + sym->value;
  return sym->chunk->addr + sym->value;
}

/// Get the definition of a symbol that a fixup in file refers to.
///
/// \param file  The object with the fixup.
/// \param index The index of the symbol in the object's symbol list.
/// \returns The defining symbol, or nullptr after reporting it undefined.
Symbol *Writer::resolveSymbol(ObjFile *file, uint32_t index) {
  Symbol *sym = file->symbols[index];
  Symbol *def = sym ? sym->resolve() : nullptr;
  if (def && def->isDefined() &&
      (def->kind != Symbol::DefinedKind || def->chunk->live ||
       def->chunk->absolute))
    return def;
  if (reportedUndefined.insert({sym, file}).second)
    error("undefined symbol: " +
          (sym ? sym->name : file->getObj().symbols_list()[index].Name) +
          "\n>>> referenced by " + toString(file));
  return nullptr;
}

/// Compute the target of a fixup or start address.
///
/// \param file   The object with the fixup.
/// \param method The OMF target method: T_Segment, T_Group or T_External.
/// \param index  The target datum, as the OMF reader gives it.
/// \param disp   The displacement field.
/// \param out    Set to the address and default frame of the target.
/// \returns False after an error.
bool Writer::computeTarget(ObjFile *file, uint8_t method, uint32_t index,
                           int64_t disp, Target &out) {
  switch (method) {
  case OMF::T_Segment: {
    const Chunk *c = file->segments[index];
    out.frame = chunkFrame(c);
    out.addr = (c->absolute ? uint64_t(c->frame) * 16 : c->addr) + disp;
    out.seg = c->absolute ? nullptr : c->osec;
    return true;
  }
  case OMF::T_Group: {
    const Group *g = file->groups[index];
    out.frame = {g->frame, false};
    out.addr = g->addr + disp;
    return true;
  }
  case OMF::T_External: {
    Symbol *sym = resolveSymbol(file, index);
    if (!sym)
      return false;
    if (sym->kind == Symbol::ImportKind) {
      if (!isNE()) {
        error("symbol " + sym->name + " is imported from " +
              sym->importModule + ", which needs NE output "
              "(--format=windows or --format=os2)\n>>> referenced by " +
              toString(file));
        return false;
      }
      out.import = sym;
      out.addr = disp;
      return true;
    }
    out.frame = symbolFrame(sym);
    out.addr = symbolAddr(sym) + disp;
    if (sym->kind == Symbol::DefinedKind && !sym->chunk->absolute)
      out.seg = sym->chunk->osec;
    return true;
  }
  }
  error(toString(file) + ": unsupported fixup target method " + Twine(method));
  return false;
}

/// Compute the frame of a fixup or start address.
///
/// \param file   The object with the fixup.
/// \param method The OMF frame method.
/// \param index  The frame datum, as the OMF reader gives it.
/// \param loc    The chunk that holds the fixup (for F_Location).
/// \param target The target, for F_Target.
/// \param out    Set to the frame.
/// \returns False after an error.
bool Writer::computeFrame(ObjFile *file, uint8_t method, uint32_t index,
                          const Chunk *loc, const Target &target, Frame &out) {
  switch (method) {
  case OMF::F_Segment:
    out = chunkFrame(file->segments[index]);
    return true;
  case OMF::F_Group:
    out = {file->groups[index]->frame, false};
    return true;
  case OMF::F_External:
    if (const Symbol *sym = resolveSymbol(file, index)) {
      // The frame of an import is the import's: the loader gives it.
      out = sym->kind == Symbol::ImportKind ? target.frame : symbolFrame(sym);
      return true;
    }
    return false;
  case OMF::F_Location:
    out = chunkFrame(loc);
    return true;
  case OMF::F_Target:
    out = target.frame;
    return true;
  }
  error(toString(file) + ": unsupported fixup frame method " + Twine(method));
  return false;
}

/// Apply the fixups of a live chunk to the image. Base fixups get an MZ
/// relocation, unless their frame is absolute.
void Writer::applyRelocations(const Chunk *c) {
  for (const Relocation &r : c->relocs) {
    Target target;
    Frame frame;
    if (!computeTarget(c->file, r.TargetMethod, r.TargetIndex, r.Displacement,
                       target) ||
        !computeFrame(c->file, r.FrameMethod, r.FrameIndex, c, target, frame))
      continue;

    uint32_t loc = c->addr + r.Offset;
    uint8_t *p = image.data() + loc;
    if (isNE() && applyNERelocation(c, r, target, frame, 0))
      continue;
    auto where = [&]() -> std::string {
      return (c->getDisplayName() + "+0x" + utohexstr(r.Offset) + " (to " +
              r.TargetName + ")")
          .str();
    };
    // The offset of the target in the frame, which must be in it.
    int64_t frameOffset = int64_t(target.addr) - int64_t(frame.number) * 16;
    // offsetValue: the value of an offset field of the given size.
    auto offsetValue = [&](unsigned size, int64_t addend) -> int64_t {
      if (!r.SegRelative)
        return int64_t(target.addr) - int64_t(loc + size) + addend;
      if (frameOffset < 0 || frameOffset > (size == 4 ? INT64_MAX : 0x10000))
        error(where() + ": the target is outside the 64 KiB frame of the "
                        "fixup");
      return frameOffset + addend;
    };
    // addBase: write a frame number, and an MZ relocation for it. (NE
    // output has its own, in applyNERelocation.)
    auto addBase = [&](uint32_t at) {
      uint8_t *b = image.data() + at;
      endian::write16le(b, endian::read16le(b) + frame.number);
      if (frame.absolute)
        return;
      uint16_t seg = c->osec->frame;
      relocations.push_back({seg, uint16_t(at - uint32_t(seg) * 16)});
    };

    if (!r.SegRelative && (r.LocType == OMF::LT_Base16 ||
                           r.LocType == OMF::LT_Pointer32 || r.LocType == 11)) {
      error(where() + ": a self-relative segment fixup is not possible");
      continue;
    }
    switch (r.LocType) {
    case OMF::LT_LowByte:
      *p = uint8_t(offsetValue(1, int8_t(*p)));
      break;
    case OMF::LT_HighByte:
      *p = uint8_t(offsetValue(1, int64_t(*p) << 8) >> 8);
      break;
    case OMF::LT_Offset16:
    case 5: // An offset that the loader resolves: the same for DOS.
      endian::write16le(p, offsetValue(2, int16_t(endian::read16le(p))));
      break;
    case OMF::LT_Base16:
      addBase(loc);
      break;
    case OMF::LT_Pointer32:
      if (ctx.arg.relax && relaxFarBranch(c, r, target, frame))
        break;
      endian::write16le(p, offsetValue(2, int16_t(endian::read16le(p))));
      addBase(loc + 2);
      break;
    case OMF::LT_Offset32:
    case 13:
      endian::write32le(p, offsetValue(4, int32_t(endian::read32le(p))));
      break;
    case 11: // A 16:32 pointer.
      endian::write32le(p, offsetValue(4, int32_t(endian::read32le(p))));
      addBase(loc + 4);
      break;
    default:
      error(where() + ": unsupported fixup location type " + Twine(r.LocType));
    }
  }
}

/// NE: apply a fixup that needs the address of a segment, which only the
/// loader knows, by adding an NE relocation. A far pointer becomes one
/// relocation for both words. A target in a moveable code segment goes
/// through its moveable entry, which the loader keeps up to date.
///
/// \param c      The chunk that holds the fixup.
/// \param r      The fixup.
/// \param target The resolved target.
/// \param frame  The frame of the fixup.
/// \param addend Unused; the addend is in the image.
/// \returns True if the fixup is done (or is an error), false if it needs
///          no relocation and is applied as for DOS.
bool Writer::applyNERelocation(const Chunk *c, const Relocation &r,
                               const Target &target, Frame frame,
                               int64_t addend) {
  (void)addend;
  uint32_t loc = c->addr + r.Offset;
  uint8_t *p = image.data() + loc;
  auto where = [&]() -> std::string {
    return (c->getDisplayName() + "+0x" + utohexstr(r.Offset) + " (to " +
            r.TargetName + ")")
        .str();
  };
  uint8_t locSeg = ne.segmentOfFrame.lookup(c->osec->frame);
  NESegment &seg = ne.segments[locSeg - 1];
  // add: add a relocation. A value in place that is not 0 makes it
  // additive; else the place ends the chain of the relocation (FFFFh).
  auto add = [&](NERelocation rel, uint8_t *word) {
    rel.offset = loc - seg.addr;
    rel.additive = endian::read16le(word) != 0;
    if (!rel.additive)
      endian::write16le(word, 0xffff);
    seg.relocs.push_back(rel);
  };

  if (target.import) {
    if (!r.SegRelative) {
      error(where() + ": a self-relative fixup to an imported symbol is not "
                      "possible");
      return true;
    }
    target.import->importUsed = true;
    NERelocation rel{};
    rel.kind = NERelocation::Import;
    rel.import = target.import;
    switch (r.LocType) {
    case OMF::LT_Pointer32:
      rel.addrType = ne::addrFarPointer;
      if (endian::read16le(p + 2) != 0) {
        error(where() + ": a far pointer to an imported symbol cannot have "
                        "a segment addend");
        return true;
      }
      break;
    case OMF::LT_Base16:
      rel.addrType = ne::addrSegment;
      break;
    case OMF::LT_Offset16:
    case 5:
      rel.addrType = ne::addrOffset;
      break;
    case OMF::LT_LowByte:
      rel.addrType = ne::addrLowByte;
      break;
    default:
      error(where() + ": unsupported fixup type to an imported symbol");
      return true;
    }
    // The displacement of the fixup is added to the value in place.
    if (target.addr) {
      uint16_t v = endian::read16le(p) + target.addr;
      endian::write16le(p, v);
    }
    add(rel, p);
    return true;
  }

  if (!r.SegRelative && target.seg && target.seg->frame != c->osec->frame) {
    error(where() + ": a self-relative fixup to another segment is not "
                    "possible in an NE file");
    return true;
  }
  if (r.LocType != OMF::LT_Base16 && r.LocType != OMF::LT_Pointer32)
    return false;
  if (frame.absolute)
    return false; // A fixed paragraph: no relocation, as for DOS.
  if (r.LocType == OMF::LT_Pointer32 && ctx.arg.relax &&
      relaxFarBranch(c, r, target, frame))
    return true;

  uint8_t targetSeg = ne.segmentOfFrame.lookup(frame.number);
  if (!targetSeg) {
    error(where() + ": the frame of the fixup is not a segment of the "
                    "program");
    return true;
  }
  int64_t frameOffset = int64_t(target.addr) - int64_t(frame.number) * 16;
  if (frameOffset < 0 || frameOffset > 0xffff) {
    error(where() + ": the target is outside the 64 KiB frame of the fixup");
    return true;
  }
  NERelocation rel{};
  rel.kind = NERelocation::Internal;
  uint8_t *segWord = r.LocType == OMF::LT_Pointer32 ? p + 2 : p;
  if (endian::read16le(segWord) != 0) {
    error(where() + ": a segment fixup with an addend is not possible in an "
                    "NE file");
    return true;
  }
  uint16_t offset = frameOffset;
  if (r.LocType == OMF::LT_Pointer32) {
    // The loader writes the offset: the target with the addend.
    offset += endian::read16le(p);
    endian::write16le(p, 0);
    rel.addrType = ne::addrFarPointer;
  } else {
    rel.addrType = ne::addrSegment;
  }
  const NESegment &dest = ne.segments[targetSeg - 1];
  if (dest.isCode && (dest.flags & ne::segMovable)) {
    rel.segment = 0xff;
    rel.target = getMovableEntry(ne, targetSeg, offset);
  } else {
    rel.segment = targetSeg;
    rel.target = offset;
  }
  add(rel, p);
  return true;
}

/// --relax: make a far call or jump to the same segment near, as the DOS
/// linkers do, so that it needs no MZ relocation and runs faster. The
/// target must be in a segment of the same frame (see packSegments):
///
///   CALL FAR seg:off (9A off seg)  ->  NOP; PUSH CS; CALL NEAR (90 0E E8 rel)
///   JMP FAR seg:off  (EA off seg)  ->  JMP NEAR; MOV AX,AX     (E9 rel 89 C0)
///
/// The called function still returns with RETF: PUSH CS gives it the code
/// segment to return to. Only a 16:16 pointer fixup in code, after a 9A or
/// EA opcode byte, with the frame of its own segment, is changed.
///
/// \param c      The chunk that holds the fixup.
/// \param r      The fixup: a segment-relative LT_Pointer32.
/// \param target The resolved target.
/// \param frame  The frame of the fixup.
/// \returns True if the instruction was changed and the fixup is done.
bool Writer::relaxFarBranch(const Chunk *c, const Relocation &r,
                            const Target &target, Frame frame) {
  if (!r.SegRelative || r.Offset == 0 || !c->isCode() || frame.absolute ||
      !target.seg || target.seg->frame != c->osec->frame ||
      frame.number != c->osec->frame)
    return false;
  uint32_t opcode = c->addr + r.Offset - 1;
  uint8_t *p = image.data() + opcode;
  // The segment word holds an addend in paragraphs, which must be 0.
  if ((p[0] != 0x9a && p[0] != 0xea) || endian::read16le(p + 3) != 0)
    return false;
  // The near displacement is from the end of the near instruction, which
  // ends 2 bytes before the 5-byte far one for a jump and at its end for a
  // call.
  int64_t addend = int16_t(endian::read16le(p + 1));
  int64_t dest = int64_t(target.addr) + addend;
  if (p[0] == 0x9a) {
    p[0] = 0x90;
    p[1] = 0x0e;
    p[2] = 0xe8;
    endian::write16le(p + 3, uint16_t(dest - int64_t(opcode + 5)));
  } else {
    p[0] = 0xe9;
    endian::write16le(p + 1, uint16_t(dest - int64_t(opcode + 3)));
    p[3] = 0x89;
    p[4] = 0xc0;
  }
  return true;
}

/// Find the start address: the --entry symbol, or the start address of the
/// first object that has one (the startup code).
void Writer::findEntry() {
  Target target;
  Frame frame;
  if (!ctx.arg.entry.empty()) {
    Symbol *sym = ctx.symtab->find(ctx.arg.entry);
    if (sym)
      sym = sym->resolve();
    if (!sym || !sym->isDefined()) {
      error("entry symbol not defined: " + ctx.arg.entry);
      return;
    }
    target.addr = symbolAddr(sym);
    frame = symbolFrame(sym);
  } else {
    ObjFile *main = nullptr;
    for (ObjFile *file : ctx.objects)
      if (file->getObj().startAddress()) {
        main = file;
        break;
      }
    if (!main) {
      // A DLL needs no start address.
      if (!(isNE() && ctx.arg.dll))
        error("no start address: link the startup code first, or use "
              "--entry");
      return;
    }
    const auto &start = *main->getObj().startAddress();
    if (!computeTarget(main, start.TargetMethod, start.TargetIndex,
                       start.Displacement, target) ||
        !computeFrame(main, start.FrameMethod, start.FrameIndex, nullptr,
                      target, frame))
      return;
  }
  int64_t offset = int64_t(target.addr) - int64_t(frame.number) * 16;
  if (offset < 0 || offset > 0xffff) {
    error("the start address is outside its frame");
    return;
  }
  layout.entryFrame = frame.number;
  layout.hasEntry = true;
  layout.entryOffset = offset;
}

/// Find the initial stack: SS is the frame of the first segment of combine
/// type stack, and SP the offset of its end.
void Writer::findStack() {
  for (OutputSegment *seg : layout.segments) {
    if (seg->combine != OMF::SC_Stack)
      continue;
    layout.stackFrame = seg->frame;
    layout.stackOffset = uint16_t(seg->addr + seg->size - seg->frame * 16);
    return;
  }
  if (ctx.arg.format == OutputFormat::Exe)
    warn("no stack segment");
}

/// NE: find the segments of DGROUP, the start address and the stack, and
/// write the file.
void Writer::writeNEFile() {
  if (Group *dgroup = ctx.symtab->getGroup("DGROUP");
      !dgroup->segments.empty())
    ne.autoData = ne.segmentOfFrame.lookup(dgroup->frame);
  if (layout.hasEntry) {
    ne.entrySegment = ne.segmentOfFrame.lookup(layout.entryFrame);
    ne.entryOffset = layout.entryOffset;
  }
  // The stack: in DGROUP, at its end. As the Watcom linkers do, a program
  // gets a stack (SP 0: the loader puts it after DGROUP) of the size of
  // --stack, or of the stack segment. The stack segment is not part of the
  // size of DGROUP; if it is smaller than --stack, it becomes the stack.
  if (!ctx.arg.dll && ne.autoData) {
    NESegment &dg = ne.segments[ne.autoData - 1];
    ne.stackSegment = ne.autoData;
    uint32_t stack = ctx.arg.stackSize;
    const OutputSegment *stackSeg = nullptr;
    for (const OutputSegment *seg : layout.segments)
      if (seg->combine == OMF::SC_Stack)
        stackSeg = seg;
    if (stackSeg && stackSeg->frame == dg.frame) {
      if (!stack)
        stack = stackSeg->size;
      uint32_t uninit = dg.memSize - dg.fileSize;
      if (uninit < stack) {
        stack = uninit;
        dg.memSize = dg.fileSize;
      } else {
        dg.memSize -= stack;
      }
    }
    ne.stackSize = stack;
  }
  for (const NESegment &s : ne.segments)
    if (s.relocs.size() > 0xffff)
      error("too many relocations in an NE segment");
  if (errorCount())
    return;
  layout.fileSize = writeNE(ne, image);
  for (const NESegment &s : ne.segments)
    layout.relocations += s.relocs.size();
}

/// Write the output file: a header, then the body.
void Writer::writeFile(ArrayRef<uint8_t> header, ArrayRef<uint8_t> body) {
  layout.fileSize = header.size() + body.size();
  Expected<std::unique_ptr<FileOutputBuffer>> bufOrErr =
      FileOutputBuffer::create(ctx.arg.outputFile, layout.fileSize,
                               FileOutputBuffer::F_executable);
  if (!bufOrErr) {
    error("cannot open " + ctx.arg.outputFile + ": " +
          toString(bufOrErr.takeError()));
    return;
  }
  std::unique_ptr<FileOutputBuffer> &buf = *bufOrErr;
  uint8_t *out = buf->getBufferStart();
  if (!header.empty())
    memcpy(out, header.data(), header.size());
  if (!body.empty())
    memcpy(out + header.size(), body.data(), body.size());
  if (Error e = buf->commit())
    error("cannot write " + ctx.arg.outputFile + ": " + toString(std::move(e)));
}

/// Write an MZ executable: the header with the relocations, padded to a
/// paragraph, then the image up to the end of its data.
void Writer::writeExe() {
  if (relocations.size() > 0xffff) {
    error("too many segment relocations: " + Twine(relocations.size()));
    return;
  }
  uint32_t headerSize = alignTo(mzHeaderSize + 4 * relocations.size(), 16);
  std::vector<uint8_t> header(headerSize, 0);
  uint32_t fileSize = headerSize + fileEnd;
  uint32_t bss = layout.imageSize - fileEnd;
  uint8_t *h = header.data();
  h[0] = 'M';
  h[1] = 'Z';
  endian::write16le(h + 0x02, fileSize % 512);            // e_cblp
  endian::write16le(h + 0x04, divideCeil(fileSize, 512)); // e_cp
  endian::write16le(h + 0x06, relocations.size());        // e_crlc
  endian::write16le(h + 0x08, headerSize / 16);           // e_cparhdr
  endian::write16le(h + 0x0a, divideCeil(bss, 16));       // e_minalloc
  endian::write16le(h + 0x0c, 0xffff);                    // e_maxalloc
  endian::write16le(h + 0x0e, layout.stackFrame);         // e_ss
  endian::write16le(h + 0x10, layout.stackOffset);        // e_sp
  endian::write16le(h + 0x14, layout.entryOffset);        // e_ip
  endian::write16le(h + 0x16, layout.entryFrame);         // e_cs
  endian::write16le(h + 0x18, mzHeaderSize);              // e_lfarlc
  uint8_t *rel = h + mzHeaderSize;
  for (auto [seg, off] : relocations) {
    endian::write16le(rel, off);
    endian::write16le(rel + 2, seg);
    rel += 4;
  }
  layout.relocations = relocations.size();
  writeFile(header, ArrayRef(image).take_front(fileEnd));
}

/// Write a .COM program: the image from offset 100h, after the PSP.
void Writer::writeCom() {
  if (!relocations.empty()) {
    error("a .COM program cannot have segment relocations: there are " +
          Twine(relocations.size()) + "; the first is at " +
          frameOffset(relocations.front().first, relocations.front().second));
    return;
  }
  if (layout.entryFrame != 0 || layout.entryOffset != comOrigin)
    error("the start address of a .COM program must be 0000:0100, not " +
          frameOffset(layout.entryFrame, layout.entryOffset));
  if (layout.imageSize > 0x10000)
    error("a .COM program must fit in 64 KiB; this one takes 0x" +
          utohexstr(layout.imageSize) + " bytes");
  for (uint32_t i = 0, e = std::min<uint32_t>(comOrigin, image.size()); i != e;
       ++i)
    if (image[i]) {
      error("a .COM program has data in its first 256 bytes, which are the "
            "PSP: start its code with .org 0x100");
      return;
    }
  ArrayRef<uint8_t> body;
  if (fileEnd > comOrigin)
    body = ArrayRef(image).slice(comOrigin, fileEnd - comOrigin);
  writeFile({}, body);
}

void Writer::run() {
  allocateCommons();
  markLive();
  createSegments();
  assignAddresses();
  if (errorCount())
    return;
  layOutGroups();
  if (!isNE())
    packSegments();
  buildImage();
  if (isNE()) {
    createNESegments(layout, ne);
    for (auto [frame, seg] : ne.segmentOfFrame)
      layout.frameLabels[frame] = seg;
    addNEExports(ne, [&](const Symbol *sym, uint8_t &seg, uint16_t &off) {
      Frame f = symbolFrame(sym);
      seg = ne.segmentOfFrame.lookup(f.number);
      int64_t o = int64_t(symbolAddr(sym)) - int64_t(f.number) * 16;
      if (f.absolute || !seg || o < 0 || o > 0xffff) {
        error("cannot export " + sym->name + ": not in a segment");
        return false;
      }
      off = o;
      return true;
    });
    if (errorCount())
      return;
  }
  for (OutputSegment *seg : layout.segments)
    for (Chunk *c : seg->chunks) {
      if (c->live)
        applyRelocations(c);
      for (Chunk *cd : c->comdats)
        if (cd->live)
          applyRelocations(cd);
    }
  findEntry();
  findStack();
  if (errorCount())
    return;
  if (ctx.arg.format == OutputFormat::Com)
    writeCom();
  else if (isNE())
    writeNEFile();
  else
    writeExe();
  if (!ctx.arg.mapFile.empty())
    writeMapFile(layout);
}

void lld::omf::writeResult() { Writer().run(); }
