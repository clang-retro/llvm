//===- VxDWriter.cpp ------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Links i386 COFF objects into a Windows VxD (a virtual device driver: an
// LE file for the VMM of Windows 3.x, 95, 98 and ME), as Microsoft's LINK
// did with /VXD and JWlink does with "format windows vxd".
//
// The link has two steps:
//
//  1. lld's COFF linker links the objects into a PE image. Each input
//     section goes, by its name and kind, into one of six output sections,
//     as the DDK names them: locked (_LTEXT, .text, and the like), init
//     (_ITEXT, _IDATA) or pageable (_PTEXT, _PDATA), each for code and for
//     data. /lldlayout writes the relocations and the symbols of the image
//     to a file.
//  2. This file writes each of the six sections that is not empty as an
//     object of the LE file. The loader puts each object at an address of
//     its own, so each absolute address is a 32-bit offset fixup, and each
//     relative one to a different object is a self-relative fixup.
//
// The VxD exports one symbol, its Device Descriptor Block (NAME_DDB), as
// ordinal 1. The header has the device ID and the DDK version of the DDB.
//
//===----------------------------------------------------------------------===//

#include "Config.h"
#include "LX.h"
#include "LXImage.h"
#include "lld/Common/Driver.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/Object/Archive.h"
#include "llvm/Object/COFF.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FileUtilities.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/raw_ostream.h"

LLD_HAS_DRIVER(coff)

using namespace llvm;
using namespace llvm::object;
using namespace llvm::support;
using namespace lld;
using namespace lld::omf;

namespace {
/// The kinds of object of a VxD, in the order of the objects in the file.
enum VxDKind {
  LockedCode,
  InitCode,
  PageableCode,
  LockedData,
  InitData,
  PageableData,
  NumKinds
};

/// For each kind: the name of its section in the PE image, its name in the
/// map file, and its object flags (as JWlink gives them, which the loader
/// reads to know the kind).
struct KindInfo {
  StringRef section;
  StringRef mapName;
  uint32_t flags;
};
constexpr KindInfo kinds[NumKinds] = {
    {"VXDLC", "_LTEXT", objRead | objExec | objPreload | objBig},
    {"VXDIC", "_ITEXT", objRead | objExec | objDiscardable | objBig},
    {"VXDPC", "_PTEXT", objRead | objExec | objBig},
    {"VXDLD", "_LDATA", objRead | objWrite | objShared | objPreload | objBig},
    {"VXDID", "_IDATA",
     objRead | objWrite | objShared | objDiscardable | objBig},
    {"VXDPD", "_PDATA", objRead | objWrite | objShared | objBig},
};

/// The kind of object that an input section goes into: init for _ITEXT
/// and _IDATA, pageable for _PTEXT and _PDATA (any case), else locked.
///
/// \param name The section name, without a '$' suffix.
/// \param code True for code, false for data.
VxDKind kindOf(StringRef name, bool code) {
  int offset = 0;
  if (name.size() == 6 && name[0] == '_' &&
      (name.substr(2).equals_insensitive("TEXT") ||
       name.substr(2).equals_insensitive("DATA"))) {
    char c = toUpper(name[1]);
    offset = c == 'I' ? 1 : c == 'P' ? 2 : 0;
  }
  return VxDKind((code ? LockedCode : LockedData) + offset);
}

/// A symbol of the image, from the layout file.
struct ImageSymbol {
  StringRef name;
  StringRef file;
  uint32_t rva;
};

/// Reads the PE image and the layout file that lld's COFF linker wrote and
/// writes the VxD.
class VxDWriter : public LXImage {
public:
  VxDWriter(const COFFObjectFile &pe, StringRef layout)
      : pe(pe), layout(layout) {}
  void run();

private:
  void readObjects();
  void readLayout();
  void addFixups();
  void writeMap();
  LXHeader header() const;

  const COFFObjectFile &pe;
  StringRef layout;
  /// The bytes of each object: the sections of its kind, from the first one
  /// to the end of the last one.
  std::vector<std::vector<uint8_t>> objectData;
  /// The kind of each object.
  std::vector<VxDKind> objectKinds;
  std::vector<uint32_t> absRelocs, relRelocs;
  std::vector<ImageSymbol> symbols;
  StringMap<uint32_t> symbolRVA;
};
} // namespace

/// Make an object of each kind whose section is not empty.
void VxDWriter::readObjects() {
  for (int k = 0; k < NumKinds; ++k) {
    uint32_t start = UINT32_MAX, end = 0;
    std::vector<const coff_section *> parts;
    for (const SectionRef &s : pe.sections()) {
      const coff_section *sec = pe.getCOFFSection(s);
      Expected<StringRef> name = pe.getSectionName(sec);
      if (!name) {
        error("cannot read the PE image: " + toString(name.takeError()));
        return;
      }
      if (*name != kinds[k].section || sec->VirtualSize == 0)
        continue;
      parts.push_back(sec);
      start = std::min<uint32_t>(start, sec->VirtualAddress);
      end = std::max<uint32_t>(end, sec->VirtualAddress + sec->VirtualSize);
    }
    if (parts.empty())
      continue;
    // The bytes in the file: up to the end of the last initialized data.
    std::vector<uint8_t> data;
    for (const coff_section *sec : parts) {
      ArrayRef<uint8_t> contents;
      if (Error e = pe.getSectionContents(sec, contents)) {
        error("cannot read the PE image: " + toString(std::move(e)));
        return;
      }
      contents = contents.take_front(sec->VirtualSize);
      if (contents.empty() ||
          llvm::all_of(contents, [](uint8_t b) { return b == 0; }))
        continue;
      uint32_t at = sec->VirtualAddress - start;
      if (data.size() < at + contents.size())
        data.resize(at + contents.size(), 0);
      llvm::copy(contents, data.begin() + at);
    }
    objectData.push_back(std::move(data));
    objectKinds.push_back(VxDKind(k));
    LXObject obj;
    obj.addr = start;
    obj.memSize = end - start;
    obj.flags = kinds[k].flags;
    objects.push_back(obj);
  }
  // Each object must hold only sections of its kind.
  for (const SectionRef &s : pe.sections()) {
    const coff_section *sec = pe.getCOFFSection(s);
    if (sec->VirtualSize == 0 ||
        (sec->Characteristics & COFF::IMAGE_SCN_MEM_DISCARDABLE))
      continue;
    Expected<StringRef> name = pe.getSectionName(sec);
    if (!name) {
      consumeError(name.takeError());
      continue;
    }
    uint16_t obj = objectOf(sec->VirtualAddress);
    if (!obj || kinds[objectKinds[obj - 1]].section != *name)
      error("section " + *name + " of the PE image is not in a VxD object");
  }
  // The base addresses in the file are those that JWlink gives: from 0,
  // each object at the page after the end of the one before it.
  uint32_t base = 0;
  for (auto [obj, data] : llvm::zip(objects, objectData)) {
    obj.data = data;
    obj.pages = divideCeil(data.size(), lxPageSize);
    obj.tableAddr = base;
    base += alignTo(obj.memSize, lxPageSize);
  }
  numberPages();
}

/// Read the relocations and the symbols in the layout file.
void VxDWriter::readLayout() {
  SmallVector<StringRef, 0> lines;
  layout.split(lines, '\n', -1, false);
  for (StringRef line : lines) {
    auto [kind, rest] = line.split(' ');
    auto [rvaText, tail] = rest.split(' ');
    uint32_t rva;
    if (rvaText.getAsInteger(16, rva)) {
      error("cannot read the layout of the PE image: " + line);
      return;
    }
    if (kind == "abs") {
      absRelocs.push_back(rva);
    } else if (kind == "rel") {
      relRelocs.push_back(rva);
    } else if (kind == "sym") {
      auto [name, file] = tail.split(' ');
      symbols.push_back({name, file, rva});
      symbolRVA.try_emplace(name, rva);
    }
  }
}

/// Make the fixups: one for each absolute address, and one for each
/// relative address to a different object.
void VxDWriter::addFixups() {
  // The 32-bit value at an RVA in an object, or nothing if the RVA is not
  // in the bytes of an object.
  auto read32 = [&](uint32_t rva, uint16_t &obj) -> std::optional<uint32_t> {
    obj = objectOf(rva);
    if (!obj)
      return std::nullopt;
    const std::vector<uint8_t> &data = objectData[obj - 1];
    uint32_t off = rva - objects[obj - 1].addr;
    if (off + 4 > data.size())
      return std::nullopt;
    return endian::read32le(&data[off]);
  };
  uint32_t imageBase = pe.getImageBase();
  for (uint32_t rva : absRelocs) {
    uint16_t obj;
    std::optional<uint32_t> v = read32(rva, obj);
    uint16_t target = v ? objectOf(*v - imageBase) : 0;
    if (!target) {
      error("a 32-bit address at RVA 0x" + utohexstr(rva) +
            " is not in a VxD object");
      continue;
    }
    fixups.push_back(
        {rva, srcOffset32, target, *v - imageBase - objects[target - 1].addr});
  }
  for (uint32_t rva : relRelocs) {
    uint16_t obj;
    std::optional<uint32_t> v = read32(rva, obj);
    if (!v)
      continue;
    uint32_t dest = rva + 4 + *v;
    uint16_t target = objectOf(dest);
    if (!target) {
      error("a relative address at RVA 0x" + utohexstr(rva) +
            " is not in a VxD object");
      continue;
    }
    if (target != obj)
      fixups.push_back(
          {rva, srcRel32, target, dest - objects[target - 1].addr});
  }
  llvm::sort(fixups,
             [](const Fixup &a, const Fixup &b) { return a.addr < b.addr; });
}

/// The values of the header: the VxD type, and the device ID and DDK
/// version from the DDB.
LXHeader VxDWriter::header() const {
  LXHeader hdr;
  hdr.os = 4; // Windows 386.
  hdr.stubMessage = "This program cannot be run in DOS mode.\r\n$";
  switch (ctx.arg.vxdType) {
  case VxDType::Win31:
    hdr.moduleFlags = 0x8020;
    break;
  case VxDType::Static:
    hdr.moduleFlags = 0x28000;
    break;
  case VxDType::Dynamic:
    hdr.moduleFlags = 0x38000;
    break;
  }
  // The DDB: its SDK version at +4 and its device number at +6.
  if (exports.size() == 1) {
    const LXExport &e = exports[0];
    const std::vector<uint8_t> &data = objectData[e.object - 1];
    if (e.offset + 8 <= data.size()) {
      hdr.vxdDdkVersion = endian::read16le(&data[e.offset + 4]);
      hdr.vxdDeviceId = endian::read16le(&data[e.offset + 6]);
    }
  }
  return hdr;
}

/// Write the map file (--Map), in the layout of the Watcom linkers' map, so
/// that mapsym.py of the Windows SDK can make a .SYM file of it: the objects,
/// then the symbols of each input file, as object:offset.
void VxDWriter::writeMap() {
  if (ctx.arg.mapFile.empty())
    return;
  std::error_code ec;
  raw_fd_ostream os(ctx.arg.mapFile, ec, sys::fs::OF_Text);
  if (ec) {
    error("cannot open map file " + ctx.arg.mapFile + ": " + ec.message());
    return;
  }
  os << "Executable Image: " << ctx.arg.outputFile << "\n"
     << "creating a Windows VxD\n\n\n"
     << "                        +--------------+\n"
     << "                        |   Segments   |\n"
     << "                        +--------------+\n\n"
     << "Segment                Class          Group          Address"
        "         Size\n"
     << "=======                =====          =====          ======="
        "         ====\n\n";
  for (auto [i, obj] : llvm::enumerate(objects)) {
    const KindInfo &k = kinds[objectKinds[i]];
    os << left_justify(k.mapName, 23)
       << left_justify(obj.flags & objExec ? "CODE" : "DATA", 15)
       << left_justify("AUTO", 15)
       << format("%04x:%08x   %08x\n", i + 1, 0, obj.memSize);
  }
  os << "\n\n"
     << "                        +----------------+\n"
     << "                        |   Memory Map   |\n"
     << "                        +----------------+\n\n"
     << "Address        Symbol\n"
     << "=======        ======\n";
  // The symbols of each file by object and offset, the files in link
  // order.
  std::vector<ImageSymbol> sorted = symbols;
  StringMap<size_t> fileOrder;
  for (const ImageSymbol &s : symbols)
    fileOrder.try_emplace(s.file, fileOrder.size());
  auto key = [&](const ImageSymbol &s) {
    return std::make_tuple(fileOrder[s.file], objectOf(s.rva), s.rva);
  };
  llvm::stable_sort(sorted, [&](const ImageSymbol &a, const ImageSymbol &b) {
    return key(a) < key(b);
  });
  StringRef file;
  for (const ImageSymbol &s : sorted) {
    uint16_t obj = objectOf(s.rva);
    if (!obj)
      continue;
    if (s.file != file || file.empty()) {
      file = s.file;
      os << "\nModule: " << file << "\n";
    }
    os << format("%04x:%08x  ", obj, s.rva - objects[obj - 1].addr) << s.name
       << "\n";
  }
}

void VxDWriter::run() {
  readObjects();
  readLayout();
  if (errorCount())
    return;
  addFixups();
  addExports({}, [&](StringRef name) -> std::optional<uint32_t> {
    auto it = symbolRVA.find(name);
    if (it == symbolRVA.end())
      return std::nullopt;
    return it->second;
  });
  if (exports.size() != 1)
    error("a VxD exports one symbol, its DDB: give one --export");
  if (errorCount())
    return;
  writeMap();
  write(header());
}

/// The sections of the COFF objects in a file, and of the COFF members of
/// an archive: their names (without a '$' suffix) and whether they are code.
///
/// \param mb  The file.
/// \param out Set to code or data for each name, if it has none yet.
static void scanSections(MemoryBufferRef mb, StringMap<bool> &out) {
  auto scanObject = [&](MemoryBufferRef obj) {
    Expected<std::unique_ptr<COFFObjectFile>> coff =
        COFFObjectFile::create(obj);
    if (!coff) {
      consumeError(coff.takeError());
      return;
    }
    for (const SectionRef &s : (*coff)->sections()) {
      const coff_section *sec = (*coff)->getCOFFSection(s);
      if (sec->Characteristics &
          (COFF::IMAGE_SCN_LNK_REMOVE | COFF::IMAGE_SCN_LNK_INFO |
           COFF::IMAGE_SCN_MEM_DISCARDABLE))
        continue;
      Expected<StringRef> name = (*coff)->getSectionName(sec);
      if (!name) {
        consumeError(name.takeError());
        continue;
      }
      StringRef n = name->split('$').first;
      if (n.empty() || n == ".llvm_addrsig" || n == ".drectve")
        continue;
      out.try_emplace(
          n, (sec->Characteristics &
              (COFF::IMAGE_SCN_CNT_CODE | COFF::IMAGE_SCN_MEM_EXECUTE)) != 0);
    }
  };
  if (identify_magic(mb.getBuffer()) != file_magic::archive) {
    scanObject(mb);
    return;
  }
  Expected<std::unique_ptr<Archive>> ar = Archive::create(mb);
  if (!ar) {
    consumeError(ar.takeError());
    return;
  }
  Error err = Error::success();
  for (const Archive::Child &c : (*ar)->children(err)) {
    Expected<MemoryBufferRef> member = c.getMemoryBufferRef();
    if (member)
      scanObject(*member);
    else
      consumeError(member.takeError());
  }
  consumeError(std::move(err));
}

void lld::omf::linkVxD(ArrayRef<std::string> inputs,
                        ArrayRef<std::string> aliases) {
  // The names of the input sections, to put each in the section of its
  // kind.
  StringMap<bool> sections;
  std::vector<std::unique_ptr<MemoryBuffer>> buffers;
  for (const std::string &path : inputs) {
    ErrorOr<std::unique_ptr<MemoryBuffer>> mb = MemoryBuffer::getFile(
        path, /*IsText=*/false, /*RequiresNullTerminator=*/false);
    if (!mb) {
      error("cannot open " + path + ": " + mb.getError().message());
      continue;
    }
    scanSections((*mb)->getMemBufferRef(), sections);
    buffers.push_back(std::move(*mb));
  }
  if (errorCount())
    return;

  SmallString<128> imagePath, layoutPath;
  if (std::error_code ec =
          sys::fs::createTemporaryFile("omf-ld-vxd", "dll", imagePath)) {
    error("cannot create a temporary file: " + ec.message());
    return;
  }
  FileRemover removeImage(imagePath);
  if (std::error_code ec =
          sys::fs::createTemporaryFile("omf-ld-vxd", "txt", layoutPath)) {
    error("cannot create a temporary file: " + ec.message());
    return;
  }
  FileRemover removeLayout(layoutPath);

  std::vector<std::string> args = {"lld-link",
                                   "/machine:x86",
                                   "/dll",
                                   "/noentry",
                                   "/nodefaultlib",
                                   "/safeseh:no",
                                   "/incremental:no",
                                   "/opt:noicf",
                                   "/dynamicbase:no",
                                   "/out:" + std::string(imagePath),
                                   "/lldlayout:" + std::string(layoutPath)};
  args.push_back(ctx.arg.gcSections ? "/opt:ref" : "/opt:noref");
  if (ctx.arg.allowMultipleDefinition)
    args.push_back("/force:multiple");
  if (ctx.arg.verbose)
    args.push_back("/verbose");
  // lld's COFF linker merges .bss into .data itself.
  for (auto &e : sections)
    if (e.first() != ".bss")
      args.push_back(("/merge:" + e.first() + "=" +
                      kinds[kindOf(e.first(), e.second)].section)
                         .str());
  // The exports are GC roots.
  for (const ExportSpec &e : ctx.exports)
    args.push_back(
        ("/include:" + (e.internal.empty() ? e.name : e.internal)).str());
  for (const std::string &alias : aliases)
    args.push_back("/alternatename:" + alias);
  for (const std::string &path : inputs)
    args.push_back(path);

  std::vector<const char *> argv;
  for (const std::string &a : args)
    argv.push_back(a.c_str());
  // The COFF linker has a context of its own, nested in ours; it reports
  // its errors itself.
  if (!lld::coff::link(argv, errorHandler().outs(), errorHandler().errs(),
                       /*exitEarly=*/false, /*disableOutput=*/false)) {
    errorHandler().errorCount++;
    return;
  }

  ErrorOr<std::unique_ptr<MemoryBuffer>> image =
      MemoryBuffer::getFile(imagePath, /*IsText=*/false,
                            /*RequiresNullTerminator=*/false);
  ErrorOr<std::unique_ptr<MemoryBuffer>> layout =
      MemoryBuffer::getFile(layoutPath, /*IsText=*/true);
  if (!image || !layout) {
    error("cannot read the output of the COFF link");
    return;
  }
  Expected<std::unique_ptr<COFFObjectFile>> pe =
      COFFObjectFile::create((*image)->getMemBufferRef());
  if (!pe) {
    error("cannot read the PE image: " + toString(pe.takeError()));
    return;
  }
  VxDWriter(**pe, (*layout)->getBuffer()).run();
}
