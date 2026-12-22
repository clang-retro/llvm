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
  Exe, ///< A DOS MZ executable.
  Com, ///< A DOS .COM program: the image of one segment, loaded at 100h.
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
};

/// The state of one link. The driver resets it before each link, so that
/// lld can link more than once in one process.
struct Ctx {
  Config arg;
  std::vector<ObjFile *> objects; ///< The object files, in link order.
  std::vector<std::unique_ptr<llvm::MemoryBuffer>> buffers;
  SymbolTable *symtab = nullptr;

  void reset() { *this = Ctx(); }
};

extern Ctx ctx;
} // namespace lld::omf

#endif
