//===-- AlphaTargetMachine.h - Alpha target machine -------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the Alpha target machine.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_ALPHA_ALPHATARGETMACHINE_H
#define LLVM_LIB_TARGET_ALPHA_ALPHATARGETMACHINE_H

#include "AlphaSubtarget.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/CodeGen/CodeGenTargetMachineImpl.h"
#include <memory>
#include <optional>

namespace llvm {

/// The Alpha target machine. Windows NT triples make COFF objects with
/// 32-bit pointers. The other triples make ELF assembly with 64-bit
/// pointers.
class AlphaTargetMachine : public CodeGenTargetMachineImpl {
  std::unique_ptr<TargetLoweringObjectFile> TLOF;
  mutable StringMap<std::unique_ptr<AlphaSubtarget>> SubtargetMap;

public:
  /// Make the target machine for a triple, a CPU and a feature string.
  AlphaTargetMachine(const Target &T, const Triple &TT, StringRef CPU,
                     StringRef FS, const TargetOptions &Options,
                     std::optional<Reloc::Model> RM,
                     std::optional<CodeModel::Model> CM, CodeGenOptLevel OL,
                     bool JIT);
  ~AlphaTargetMachine() override;

  /// Return the subtarget for the "target-cpu" and "target-features"
  /// attributes of a function.
  const AlphaSubtarget *getSubtargetImpl(const Function &F) const override;

  /// Make the pass configuration of the code generator.
  TargetPassConfig *createPassConfig(PassManagerBase &PM) override;

  /// Make the Alpha function information.
  MachineFunctionInfo *
  createMachineFunctionInfo(BumpPtrAllocator &Allocator, const Function &F,
                            const TargetSubtargetInfo *STI) const override;

  /// Return the object file lowering.
  TargetLoweringObjectFile *getObjFileLowering() const override {
    return TLOF.get();
  }
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_ALPHA_ALPHATARGETMACHINE_H
