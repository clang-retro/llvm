//===-- SuperHTargetMachine.cpp - SuperH target machine -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH target machine and the pass pipeline of the
// code generator.
//
//===----------------------------------------------------------------------===//

#include "SuperHTargetMachine.h"
#include "SuperH.h"
#include "SuperHMachineFunctionInfo.h"
#include "SuperHTargetTransformInfo.h"
#include "TargetInfo/SuperHTargetInfo.h"
#include "llvm/CodeGen/Passes.h"
#include "llvm/CodeGen/TargetLoweringObjectFileImpl.h"
#include "llvm/CodeGen/TargetPassConfig.h"
#include "llvm/IR/Function.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/Compiler.h"
#include <optional>

using namespace llvm;

/// Register the target machines (big-endian and little-endian) and the
/// passes.
extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void LLVMInitializeSuperHTarget() {
  RegisterTargetMachine<SuperHTargetMachine> X(getTheSuperHTarget());
  RegisterTargetMachine<SuperHTargetMachine> Y(getTheSuperHLETarget());

  PassRegistry &PR = *PassRegistry::getPassRegistry();
  initializeSuperHDAGToDAGISelLegacyPass(PR);
  initializeSuperHAsmPrinterPass(PR);
  initializeSuperHFPSCRModePass(PR);
  initializeSuperHFixedRegsPass(PR);
  initializeSuperHConstantIslandsPass(PR);
  initializeSuperHDelaySlotFillerPass(PR);
  initializeSuperHTargetLoadsPass(PR);
}

/// Return the relocation model. The default is static code.
static Reloc::Model getEffectiveRelocModel(std::optional<Reloc::Model> RM) {
  return RM.value_or(Reloc::Static);
}

/// Make the object file lowering: COFF for Windows CE, else ELF.
static std::unique_ptr<TargetLoweringObjectFile> createTLOF(const Triple &TT) {
  if (TT.isOSBinFormatCOFF())
    return std::make_unique<TargetLoweringObjectFileCOFF>();
  return std::make_unique<TargetLoweringObjectFileELF>();
}

/// Make the target machine.
SuperHTargetMachine::SuperHTargetMachine(const Target &T, const Triple &TT,
                                         StringRef CPU, StringRef FS,
                                         const TargetOptions &Options,
                                         std::optional<Reloc::Model> RM,
                                         std::optional<CodeModel::Model> CM,
                                         CodeGenOptLevel OL, bool JIT)
    : CodeGenTargetMachineImpl(T, TT, CPU, FS, Options,
                               getEffectiveRelocModel(RM),
                               getEffectiveCodeModel(CM, CodeModel::Small), OL),
      TLOF(createTLOF(TT)) {
  initAsmInfo();
}

SuperHTargetMachine::~SuperHTargetMachine() = default;

/// Return the subtarget of a function. Functions with the same CPU and
/// features share one subtarget.
const SuperHSubtarget *
SuperHTargetMachine::getSubtargetImpl(const Function &F) const {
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
    I = std::make_unique<SuperHSubtarget>(getTargetTriple(), CPU, TuneCPU, FS,
                                          *this);
  return I.get();
}

/// Make the SuperH function information.
MachineFunctionInfo *SuperHTargetMachine::createMachineFunctionInfo(
    BumpPtrAllocator &Allocator, const Function &F,
    const TargetSubtargetInfo *STI) const {
  return SuperHFunctionInfo::create<SuperHFunctionInfo>(Allocator, F, STI);
}

/// Return the cost model of the IR passes.
TargetTransformInfo
SuperHTargetMachine::getTargetTransformInfo(const Function &F) const {
  return TargetTransformInfo(std::make_unique<SuperHTTIImpl>(this, F));
}

namespace {

/// The pass pipeline of the SuperH code generator.
class SuperHPassConfig : public TargetPassConfig {
public:
  /// Make the pass configuration. The machine scheduler also runs after
  /// register allocation. In SHmedia code, the loop exit test can compare
  /// an address with the end address in place of a separate counter
  /// (LoopTermFold), as GCC does: SHmedia has no "dt" instruction.
  SuperHPassConfig(SuperHTargetMachine &TM, PassManagerBase &PM)
      : TargetPassConfig(TM, PM) {
    substitutePass(&PostRASchedulerID, &PostMachineSchedulerID);
    if (TM.getTargetFeatureString().contains("+shmedia"))
      EnableLoopTermFold = true;
  }

  SuperHTargetMachine &getSuperHTargetMachine() const {
    return getTM<SuperHTargetMachine>();
  }

  void addIRPasses() override;
  bool addInstSelector() override;
  void addPreRegAlloc() override;
  void addPreEmitPass() override;
  void addPreEmitPass2() override;
};

} // namespace

/// Make the pass configuration.
TargetPassConfig *SuperHTargetMachine::createPassConfig(PassManagerBase &PM) {
  return new SuperHPassConfig(*this, PM);
}

/// Expand the atomic operations into the forms that the instruction
/// selector knows, then add the usual IR passes.
void SuperHPassConfig::addIRPasses() {
  addPass(createAtomicExpandLegacyPass());
  TargetPassConfig::addIRPasses();
}

/// Add the instruction selector, then give the r0 and fr0 operands their
/// physical registers.
bool SuperHPassConfig::addInstSelector() {
  addPass(createSuperHISelDag(getSuperHTargetMachine(), getOptLevel()));
  addPass(createSuperHFixedRegsPass());
  return false;
}

/// Set FPSCR.PR before the floating-point instructions. The pass runs
/// before register allocation, so that it can use virtual registers for
/// the mode change.
void SuperHPassConfig::addPreRegAlloc() {
  addPass(createSuperHFPSCRModePass());
}

/// Put the constant pools in the code, make the out-of-range branches
/// longer, then fill the delay slots. The delay slot filler can only make
/// the code shorter, so the ranges stay correct. In SHmedia code, the last
/// pass moves the branch target loads out of loops (after the layout).
void SuperHPassConfig::addPreEmitPass() {
  addPass(createSuperHConstantIslandPass());
  addPass(createSuperHDelaySlotFillerPass());
  if (getOptLevel() != CodeGenOptLevel::None)
    addPass(createSuperHTargetLoadsPass());
}

/// Nothing runs after the delay slot filler.
void SuperHPassConfig::addPreEmitPass2() {}
