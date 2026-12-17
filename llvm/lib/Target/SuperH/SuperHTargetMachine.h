//===-- SuperHTargetMachine.h - SuperH target machine -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH target machine.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_SUPERHTARGETMACHINE_H
#define LLVM_LIB_TARGET_SUPERH_SUPERHTARGETMACHINE_H

#include "SuperHSubtarget.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/CodeGen/CodeGenTargetMachineImpl.h"
#include <memory>
#include <optional>

namespace llvm {

class SuperHTargetMachine : public CodeGenTargetMachineImpl {
  std::unique_ptr<TargetLoweringObjectFile> TLOF;
  mutable StringMap<std::unique_ptr<SuperHSubtarget>> SubtargetMap;

public:
  /// Make the target machine for a triple, a CPU and a feature string.
  SuperHTargetMachine(const Target &T, const Triple &TT, StringRef CPU,
                      StringRef FS, const TargetOptions &Options,
                      std::optional<Reloc::Model> RM,
                      std::optional<CodeModel::Model> CM, CodeGenOptLevel OL,
                      bool JIT);
  ~SuperHTargetMachine() override;

  /// Return the subtarget for the "target-cpu" and "target-features"
  /// attributes of a function.
  const SuperHSubtarget *getSubtargetImpl(const Function &F) const override;

  /// Make the pass configuration of the code generator.
  TargetPassConfig *createPassConfig(PassManagerBase &PM) override;

  /// Return the cost model of the IR passes.
  TargetTransformInfo getTargetTransformInfo(const Function &F) const override;

  TargetLoweringObjectFile *getObjFileLowering() const override {
    return TLOF.get();
  }

  /// Make the SuperH function information.
  MachineFunctionInfo *
  createMachineFunctionInfo(BumpPtrAllocator &Allocator, const Function &F,
                            const TargetSubtargetInfo *STI) const override;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_SUPERHTARGETMACHINE_H
