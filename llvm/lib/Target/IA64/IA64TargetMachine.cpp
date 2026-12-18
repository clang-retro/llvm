//===-- IA64TargetMachine.cpp - Define TargetMachine for IA64 -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the IA64 specific subclass of TargetMachine.
//
// The companion LLVMInitializeIA64TargetMC() lives in MCTargetDesc/.
//
//===----------------------------------------------------------------------===//

#include "IA64TargetMachine.h"
#include "IA64.h"
#include "IA64MachineFunctionInfo.h"
#include "IA64RegisterInfo.h"
#include "IA64TargetTransformInfo.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "TargetInfo/IA64TargetInfo.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/CodeGen/Passes.h"
#include "llvm/CodeGen/TargetLoweringObjectFileImpl.h"
#include "llvm/CodeGen/TargetPassConfig.h"
#include "llvm/IR/Function.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Transforms/Scalar.h"
#include <optional>

using namespace llvm;

extern "C" LLVM_ABI LLVM_EXTERNAL_VISIBILITY void LLVMInitializeIA64Target() {
  // Register the target machine, so `llc -mtriple=ia64` can allocate one.
  RegisterTargetMachine<IA64TargetMachine> X(getTheIA64Target());

  PassRegistry &PR = *PassRegistry::getPassRegistry();
  initializeIA64DAGToDAGISelLegacyPass(PR);
  initializeIA64DataSpeculationPass(PR);
  initializeIA64CheckLoadFixupPass(PR);
  initializeIA64IntControlSpecPass(PR);
  initializeIA64BranchHintsPass(PR);
  initializeIA64RegionSchedulePass(PR);
  initializeIA64LoopExitMergePass(PR);
}

static Reloc::Model getEffectiveRelocModel(std::optional<Reloc::Model> RM) {
  return RM.value_or(Reloc::Static);
}

IA64TargetMachine::IA64TargetMachine(const Target &T, const Triple &TT,
                                     StringRef CPU, StringRef FS,
                                     const TargetOptions &Options,
                                     std::optional<Reloc::Model> RM,
                                     std::optional<CodeModel::Model> CM,
                                     CodeGenOptLevel OL, bool JIT)
    : CodeGenTargetMachineImpl(T, TT, CPU, FS, Options,
                               getEffectiveRelocModel(RM),
                               getEffectiveCodeModel(CM, CodeModel::Small), OL),
      TLOF(std::make_unique<TargetLoweringObjectFileELF>()) {
  initAsmInfo();
}

IA64TargetMachine::~IA64TargetMachine() = default;

const IA64Subtarget *
IA64TargetMachine::getSubtargetImpl(const Function &F) const {
  Attribute CPUAttr = F.getFnAttribute("target-cpu");
  Attribute TuneAttr = F.getFnAttribute("tune-cpu");
  Attribute FSAttr = F.getFnAttribute("target-features");

  std::string CPU =
      CPUAttr.isValid() ? CPUAttr.getValueAsString().str() : TargetCPU;
  std::string TuneCPU =
      TuneAttr.isValid() ? TuneAttr.getValueAsString().str() : CPU;
  std::string FS =
      FSAttr.isValid() ? FSAttr.getValueAsString().str() : TargetFS;

  auto &I = SubtargetMap[CPU + FS];
  if (!I) {
    I = std::make_unique<IA64Subtarget>(getTargetTriple(), CPU, TuneCPU, FS,
                                        *this);
  }
  return I.get();
}

MachineFunctionInfo *IA64TargetMachine::createMachineFunctionInfo(
    BumpPtrAllocator &Allocator, const Function &F,
    const TargetSubtargetInfo *STI) const {
  return IA64FunctionInfo::create<IA64FunctionInfo>(Allocator, F, STI);
}

//===----------------------------------------------------------------------===//
// Pass Pipeline Configuration
//===----------------------------------------------------------------------===//

namespace {
// Rewrite the symbolic output registers out0-out7 in debug values to the real
// stacked register they alias. gas resolves 'out0' to r(32+inputs+locals) from
// the 'alloc', but the .td gives out0-out7 the fixed DwarfRegNum 120-127 (=
// physical r120-r127), so a variable that lives in an output register at some
// PC, e.g. a parameter already moved into place for a call would be read by gdb
// from the wrong register. The actual stacked register has the correct
// DwarfRegNum, so map to it.
// Runs in addPreEmitPass2, after LiveDebugValues has finalized the debug
// values.
struct IA64FixupDebugOutRegs : public MachineFunctionPass {
  static char ID;
  IA64FixupDebugOutRegs() : MachineFunctionPass(ID) {}
  StringRef getPassName() const override {
    return "IA64 debug output-register fixup";
  }
  bool runOnMachineFunction(MachineFunction &MF) override {
    if (!MF.getFunction().getSubprogram())
      return false; // no debug info -> no debug values to fix

    static const MCPhysReg OutRegs[8] = {IA64::out0, IA64::out1, IA64::out2,
                                         IA64::out3, IA64::out4, IA64::out5,
                                         IA64::out6, IA64::out7};

    // out_i is the stacked register just above the input+local region the
    // 'alloc' sized: index (inputs + locals + i). alloc operands are
    // dst, inputs, locals, outputs, rotating.
    unsigned Base = 0;
    bool FoundAlloc = false;
    for (MachineInstr &MI : MF.front())
      if (MI.getOpcode() == IA64::ALLOC) {
        Base = MI.getOperand(1).getImm() + MI.getOperand(2).getImm();
        FoundAlloc = true;
        break;
      }
    if (!FoundAlloc)
      return false;

    bool Changed = false;
    for (MachineBasicBlock &MBB : MF)
      for (MachineInstr &MI : MBB) {
        if (!MI.isDebugValue())
          continue;
        for (MachineOperand &MO : MI.debug_operands()) {
          if (!MO.isReg() || !MO.getReg())
            continue;
          for (unsigned i = 0; i != 8; ++i)
            if (MO.getReg() == OutRegs[i] && Base + i < IA64NumStackedGPRs) {
              MO.setReg(getIA64StackedGPR(Base + i));
              Changed = true;
              break;
            }
        }
      }
    return Changed;
  }
};
char IA64FixupDebugOutRegs::ID = 0;

class IA64PassConfig : public TargetPassConfig {
public:
  /// Make the pass configuration. The post-RA scheduler is the machine
  /// scheduler, which uses the scheduling model, in place of the list
  /// scheduler.
  IA64PassConfig(IA64TargetMachine &TM, PassManagerBase &PM)
      : TargetPassConfig(TM, PM) {
    substitutePass(&PostRASchedulerID, &PostMachineSchedulerID);
  }

  IA64TargetMachine &getIA64TargetMachine() const {
    return getTM<IA64TargetMachine>();
  }

  void addIRPasses() override;
  bool addILPOpts() override;
  bool addInstSelector() override;
  void addPreEmitPass() override;
  void addPreEmitPass2() override;
  void addPreRegAlloc() override;
  void addPreSched2() override;
};
} // end anonymous namespace

static cl::opt<bool> EnableIA64LoopVersioning(
    "ia64-loop-versioning", cl::Hidden, cl::init(true),
    cl::desc("Version small loops with a run-time alias check, so that the "
             "software pipeliner can overlap their iterations"));

/// Add the IA-64 IR passes to the pass pipelines of \p PB, and let opt run
/// them by name.
void IA64TargetMachine::registerPassBuilderCallbacks(PassBuilder &PB) {
  PB.registerPipelineParsingCallback(
      [](StringRef Name, FunctionPassManager &FPM,
         ArrayRef<PassBuilder::PipelineElement>) {
        if (Name != "ia64-loop-versioning")
          return false;
        FPM.addPass(IA64LoopVersioningPass());
        return true;
      });
  // Before the loop vectorizer: the loops are rotated there.
  PB.registerVectorizerStartEPCallback(
      [](FunctionPassManager &FPM, OptimizationLevel Level) {
        if (EnableIA64LoopVersioning &&
            (Level == OptimizationLevel::O2 || Level == OptimizationLevel::O3))
          FPM.addPass(IA64LoopVersioningPass());
      });
}

TargetTransformInfo
IA64TargetMachine::getTargetTransformInfo(const Function &F) const {
  return TargetTransformInfo(std::make_unique<IA64TTIImpl>(this, F));
}

TargetPassConfig *IA64TargetMachine::createPassConfig(PassManagerBase &PM) {
  return new IA64PassConfig(*this, PM);
}

static cl::opt<bool> EnableIA64LoopPrefetch(
    "ia64-loop-prefetch", cl::Hidden, cl::init(false),
    cl::desc("Add lfetch instructions for strided loads and stores in loops"));

void IA64PassConfig::addIRPasses() {
  // Expand atomics the backend cannot select directly: turn every atomicrmw
  // into a cmpxchg loop (shouldExpandAtomicRMWInIR) and bracket stronger-than-
  // monotonic atomics with fences (shouldInsertFencesForAtomic).
  addPass(createAtomicExpandLegacyPass());

  // Prefetch the strided data of loops with lfetch (off by default: the
  // simulator does not model the caches, so the gain is not measured yet).
  if (EnableIA64LoopPrefetch && getOptLevel() != CodeGenOptLevel::None)
    addPass(createLoopDataPrefetchPass());

  TargetPassConfig::addIRPasses();

  // Make small search loops (two exits) one block, so that the software
  // pipeliner can take them as while loops.
  if (getOptLevel() != CodeGenOptLevel::None)
    addPass(createIA64LoopExitMergePass());

  // Count the iterations of innermost loops in ar.lc and close them with
  // br.cloop (IA64TTIImpl::isHardwareLoopProfitable). Loop strength
  // reduction has run, so it sees the plain loops.
  if (getOptLevel() != CodeGenOptLevel::None)
    addPass(createHardwareLoopsLegacyPass());
}

static cl::opt<bool>
    EnableIA64IfConversion("ia64-ifcvt", cl::Hidden, cl::init(true),
                           cl::desc("Predicate small if-then and if-then-else "
                                    "blocks in place of the branches"));

bool IA64PassConfig::addILPOpts() {
  // Predicate the small blocks of an if (IA64InstrInfo::PredicateInstruction
  // and isProfitableToIfCvt). A loop body that becomes one block can then
  // be software pipelined.
  if (EnableIA64IfConversion)
    addPass(&EarlyIfPredicatorID);
  return true;
}

bool IA64PassConfig::addInstSelector() {
  addPass(createIA64ISelDag(getIA64TargetMachine()));
  return false;
}

static cl::opt<bool>
    EnableIA64Pipeliner("ia64-pipeliner", cl::Hidden, cl::init(true),
                        cl::desc("Software pipeline the IA-64 counted loops"));

void IA64PassConfig::addPreRegAlloc() {
  if (getOptLevel() == CodeGenOptLevel::None)
    return;
  // Move instructions of a successor up into the free slots of the block
  // with the branch.
  addPass(createIA64RegionSchedulePass());
  // Software pipelining of the counted loops (br.cloop). A post-increment
  // store first gets its own address, so that the loads of the next
  // iteration do not wait for it.
  if (EnableIA64Pipeliner) {
    addPass(createIA64SplitStoreAddressPass());
    addPass(&MachinePipelinerID);
  }
  // Move loads above the stores that can alias them (ld.a and ld.c).
  addPass(createIA64DataSpeculationPass());
  // Give the caller its ar.lc back in a function with counted loops.
  addPass(createIA64SaveLoopCountPass());
}

void IA64PassConfig::addPreSched2() {
  // Move integer loads above branches as ld.sa. After register allocation,
  // so that no NaT value is spilled with st8.
  if (getOptLevel() != CodeGenOptLevel::None)
    addPass(createIA64IntControlSpecPass());
}

void IA64PassConfig::addPreEmitPass() {
  // Check that each check load has its advanced load in the same register.
  if (getOptLevel() != CodeGenOptLevel::None)
    addPass(createIA64CheckLoadFixupPass());
  // Insert stop bits so the assembler can bundle correctly.
  addPass(createIA64BundlingPass());
  // Order the instructions of each group for fewer bundles.
  if (getOptLevel() != CodeGenOptLevel::None) {
    addPass(createIA64BundleOrderPass());
    // Give the conditional branches the hints of their probabilities.
    addPass(createIA64BranchHintsPass());
  }
}

void IA64PassConfig::addPreEmitPass2() {
  // Fix up out0-out7 in debug values now that LiveDebugValues has run and the
  // debug locations are final (see IA64FixupDebugOutRegs).
  addPass(new IA64FixupDebugOutRegs());
}
