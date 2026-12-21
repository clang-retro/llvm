//===-- AlphaISelLowering.h - Alpha DAG lowering ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the lowering of LLVM code to the Alpha SelectionDAG.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_ALPHA_ALPHAISELLOWERING_H
#define LLVM_LIB_TARGET_ALPHA_ALPHAISELLOWERING_H

#include "AlphaSelectionDAGInfo.h"
#include "MCTargetDesc/AlphaMCTargetDesc.h"
#include "llvm/CodeGen/SelectionDAG.h"
#include "llvm/CodeGen/TargetLowering.h"

namespace llvm {

class AlphaSubtarget;

/// The lowering of LLVM code to Alpha nodes. The i32 and i64 values are in
/// the 64-bit integer registers. An i32 value is always sign-extended to 64
/// bits, as the Alpha calling standard requires.
class AlphaTargetLowering : public TargetLowering {
  const AlphaSubtarget &Subtarget;

public:
  /// Set the legal types and the actions of the operations.
  AlphaTargetLowering(const TargetMachine &TM, const AlphaSubtarget &STI);

  /// Lower the operations with the Custom action.
  SDValue LowerOperation(SDValue Op, SelectionDAG &DAG) const override;

  /// A landing pad gets the exception pointer in a0, as with GCC.
  Register
  getExceptionPointerRegister(ExceptionHandling EH,
                              const Constant *PersonalityFn) const override {
    return Alpha::R16;
  }

  /// A landing pad gets the exception selector in a1, as with GCC.
  Register
  getExceptionSelectorRegister(ExceptionHandling EH,
                               const Constant *PersonalityFn) const override {
    return Alpha::R17;
  }

  /// A compare gives 0 or 1 in an i64 register.
  EVT getSetCCResultType(const DataLayout &DL, LLVMContext &Context,
                         EVT VT) const override {
    return MVT::i64;
  }

  /// The shift amount has the type of the shifted value: i32 for an i32
  /// shift, else i64.
  MVT getScalarShiftAmountTy(const DataLayout &DL, EVT VT) const override {
    return VT == MVT::i32 ? MVT::i32 : MVT::i64;
  }

  /// Copy the arguments out of the registers and the stack.
  SDValue LowerFormalArguments(SDValue Chain, CallingConv::ID CallConv,
                               bool IsVarArg,
                               const SmallVectorImpl<ISD::InputArg> &Ins,
                               const SDLoc &DL, SelectionDAG &DAG,
                               SmallVectorImpl<SDValue> &InVals) const override;

  /// Make a call with BSR, or with JSR through t12.
  SDValue LowerCall(CallLoweringInfo &CLI,
                    SmallVectorImpl<SDValue> &InVals) const override;

  /// Return true if the result fits the return registers.
  bool CanLowerReturn(CallingConv::ID CallConv, MachineFunction &MF,
                      bool IsVarArg,
                      const SmallVectorImpl<ISD::OutputArg> &Outs,
                      LLVMContext &Context, const Type *RetTy) const override;

  /// Copy the results to the return registers and return.
  SDValue LowerReturn(SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
                      const SmallVectorImpl<ISD::OutputArg> &Outs,
                      const SmallVectorImpl<SDValue> &OutVals, const SDLoc &DL,
                      SelectionDAG &DAG) const override;

  /// The operate instructions take an 8-bit unsigned literal.
  bool isLegalICmpImmediate(int64_t Imm) const override {
    return isUInt<8>(Imm);
  }

  /// LDA adds a signed 16-bit value.
  bool isLegalAddImmediate(int64_t Imm) const override {
    return isInt<16>(Imm);
  }

  /// The addresses are a register plus a signed 16-bit displacement.
  bool isLegalAddressingMode(const DataLayout &DL, const AddrMode &AM, Type *Ty,
                             unsigned AS,
                             Instruction *I = nullptr) const override;

  /// An i32 value is already sign-extended in its register, so a sign
  /// extension to i64 is free. A zero extension needs ZAPNOT.
  bool isSExtCheaperThanZExt(EVT SrcVT, EVT DstVT) const override {
    return SrcVT == MVT::i32 && DstVT == MVT::i64;
  }

  /// Return the kind of an inline asm constraint: r and f are register
  /// classes.
  ConstraintType getConstraintType(StringRef Constraint) const override;

  /// Return the register or the register class of an inline asm
  /// constraint: r (integer register), f (floating-point register), or a
  /// GCC register name in braces ({$N} or {$fN}).
  std::pair<unsigned, const TargetRegisterClass *>
  getRegForInlineAsmConstraint(const TargetRegisterInfo *TRI,
                               StringRef Constraint, MVT VT) const override;

  /// Put fences (MB) around the atomic operations that need them.
  bool shouldInsertFencesForAtomic(const Instruction *I) const override {
    return true;
  }

  /// Turn each read-modify-write operation into a compare-and-swap loop.
  AtomicExpansionKind
  shouldExpandAtomicRMWInIR(const AtomicRMWInst *RMW) const override {
    return AtomicExpansionKind::CmpXChg;
  }

  /// Without BWX, a byte or word atomic load is a load of its longword
  /// (see emitExpandAtomicLoad).
  AtomicExpansionKind
  shouldExpandAtomicLoadInIR(const LoadInst *LI) const override;

  /// Replace a byte or word atomic load with an atomic load of the aligned
  /// longword that holds it, then a shift and a truncation.
  void emitExpandAtomicLoad(LoadInst *LI) const override;

  /// Without BWX, a byte or word atomic store is an exchange of its
  /// longword.
  AtomicExpansionKind
  shouldExpandAtomicStoreInIR(const StoreInst *SI) const override;

  /// The memory instructions need natural alignment.
  bool allowsMisalignedMemoryAccesses(EVT VT, unsigned AddrSpace,
                                      Align Alignment,
                                      MachineMemOperand::Flags Flags,
                                      unsigned *Fast = nullptr) const override {
    return false;
  }

  /// Only +0.0 is a legal floating-point immediate: it is f31. The other
  /// immediates come from the constant pool.
  FPImmAction getFPImmAction(const APFloat &Imm, EVT VT,
                             bool ForCodeSize) const override {
    return Imm.isPosZero() ? FPImmAction::Legal : FPImmAction::ConstantPool;
  }

private:
  SDValue lowerSymbol(SDValue Op, SelectionDAG &DAG) const;
  SDValue moveToFP(SDValue V, const SDLoc &DL, SelectionDAG &DAG) const;
  SDValue moveToInt(SDValue V, const SDLoc &DL, SelectionDAG &DAG) const;
  SDValue lowerBITCAST(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerSETCC(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerBR_CC(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerSELECT_CC(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerSELECT(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerSINT_TO_FP(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerFP_TO_SINT(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerVASTART(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerVACOPY(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerGlobalTLSAddress(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerLoad(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerStore(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerCallResult(SDValue Chain, SDValue InGlue,
                          CallingConv::ID CallConv, bool IsVarArg,
                          const SmallVectorImpl<ISD::InputArg> &Ins,
                          const SDLoc &DL, SelectionDAG &DAG,
                          SmallVectorImpl<SDValue> &InVals) const;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_ALPHA_ALPHAISELLOWERING_H
