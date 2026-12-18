//===-- AlphaTargetMachine.cpp - Alpha target machine ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the Alpha target machine and the pass pipeline of the
// code generator.
//
//===----------------------------------------------------------------------===//

#include "AlphaTargetMachine.h"
#include "Alpha.h"
#include "AlphaMachineFunctionInfo.h"
#include "TargetInfo/AlphaTargetInfo.h"
#include "llvm/CodeGen/Passes.h"
#include "llvm/CodeGen/TargetLoweringObjectFileImpl.h"
#include "llvm/CodeGen/TargetPassConfig.h"
#include "llvm/IR/Function.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include <optional>

using namespace llvm;

/// Register the target machine and the passes.
extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void LLVMInitializeAlphaTarget() {
  RegisterTargetMachine<AlphaTargetMachine> X(getTheAlphaTarget());

  PassRegistry &PR = *PassRegistry::getPassRegistry();
  initializeAlphaDAGToDAGISelLegacyPass(PR);
  initializeAlphaExpandAtomicPseudoPass(PR);
  initializeAlphaAsmPrinterPass(PR);
}

/// Return the object file lowering of a triple: COFF for Windows, else ELF.
static std::unique_ptr<TargetLoweringObjectFile> createTLOF(const Triple &TT) {
  if (TT.isOSBinFormatCOFF())
    return std::make_unique<TargetLoweringObjectFileCOFF>();
  return std::make_unique<TargetLoweringObjectFileELF>();
}

/// Make the target machine. The code is static: Windows NT on Alpha does
/// not use a global pointer.
AlphaTargetMachine::AlphaTargetMachine(const Target &T, const Triple &TT,
                                       StringRef CPU, StringRef FS,
                                       const TargetOptions &Options,
                                       std::optional<Reloc::Model> RM,
                                       std::optional<CodeModel::Model> CM,
                                       CodeGenOptLevel OL, bool JIT)
    : CodeGenTargetMachineImpl(T, TT, CPU, FS, Options,
                               RM.value_or(Reloc::Static),
                               getEffectiveCodeModel(CM, CodeModel::Small), OL),
      TLOF(createTLOF(TT)) {
  initAsmInfo();
}

AlphaTargetMachine::~AlphaTargetMachine() = default;

/// Return the subtarget of a function. Functions with the same CPU and
/// features share one subtarget.
const AlphaSubtarget *
AlphaTargetMachine::getSubtargetImpl(const Function &F) const {
  Attribute CPUAttr = F.getFnAttribute("target-cpu");
  Attribute TuneAttr = F.getFnAttribute("tune-cpu");
  Attribute FSAttr = F.getFnAttribute("target-features");

  std::string CPU =
      CPUAttr.isValid() ? CPUAttr.getValueAsString().str() : TargetCPU;
  std::string TuneCPU =
      TuneAttr.isValid() ? TuneAttr.getValueAsString().str() : CPU;
  std::string FS =
      FSAttr.isValid() ? FSAttr.getValueAsString().str() : TargetFS;

  auto &I = SubtargetMap[CPU + "\0" + TuneCPU + "\0" + FS];
  if (!I)
    I = std::make_unique<AlphaSubtarget>(getTargetTriple(), CPU, TuneCPU, FS,
                                         *this);
  return I.get();
}

/// Make the Alpha function information.
MachineFunctionInfo *AlphaTargetMachine::createMachineFunctionInfo(
    BumpPtrAllocator &Allocator, const Function &F,
    const TargetSubtargetInfo *STI) const {
  return AlphaFunctionInfo::create<AlphaFunctionInfo>(Allocator, F, STI);
}

namespace {

/// The pass pipeline of the Alpha code generator.
class AlphaPassConfig : public TargetPassConfig {
public:
  /// Make the pass configuration.
  AlphaPassConfig(AlphaTargetMachine &TM, PassManagerBase &PM)
      : TargetPassConfig(TM, PM) {}

  /// Expand the atomic operations, then add the usual IR passes.
  void addIRPasses() override {
    addPass(createAtomicExpandLegacyPass());
    TargetPassConfig::addIRPasses();
  }

  /// Add the instruction selector.
  bool addInstSelector() override {
    addPass(createAlphaISelDag(getTM<AlphaTargetMachine>(), getOptLevel()));
    return false;
  }

  /// Expand the compare-and-swap pseudos after register allocation.
  void addPreEmitPass() override {
    addPass(createAlphaExpandAtomicPseudoPass());
  }
};

} // namespace

/// Make the pass configuration.
TargetPassConfig *AlphaTargetMachine::createPassConfig(PassManagerBase &PM) {
  return new AlphaPassConfig(*this, PM);
}
