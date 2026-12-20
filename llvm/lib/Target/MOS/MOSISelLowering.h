//===-- MOSISelLowering.h - MOS DAG Lowering Interface ----------*- C++ -*-===//
//
// Part of LLVM-MOS, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file defines the interfaces that MOS uses to lower LLVM code into a
// selection DAG.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_MOS_MOSISELLOWERING_H
#define LLVM_LIB_TARGET_MOS_MOSISELLOWERING_H

#include "llvm/CodeGen/TargetLowering.h"

#include "llvm/Target/TargetMachine.h"

namespace llvm {

class MOSSubtarget;
class MOSTargetMachine;

class MOSTargetLowering : public TargetLowering {
public:
  MOSTargetLowering(const MOSTargetMachine &TM, const MOSSubtarget &STI);

  bool isSelectSupported(SelectSupportKind /*kind*/) const override {
    return false;
  }

  // While integer division isn't "cheap", long division is not all that much
  // slower than long multiplication, and the division->multiplication
  // optimization this disables performs multiplciation at double the width,
  // which is extraordinarily more expensive.
  bool isIntDivCheap(EVT VT, AttributeList Attr) const override { return true; }

  bool areJTsAllowed(const Function *Fn) const override {
    return !Fn->getFnAttribute("no-jump-tables").getValueAsBool();
  }

  bool isSuitableForJumpTable(const SwitchInst *SI, uint64_t NumCases,
                              uint64_t Range, ProfileSummaryInfo *PSI,
                              BlockFrequencyInfo *BFI) const override;

  MVT getCachedRegisterType(MVT VT) const override;

  unsigned getCachedNumRegisters(MVT VT) const override;

  unsigned getNumRegistersForInlineAsm(LLVMContext &Context,
                                       EVT VT) const override;

  ConstraintType getConstraintType(StringRef Constraint) const override;

  MVT getRegisterTypeForCallingConv(
      LLVMContext &Context, CallingConv::ID CC, EVT VT,
      const ISD::ArgFlagsTy &Flags) const override;

  unsigned
  getNumRegistersForCallingConv(LLVMContext &Context, CallingConv::ID CC,
                                EVT VT,
                                const ISD::ArgFlagsTy &Flags) const override;

  std::pair<unsigned, const TargetRegisterClass *>
  getRegForInlineAsmConstraint(const TargetRegisterInfo *TRI,
                               StringRef Constraint, MVT VT) const override;

  bool isLegalAddressingMode(const DataLayout &DL, const AddrMode &AM, Type *Ty,
                             unsigned AddrSpace,
                             Instruction *I = nullptr) const override;

  bool isTruncateFree(Type *FromTy, Type *ToTy) const override;
  bool isTruncateFree(LLT FromTy, LLT ToTy, LLVMContext &Ctx) const override;

  bool isZExtFree(Type *FromTy, Type *ToTy) const override;
  bool isZExtFree(LLT FromTy, LLT ToTy, LLVMContext &Ctx) const override;

  bool preferNarrowTypes() const override { return true; }

  EVT getOptimalMemOpType(LLVMContext &Context, const MemOp &Op,
                          const AttributeList &FuncAttributes) const override {
    return MVT::i8;
  }

  LLT getOptimalMemOpLLT(const MemOp &Op,
                         const AttributeList &FuncAttributes) const override {
    return LLT::scalar(8);
  }

  MachineBasicBlock *
  EmitInstrWithCustomInserter(MachineInstr &MI,
                              MachineBasicBlock *MBB) const override;

  // Atomics. The 6502 has one core and no atomic instructions. An access
  // becomes atomic when interrupts cannot occur during it. A one-byte load or
  // store is one instruction, so it is atomic without more work. All other
  // atomic operations mask IRQs (PHP, SEI ... PLP) for their duration. NMIs
  // cannot be masked.

  /// Return true for each alignment: the 6502 has no alignment rules.
  bool isAtomicAlignmentSupported(Align Alignment,
                                  uint64_t SizeInBytes) const override {
    return true;
  }

  /// Expand each atomic load in IR with emitExpandAtomicLoad.
  AtomicExpansionKind
  shouldExpandAtomicLoadInIR(const LoadInst *LI) const override {
    return AtomicExpansionKind::CustomExpand;
  }

  /// Expand each atomic store in IR with emitExpandAtomicStore.
  AtomicExpansionKind
  shouldExpandAtomicStoreInIR(const StoreInst *SI) const override {
    return AtomicExpansionKind::CustomExpand;
  }

  /// Expand each atomic read-modify-write in IR with emitExpandAtomicRMW.
  AtomicExpansionKind
  shouldExpandAtomicRMWInIR(const AtomicRMWInst *RMW) const override {
    return AtomicExpansionKind::CustomExpand;
  }

  /// Expand each compare-exchange in IR with emitExpandAtomicCmpXchg.
  AtomicExpansionKind
  shouldExpandAtomicCmpXchgInIR(const AtomicCmpXchgInst *CI) const override {
    return AtomicExpansionKind::CustomExpand;
  }

  /// Replace an atomic load with a volatile load, masked if it is wide.
  void emitExpandAtomicLoad(LoadInst *LI) const override;

  /// Replace an atomic store with a volatile store, masked if it is wide.
  void emitExpandAtomicStore(StoreInst *SI) const override;

  /// Replace an atomic read-modify-write with a masked load and store.
  void emitExpandAtomicRMW(AtomicRMWInst *AI) const override;

  /// Replace a compare-exchange with a masked load, compare and store.
  void emitExpandAtomicCmpXchg(AtomicCmpXchgInst *CI) const override;
};

} // namespace llvm

#endif // not LLVM_LIB_TARGET_MOS_MOSISELLOWERING_H
