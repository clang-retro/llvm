//===-- SuperHISelLowering.h - SuperH DAG lowering --------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the lowering of LLVM code to the SuperH SelectionDAG.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_SUPERHISELLOWERING_H
#define LLVM_LIB_TARGET_SUPERH_SUPERHISELLOWERING_H

#include "MCTargetDesc/SuperHMCTargetDesc.h"
#include "SuperHSelectionDAGInfo.h"
#include "llvm/CodeGen/CallingConvLower.h"
#include "llvm/CodeGen/SelectionDAG.h"
#include "llvm/CodeGen/TargetLowering.h"

namespace llvm {

class SuperHSubtarget;

namespace SHCMP {
/// The compare instructions. Each one sets T.
enum Kind : unsigned {
  EQ,  ///< cmp/eq rm,rn: T = (rn == rm)
  HS,  ///< cmp/hs rm,rn: T = (rn >= rm), unsigned
  GE,  ///< cmp/ge rm,rn: T = (rn >= rm), signed
  HI,  ///< cmp/hi rm,rn: T = (rn > rm), unsigned
  GT,  ///< cmp/gt rm,rn: T = (rn > rm), signed
  PZ,  ///< cmp/pz rn: T = (rn >= 0)
  PL,  ///< cmp/pl rn: T = (rn > 0)
  TST, ///< tst rm,rn: T = ((rn & rm) == 0)
  FEQ, ///< fcmp/eq frm,frn: T = (frn == frm)
  FGT  ///< fcmp/gt frm,frn: T = (frn > frm)
};
} // namespace SHCMP

class SuperHTargetLowering : public TargetLowering {
  const SuperHSubtarget &Subtarget;

public:
  /// Set the legal types and the operation actions for the subtarget.
  SuperHTargetLowering(const TargetMachine &TM, const SuperHSubtarget &STI);

  /// Lower the operations that have the Custom action.
  SDValue LowerOperation(SDValue Op, SelectionDAG &DAG) const override;

  /// Combine the DAG nodes before and after legalization.
  SDValue PerformDAGCombine(SDNode *N, DAGCombinerInfo &DCI) const override;

  /// The register that holds the exception pointer at the start of a
  /// landing pad: r4, the first argument register, as in GCC and libunwind.
  Register
  getExceptionPointerRegister(ExceptionHandling EH,
                              const Constant *PersonalityFn) const override {
    return SH::R4;
  }

  /// The register that holds the type selector at the start of a landing
  /// pad: r5, the second argument register.
  Register
  getExceptionSelectorRegister(ExceptionHandling EH,
                               const Constant *PersonalityFn) const override {
    return SH::R5;
  }

  /// A compare gives an i32 value 0 or 1.
  EVT getSetCCResultType(const DataLayout &DL, LLVMContext &Context,
                         EVT VT) const override {
    return MVT::i32;
  }

  /// Make the compare instruction for (LHS CC RHS). Return the glue that
  /// carries T, and set Invert if the condition is true when T is 0.
  SDValue emitCompare(SDValue LHS, SDValue RHS, ISD::CondCode CC,
                      const SDLoc &DL, SelectionDAG &DAG, bool &Invert) const;

  SDValue LowerFormalArguments(SDValue Chain, CallingConv::ID CallConv,
                               bool IsVarArg,
                               const SmallVectorImpl<ISD::InputArg> &Ins,
                               const SDLoc &DL, SelectionDAG &DAG,
                               SmallVectorImpl<SDValue> &InVals) const override;

  SDValue LowerCall(CallLoweringInfo &CLI,
                    SmallVectorImpl<SDValue> &InVals) const override;

  bool CanLowerReturn(CallingConv::ID CallConv, MachineFunction &MF,
                      bool IsVarArg,
                      const SmallVectorImpl<ISD::OutputArg> &Outs,
                      LLVMContext &Context, const Type *RetTy) const override;

  SDValue LowerReturn(SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
                      const SmallVectorImpl<ISD::OutputArg> &Outs,
                      const SmallVectorImpl<SDValue> &OutVals, const SDLoc &DL,
                      SelectionDAG &DAG) const override;

  /// An array argument (a coerced aggregate) goes in registers or on the
  /// stack as a whole, as GCC does.
  bool functionArgumentNeedsConsecutiveRegisters(
      Type *Ty, CallingConv::ID CallConv, bool IsVarArg,
      const DataLayout &DL) const override {
    return Ty->isArrayTy();
  }

  /// Expand the pseudo instructions that make branches (SELECT_T).
  MachineBasicBlock *
  EmitInstrWithCustomInserter(MachineInstr &MI,
                              MachineBasicBlock *MBB) const override;

  /// Return true if the addressing mode AM is legal for a load or store of
  /// type Ty: @rn, @(disp,rn) and @(r0,rn).
  bool isLegalAddressingMode(const DataLayout &DL, const AddrMode &AM, Type *Ty,
                             unsigned AS,
                             Instruction *I = nullptr) const override;

  /// add #imm takes a signed 8-bit immediate.
  bool isLegalAddImmediate(int64_t Imm) const override { return isInt<8>(Imm); }

  /// cmp/eq #imm,r0 takes a signed 8-bit immediate.
  bool isLegalICmpImmediate(int64_t Imm) const override {
    return isInt<8>(Imm);
  }

  /// fmac (fr0 * frm + frn) is one instruction. It is single precision
  /// only, and only a CPU with an FPU has it.
  bool isFMAFasterThanFMulAndFAdd(const MachineFunction &MF,
                                  EVT VT) const override;

  /// The J2 makes the atomic read-modify-write operations with cas.l.
  AtomicExpansionKind
  shouldExpandAtomicRMWInIR(const AtomicRMWInst *AI) const override;

  /// A truncate is free: it is the same register.
  bool isTruncateFree(Type *Ty1, Type *Ty2) const override;
  bool isTruncateFree(EVT VT1, EVT VT2) const override;

  /// The loads of 8 and 16 bits sign-extend, so a sign extension of a
  /// loaded value is free.
  bool isSExtCheaperThanZExt(EVT SrcVT, EVT DstVT) const override {
    return SrcVT == MVT::i8 || SrcVT == MVT::i16;
  }

  /// Return the constraint type of an inline assembly constraint.
  ConstraintType getConstraintType(StringRef Constraint) const override;

  /// Return the register class of an inline assembly constraint.
  std::pair<unsigned, const TargetRegisterClass *>
  getRegForInlineAsmConstraint(const TargetRegisterInfo *TRI,
                               StringRef Constraint, MVT VT) const override;

  /// Return the register of a named global register variable.
  Register getRegisterByName(const char *RegName, LLT VT,
                             const MachineFunction &MF) const override;

private:
  SDValue lowerGlobalAddress(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerGlobalTLSAddress(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerExternalSymbol(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerBlockAddress(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerJumpTable(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerConstantPool(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerConstant(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerConstantFP(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerSETCC(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerSELECT(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerBRCOND(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerATOMIC_CMP_SWAP(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerBR_JT(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerLoadF64(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerStoreF64(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerREM(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerMUL(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerShift(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerRotate(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerVASTART(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerVACOPY(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerDYNAMIC_STACKALLOC(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerFRAMEADDR(SDValue Op, SelectionDAG &DAG) const;
  SDValue lowerRETURNADDR(SDValue Op, SelectionDAG &DAG) const;

  /// Load the address of a symbol from a constant pool entry.
  SDValue loadAddress(SDValue Sym, const SDLoc &DL, SelectionDAG &DAG) const;

  /// Return the return value convention of the subtarget.
  CCAssignFn *getRetCC() const;

  /// Assign the argument parts with the Windows CE rules (argument slots
  /// and a 16-byte home area).
  void analyzeWinCEArguments(CCState &State, ArrayRef<MVT> VTs,
                             ArrayRef<ISD::ArgFlagsTy> Flags,
                             unsigned &NumIntRegs) const;

  /// Assign the arguments with the SH-5 32-bit ABI rules (8-byte slots,
  /// r2-r9 and fr0-fr11).
  void analyzeSH5Arguments(CCState &State, ArrayRef<MVT> VTs,
                           ArrayRef<ISD::ArgFlagsTy> Flags,
                           ArrayRef<unsigned> OrigIdx, unsigned &NumIntRegs,
                           unsigned &NumFPRegs) const;

  /// Assign the arguments to registers and stack slots with the GCC rules.
  void analyzeArguments(CCState &State, ArrayRef<MVT> VTs,
                        ArrayRef<ISD::ArgFlagsTy> Flags,
                        ArrayRef<unsigned> OrigIdx, unsigned &NumIntRegs,
                        unsigned &NumFPRegs) const;

  /// Report an SH-5 result that needs the return trampoline.
  void checkSH5Result(MachineFunction &MF, ArrayRef<CCValAssign> RVLocs) const;

  /// Copy the results of a call out of the return registers.
  SDValue lowerCallResult(SDValue Chain, SDValue InGlue,
                          CallingConv::ID CallConv, bool IsVarArg,
                          const SmallVectorImpl<ISD::InputArg> &Ins,
                          const SDLoc &DL, SelectionDAG &DAG,
                          SmallVectorImpl<SDValue> &InVals) const;

  /// Return true when the FPU save area of the unnamed registers must be
  /// aligned at run time.
  bool needsVarArgsSaveAlign(unsigned NumFP) const;
  /// Return the start address of the FPU save area of the unnamed registers.
  SDValue getVarArgsSaveBase(SelectionDAG &DAG, const SDLoc &DL, int FI,
                             unsigned NumFP) const;
  /// Save the unnamed argument registers of a variable-argument function.
  void saveVarArgRegisters(SDValue &Chain, const SDLoc &DL, SelectionDAG &DAG,
                           unsigned NumIntRegs, unsigned NumFPRegs,
                           unsigned StackArgSize) const;

  MachineBasicBlock *emitSelect(MachineInstr &MI, MachineBasicBlock *MBB) const;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_SUPERHISELLOWERING_H
