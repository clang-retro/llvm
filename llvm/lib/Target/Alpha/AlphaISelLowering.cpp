//===-- AlphaISelLowering.cpp - Alpha DAG lowering ------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file lowers LLVM code to the Alpha SelectionDAG: the calling
// convention, the addresses of symbols, and the byte and word accesses of
// CPUs without the BWX extension.
//
//===----------------------------------------------------------------------===//

#include "AlphaISelLowering.h"
#include "Alpha.h"
#include "AlphaMachineFunctionInfo.h"
#include "AlphaSubtarget.h"
#include "llvm/CodeGen/CallingConvLower.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/IR/DiagnosticInfo.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Intrinsics.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Target/TargetMachine.h"

using namespace llvm;

#define DEBUG_TYPE "alpha-lower"

#define GET_CALLING_CONV_IMPL
#include "AlphaGenCallingConv.inc"

/// Set the legal types and the actions of the operations.
AlphaTargetLowering::AlphaTargetLowering(const TargetMachine &TM,
                                         const AlphaSubtarget &STI)
    : TargetLowering(TM, STI), Subtarget(STI) {
  addRegisterClass(MVT::i64, &Alpha::GPRCRegClass);
  addRegisterClass(MVT::i32, &Alpha::GPRCRegClass);
  addRegisterClass(MVT::f64, &Alpha::F8RCRegClass);
  addRegisterClass(MVT::f32, &Alpha::F8RCRegClass);
  computeRegisterProperties(STI.getRegisterInfo());

  setStackPointerRegisterToSaveRestore(Alpha::R30);
  setBooleanContents(ZeroOrOneBooleanContent);
  setMinFunctionAlignment(Align(4));
  setPrefFunctionAlignment(Align(16));
  // LDx_L and STx_C work on longwords and quadwords. AtomicExpand turns
  // byte and word operations into longword compare-and-swap loops.
  setMaxAtomicSizeInBitsSupported(64);
  setMinCmpXchgSizeInBits(32);
  for (MVT VT : {MVT::i32, MVT::i64})
    setOperationAction(ISD::ATOMIC_CMP_SWAP_WITH_SUCCESS, VT, Expand);
  // With BWX, LDBU and LDWU load an atomic byte or word.
  if (STI.hasBWX())
    setAtomicLoadExtAction({ISD::EXTLOAD, ISD::ZEXTLOAD, ISD::SEXTLOAD},
                           MVT::i32, {MVT::i8, MVT::i16}, Legal);

  MVT PtrVT = MVT::getIntegerVT(TM.getPointerSizeInBits(0));
  setOperationAction({ISD::GlobalAddress, ISD::ExternalSymbol,
                      ISD::ConstantPool, ISD::JumpTable, ISD::BlockAddress},
                     PtrVT, Custom);
  setOperationAction(ISD::BR_JT, MVT::Other, Expand);
  // Variable-size objects. The legalizer looks up STACKSAVE and
  // STACKRESTORE with MVT::Other, and DYNAMIC_STACKALLOC with the pointer
  // type.
  setOperationAction(ISD::DYNAMIC_STACKALLOC, {MVT::i32, MVT::i64}, Expand);
  setOperationAction({ISD::STACKSAVE, ISD::STACKRESTORE}, MVT::Other, Expand);
  setOperationAction({ISD::VAARG, ISD::VACOPY, ISD::VAEND}, MVT::Other, Expand);

  for (MVT VT : {MVT::i32, MVT::i64}) {
    // There is no divide instruction. The other operations have no single
    // instruction.
    setOperationAction({ISD::SDIV, ISD::UDIV, ISD::SREM, ISD::UREM,
                        ISD::SDIVREM, ISD::UDIVREM, ISD::SMUL_LOHI,
                        ISD::UMUL_LOHI, ISD::MULHS, ISD::ROTL, ISD::ROTR,
                        ISD::BSWAP, ISD::SELECT_CC, ISD::BR_CC, ISD::SHL_PARTS,
                        ISD::SRA_PARTS, ISD::SRL_PARTS},
                       VT, Expand);
    setLoadExtAction({ISD::EXTLOAD, ISD::ZEXTLOAD, ISD::SEXTLOAD}, VT, MVT::i1,
                     Promote);
    if (!STI.hasBWX()) {
      setLoadExtAction({ISD::EXTLOAD, ISD::ZEXTLOAD, ISD::SEXTLOAD}, VT,
                       {MVT::i8, MVT::i16}, Custom);
      setTruncStoreAction(VT, MVT::i8, Custom);
      setTruncStoreAction(VT, MVT::i16, Custom);
    }
  }
  // The CIX instructions are 64-bit only.
  setOperationAction({ISD::CTPOP, ISD::CTLZ, ISD::CTTZ, ISD::MULHU}, MVT::i32,
                     Expand);
  if (!STI.hasCIX())
    setOperationAction({ISD::CTPOP, ISD::CTLZ, ISD::CTTZ}, MVT::i64, Expand);
  setOperationAction(ISD::SIGN_EXTEND_INREG, MVT::i1, Expand);
  if (!STI.hasBWX())
    setOperationAction(ISD::SIGN_EXTEND_INREG, {MVT::i8, MVT::i16}, Expand);

  setLoadExtAction(ISD::EXTLOAD, MVT::f64, MVT::f32, Expand);
  setTruncStoreAction(MVT::f64, MVT::f32, Expand);
  setOperationAction({ISD::FREM, ISD::FMA}, {MVT::f32, MVT::f64}, Expand);
  if (!STI.hasFIX())
    setOperationAction(ISD::FSQRT, {MVT::f32, MVT::f64}, Expand);

  // The floating-point compares write 2.0 or 0.0 to a floating-point
  // register. The branches and the conditional moves test that register.
  for (MVT VT : {MVT::f32, MVT::f64}) {
    setOperationAction({ISD::SETCC, ISD::BR_CC, ISD::SELECT_CC, ISD::SELECT},
                       VT, Custom);
    setCondCodeAction({ISD::SETONE, ISD::SETUEQ}, VT, Expand);
  }
  setOperationAction(ISD::BITCAST, {MVT::i32, MVT::i64, MVT::f32, MVT::f64},
                     Custom);
  setOperationAction({ISD::SINT_TO_FP, ISD::FP_TO_SINT}, {MVT::i32, MVT::i64},
                     Custom);
  setOperationAction({ISD::UINT_TO_FP, ISD::FP_TO_UINT}, MVT::i32, Promote);
  setOperationAction({ISD::UINT_TO_FP, ISD::FP_TO_UINT}, MVT::i64, Expand);
  setOperationAction({ISD::VASTART, ISD::VACOPY}, MVT::Other, Custom);
  // Thread-local variables: emulated TLS (__emutls_get_address).
  setOperationAction(ISD::GlobalTLSAddress, PtrVT, Custom);
}

/// Lower the operations with the Custom action.
SDValue AlphaTargetLowering::LowerOperation(SDValue Op,
                                            SelectionDAG &DAG) const {
  switch (Op.getOpcode()) {
  case ISD::GlobalAddress:
  case ISD::ExternalSymbol:
  case ISD::ConstantPool:
  case ISD::JumpTable:
  case ISD::BlockAddress:
    return lowerSymbol(Op, DAG);
  case ISD::LOAD:
    return lowerLoad(Op, DAG);
  case ISD::STORE:
    return lowerStore(Op, DAG);
  case ISD::BITCAST:
    return lowerBITCAST(Op, DAG);
  case ISD::SETCC:
    return lowerSETCC(Op, DAG);
  case ISD::BR_CC:
    return lowerBR_CC(Op, DAG);
  case ISD::SELECT_CC:
    return lowerSELECT_CC(Op, DAG);
  case ISD::SELECT:
    return lowerSELECT(Op, DAG);
  case ISD::SINT_TO_FP:
    return lowerSINT_TO_FP(Op, DAG);
  case ISD::FP_TO_SINT:
    return lowerFP_TO_SINT(Op, DAG);
  case ISD::VASTART:
    return lowerVASTART(Op, DAG);
  case ISD::VACOPY:
    return lowerVACOPY(Op, DAG);
  case ISD::GlobalTLSAddress:
    return lowerGlobalTLSAddress(Op, DAG);
  default:
    llvm_unreachable("unexpected operation");
  }
}

/// Lower the address of a thread-local variable to a call of
/// __emutls_get_address. The Alpha has no native TLS model yet: the
/// Windows NT 4.0 and earlier targets use emulated TLS by default.
SDValue AlphaTargetLowering::lowerGlobalTLSAddress(SDValue Op,
                                                   SelectionDAG &DAG) const {
  if (!DAG.getTarget().useEmulatedTLS())
    report_fatal_error("Alpha: thread-local variables need -femulated-tls");
  return LowerToTLSEmulatedModel(cast<GlobalAddressSDNode>(Op), DAG);
}

/// Return the i64 target node of the symbol of Op, with the target flag
/// Flag.
static SDValue getTargetSymbol(SDValue Op, unsigned Flag, SelectionDAG &DAG) {
  SDLoc DL(Op);
  switch (Op.getOpcode()) {
  case ISD::GlobalAddress: {
    auto *N = cast<GlobalAddressSDNode>(Op);
    return DAG.getTargetGlobalAddress(N->getGlobal(), DL, MVT::i64,
                                      N->getOffset(), Flag);
  }
  case ISD::ExternalSymbol:
    return DAG.getTargetExternalSymbol(
        cast<ExternalSymbolSDNode>(Op)->getSymbol(), MVT::i64, Flag);
  case ISD::ConstantPool: {
    auto *N = cast<ConstantPoolSDNode>(Op);
    if (N->isMachineConstantPoolEntry())
      return DAG.getTargetConstantPool(N->getMachineCPVal(), MVT::i64,
                                       N->getAlign(), N->getOffset(), Flag);
    return DAG.getTargetConstantPool(N->getConstVal(), MVT::i64, N->getAlign(),
                                     N->getOffset(), Flag);
  }
  case ISD::JumpTable:
    return DAG.getTargetJumpTable(cast<JumpTableSDNode>(Op)->getIndex(),
                                  MVT::i64, Flag);
  case ISD::BlockAddress: {
    auto *N = cast<BlockAddressSDNode>(Op);
    return DAG.getTargetBlockAddress(N->getBlockAddress(), MVT::i64,
                                     N->getOffset(), Flag);
  }
  default:
    llvm_unreachable("not a symbol");
  }
}

/// Load the address of a symbol: "ldah r, %hi(sym)(zero)" then
/// "lda r, %lo(sym)(r)". The selector can put the LO part in the
/// displacement of a load or a store.
SDValue AlphaTargetLowering::lowerSymbol(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  EVT VT = Op.getValueType();
  SDValue Hi = DAG.getNode(AlphaISD::HI, DL, VT,
                           getTargetSymbol(Op, AlphaII::MO_HI, DAG));
  return DAG.getNode(AlphaISD::LO, DL, VT, Hi,
                     getTargetSymbol(Op, AlphaII::MO_LO, DAG));
}

/// Return the aligned quadword that holds the byte at Ptr.
static SDValue getAlignedQuadAddress(SDValue Ptr, const SDLoc &DL,
                                     SelectionDAG &DAG) {
  EVT PtrVT = Ptr.getValueType();
  return DAG.getNode(ISD::AND, DL, PtrVT, Ptr,
                     DAG.getSignedConstant(-8, DL, PtrVT));
}

/// Load a byte or an aligned word without BWX: load the aligned quadword
/// with LDQ_U, then extract the byte or the word with EXTBL or EXTWL. An
/// unaligned word becomes two byte loads.
SDValue AlphaTargetLowering::lowerLoad(SDValue Op, SelectionDAG &DAG) const {
  auto *LD = cast<LoadSDNode>(Op);
  EVT MemVT = LD->getMemoryVT();
  if (MemVT == MVT::i16 && LD->getAlign() < Align(2)) {
    auto [Value, Chain] = expandUnalignedLoad(LD, DAG);
    return DAG.getMergeValues({Value, Chain}, SDLoc(Op));
  }

  SDLoc DL(Op);
  SDValue Ptr = LD->getBasePtr();
  SDValue Quad = DAG.getLoad(MVT::i64, DL, LD->getChain(),
                             getAlignedQuadAddress(Ptr, DL, DAG),
                             MachinePointerInfo(LD->getAddressSpace()),
                             Align(8), LD->getMemOperand()->getFlags());
  SDValue V =
      DAG.getNode(MemVT == MVT::i8 ? AlphaISD::EXTBL : AlphaISD::EXTWL, DL,
                  MVT::i64, Quad, DAG.getAnyExtOrTrunc(Ptr, DL, MVT::i64));
  if (LD->getExtensionType() == ISD::SEXTLOAD)
    V = DAG.getNode(ISD::SIGN_EXTEND_INREG, DL, MVT::i64, V,
                    DAG.getValueType(MemVT));
  V = DAG.getSExtOrTrunc(V, DL, Op.getValueType());
  return DAG.getMergeValues({V, Quad.getValue(1)}, DL);
}

/// Store a byte or an aligned word without BWX: load the aligned quadword,
/// clear the byte or the word with MSKBL or MSKWL, insert the new value
/// with INSBL or INSWL, then store the quadword. An unaligned word becomes
/// two byte stores.
SDValue AlphaTargetLowering::lowerStore(SDValue Op, SelectionDAG &DAG) const {
  auto *ST = cast<StoreSDNode>(Op);
  EVT MemVT = ST->getMemoryVT();
  if (MemVT == MVT::i16 && ST->getAlign() < Align(2))
    return expandUnalignedStore(ST, DAG);

  SDLoc DL(Op);
  bool IsByte = MemVT == MVT::i8;
  SDValue Ptr = ST->getBasePtr();
  SDValue Addr = getAlignedQuadAddress(Ptr, DL, DAG);
  SDValue Ptr64 = DAG.getAnyExtOrTrunc(Ptr, DL, MVT::i64);
  MachinePointerInfo PtrInfo(ST->getAddressSpace());
  MachineMemOperand::Flags Flags =
      ST->getMemOperand()->getFlags() & ~MachineMemOperand::MOStore;
  SDValue Quad =
      DAG.getLoad(MVT::i64, DL, ST->getChain(), Addr, PtrInfo, Align(8), Flags);
  SDValue Ins =
      DAG.getNode(IsByte ? AlphaISD::INSBL : AlphaISD::INSWL, DL, MVT::i64,
                  DAG.getAnyExtOrTrunc(ST->getValue(), DL, MVT::i64), Ptr64);
  SDValue Msk = DAG.getNode(IsByte ? AlphaISD::MSKBL : AlphaISD::MSKWL, DL,
                            MVT::i64, Quad, Ptr64);
  SDValue Merged = DAG.getNode(ISD::OR, DL, MVT::i64, Msk, Ins);
  return DAG.getStore(Quad.getValue(1), DL, Merged, Addr, PtrInfo, Align(8),
                      ST->getMemOperand()->getFlags());
}

/// Return true if AM is a register plus a signed 16-bit displacement.
bool AlphaTargetLowering::isLegalAddressingMode(const DataLayout &DL,
                                                const AddrMode &AM, Type *Ty,
                                                unsigned AS,
                                                Instruction *I) const {
  if (AM.BaseGV || !isInt<16>(AM.BaseOffs))
    return false;
  return AM.Scale == 0 || (AM.Scale == 1 && !AM.HasBaseReg);
}

//===----------------------------------------------------------------------===//
// Floating point
//===----------------------------------------------------------------------===//

/// Store V to a new stack slot, then load the slot as type VT. This moves
/// the bits of a value between the register files without FIX. STS and LDS
/// convert between the S format in memory and the T format in a register.
static SDValue moveThroughStack(SDValue V, MVT VT, const SDLoc &DL,
                                SelectionDAG &DAG) {
  SDValue Slot = DAG.CreateStackTemporary(TypeSize::getFixed(8), Align(8));
  int FI = cast<FrameIndexSDNode>(Slot)->getIndex();
  MachinePointerInfo PtrInfo =
      MachinePointerInfo::getFixedStack(DAG.getMachineFunction(), FI);
  SDValue Chain = DAG.getStore(DAG.getEntryNode(), DL, V, Slot, PtrInfo);
  return DAG.getLoad(VT, DL, Chain, Slot, PtrInfo);
}

/// Move the bits of an i64 value to a floating-point register: ITOFT with
/// FIX, else a stack slot.
SDValue AlphaTargetLowering::moveToFP(SDValue V, const SDLoc &DL,
                                      SelectionDAG &DAG) const {
  V = DAG.getSExtOrTrunc(V, DL, MVT::i64);
  if (Subtarget.hasFIX())
    return DAG.getNode(AlphaISD::ITOF, DL, MVT::f64, V);
  return moveThroughStack(V, MVT::f64, DL, DAG);
}

/// Move the bits of an f64 value to an integer register: FTOIT with FIX,
/// else a stack slot.
SDValue AlphaTargetLowering::moveToInt(SDValue V, const SDLoc &DL,
                                       SelectionDAG &DAG) const {
  if (Subtarget.hasFIX())
    return DAG.getNode(AlphaISD::FTOI, DL, MVT::i64, V);
  return moveThroughStack(V, MVT::i64, DL, DAG);
}

/// Lower a bitcast between an integer and a floating-point type.
SDValue AlphaTargetLowering::lowerBITCAST(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  SDValue V = Op.getOperand(0);
  MVT VT = Op.getSimpleValueType();
  if (VT == MVT::f64 && V.getValueType() == MVT::i64)
    return moveToFP(V, DL, DAG);
  if (VT == MVT::i64 && V.getValueType() == MVT::f64)
    return moveToInt(V, DL, DAG);
  return moveThroughStack(V, VT, DL, DAG);
}

/// Make the floating-point compare for condition CC. The result is 2.0 if
/// the compare is true and 0.0 if it is false. Set Invert if the condition
/// is true when the result is 0.0.
static SDValue getFPCompare(SDValue LHS, SDValue RHS, ISD::CondCode CC,
                            const SDLoc &DL, SelectionDAG &DAG, bool &Invert) {
  unsigned Opc;
  bool Swap = false;
  Invert = false;
  switch (CC) {
  case ISD::SETOEQ:
  case ISD::SETEQ:
    Opc = AlphaISD::FCMPEQ;
    break;
  case ISD::SETUNE:
  case ISD::SETNE:
    Opc = AlphaISD::FCMPEQ;
    Invert = true;
    break;
  case ISD::SETOLT:
  case ISD::SETLT:
    Opc = AlphaISD::FCMPLT;
    break;
  case ISD::SETUGE:
  case ISD::SETGE:
    Opc = AlphaISD::FCMPLT;
    Invert = true;
    break;
  case ISD::SETOLE:
  case ISD::SETLE:
    Opc = AlphaISD::FCMPLE;
    break;
  case ISD::SETUGT:
  case ISD::SETGT:
    Opc = AlphaISD::FCMPLE;
    Invert = true;
    break;
  case ISD::SETOGT:
    Opc = AlphaISD::FCMPLT;
    Swap = true;
    break;
  case ISD::SETULE:
    Opc = AlphaISD::FCMPLT;
    Swap = Invert = true;
    break;
  case ISD::SETOGE:
    Opc = AlphaISD::FCMPLE;
    Swap = true;
    break;
  case ISD::SETULT:
    Opc = AlphaISD::FCMPLE;
    Swap = Invert = true;
    break;
  case ISD::SETUO:
    Opc = AlphaISD::FCMPUN;
    break;
  case ISD::SETO:
    Opc = AlphaISD::FCMPUN;
    Invert = true;
    break;
  default:
    llvm_unreachable("unexpected floating-point condition");
  }
  if (Swap)
    std::swap(LHS, RHS);
  return DAG.getNode(Opc, DL, MVT::f64, LHS, RHS);
}

/// Lower a floating-point compare to an integer 0 or 1: move the compare
/// result to an integer register, then compare it with zero.
SDValue AlphaTargetLowering::lowerSETCC(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  bool Invert;
  SDValue Cmp = getFPCompare(Op.getOperand(0), Op.getOperand(1),
                             cast<CondCodeSDNode>(Op.getOperand(2))->get(), DL,
                             DAG, Invert);
  return DAG.getSetCC(DL, Op.getValueType(), moveToInt(Cmp, DL, DAG),
                      DAG.getConstant(0, DL, MVT::i64),
                      Invert ? ISD::SETEQ : ISD::SETNE);
}

/// Lower a branch on a floating-point compare to FBNE or FBEQ.
SDValue AlphaTargetLowering::lowerBR_CC(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  bool Invert;
  SDValue Cmp = getFPCompare(Op.getOperand(2), Op.getOperand(3),
                             cast<CondCodeSDNode>(Op.getOperand(1))->get(), DL,
                             DAG, Invert);
  return DAG.getNode(Invert ? AlphaISD::FBREQ : AlphaISD::FBRNE, DL, MVT::Other,
                     Op.getOperand(0), Cmp, Op.getOperand(4));
}

/// Lower a select on a compare. With a floating-point compare, a
/// floating-point result
/// uses FCMOVNE or FCMOVEQ. An integer result moves the compare result to
/// an integer register and uses CMOVNE.
SDValue AlphaTargetLowering::lowerSELECT_CC(SDValue Op,
                                            SelectionDAG &DAG) const {
  SDLoc DL(Op);
  SDValue LHS = Op.getOperand(0), RHS = Op.getOperand(1);
  SDValue T = Op.getOperand(2), F = Op.getOperand(3);
  ISD::CondCode CC = cast<CondCodeSDNode>(Op.getOperand(4))->get();
  // An integer compare selects floating-point values (the action of
  // SELECT_CC follows the type of the values): compare in an integer
  // register, then select with FCMOVNE.
  if (!LHS.getValueType().isFloatingPoint())
    return DAG.getNode(
        AlphaISD::FSELNE, DL, Op.getValueType(),
        moveToFP(DAG.getSetCC(DL, MVT::i64, LHS, RHS, CC), DL, DAG), T, F);
  bool Invert;
  SDValue Cmp = getFPCompare(LHS, RHS, CC, DL, DAG, Invert);
  EVT VT = Op.getValueType();
  if (VT.isFloatingPoint())
    return DAG.getNode(Invert ? AlphaISD::FSELEQ : AlphaISD::FSELNE, DL, VT,
                       Cmp, T, F);
  SDValue Cond = DAG.getSetCC(DL, MVT::i64, moveToInt(Cmp, DL, DAG),
                              DAG.getConstant(0, DL, MVT::i64),
                              Invert ? ISD::SETEQ : ISD::SETNE);
  return DAG.getSelect(DL, VT, Cond, T, F);
}

/// Lower a select of floating-point values on an integer condition: move
/// the condition to a floating-point register, then use FCMOVNE. FCMOVNE
/// tests all the bits of the register, so the integer 1 is true.
SDValue AlphaTargetLowering::lowerSELECT(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  return DAG.getNode(AlphaISD::FSELNE, DL, Op.getValueType(),
                     moveToFP(Op.getOperand(0), DL, DAG), Op.getOperand(1),
                     Op.getOperand(2));
}

/// Convert a signed integer to a floating-point value: move the integer to
/// a floating-point register, then use CVTQT or CVTQS. An i32 value is
/// already sign-extended to 64 bits.
SDValue AlphaTargetLowering::lowerSINT_TO_FP(SDValue Op,
                                             SelectionDAG &DAG) const {
  SDLoc DL(Op);
  return DAG.getNode(AlphaISD::CVTQ, DL, Op.getValueType(),
                     moveToFP(Op.getOperand(0), DL, DAG));
}

/// Convert a floating-point value to a signed integer, rounded toward zero:
/// CVTTQ/C, then move the result to an integer register.
SDValue AlphaTargetLowering::lowerFP_TO_SINT(SDValue Op,
                                             SelectionDAG &DAG) const {
  SDLoc DL(Op);
  SDValue Q = DAG.getNode(AlphaISD::CVTTQ, DL, MVT::f64, Op.getOperand(0));
  return DAG.getSExtOrTrunc(moveToInt(Q, DL, DAG), DL, Op.getValueType());
}

//===----------------------------------------------------------------------===//
// Variable arguments
//===----------------------------------------------------------------------===//

/// The integer and the floating-point argument registers.
static const MCPhysReg IntArgRegs[] = {Alpha::R16, Alpha::R17, Alpha::R18,
                                       Alpha::R19, Alpha::R20, Alpha::R21};
static const MCPhysReg FPArgRegs[] = {Alpha::F16, Alpha::F17, Alpha::F18,
                                      Alpha::F19, Alpha::F20, Alpha::F21};

/// Write the va_list structure { char *base; int offset; }. The base is the
/// save area of the integer argument registers. The save area of the
/// floating-point argument registers is 48 bytes below it, and the stack
/// arguments are 48 bytes above it. The offset is the size of the named
/// arguments.
SDValue AlphaTargetLowering::lowerVASTART(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  MachineFunction &MF = DAG.getMachineFunction();
  auto *FuncInfo = MF.getInfo<AlphaFunctionInfo>();
  EVT PtrVT = getPointerTy(DAG.getDataLayout());
  unsigned PtrSize = PtrVT.getSizeInBits() / 8;
  SDValue Chain = Op.getOperand(0), Ptr = Op.getOperand(1);
  const Value *SV = cast<SrcValueSDNode>(Op.getOperand(2))->getValue();

  SDValue Base = DAG.getFrameIndex(FuncInfo->getVarArgsFrameIndex(), PtrVT);
  SDValue Stores[] = {
      DAG.getStore(Chain, DL, Base, Ptr, MachinePointerInfo(SV)),
      DAG.getStore(
          Chain, DL,
          DAG.getConstant(FuncInfo->getVarArgsOffset(), DL, MVT::i32),
          DAG.getMemBasePlusOffset(Ptr, TypeSize::getFixed(PtrSize), DL),
          MachinePointerInfo(SV, PtrSize))};
  return DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Stores);
}

/// Copy the va_list structure: two pointer-sized fields.
SDValue AlphaTargetLowering::lowerVACOPY(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  EVT PtrVT = getPointerTy(DAG.getDataLayout());
  unsigned Size = PtrVT.getSizeInBits() / 4;
  const Value *DstSV = cast<SrcValueSDNode>(Op.getOperand(3))->getValue();
  const Value *SrcSV = cast<SrcValueSDNode>(Op.getOperand(4))->getValue();
  return DAG.getMemcpy(Op.getOperand(0), DL, Op.getOperand(1), Op.getOperand(2),
                       DAG.getConstant(Size, DL, PtrVT), Align(4), Align(4),
                       /*isVolatile=*/false,
                       /*AlwaysInline=*/true,
                       /*CI=*/nullptr, std::nullopt, MachinePointerInfo(DstSV),
                       MachinePointerInfo(SrcSV));
}

/// Save the argument registers of the unnamed arguments of a function with
/// variable arguments. The integer registers go in the 48 bytes below the
/// stack arguments, and the floating-point registers in the 48 bytes below
/// these.
static SDValue saveVarArgRegisters(SDValue Chain, const SDLoc &DL,
                                   SelectionDAG &DAG, CCState &CCInfo,
                                   EVT PtrVT) {
  MachineFunction &MF = DAG.getMachineFunction();
  MachineFrameInfo &MFI = MF.getFrameInfo();
  MachineRegisterInfo &RegInfo = MF.getRegInfo();
  auto *FuncInfo = MF.getInfo<AlphaFunctionInfo>();

  unsigned NumNamed = CCInfo.getFirstUnallocated(IntArgRegs);
  int IntFI = MFI.CreateFixedObject(48, -48, /*IsImmutable=*/false);
  int FPFI = MFI.CreateFixedObject(48, -96, /*IsImmutable=*/false);
  FuncInfo->setVarArgsFrameIndex(IntFI);
  FuncInfo->setVarArgsOffset(NumNamed * 8 + CCInfo.getStackSize());

  SmallVector<SDValue, 12> Stores;
  for (unsigned I = NumNamed; I < 6; ++I) {
    for (auto [Reg, FI, VT, RC] :
         {std::tuple(IntArgRegs[I], IntFI, MVT::i64, &Alpha::GPRCRegClass),
          std::tuple(FPArgRegs[I], FPFI, MVT::f64, &Alpha::F8RCRegClass)}) {
      Register VReg = RegInfo.createVirtualRegister(RC);
      RegInfo.addLiveIn(Reg, VReg);
      SDValue V = DAG.getCopyFromReg(Chain, DL, VReg, VT);
      SDValue Addr = DAG.getMemBasePlusOffset(DAG.getFrameIndex(FI, PtrVT),
                                              TypeSize::getFixed(I * 8), DL);
      Stores.push_back(
          DAG.getStore(V.getValue(1), DL, V, Addr,
                       MachinePointerInfo::getFixedStack(MF, FI, I * 8)));
    }
  }
  if (Stores.empty())
    return Chain;
  return DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Stores);
}

//===----------------------------------------------------------------------===//
// Calling convention
//===----------------------------------------------------------------------===//

/// Copy a value from its location. An i32 value is sign-extended in its
/// 64-bit location, so the truncation needs no instruction.
static SDValue convertFromLoc(SDValue V, const CCValAssign &VA, const SDLoc &DL,
                              SelectionDAG &DAG) {
  if (VA.getLocVT() == VA.getValVT())
    return V;
  V = DAG.getNode(ISD::AssertSext, DL, VA.getLocVT(), V,
                  DAG.getValueType(VA.getValVT()));
  return DAG.getNode(ISD::TRUNCATE, DL, VA.getValVT(), V);
}

/// Copy a value to its location. The calling standard sign-extends each
/// 32-bit value, also an unsigned value.
static SDValue convertToLoc(SDValue V, const CCValAssign &VA, const SDLoc &DL,
                            SelectionDAG &DAG) {
  if (VA.getLocVT() == VA.getValVT())
    return V;
  return DAG.getNode(ISD::SIGN_EXTEND, DL, VA.getLocVT(), V);
}

/// Copy the arguments out of the registers and the stack.
SDValue AlphaTargetLowering::LowerFormalArguments(
    SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
    const SmallVectorImpl<ISD::InputArg> &Ins, const SDLoc &DL,
    SelectionDAG &DAG, SmallVectorImpl<SDValue> &InVals) const {
  MachineFunction &MF = DAG.getMachineFunction();
  MachineFrameInfo &MFI = MF.getFrameInfo();
  MachineRegisterInfo &RegInfo = MF.getRegInfo();
  EVT PtrVT = getPointerTy(DAG.getDataLayout());

  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, ArgLocs, *DAG.getContext());
  CCInfo.AnalyzeFormalArguments(Ins, CC_Alpha);

  for (const CCValAssign &VA : ArgLocs) {
    SDValue V;
    if (VA.isRegLoc()) {
      Register VReg =
          RegInfo.createVirtualRegister(getRegClassFor(VA.getLocVT()));
      RegInfo.addLiveIn(VA.getLocReg(), VReg);
      V = DAG.getCopyFromReg(Chain, DL, VReg, VA.getLocVT());
    } else {
      ISD::ArgFlagsTy F = Ins[VA.getValNo()].Flags;
      if (F.isByVal()) {
        int FI =
            MFI.CreateFixedObject(F.getByValSize(), VA.getLocMemOffset(), true);
        InVals.push_back(DAG.getFrameIndex(FI, PtrVT));
        continue;
      }
      int FI = MFI.CreateFixedObject(8, VA.getLocMemOffset(), true);
      V = DAG.getLoad(VA.getLocVT(), DL, Chain, DAG.getFrameIndex(FI, PtrVT),
                      MachinePointerInfo::getFixedStack(MF, FI));
    }
    InVals.push_back(convertFromLoc(V, VA, DL, DAG));
  }
  if (IsVarArg)
    Chain = saveVarArgRegisters(Chain, DL, DAG, CCInfo, PtrVT);
  return Chain;
}

/// Make a call. A direct call is "bsr ra, sym". An indirect call loads the
/// address in t12, then does "jsr ra, (t12)".
SDValue AlphaTargetLowering::LowerCall(CallLoweringInfo &CLI,
                                       SmallVectorImpl<SDValue> &InVals) const {
  SelectionDAG &DAG = CLI.DAG;
  SDLoc &DL = CLI.DL;
  SmallVectorImpl<ISD::OutputArg> &Outs = CLI.Outs;
  SmallVectorImpl<SDValue> &OutVals = CLI.OutVals;
  SDValue Chain = CLI.Chain;
  SDValue Callee = CLI.Callee;
  MachineFunction &MF = DAG.getMachineFunction();
  EVT PtrVT = getPointerTy(DAG.getDataLayout());
  CLI.IsTailCall = false;

  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CLI.CallConv, CLI.IsVarArg, MF, ArgLocs, *DAG.getContext());
  CCInfo.AnalyzeCallOperands(Outs, CC_Alpha);
  unsigned NumBytes = CCInfo.getStackSize();

  Chain = DAG.getCALLSEQ_START(Chain, NumBytes, 0, DL);

  SmallVector<std::pair<Register, SDValue>, 8> RegsToPass;
  SmallVector<SDValue, 8> MemOps;
  SDValue SP;
  for (const CCValAssign &VA : ArgLocs) {
    SDValue Arg = OutVals[VA.getValNo()];
    ISD::ArgFlagsTy F = Outs[VA.getValNo()].Flags;
    if (VA.isRegLoc()) {
      RegsToPass.push_back({VA.getLocReg(), convertToLoc(Arg, VA, DL, DAG)});
      continue;
    }
    if (!SP)
      SP = DAG.getCopyFromReg(Chain, DL, Alpha::R30, PtrVT);
    SDValue Addr = DAG.getMemBasePlusOffset(
        SP, TypeSize::getFixed(VA.getLocMemOffset()), DL);
    if (F.isByVal()) {
      // The copy is in the call sequence, so it must not call memcpy.
      MemOps.push_back(DAG.getMemcpy(
          Chain, DL, Addr, Arg, DAG.getConstant(F.getByValSize(), DL, PtrVT),
          F.getNonZeroByValAlign(), Align(8), /*isVolatile=*/false,
          /*AlwaysInline=*/true, /*CI=*/nullptr, std::nullopt,
          MachinePointerInfo(), MachinePointerInfo()));
      continue;
    }
    MemOps.push_back(DAG.getStore(Chain, DL, convertToLoc(Arg, VA, DL, DAG),
                                  Addr, MachinePointerInfo()));
  }
  if (!MemOps.empty())
    Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, MemOps);

  unsigned Opc = AlphaISD::CALL;
  if (auto *G = dyn_cast<GlobalAddressSDNode>(Callee)) {
    Callee = DAG.getTargetGlobalAddress(G->getGlobal(), DL, MVT::i64,
                                        G->getOffset());
  } else if (auto *S = dyn_cast<ExternalSymbolSDNode>(Callee)) {
    Callee = DAG.getTargetExternalSymbol(S->getSymbol(), MVT::i64);
  } else {
    Opc = AlphaISD::CALLR;
    RegsToPass.push_back({Alpha::R27, Callee});
  }

  SDValue InGlue;
  for (auto &[Reg, V] : RegsToPass) {
    Chain = DAG.getCopyToReg(Chain, DL, Reg, V, InGlue);
    InGlue = Chain.getValue(1);
  }

  SmallVector<SDValue, 12> Ops = {Chain};
  if (Opc == AlphaISD::CALL)
    Ops.push_back(Callee);
  for (auto &[Reg, V] : RegsToPass)
    Ops.push_back(DAG.getRegister(Reg, V.getValueType()));
  Ops.push_back(DAG.getRegisterMask(
      Subtarget.getRegisterInfo()->getCallPreservedMask(MF, CLI.CallConv)));
  if (InGlue)
    Ops.push_back(InGlue);

  Chain = DAG.getNode(Opc, DL, DAG.getVTList(MVT::Other, MVT::Glue), Ops);
  InGlue = Chain.getValue(1);
  Chain = DAG.getCALLSEQ_END(Chain, NumBytes, 0, InGlue, DL);
  InGlue = Chain.getValue(1);
  return lowerCallResult(Chain, InGlue, CLI.CallConv, CLI.IsVarArg, CLI.Ins, DL,
                         DAG, InVals);
}

/// Copy the results of a call out of the return registers.
SDValue AlphaTargetLowering::lowerCallResult(
    SDValue Chain, SDValue InGlue, CallingConv::ID CallConv, bool IsVarArg,
    const SmallVectorImpl<ISD::InputArg> &Ins, const SDLoc &DL,
    SelectionDAG &DAG, SmallVectorImpl<SDValue> &InVals) const {
  SmallVector<CCValAssign, 4> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, DAG.getMachineFunction(), RVLocs,
                 *DAG.getContext());
  CCInfo.AnalyzeCallResult(Ins, RetCC_Alpha);
  for (const CCValAssign &VA : RVLocs) {
    SDValue V =
        DAG.getCopyFromReg(Chain, DL, VA.getLocReg(), VA.getLocVT(), InGlue);
    Chain = V.getValue(1);
    InGlue = V.getValue(2);
    InVals.push_back(convertFromLoc(V, VA, DL, DAG));
  }
  return Chain;
}

/// Return true if the result fits the return registers.
bool AlphaTargetLowering::CanLowerReturn(
    CallingConv::ID CallConv, MachineFunction &MF, bool IsVarArg,
    const SmallVectorImpl<ISD::OutputArg> &Outs, LLVMContext &Context,
    const Type *RetTy) const {
  SmallVector<CCValAssign, 4> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, RVLocs, Context);
  return CCInfo.CheckReturn(Outs, RetCC_Alpha);
}

/// Copy the results to the return registers and return with
/// "ret zero, (ra), 1".
SDValue
AlphaTargetLowering::LowerReturn(SDValue Chain, CallingConv::ID CallConv,
                                 bool IsVarArg,
                                 const SmallVectorImpl<ISD::OutputArg> &Outs,
                                 const SmallVectorImpl<SDValue> &OutVals,
                                 const SDLoc &DL, SelectionDAG &DAG) const {
  SmallVector<CCValAssign, 4> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, DAG.getMachineFunction(), RVLocs,
                 *DAG.getContext());
  CCInfo.AnalyzeReturn(Outs, RetCC_Alpha);

  SDValue Glue;
  SmallVector<SDValue, 4> Ops = {Chain};
  for (unsigned I = 0, E = RVLocs.size(); I != E; ++I) {
    const CCValAssign &VA = RVLocs[I];
    Chain = DAG.getCopyToReg(Chain, DL, VA.getLocReg(),
                             convertToLoc(OutVals[I], VA, DL, DAG), Glue);
    Glue = Chain.getValue(1);
    Ops.push_back(DAG.getRegister(VA.getLocReg(), VA.getLocVT()));
  }
  Ops[0] = Chain;
  if (Glue)
    Ops.push_back(Glue);
  return DAG.getNode(AlphaISD::RET, DL, MVT::Other, Ops);
}

/// Returns true if the atomic access \p I of \p Ty needs the longword
/// form: the type is smaller than 32 bits and the CPU has no BWX.
static bool needsLongwordAtomic(const AlphaSubtarget &STI,
                                const Instruction *I, Type *Ty) {
  return !STI.hasBWX() &&
         I->getDataLayout().getTypeStoreSizeInBits(Ty) < 32;
}

TargetLowering::AtomicExpansionKind
AlphaTargetLowering::shouldExpandAtomicLoadInIR(const LoadInst *LI) const {
  return needsLongwordAtomic(Subtarget, LI, LI->getType())
             ? AtomicExpansionKind::CustomExpand
             : AtomicExpansionKind::None;
}

void AlphaTargetLowering::emitExpandAtomicLoad(LoadInst *LI) const {
  IRBuilder<> B(LI);
  const DataLayout &DL = LI->getDataLayout();
  Type *IntPtrTy = DL.getIntPtrType(LI->getPointerOperandType());
  Value *Ptr = LI->getPointerOperand();
  Value *Aligned = B.CreateIntrinsic(
      Intrinsic::ptrmask, {Ptr->getType(), IntPtrTy},
      {Ptr, ConstantInt::getSigned(IntPtrTy, -4)}, nullptr, "aligned");
  Value *Shift = B.CreateShl(
      B.CreateAnd(B.CreatePtrToInt(Ptr, IntPtrTy), 3), 3, "shift");
  LoadInst *Word = B.CreateAlignedLoad(B.getInt32Ty(), Aligned, Align(4),
                                       LI->isVolatile(), "word");
  Word->setAtomic(LI->getOrdering(), LI->getSyncScopeID());
  Value *Part = B.CreateLShr(Word, B.CreateZExtOrTrunc(Shift, B.getInt32Ty()));
  Value *Result = B.CreateTrunc(Part, B.getIntNTy(DL.getTypeStoreSizeInBits(
                                          LI->getType())));
  Result = B.CreateBitOrPointerCast(Result, LI->getType());
  LI->replaceAllUsesWith(Result);
  LI->eraseFromParent();
}

TargetLowering::AtomicExpansionKind
AlphaTargetLowering::shouldExpandAtomicStoreInIR(const StoreInst *SI) const {
  return needsLongwordAtomic(Subtarget, SI,
                             SI->getValueOperand()->getType())
             ? AtomicExpansionKind::Expand
             : AtomicExpansionKind::None;
}

TargetLowering::ConstraintType
AlphaTargetLowering::getConstraintType(StringRef Constraint) const {
  if (Constraint.size() == 1 && (Constraint[0] == 'r' || Constraint[0] == 'f'))
    return C_RegisterClass;
  return TargetLowering::getConstraintType(Constraint);
}

std::pair<unsigned, const TargetRegisterClass *>
AlphaTargetLowering::getRegForInlineAsmConstraint(const TargetRegisterInfo *TRI,
                                                  StringRef Constraint,
                                                  MVT VT) const {
  if (Constraint.size() == 1) {
    if (Constraint[0] == 'r')
      return {0U, &Alpha::GPRCRegClass};
    if (Constraint[0] == 'f')
      return {0U, &Alpha::F8RCRegClass};
  }
  // The GCC register names: {$N} for an integer register and {$fN} for a
  // floating-point register. Clang gives the software names (v0, sp) as
  // these names.
  if (Constraint.consume_front("{$") && Constraint.consume_back("}")) {
    bool IsFP = Constraint.consume_front("f");
    unsigned N;
    const TargetRegisterClass *RC =
        IsFP ? &Alpha::F8RCRegClass : &Alpha::GPRCRegClass;
    if (!Constraint.getAsInteger(10, N))
      for (MCPhysReg Reg : *RC)
        if (TRI->getEncodingValue(Reg) == N)
          return {Reg, RC};
  }
  return TargetLowering::getRegForInlineAsmConstraint(TRI, Constraint, VT);
}
