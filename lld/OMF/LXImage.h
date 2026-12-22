//===- LXImage.h ------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The parts of an LE or LX file (objects, fixups, exports and imports) and
// the code that writes them. A reader fills them from the output of a
// different linker: LXWriter.cpp from an ELF executable, VxDWriter.cpp from
// a PE image.
//
//===----------------------------------------------------------------------===//

#ifndef LLD_OMF_LXIMAGE_H
#define LLD_OMF_LXIMAGE_H

#include "ExeFile.h"
#include "LX.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/MapVector.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include <cstdint>
#include <optional>
#include <vector>

namespace lld::omf {
constexpr uint32_t lxPageSize = 4096;
/// The size of the LE and LX headers that JWlink writes.
constexpr uint32_t headerSize = 0xc4;

// Object flags.
constexpr uint32_t objRead = 0x0001, objWrite = 0x0002, objExec = 0x0004,
                   objDiscardable = 0x0010, objShared = 0x0020,
                   objPreload = 0x0040, objAlias16 = 0x1000, objBig = 0x2000;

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

/// An object of the output.
struct LXObject {
  uint32_t addr;    ///< The base address.
  uint32_t memSize; ///< The size in memory.
  uint32_t flags;
  llvm::ArrayRef<uint8_t> data; ///< The bytes in the file.
  uint32_t firstPage = 0;       ///< The number of its first page, from 1.
  /// The base address in the object table, if not addr.
  std::optional<uint32_t> tableAddr;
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
  llvm::StringRef name;
  uint16_t ordinal;
  uint16_t object;
  uint32_t offset;
  bool resident;
  bool isPrivate;
};

/// The values of the header that depend on the kind of file.
struct LXHeader {
  bool lx = false; ///< LX, else LE.
  uint16_t os = 1; ///< 1: OS/2. 4: Windows 386 (a VxD).
  uint32_t moduleFlags = 0;
  uint16_t eipObject = 0, espObject = 0;
  uint32_t eip = 0, esp = 0;
  uint32_t stackSize = 0;
  llvm::StringRef stubMessage; ///< What the DOS stub prints.
  /// A VxD: the device ID and the DDK version of its DDB, which Windows
  /// reads from the header.
  uint16_t vxdDeviceId = 0, vxdDdkVersion = 0;
};

/// The objects, fixups, exports and imports of an LE or LX file. A reader
/// derives from it, fills them in and calls write().
class LXImage {
public:
  virtual ~LXImage() = default;

protected:
  /// The object that holds an address, from 1, or 0 if none does. An
  /// address at the end of an object is in it, so that a symbol at the end
  /// of the data (such as the top of the stack) has an object.
  uint16_t objectOf(uint32_t addr) const;

  /// The number of the import module of an import, from 1. The first use
  /// of a module adds it to the import module table.
  uint16_t moduleIndex(const Import &imp);

  /// Give each object its pages, in order from page 1.
  void numberPages();

  /// Make the entry table from --export and from more export names.
  ///
  /// \param moreNames Names to export that --export does not name, such as
  ///                  the ones of .drectve sections.
  /// \param lookup    The address of a symbol, or nothing if it is not
  ///                  defined in an object.
  void addExports(
      llvm::ArrayRef<llvm::StringRef> moreNames,
      llvm::function_ref<std::optional<uint32_t>(llvm::StringRef)> lookup);

  /// Write the file to ctx.arg.outputFile.
  ///
  /// \param hdr The values of the header that the reader gives.
  void write(const LXHeader &hdr);

  std::vector<LXObject> objects;
  std::vector<Fixup> fixups;
  std::vector<LXExport> exports;
  /// The modules of the imports that the program uses, in order of use.
  llvm::MapVector<llvm::StringRef, uint16_t> modules;
  /// The import procedure table: the names of imports by name.
  Buffer procNames;
  llvm::StringMap<uint32_t> procNameOffsets;
};
} // namespace lld::omf

#endif
