//===- WindowsMachineFlag.h -------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Functions for implementing the /machine: flag.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_OBJECT_WINDOWSMACHINEFLAG_H
#define LLVM_OBJECT_WINDOWSMACHINEFLAG_H

#include "llvm/BinaryFormat/COFF.h"
#include "llvm/Support/Compiler.h"
#include "llvm/TargetParser/Triple.h"

namespace llvm {

class StringRef;
namespace COFF {
enum MachineTypes : unsigned;
}

// Returns a user-readable string for the input machine type,
// or "unknown" for machine types not supported by this function.
LLVM_ABI StringRef machineToStr(COFF::MachineTypes MT);

// Maps /machine: arguments to a MachineTypes value.
// Returns IMAGE_FILE_MACHINE_UNKNOWN for unrecognized arguments.
LLVM_ABI COFF::MachineTypes getMachineType(StringRef S);

/// Returns the COFF machine type of the SuperH triple \p T: SH4 for an SH-4
/// sub-architecture, else SH3.
inline COFF::MachineTypes getSuperHMachineType(const Triple &T) {
  switch (T.getSubArch()) {
  case Triple::SuperHSubArch_4:
  case Triple::SuperHSubArch_4a:
    return COFF::IMAGE_FILE_MACHINE_SH4;
  default:
    return COFF::IMAGE_FILE_MACHINE_SH3;
  }
}

template <typename T> Triple::ArchType getMachineArchType(T machine) {
  switch (machine) {
  case COFF::IMAGE_FILE_MACHINE_I386:
    return llvm::Triple::ArchType::x86;
  case COFF::IMAGE_FILE_MACHINE_AMD64:
    return llvm::Triple::ArchType::x86_64;
  case COFF::IMAGE_FILE_MACHINE_ARMNT:
    return llvm::Triple::ArchType::thumb;
  // Windows CE: ARM code, which can call Thumb code on ARMv4T and later.
  case COFF::IMAGE_FILE_MACHINE_ARM:
  case COFF::IMAGE_FILE_MACHINE_THUMB:
    return llvm::Triple::ArchType::arm;
  case COFF::IMAGE_FILE_MACHINE_ARM64:
  case COFF::IMAGE_FILE_MACHINE_ARM64EC:
  case COFF::IMAGE_FILE_MACHINE_ARM64X:
    return llvm::Triple::ArchType::aarch64;
  case COFF::IMAGE_FILE_MACHINE_R4000:
    return llvm::Triple::ArchType::mipsel;
  case COFF::IMAGE_FILE_MACHINE_SH3:
  case COFF::IMAGE_FILE_MACHINE_SH3DSP:
  case COFF::IMAGE_FILE_MACHINE_SH4:
    return llvm::Triple::ArchType::shel;
  case COFF::IMAGE_FILE_MACHINE_ALPHA:
    return llvm::Triple::ArchType::alpha;
  case COFF::IMAGE_FILE_MACHINE_POWERPC:
  case COFF::IMAGE_FILE_MACHINE_POWERPCFP:
    return llvm::Triple::ArchType::ppcle;
  default:
    return llvm::Triple::ArchType::UnknownArch;
  }
}

} // namespace llvm

#endif
