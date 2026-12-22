//===-- SuperHSubtarget.h - SuperH subtarget information --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH subtarget: the CPU features and the floating-
// point ABI of a function.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_SUPERHSUBTARGET_H
#define LLVM_LIB_TARGET_SUPERH_SUPERHSUBTARGET_H

#include "SuperHFrameLowering.h"
#include "SuperHISelLowering.h"
#include "SuperHInstrInfo.h"
#include "SuperHSelectionDAGInfo.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"
#include "llvm/TargetParser/Triple.h"

#define GET_SUBTARGETINFO_HEADER
#include "SuperHGenSubtargetInfo.inc"

namespace llvm {

class StringRef;
class TargetMachine;

class SuperHSubtarget : public SuperHGenSubtargetInfo {
  virtual void anchor();

#define GET_SUBTARGETINFO_MACRO(ATTRIBUTE, DEFAULT, GETTER)                    \
  bool ATTRIBUTE = DEFAULT;
#include "SuperHGenSubtargetInfo.inc"

  Triple TargetTriple;
  // InstrInfo owns the RegisterInfo, and the constructor of TLInfo reads
  // it. Thus InstrInfo comes before TLInfo.
  std::unique_ptr<SuperHFrameLowering> FrameLowering;
  SuperHInstrInfo InstrInfo;
  SuperHTargetLowering TLInfo;
  SuperHSelectionDAGInfo TSInfo;

  /// Read the features and return this object, for the member initializers.
  SuperHSubtarget &initializeSubtargetDependencies(StringRef CPU,
                                                   StringRef TuneCPU,
                                                   StringRef FS);

public:
  /// Make the subtarget for a CPU and a feature string.
  SuperHSubtarget(const Triple &TT, StringRef CPU, StringRef TuneCPU,
                  StringRef FS, const TargetMachine &TM);

  /// Set the features from the CPU and the feature string. TableGen makes
  /// this function.
  void ParseSubtargetFeatures(StringRef CPU, StringRef TuneCPU, StringRef FS);

#define GET_SUBTARGETINFO_MACRO(ATTRIBUTE, DEFAULT, GETTER)                    \
  bool GETTER() const { return ATTRIBUTE; }
#include "SuperHGenSubtargetInfo.inc"

  const SuperHInstrInfo *getInstrInfo() const override { return &InstrInfo; }
  const SuperHFrameLowering *getFrameLowering() const override {
    return FrameLowering.get();
  }
  const SuperHRegisterInfo *getRegisterInfo() const override {
    return &InstrInfo.getRegisterInfo();
  }
  const SuperHTargetLowering *getTargetLowering() const override {
    return &TLInfo;
  }
  const SelectionDAGTargetInfo *getSelectionDAGInfo() const override {
    return &TSInfo;
  }

  const Triple &getTargetTriple() const { return TargetTriple; }
  bool isLittleEndian() const { return TargetTriple.isLittleEndian(); }

  /// Return true for Windows CE, which uses the Microsoft calling
  /// convention: a 16-byte home area for r4-r7, argument slots, and the
  /// structure result address in r4.
  bool isTargetWinCE() const { return TargetTriple.isOSWinCE(); }

  /// Return true if va_list is a pointer to the next argument word. This is
  /// true without an FPU, on Windows CE, where all the variable arguments
  /// are in r4-r7 and the stack, and on the SH-5, where they are 8-byte
  /// slots.
  bool usesPointerVAList() const {
    return !HasFPU || isTargetWinCE() || hasSH5();
  }

  /// Return true if f32 values are in the floating-point registers.
  bool hasFPRegs() const { return HasFPU; }

  /// Return true if f64 values are in register pairs (drN). This is false
  /// for -m4-single-only, where the C double is 32 bits and a 64-bit IR
  /// double uses the software routines.
  bool hasDoubleRegs() const { return HasFPUDouble && !FPUSingleOnly; }

  /// Return true if the code must set FPSCR.PR: the FPU has single and
  /// double precision, and the code uses both.
  bool needsPRSwitch() const { return hasDoubleRegs(); }

  /// Return the value of FPSCR.PR at function boundaries: 1 for -m4, 0 for
  /// -m4-single and -m4-single-only.
  bool getABIPrecisionDouble() const {
    // Windows CE keeps FPSCR.PR at 0 (single precision) at calls.
    return hasDoubleRegs() && !FPUSingleDefault && !isTargetWinCE();
  }

  /// Use the machine scheduler before register allocation, with the SH-4
  /// model.
  bool enableMachineScheduler() const override { return true; }

  /// Use the machine scheduler after register allocation too. The SH-4 can
  /// issue two instructions in a cycle if they use different units.
  bool enablePostRAMachineScheduler() const override { return true; }

  /// Let the schedulers use alias analysis.
  bool useAA() const override { return true; }
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_SUPERHSUBTARGET_H
