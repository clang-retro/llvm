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
#include "AlphaSubtarget.h"
#include "llvm/CodeGen/CallingConvLower.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/IR/DiagnosticInfo.h"
#include "llvm/IR/Function.h"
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

  MVT PtrVT = MVT::getIntegerVT(TM.getPointerSizeInBits(0));
  setOperationAction({ISD::GlobalAddress, ISD::ExternalSymbol,
                      ISD::ConstantPool, ISD::JumpTable, ISD::BlockAddress},
                     PtrVT, Custom);
  setOperationAction(ISD::BR_JT, MVT::Other, Expand);
  setOperationAction(
      {ISD::DYNAMIC_STACKALLOC, ISD::STACKSAVE, ISD::STACKRESTORE},
      {MVT::i32, MVT::i64}, Expand);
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
  setOperationAction({ISD::FREM, ISD::FMA, ISD::FSQRT}, {MVT::f32, MVT::f64},
                     Expand);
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
  default:
    llvm_unreachable("unexpected operation");
  }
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

  if (IsVarArg)
    DAG.getContext()->diagnose(DiagnosticInfoUnsupported(
        MF.getFunction(),
        "Alpha functions with variable arguments are not "
        "supported yet",
        DL.getDebugLoc()));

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
