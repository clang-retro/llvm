//===-- SuperHSubtarget.cpp - SuperH subtarget information ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SuperHSubtarget.h"
#include "SuperH.h"

using namespace llvm;

#define DEBUG_TYPE "superh-subtarget"

#define GET_SUBTARGETINFO_TARGET_DESC
#define GET_SUBTARGETINFO_CTOR
#include "SuperHGenSubtargetInfo.inc"

/// Anchor the vtable in this file.
void SuperHSubtarget::anchor() {}

/// Read the features. An empty CPU name selects the CPU of the triple
/// (see SuperH_MC::selectCPU).
SuperHSubtarget &SuperHSubtarget::initializeSubtargetDependencies(
    StringRef CPU, StringRef TuneCPU, StringRef FS) {
  CPU = SuperH_MC::selectCPU(TargetTriple, CPU);
  if (TuneCPU.empty())
    TuneCPU = CPU;
  ParseSubtargetFeatures(CPU, TuneCPU, FS);
  return *this;
}

/// Make the subtarget. The member initializers run after the features are
/// read.
SuperHSubtarget::SuperHSubtarget(const Triple &TT, StringRef CPU,
                                 StringRef TuneCPU, StringRef FS,
                                 const TargetMachine &TM)
    : SuperHGenSubtargetInfo(TT, SuperH_MC::selectCPU(TT, CPU), TuneCPU, FS),
      TargetTriple(TT), FrameLowering(SuperHFrameLowering::create(
                            initializeSubtargetDependencies(CPU, TuneCPU, FS))),
      InstrInfo(*this), TLInfo(TM, *this) {}
