//===-- AlphaSubtarget.cpp - Alpha subtarget information ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "AlphaSubtarget.h"

using namespace llvm;

#define DEBUG_TYPE "alpha-subtarget"

#define GET_SUBTARGETINFO_TARGET_DESC
#define GET_SUBTARGETINFO_CTOR
#include "AlphaGenSubtargetInfo.inc"

/// Anchor the vtable in this file.
void AlphaSubtarget::anchor() {}

/// Read the features. An empty CPU name selects the generic CPU: the EV4
/// without extensions, which all Windows NT systems can run.
AlphaSubtarget &AlphaSubtarget::initializeSubtargetDependencies(
    StringRef CPU, StringRef TuneCPU, StringRef FS) {
  if (CPU.empty())
    CPU = "generic";
  if (TuneCPU.empty())
    TuneCPU = CPU;
  ParseSubtargetFeatures(CPU, TuneCPU, FS);
  return *this;
}

/// Make the subtarget. The member initializers run after the features are
/// read.
AlphaSubtarget::AlphaSubtarget(const Triple &TT, StringRef CPU,
                               StringRef TuneCPU, StringRef FS,
                               const TargetMachine &TM)
    : AlphaGenSubtargetInfo(TT, CPU.empty() ? "generic" : CPU, TuneCPU, FS),
      FrameLowering(initializeSubtargetDependencies(CPU, TuneCPU, FS)),
      InstrInfo(*this), TLInfo(TM, *this) {}
