//===-- SuperHTargetParser - Parser for SuperH target features --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements a target parser to recognise SuperH hardware features
// such as FPU/CPU/ARCH/extensions.
//
//===----------------------------------------------------------------------===//

#include "llvm/TargetParser/SuperHTargetParser.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/Support/Debug.h"

using namespace llvm;

namespace {
struct SHISA {
  StringRef Name;
  SuperH::ISAKind Kind;
};
} // namespace

/// Returns true if Rest is a permitted endian suffix. An empty suffix is
/// permitted and selects little endian, as the GNU sh*-linux triples do.
static bool isEndianSuffix(StringRef Rest) {
  return Rest.empty() || Rest == "l" || Rest == "el" || Rest == "b" ||
         Rest == "eb";
}

/// Removes the ISA part ("sh", "sh1" ... "sh4a", "sh5", "sh64") from the front
/// of ArchName and returns its kind. The remainder must be an endian suffix.
/// The names "sh2e" and "sh3e" take only the suffixes "eb", "el" and the empty
/// suffix, because "sh2eb" is "sh2" with the "eb" suffix.
static SuperH::ISAKind consumeISAKind(StringRef &ArchName) {
  // The list puts the longer names first, so that "sh4a" does not match
  // as "sh4" with the remainder "a".
  static const SHISA ISANames[] = {
      {"sh2a", SuperH::ISAKind::SH2A},
      {"sh2e", SuperH::ISAKind::SH2E},
      {"sh3e", SuperH::ISAKind::SH3E},
      {"sh4a", SuperH::ISAKind::SH4A},
      // GCC calls the SH-5 target "sh64" (sh64-elf, sh64-linux).
      {"sh64", SuperH::ISAKind::SH5},
      {"sh1", SuperH::ISAKind::SH1},
      {"sh2", SuperH::ISAKind::SH2},
      {"sh3", SuperH::ISAKind::SH3},
      {"sh4", SuperH::ISAKind::SH4},
      {"sh5", SuperH::ISAKind::SH5},

      // If no subtype is defined, assume 4a, this conforms to
      // what GCC does.
      {"sh", SuperH::ISAKind::SH4A},
  };

  for (const SHISA &KV : ISANames) {
    StringRef Rest = ArchName;
    if (!Rest.consume_front(KV.Name))
      continue;
    if (KV.Name.ends_with("e") && Rest != "eb" && Rest != "el" && !Rest.empty())
      continue;
    if (!isEndianSuffix(Rest))
      continue;
    ArchName = Rest;
    return KV.Kind;
  }
  return SuperH::ISAKind::INVALID;
}

/// Returns the ISA of a SuperH architecture name such as "sh4al".
SuperH::ISAKind SuperH::parseArchISA(StringRef ArchName) {
  return consumeISAKind(ArchName);
}

/// Returns the byte order of a SuperH architecture name. A name without an
/// endian suffix ("sh4") is little endian.
SuperH::EndianKind SuperH::parseArchEndian(StringRef ArchName) {
  if (consumeISAKind(ArchName) == SuperH::ISAKind::INVALID)
    return EndianKind::INVALID;
  return StringSwitch<SuperH::EndianKind>(ArchName)
      .Cases({"eb", "b"}, EndianKind::BIG)
      .Default(EndianKind::LITTLE);
}