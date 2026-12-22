//===- LX.h -----------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// 32-bit LE and LX output: programs for DOS extenders (DOS/32A) and OS/2
// 2.x programs and DLLs, linked from i386 ELF objects.
//
//===----------------------------------------------------------------------===//

#ifndef LLD_OMF_LX_H
#define LLD_OMF_LX_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include <cstdint>
#include <string>

namespace lld::omf {
/// A symbol that the program imports from a DLL: by ordinal, or by name if
/// ordinal is 0.
struct Import {
  llvm::StringRef name;   ///< The symbol in the program.
  llvm::StringRef module; ///< The DLL.
  llvm::StringRef entry;  ///< The name in the DLL, if ordinal is 0.
  uint32_t ordinal = 0;
};

/// Link i386 ELF objects into an LE or LX file (ctx.arg.format).
///
/// lld's ELF linker resolves the symbols, loads the archive members and
/// lays out the code and data. This function then writes its result as an
/// LE or LX file.
///
/// \param elfArgs The inputs and the options for the ELF linker, in order:
///                files, -L, -l and the like.
/// \param imports The symbols that the program can import from DLLs.
void linkLX(llvm::ArrayRef<std::string> elfArgs,
            llvm::ArrayRef<Import> imports);

/// Link i386 COFF objects into a Windows VxD (ctx.arg.format is VxD).
///
/// lld's COFF linker resolves the symbols, loads the archive members and
/// lays out the code and data. This function then writes its result as an
/// LE file for the Windows VMM.
///
/// \param inputs  The objects and archives, in order.
/// \param aliases NAME=TARGET: NAME is another name for TARGET (--alias).
void linkVxD(llvm::ArrayRef<std::string> inputs,
             llvm::ArrayRef<std::string> aliases);
} // namespace lld::omf

#endif
