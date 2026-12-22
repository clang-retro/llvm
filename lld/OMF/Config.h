//===- Config.h -------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The options of the OMF linker and the state of one link.
//
//===----------------------------------------------------------------------===//

#ifndef LLD_OMF_CONFIG_H
#define LLD_OMF_CONFIG_H

#include "llvm/ADT/StringRef.h"
#include "llvm/Support/MemoryBuffer.h"
#include <memory>
#include <string>
#include <vector>

namespace lld::omf {
class InputFile;
class ObjFile;
class SymbolTable;

/// The kinds of output file.
enum class OutputFormat {
  Exe,     ///< A DOS MZ executable.
  Com,     ///< A DOS .COM program: the image of one segment, loaded at 100h.
  Windows, ///< A 16-bit Windows NE program or DLL.
  OS2,     ///< An OS/2 1.x NE program or DLL.
  LE,      ///< A 32-bit LE program for a DOS extender, from ELF objects.
  LX,      ///< A 32-bit OS/2 2.x LX program or DLL, from ELF objects.
  VxD,     ///< A Windows virtual device driver (LE), from COFF objects.
};

/// How Windows loads a VxD.
enum class VxDType : uint8_t {
  Win31,   ///< From SYSTEM.INI, as Windows 3.x VxDs were marked.
  Static,  ///< Windows 95 and later: from SYSTEM.INI, at startup.
  Dynamic, ///< Windows 95 and later: at run time (VXDLDR), or at startup.
};

/// An exported entry point of an NE program or DLL.
struct ExportSpec {
  llvm::StringRef name;     ///< The exported name.
  llvm::StringRef internal; ///< The symbol; empty: the same as name.
  uint16_t ordinal = 0;     ///< 0: the linker gives the next free one.
  bool resident = false;    ///< Keep the name in the resident name table.
  bool isPrivate = false;   ///< Leave the name out of the name tables.
  uint8_t paramWords = 0;   ///< OS/2: parameter words of an IOPL function.
};

/// The attributes that a "segment" directive sets: for code or data, for a
/// class or for one segment.
struct SegmentRule {
  enum Kind : uint8_t { Code, Data, Class, Segment } kind;
  llvm::StringRef name; ///< Class or Segment: the name.
  uint16_t set = 0;     ///< NE segment flags to set.
  uint16_t clear = 0;   ///< NE segment flags to clear.
};

/// The kind of program, in the NE header: how it uses the screen.
enum class AppType : uint8_t {
  Default,    ///< PM compatible.
  FullScreen, ///< Not PM compatible: runs in a full screen session.
  Compatible, ///< PM compatible: a text program that runs in a window.
  PM,         ///< A Presentation Manager program.
};

struct Config {
  std::string outputFile = "a.exe";
  OutputFormat format = OutputFormat::Exe;
  std::string entry;   ///< Empty: the start address of the main module.
  std::string mapFile; ///< Empty: no map file.
  std::vector<std::string> searchPaths;
  uint32_t stackSize = 0; ///< The smallest size of the stack segment.
  bool allowMultipleDefinition = false;
  bool gcSections = false;
  bool relax = true; ///< Make far calls and jumps in one segment near.
  bool printGcSections = false;
  bool verbose = false;

  // NE, LE and LX output (--format=windows, os2, le and lx).
  bool dll = false;
  uint32_t heapSize = 0;
  /// The Windows version that the program expects, as 0xMMmm (0: 3.0).
  uint16_t windowsVersion = 0;
  bool protmode = false;      ///< The program runs in protected mode only.
  bool initInstance = false;  ///< Initialize a DLL for each process.
  bool termInstance = false;  ///< LX: end a DLL for each process.
  VxDType vxdType = VxDType::Win31;
  bool multipleData = false;  ///< A DLL gets a DGROUP for each process.
  AppType appType = AppType::Default;
  std::string description; ///< Empty: the name of the output file.
  std::string moduleName;  ///< Empty: the output file name, no extension.
  std::string stub;        ///< Empty: a stub that prints a message.
  std::string resourceFile;
  uint8_t alignShift = 0; ///< 0: the smallest that fits the file.
  std::vector<SegmentRule> segmentRules;
};

/// The state of one link. The driver resets it before each link, so that
/// lld can link more than once in one process.
struct Ctx {
  Config arg;
  std::vector<ObjFile *> objects; ///< The object files, in link order.
  std::vector<ExportSpec> exports; ///< --export and EXPDEF, in order.
  std::vector<std::unique_ptr<llvm::MemoryBuffer>> buffers;
  SymbolTable *symtab = nullptr;

  void reset() { *this = Ctx(); }
};

extern Ctx ctx;
} // namespace lld::omf

#endif
