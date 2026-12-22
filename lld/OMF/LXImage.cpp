//===- LXImage.cpp --------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Writes an LE or LX file from its objects, fixups, exports and imports. The
// tables are in the order that JWlink writes them.
//
//===----------------------------------------------------------------------===//

#include "LXImage.h"
#include "Config.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileOutputBuffer.h"
#include "llvm/Support/Path.h"

using namespace llvm;
using namespace llvm::support;
using namespace lld;
using namespace lld::omf;

uint16_t LXImage::objectOf(uint32_t addr) const {
  for (auto [i, obj] : llvm::enumerate(objects))
    if (addr >= obj.addr && addr < obj.addr + obj.memSize)
      return i + 1;
  for (auto [i, obj] : llvm::enumerate(objects))
    if (addr == obj.addr + obj.memSize)
      return i + 1;
  return 0;
}

uint16_t LXImage::moduleIndex(const Import &imp) {
  auto [it, inserted] = modules.insert({imp.module, modules.size() + 1});
  return it->second;
}

void LXImage::numberPages() {
  uint32_t page = 1;
  for (LXObject &obj : objects) {
    obj.firstPage = page;
    page += obj.pages;
  }
}

void LXImage::addExports(
    ArrayRef<StringRef> moreNames,
    function_ref<std::optional<uint32_t>(StringRef)> lookup) {
  // --export first, then the .drectve exports that it does not name.
  std::vector<ExportSpec> specs = ctx.exports;
  StringSet<> seen;
  for (const ExportSpec &e : specs)
    seen.insert(e.name);
  for (StringRef name : moreNames)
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
    std::optional<uint32_t> addr = lookup(symName);
    uint32_t value = addr.value_or(0);
    uint16_t object = addr ? objectOf(value) : 0;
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

/// Write the LE or LX file.
void LXImage::write(const LXHeader &hdr) {
  bool lx = hdr.lx;
  std::vector<uint8_t> stub = makeStub(hdr.stubMessage);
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
    uint32_t page = obj.firstPage + off / lxPageSize;
    writeRecord(pageFixups[page - 1], f, off % lxPageSize);
    uint32_t size = f.source == srcSel16 || f.source == srcOffset16 ? 2 : 4;
    if (off % lxPageSize + size > lxPageSize &&
        page < obj.firstPage + obj.pages - 1)
      writeRecord(pageFixups[page], f, int16_t(off % lxPageSize) - lxPageSize);
  }

  // The tables after the header, in JWlink's order: objects, pages,
  // resources (none), resident names, entries, then the fixup pages, the
  // fixup records, the import modules and the import procedures.
  Buffer t;
  uint32_t objTable = headerSize;
  t.data.resize(headerSize);
  for (const LXObject &obj : objects) {
    t.u32(obj.memSize);
    t.u32(obj.tableAddr.value_or(obj.addr));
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
          std::min<uint32_t>(lxPageSize, obj.data.size() - i * lxPageSize);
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
      ArrayRef<uint8_t> page = obj.data.slice(i * lxPageSize);
      page = page.take_front(lxPageSize);
      pages.bytes(page);
      if (!lx && page.size() < lxPageSize && obj.firstPage + i < numPages)
        pages.data.resize(pages.size() + lxPageSize - page.size(), 0);
    }
  uint32_t nonresAt = nonresNames.size() ? dataPages + pages.size() : 0;

  uint16_t autoData = 0;
  for (auto [i, obj] : llvm::enumerate(objects))
    if (!autoData && (obj.flags & objWrite))
      autoData = i + 1;

  // The header.
  uint8_t *h = t.data.data();
  auto w16 = [&](uint32_t at, uint16_t v) { endian::write16le(h + at, v); };
  auto w32 = [&](uint32_t at, uint32_t v) { endian::write32le(h + at, v); };
  h[0] = 'L';
  h[1] = lx ? 'X' : 'E';
  w16(0x08, 2); // An 80386.
  w16(0x0a, hdr.os);
  w32(0x10, hdr.moduleFlags);
  w32(0x14, numPages);
  w32(0x18, hdr.eipObject);
  w32(0x1c, hdr.eip);
  w32(0x20, hdr.espObject);
  w32(0x24, hdr.esp);
  w32(0x28, lxPageSize);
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
  w32(0xac, hdr.stackSize);
  w16(0xc0, hdr.vxdDeviceId);
  w16(0xc2, hdr.vxdDdkVersion);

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
