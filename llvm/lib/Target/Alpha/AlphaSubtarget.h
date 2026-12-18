//===-- AlphaSubtarget.h - Alpha subtarget information ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the Alpha subtarget: the CPU extensions of a function.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_ALPHA_ALPHASUBTARGET_H
#define LLVM_LIB_TARGET_ALPHA_ALPHASUBTARGET_H

#include "AlphaFrameLowering.h"
#include "AlphaISelLowering.h"
#include "AlphaInstrInfo.h"
#include "AlphaSelectionDAGInfo.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"
#include "llvm/TargetParser/Triple.h"

#define GET_SUBTARGETINFO_HEADER
#include "AlphaGenSubtargetInfo.inc"

namespace llvm {

class StringRef;
class TargetMachine;

/// The Alpha subtarget. The extensions are BWX (byte and word access), CIX
/// (bit counts), FIX (moves between the register files) and MAX
/// (multimedia).
class AlphaSubtarget : public AlphaGenSubtargetInfo {
  virtual void anchor();

#define GET_SUBTARGETINFO_MACRO(ATTRIBUTE, DEFAULT, GETTER)                    \
  bool ATTRIBUTE = DEFAULT;
#include "AlphaGenSubtargetInfo.inc"

  // The constructor of TLInfo reads the register information, which
  // InstrInfo owns. Thus InstrInfo comes before TLInfo.
  AlphaFrameLowering FrameLowering;
  AlphaInstrInfo InstrInfo;
  AlphaTargetLowering TLInfo;
  AlphaSelectionDAGInfo TSInfo;

  /// Read the features and return this object, for the member initializers.
  AlphaSubtarget &initializeSubtargetDependencies(StringRef CPU,
                                                  StringRef TuneCPU,
                                                  StringRef FS);

public:
  /// Make the subtarget for a CPU and a feature string.
  AlphaSubtarget(const Triple &TT, StringRef CPU, StringRef TuneCPU,
                 StringRef FS, const TargetMachine &TM);

  /// Set the features from the CPU and the feature string. TableGen makes
  /// this function.
  void ParseSubtargetFeatures(StringRef CPU, StringRef TuneCPU, StringRef FS);

#define GET_SUBTARGETINFO_MACRO(ATTRIBUTE, DEFAULT, GETTER)                    \
  bool GETTER() const { return ATTRIBUTE; }
#include "AlphaGenSubtargetInfo.inc"

  /// Use the machine scheduler with the model of the processor.
  bool enableMachineScheduler() const override { return true; }

  const AlphaInstrInfo *getInstrInfo() const override { return &InstrInfo; }
  const AlphaFrameLowering *getFrameLowering() const override {
    return &FrameLowering;
  }
  const AlphaRegisterInfo *getRegisterInfo() const override {
    return &InstrInfo.getRegisterInfo();
  }
  const AlphaTargetLowering *getTargetLowering() const override {
    return &TLInfo;
  }
  const SelectionDAGTargetInfo *getSelectionDAGInfo() const override {
    return &TSInfo;
  }
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_ALPHA_ALPHASUBTARGET_H
