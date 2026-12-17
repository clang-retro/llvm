//===-- IA64Speculate.cpp - Data speculation of loads ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The scheduler cannot move a load above a store that can write the same
// memory. On IA-64 an advanced load (ld.a) can go above such a store. The
// processor keeps the address in the ALAT, and a store to that address
// removes the entry. A check load (ld.c.clr) stays where the load was. If the
// entry is still there, the check keeps the register value at no cost (Itanium
// 2 manual, table 4-1); else it loads again (8 cycles).
//
// IA64DataSpeculation runs before register allocation, on SSA. In each block
// it finds the loads that come after a store that can alias them, and that
// cannot alias them for certain. It puts an advanced load before the first of
// these stores and changes the load to a check load. The check load has the
// advanced load value as a tied input, so the two get the same register.
//
// IA64CheckLoadFixup runs after register allocation. A check load is correct
// only if the last write of its register is the advanced load. If the
// register allocator put a copy or a reload between them, the pass makes the
// check load a plain load.
//
//===----------------------------------------------------------------------===//

#include "IA64.h"
#include "IA64InstrInfo.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/Analysis/AliasAnalysis.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/TargetRegisterInfo.h"
#include "llvm/CodeGen/TargetSubtargetInfo.h"
#include "llvm/InitializePasses.h"
#include "llvm/Support/CommandLine.h"

using namespace llvm;

#define DEBUG_TYPE "ia64-speculate"

STATISTIC(NumAdvanced, "Number of loads moved above stores with ld.a");
STATISTIC(NumDemoted, "Number of check loads made plain loads again");

namespace {
/// Which loads the pass can move above stores.
enum class SpecKind { None, FP, All };
} // end anonymous namespace

static cl::opt<SpecKind> DataSpec(
    "ia64-data-spec", cl::Hidden, cl::init(SpecKind::FP),
    cl::desc("Loads that IA-64 data speculation moves above stores"),
    cl::values(clEnumValN(SpecKind::None, "none", "No data speculation"),
               clEnumValN(SpecKind::FP, "fp", "FP loads only (6 cycles)"),
               clEnumValN(SpecKind::All, "all", "FP and integer loads")));

/// The most advanced loads that can wait for their check in one block. The
/// Itanium 2 ALAT has 32 entries.
static constexpr unsigned MaxInFlight = 16;

namespace {
/// The advanced and check opcodes of a load.
struct SpecOpcodes {
  unsigned Plain, Advanced, Check;
  bool IsFP;
};
} // end anonymous namespace

static constexpr SpecOpcodes SpecTable[] = {
    {IA64::LD1, IA64::LD1_A, IA64::LD1_C, false},
    {IA64::LD2, IA64::LD2_A, IA64::LD2_C, false},
    {IA64::LD4, IA64::LD4_A, IA64::LD4_C, false},
    {IA64::LD8, IA64::LD8_A, IA64::LD8_C, false},
    {IA64::LDF4, IA64::LDF4_A, IA64::LDF4_C, true},
    {IA64::LDF8, IA64::LDF8_A, IA64::LDF8_C, true},
};

/// Return the table row whose plain load is \p Opc, or null.
static const SpecOpcodes *findByPlain(unsigned Opc) {
  for (const SpecOpcodes &S : SpecTable)
    if (S.Plain == Opc)
      return &S;
  return nullptr;
}

/// Return the table row whose check load is \p Opc, or null.
static const SpecOpcodes *findByCheck(unsigned Opc) {
  for (const SpecOpcodes &S : SpecTable)
    if (S.Check == Opc)
      return &S;
  return nullptr;
}

namespace {
/// Move loads above the stores that can alias them, with ld.a and ld.c.
class IA64DataSpeculation : public MachineFunctionPass {
public:
  static char ID;
  IA64DataSpeculation() : MachineFunctionPass(ID) {
    initializeIA64DataSpeculationPass(*PassRegistry::getPassRegistry());
  }

  /// Return the name of the pass.
  StringRef getPassName() const override { return "IA64 data speculation"; }

  /// Ask for alias analysis, and keep the CFG.
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.addRequired<AAResultsWrapperPass>();
    AU.setPreservesCFG();
    MachineFunctionPass::getAnalysisUsage(AU);
  }

  /// Speculate the loads of each block of \p MF. Return true on a change.
  bool runOnMachineFunction(MachineFunction &MF) override;

private:
  /// Speculate the loads of \p MBB. Return true on a change.
  bool runOnBlock(MachineBasicBlock &MBB);

  /// Move \p Def, and the instructions that compute its inputs, above
  /// \p Before if they have no side effects and their inputs are ready there.
  /// \p Pos gives the position of each instruction in the block. Return true
  /// if \p Def is above \p Before after the call.
  bool hoistAddress(MachineInstr &Def, MachineInstr &Before,
                    DenseMap<const MachineInstr *, unsigned> &Pos,
                    unsigned Depth);

  /// Return true if \p Store writes the memory of \p Load for certain.
  bool mustAlias(const MachineInstr &Store, const MachineInstr &Load) const;

  AAResults *AA = nullptr;
  const TargetInstrInfo *TII = nullptr;
  MachineRegisterInfo *MRI = nullptr;
};

/// Make check loads plain loads where the register allocator broke the
/// connection to their advanced load.
class IA64CheckLoadFixup : public MachineFunctionPass {
public:
  static char ID;
  IA64CheckLoadFixup() : MachineFunctionPass(ID) {
    initializeIA64CheckLoadFixupPass(*PassRegistry::getPassRegistry());
  }

  /// Return the name of the pass.
  StringRef getPassName() const override { return "IA64 check load fixup"; }

  /// Keep the CFG.
  void getAnalysisUsage(AnalysisUsage &AU) const override {
    AU.setPreservesCFG();
    MachineFunctionPass::getAnalysisUsage(AU);
  }

  /// Examine each check load of \p MF. Return true on a change.
  bool runOnMachineFunction(MachineFunction &MF) override;
};
} // end anonymous namespace

char IA64DataSpeculation::ID = 0;
char IA64CheckLoadFixup::ID = 0;

INITIALIZE_PASS_BEGIN(IA64DataSpeculation, "ia64-data-spec",
                      "IA64 data speculation", false, false)
INITIALIZE_PASS_DEPENDENCY(AAResultsWrapperPass)
INITIALIZE_PASS_END(IA64DataSpeculation, "ia64-data-spec",
                    "IA64 data speculation", false, false)
INITIALIZE_PASS(IA64CheckLoadFixup, "ia64-check-load-fixup",
                "IA64 check load fixup", false, false)

/// Return true if \p MI stops all speculation: a call, an ordered memory
/// access, a fence, inline assembly or an instruction with side effects.
static bool isBarrier(const MachineInstr &MI) {
  return MI.isCall() || MI.isInlineAsm() || MI.hasUnmodeledSideEffects() ||
         MI.hasOrderedMemoryRef() || MI.isTerminator();
}

/// Return true if \p Store writes the memory of \p Load for certain: the same
/// address register, or the same IR value and offset.
bool IA64DataSpeculation::mustAlias(const MachineInstr &Store,
                                    const MachineInstr &Load) const {
  // The address is operand 0 of a store, and operand 1 of a post-increment
  // store (after the new address); operand 1 of a load.
  unsigned StoreAddr = Store.getNumExplicitDefs();
  if (Store.getOperand(StoreAddr).isReg() &&
      Store.getOperand(StoreAddr).getReg() == Load.getOperand(1).getReg())
    return true;
  if (!Store.hasOneMemOperand() || !Load.hasOneMemOperand())
    return false;
  const MachineMemOperand *SM = *Store.memoperands_begin();
  const MachineMemOperand *LM = *Load.memoperands_begin();
  if (SM->getValue() && SM->getValue() == LM->getValue() &&
      SM->getOffset() == LM->getOffset())
    return true;
  if (!SM->getValue() || !LM->getValue() || !AA)
    return false;
  MemoryLocation SL(SM->getValue(), SM->getSize(), SM->getAAInfo());
  MemoryLocation LL(LM->getValue(), LM->getSize(), LM->getAAInfo());
  return SM->getOffset() == LM->getOffset() &&
         AA->alias(SL, LL) == AliasResult::MustAlias;
}

/// Move \p Def above \p Before. The instructions are in SSA form, so a pure
/// instruction can move up to any place where its inputs are defined.
bool IA64DataSpeculation::hoistAddress(
    MachineInstr &Def, MachineInstr &Before,
    DenseMap<const MachineInstr *, unsigned> &Pos, unsigned Depth) {
  MachineBasicBlock &MBB = *Before.getParent();
  if (Def.getParent() != &MBB || Pos.lookup(&Def) < Pos.lookup(&Before))
    return true;
  if (Depth > 3 || Def.isPHI() || Def.mayLoadOrStore() || Def.isCall() ||
      Def.hasUnmodeledSideEffects() || Def.isInlineAsm() ||
      Def.getNumExplicitDefs() != 1 || Def.hasImplicitDef())
    return false;
  for (const MachineOperand &MO : Def.operands()) {
    if (!MO.isReg() || MO.isDef())
      continue;
    // A physical input (r0, gp) is only safe if it is constant.
    if (MO.getReg().isPhysical()) {
      if (!MRI->isConstantPhysReg(MO.getReg()))
        return false;
      continue;
    }
    MachineInstr *In = MRI->getVRegDef(MO.getReg());
    if (!In || !hoistAddress(*In, Before, Pos, Depth + 1))
      return false;
  }
  Def.moveBefore(&Before);
  // Positions are even; a moved instruction gets the odd one before Before.
  Pos[&Def] = Pos.lookup(&Before) - 1;
  return true;
}

/// Speculate the loads of \p MBB. The window is the part of the block after
/// the last barrier. For each load, find the first store in the window that
/// can alias it, with no store that must alias it after that store. Put an
/// advanced load before that store, after the address is defined.
bool IA64DataSpeculation::runOnBlock(MachineBasicBlock &MBB) {
  bool Changed = false;
  // The stores of the window, in block order, and the position of each
  // instruction in the block.
  SmallVector<MachineInstr *, 16> Stores;
  DenseMap<const MachineInstr *, unsigned> Pos;
  unsigned InFlight = 0;
  for (MachineInstr &MI : llvm::make_early_inc_range(MBB)) {
    // Even positions leave room for the instructions that hoistAddress moves.
    Pos[&MI] = 2 * (Pos.size() + 1);
    if (isBarrier(MI)) {
      Stores.clear();
      InFlight = 0;
      continue;
    }
    if (MI.mayStore()) {
      Stores.push_back(&MI);
      continue;
    }
    if (Stores.empty() || InFlight >= MaxInFlight)
      continue;
    const SpecOpcodes *Ops = findByPlain(MI.getOpcode());
    if (!Ops || (!Ops->IsFP && DataSpec != SpecKind::All) ||
        !MI.hasOneMemOperand())
      continue;
    Register Addr = MI.getOperand(1).getReg();
    if (!Addr.isVirtual())
      continue;
    // The address must be defined before the advanced load. In SSA its one
    // definition is outside the block or before the load.
    MachineInstr *AddrDef = MRI->getVRegDef(Addr);
    if (!AddrDef)
      continue;
    unsigned DefPos = AddrDef->getParent() == &MBB ? Pos.lookup(AddrDef) : 0;
    // The first store that can alias the load, with no store that must alias
    // it after that store. The address can be computed after that store: then
    // hoistAddress moves the computation up.
    MachineInstr *First = nullptr;
    for (MachineInstr *St : llvm::reverse(Stores)) {
      if (mustAlias(*St, MI))
        break;
      if (!St->mayAlias(AA, MI, /*UseTBAA=*/true))
        continue;
      First = St;
    }
    if (!First)
      continue;
    if (AddrDef->getParent() == &MBB && DefPos > Pos.lookup(First) &&
        !hoistAddress(*AddrDef, *First, Pos, /*Depth=*/0))
      continue;

    const TargetRegisterClass *RC = MRI->getRegClass(MI.getOperand(0).getReg());
    Register Early = MRI->createVirtualRegister(RC);
    BuildMI(MBB, First->getIterator(), MI.getDebugLoc(),
            TII->get(Ops->Advanced), Early)
        .addReg(Addr)
        .addMemOperand(*MI.memoperands_begin());
    MRI->clearKillFlags(Addr);
    MI.setDesc(TII->get(Ops->Check));
    MI.insert(MI.operands_begin() + 1,
              MachineOperand::CreateReg(Early, /*isDef=*/false));
    ++NumAdvanced;
    ++InFlight;
    Changed = true;
    LLVM_DEBUG(dbgs() << "Advanced above " << *First << "  " << MI);
  }
  return Changed;
}

/// Speculate the loads of each block of \p MF.
bool IA64DataSpeculation::runOnMachineFunction(MachineFunction &MF) {
  if (DataSpec == SpecKind::None || skipFunction(MF.getFunction()))
    return false;
  AA = &getAnalysis<AAResultsWrapperPass>().getAAResults();
  TII = MF.getSubtarget().getInstrInfo();
  MRI = &MF.getRegInfo();
  bool Changed = false;
  for (MachineBasicBlock &MBB : MF)
    Changed |= runOnBlock(MBB);
  return Changed;
}

/// For each check load, find the last write of its register before it in
/// the block. If that write is not an advanced load of the same address
/// register, make the check load a plain load.
bool IA64CheckLoadFixup::runOnMachineFunction(MachineFunction &MF) {
  const TargetInstrInfo *TII = MF.getSubtarget().getInstrInfo();
  const TargetRegisterInfo *TRI = MF.getSubtarget().getRegisterInfo();
  bool Changed = false;
  for (MachineBasicBlock &MBB : MF) {
    for (MachineInstr &MI : MBB) {
      const SpecOpcodes *Ops = findByCheck(MI.getOpcode());
      if (!Ops)
        continue;
      Register Dst = MI.getOperand(0).getReg();
      Register Addr = MI.getOperand(2).getReg();
      bool Good = false;
      for (MachineBasicBlock::reverse_iterator I = MI.getReverseIterator(),
                                               E = MBB.rend();
           ++I != E;) {
        if (I->isDebugInstr())
          continue;
        if (I->isCall() || I->isInlineAsm())
          break;
        if (!I->modifiesRegister(Dst, TRI)) {
          // The address must not change between the two loads.
          if (I->modifiesRegister(Addr, TRI))
            break;
          continue;
        }
        Good = I->getOpcode() == Ops->Advanced &&
               I->getOperand(1).getReg() == Addr;
        break;
      }
      if (Good)
        continue;
      LLVM_DEBUG(dbgs() << "Plain load again: " << MI);
      MI.untieRegOperand(1);
      MI.removeOperand(1);
      MI.setDesc(TII->get(Ops->Plain));
      ++NumDemoted;
      Changed = true;
    }
  }
  return Changed;
}

/// Make the pass that moves loads above stores.
FunctionPass *llvm::createIA64DataSpeculationPass() {
  return new IA64DataSpeculation();
}

/// Make the pass that checks the check loads after register allocation.
FunctionPass *llvm::createIA64CheckLoadFixupPass() {
  return new IA64CheckLoadFixup();
}
