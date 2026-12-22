//===- MapFile.cpp --------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Writes the map file (--Map). Its layout is close to the map of the Watcom
// linkers, so that the tools that read those maps can read it too:
//
//   Segment                Class          Group          Address         Size
//   _TEXT                  CODE           AUTO           0000:0000 00000123
//
//   Address        Symbol
//   Module: hello.o
//   0000:0010      _main
//
// Addresses are a frame and an offset, in hexadecimal. A symbol's frame is
// its group's, or its segment's.
//
//===----------------------------------------------------------------------===//

#include "Config.h"
#include "InputFiles.h"
#include "SymbolTable.h"
#include "Writer.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;
using namespace lld;
using namespace lld::omf;

/// Write a frame (NE: its segment number) and an offset as ffff:oooo.
static void writeAddress(raw_ostream &os, const Layout &layout, uint32_t addr,
                         uint16_t frame) {
  uint16_t label = layout.frameLabels.empty()
                       ? frame
                       : layout.frameLabels.lookup(frame);
  os << format("%04x:%04x", label, addr - uint32_t(frame) * 16);
}

void lld::omf::writeMapFile(const Layout &layout) {
  std::error_code ec;
  raw_fd_ostream os(ctx.arg.mapFile, ec, sys::fs::OF_None);
  if (ec) {
    error("cannot open " + ctx.arg.mapFile + ": " + ec.message());
    return;
  }

  os << "Executable Image: " << ctx.arg.outputFile << "\n\n";
  os << format("%-22s %-14s %-14s %-15s %s\n", "Segment", "Class", "Group",
               "Address", "Size");
  os << format("%-22s %-14s %-14s %-15s %s\n\n",
               "=======", "=====", "=====", "=======", "====");
  for (const OutputSegment *seg : layout.segments) {
    os << format("%-22s %-14s %-14s ", seg->name.str().c_str(),
                 seg->className.str().c_str(),
                 seg->group ? seg->group->name.str().c_str() : "AUTO");
    writeAddress(os, layout, seg->addr, seg->frame);
    os << format("       %08x\n", seg->size);
  }

  os << "\n\n";
  os << "                        +----------------+\n";
  os << "                        |   Memory Map   |\n";
  os << "                        +----------------+\n\n";
  os << format("%-14s %s\n", "Address", "Symbol");
  os << format("%-14s %s\n\n", "=======", "======");
  // The symbols that each object defines, by address.
  for (const ObjFile *file : ctx.objects) {
    struct Entry {
      uint32_t addr;
      uint16_t frame;
      StringRef name;
    };
    std::vector<Entry> entries;
    DenseSet<const Symbol *> seen;
    for (const Symbol *sym : file->symbols) {
      // A symbol is listed once, under the object that defines it.
      if (!sym || sym->file != file || !seen.insert(sym).second)
        continue;
      if (sym->kind == Symbol::AbsoluteKind) {
        entries.push_back(
            {uint32_t(sym->frame) * 16 + sym->value, sym->frame, sym->name});
        continue;
      }
      if (sym->kind != Symbol::DefinedKind || !sym->chunk->live)
        continue;
      const Chunk *c = sym->chunk;
      if (c->absolute) {
        entries.push_back(
            {uint32_t(c->frame) * 16 + sym->value, c->frame, sym->name});
      } else if (c->osec) {
        uint16_t frame = sym->group && !sym->group->segments.empty()
                             ? sym->group->frame
                             : c->osec->frame;
        entries.push_back({c->addr + sym->value, frame, sym->name});
      }
    }
    if (entries.empty())
      continue;
    llvm::stable_sort(entries, [](const Entry &a, const Entry &b) {
      return a.addr < b.addr;
    });
    os << "Module: " << toString(file) << "\n";
    for (const Entry &e : entries) {
      writeAddress(os, layout, e.addr, e.frame);
      os << "       " << e.name << "\n";
    }
  }

  os << "\n\n";
  os << "                        +--------------------+\n";
  os << "                        |   Linker Summary   |\n";
  os << "                        +--------------------+\n\n";
  uint16_t entryLabel = layout.frameLabels.empty()
                            ? layout.entryFrame
                            : layout.frameLabels.lookup(layout.entryFrame);
  os << format("Entry point address: %04x:%04x\n", entryLabel,
               layout.entryOffset);
  uint16_t stackLabel = layout.frameLabels.empty()
                            ? layout.stackFrame
                            : layout.frameLabels.lookup(layout.stackFrame);
  os << format("Stack:               %04x:%04x\n", stackLabel,
               layout.stackOffset);
  os << format("Memory size:         %08x (%u.)\n", layout.imageSize,
               layout.imageSize);
  os << format("File size:           %08x (%u.)\n", layout.fileSize,
               layout.fileSize);
  os << format("Relocations:         %u\n", layout.relocations);
}
