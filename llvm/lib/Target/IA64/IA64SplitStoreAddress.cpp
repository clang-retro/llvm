//===-- IA64SplitStoreAddress.cpp - Own address for post-increment stores -===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// In a loop such as "y[i] = y[i] * a", the selector makes one address for
// y: the load reads it, and a post-increment store writes the next address.
//
//   p = PHI [y, preheader], [p2, loop]
//   v = LDF8 p
//   w = FMPY v, a
//   p2 = STF8_POST p, w, 8
//
// The load of the next iteration then waits for the store, and the store
// waits for the load and the multiply. This recurrence (11 cycles here)
// sets the initiation interval of the software pipeliner. Itanium code
// gives the store its own address:
//
//   p = PHI [y, preheader], [p2, loop]
//   q = PHI [y, preheader], [q2, loop]
//   v, p2 = LDF8_POST p, 8
//   w = FMPY v, a
//   q2 = STF8_POST q, w, 8
//
// Now each address recurrence is one cycle. This pass does this before the
// software pipeliner, in the counted loops that it can pipeline. The next
// value of the old address comes from a plain load or store of the same
// address, which becomes a post-increment access, or else from an add.
//
//===----------------------------------------------------------------------===//

#include "IA64.h"
#include "IA64InstrInfo.h"
#include "MCTargetDesc/IA64MCTargetDesc.h"
#include "llvm/ADT/Statistic.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"

using namespace llvm;

#define DEBUG_TYPE "ia64-split-store-address"

STATISTIC(NumSplit, "Number of post-increment stores with their own address");

namespace {
class IA64SplitStoreAddress : public MachineFunctionPass {
public:
  static char ID;
  IA64SplitStoreAddress() : MachineFunctionPass(ID) {}

  /// Return the name of the pass.
  StringRef getPassName() const override {
    return "IA64 split store addresses";
  }

  /// Give the post-increment stores of the counted loops of \p MF their own
  /// address. Return true if \p MF changed.
  bool runOnMachineFunction(MachineFunction &MF) override;

private:
  const IA64InstrInfo *TII = nullptr;
  MachineRegisterInfo *MRI = nullptr;

  bool splitStore(MachineBasicBlock &Loop, MachineInstr &Store);
};
} // end anonymous namespace

char IA64SplitStoreAddress::ID = 0;

/// Return the post-increment form of the plain load or store \p Opc, or 0.
static unsigned postIncrementForm(unsigned Opc) {
  static constexpr std::pair<unsigned, unsigned> Forms[] = {
      {IA64::LD1, IA64::LD1_POST},   {IA64::LD2, IA64::LD2_POST},
      {IA64::LD4, IA64::LD4_POST},   {IA64::LD8, IA64::LD8_POST},
      {IA64::LDF4, IA64::LDF4_POST}, {IA64::LDF8, IA64::LDF8_POST},
      {IA64::ST1, IA64::ST1_POST},   {IA64::ST2, IA64::ST2_POST},
      {IA64::ST4, IA64::ST4_POST},   {IA64::ST8, IA64::ST8_POST},
      {IA64::STF4, IA64::STF4_POST}, {IA64::STF8, IA64::STF8_POST}};
  for (auto [Plain, Post] : Forms)
    if (Opc == Plain)
      return Post;
  return 0;
}

/// Return true if \p Opc is a post-increment store.
static bool isPostIncStore(unsigned Opc) {
  switch (Opc) {
  case IA64::ST1_POST:
  case IA64::ST2_POST:
  case IA64::ST4_POST:
  case IA64::ST8_POST:
  case IA64::STF4_POST:
  case IA64::STF8_POST:
    return true;
  default:
    return false;
  }
}

/// Give \p Store (a post-increment store in \p Loop) its own address, if
/// other instructions of the loop read its address. Return true if the loop
/// changed.
bool IA64SplitStoreAddress::splitStore(MachineBasicBlock &Loop,
                                       MachineInstr &Store) {
  // STx_POST wb, base, value, inc.
  Register Next = Store.getOperand(0).getReg();
  Register Base = Store.getOperand(1).getReg();
  int64_t Inc = Store.getOperand(3).getImm();
  MachineInstr *Phi = MRI->getVRegDef(Base);
  if (!Phi || !Phi->isPHI() || Phi->getParent() != &Loop ||
      Phi->getNumOperands() != 5 || !MRI->hasOneNonDBGUse(Next))
    return false;
  unsigned LoopIdx = Phi->getOperand(2).getMBB() == &Loop ? 1 : 3;
  unsigned InitIdx = LoopIdx == 1 ? 3 : 1;
  if (Phi->getOperand(LoopIdx).getReg() != Next)
    return false;

  // The other instructions that read the address.
  SmallVector<MachineInstr *, 4> Readers;
  for (MachineInstr &UseMI : MRI->use_nodbg_instructions(Base))
    if (&UseMI != &Store)
      Readers.push_back(&UseMI);
  if (Readers.empty())
    return false;

  // The store gets a new address register.
  const TargetRegisterClass *RC = MRI->getRegClass(Base);
  Register NewBase = MRI->createVirtualRegister(RC);
  Register NewNext = MRI->createVirtualRegister(RC);
  DebugLoc DL = Store.getDebugLoc();
  BuildMI(Loop, Loop.begin(), DL, TII->get(TargetOpcode::PHI), NewBase)
      .add(Phi->getOperand(InitIdx))
      .add(Phi->getOperand(InitIdx + 1))
      .addReg(NewNext)
      .addMBB(&Loop);
  Store.getOperand(0).setReg(NewNext);
  Store.getOperand(1).setReg(NewBase);

  // The next value of the old address: a plain access of the same address
  // becomes a post-increment access, or else an add.
  Register OldNext = MRI->createVirtualRegister(RC);
  MachineInstr *Plain = nullptr;
  for (MachineInstr *MI : Readers) {
    unsigned Post = postIncrementForm(MI->getOpcode());
    unsigned AddrIdx = MI->mayStore() ? 0 : 1;
    if (Post && MI->getParent() == &Loop && MI->hasOneMemOperand() &&
        MI->getOperand(AddrIdx).isReg() &&
        MI->getOperand(AddrIdx).getReg() == Base) {
      Plain = MI;
      break;
    }
  }
  if (Plain) {
    unsigned Post = postIncrementForm(Plain->getOpcode());
    MachineInstrBuilder MIB =
        BuildMI(Loop, *Plain, Plain->getDebugLoc(), TII->get(Post));
    if (Plain->mayStore()) {
      // STx ptr, value -> STx_POST wb, ptr, value, inc.
      MIB.addReg(OldNext, RegState::Define)
          .add(Plain->getOperand(0))
          .add(Plain->getOperand(1))
          .addImm(Inc);
    } else {
      // LDx dst, ptr -> LDx_POST dst, wb, ptr, inc.
      MIB.add(Plain->getOperand(0))
          .addReg(OldNext, RegState::Define)
          .add(Plain->getOperand(1))
          .addImm(Inc);
    }
    MIB.cloneMemRefs(*Plain);
    Plain->eraseFromParent();
  } else {
    BuildMI(Loop, Loop.getFirstNonPHI(), DL, TII->get(IA64::ADDS), OldNext)
        .addReg(Base)
        .addImm(Inc);
  }
  Phi->getOperand(LoopIdx).setReg(OldNext);
  ++NumSplit;
  return true;
}

bool IA64SplitStoreAddress::runOnMachineFunction(MachineFunction &MF) {
  if (skipFunction(MF.getFunction()))
    return false;
  TII = static_cast<const IA64InstrInfo *>(MF.getSubtarget().getInstrInfo());
  MRI = &MF.getRegInfo();
  bool Changed = false;
  for (MachineBasicBlock &MBB : MF) {
    // Only the single-block counted loops: the software pipeliner takes
    // them.
    MachineBasicBlock::iterator Term = MBB.getFirstTerminator();
    if (Term == MBB.end() || Term->getOpcode() != IA64::BR_CLOOP ||
        Term->getOperand(0).getMBB() != &MBB)
      continue;
    SmallVector<MachineInstr *, 4> Stores;
    for (MachineInstr &MI : MBB)
      if (isPostIncStore(MI.getOpcode()))
        Stores.push_back(&MI);
    for (MachineInstr *Store : Stores)
      Changed |= splitStore(MBB, *Store);
  }
  return Changed;
}

FunctionPass *llvm::createIA64SplitStoreAddressPass() {
  return new IA64SplitStoreAddress();
}
