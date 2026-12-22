//===-- SuperHISelLoweringSHmedia.cpp - SHmedia DAG lowering --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file lowers LLVM code to the SelectionDAG of the SH-5 in SHmedia mode
// (GCC -m5-32media). It uses the GCC sh64 32-bit ABI:
//
//  - The general registers are 64 bits. A pointer is 32 bits. An i32 value
//    is sign-extended to 64 bits in its register; an i64 value uses the
//    full register.
//  - Each argument takes one 8-byte slot: the first eight slots are r2-r9,
//    the other slots are on the stack. A value of 4 bytes or less is in the
//    high-address half of a stack slot on a big-endian CPU.
//  - A named float or double goes in the next free fr0-fr11 (a double in
//    a pair) and its slot stays unused. When these registers are full, it
//    uses its slot: a float in the low 32 bits of the general register, a
//    double in the full register.
//  - The result is in r2, fr0 or dr0. The return address is in r18.
//  - The callee saves r10-r14 (GCC keeps only their low 32 bits),
//    r28-r35, r44-r59, fr12-fr15 and fr36-fr63. The stack pointer r15 is
//    aligned to 8 bytes.
//
// The slot rules are the same as in SHcompact mode, so the arguments use
// SuperHTargetLowering::analyzeSH5Arguments.
//
//===----------------------------------------------------------------------===//

#include "SuperHISelLowering.h"
#include "SuperHSubtarget.h"
#include "llvm/CodeGen/CallingConvLower.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/IR/DiagnosticInfo.h"
#include "llvm/IR/Function.h"

using namespace llvm;

#define DEBUG_TYPE "superh-lower"

/// Set the legal types and the operation actions of SHmedia mode. The
/// instructions are in SuperHPatternsSHmedia.td; SuperHISelDAGToDAG.cpp
/// selects the constants, the addresses and the frame indexes.
void SuperHTargetLowering::initSHmedia() {
  addRegisterClass(MVT::i32, &SH::SMGPRRegClass);
  addRegisterClass(MVT::i64, &SH::SMGPRRegClass);
  const bool HasFPU = Subtarget.hasFPRegs();
  if (HasFPU) {
    addRegisterClass(MVT::f32, &SH::SMFPRRegClass);
    addRegisterClass(MVT::f64, &SH::SMDPRRegClass);
  }
  computeRegisterProperties(Subtarget.getRegisterInfo());
  if (HasFPU)
    initSHmediaFP();

  setStackPointerRegisterToSaveRestore(SH::R15);
  setBooleanContents(ZeroOrOneBooleanContent);
  setSchedulingPreference(Sched::RegPressure);

  // Loads of i1 are loads of i8.
  for (MVT VT : MVT::integer_valuetypes())
    for (auto Ext : {ISD::EXTLOAD, ISD::ZEXTLOAD, ISD::SEXTLOAD})
      setLoadExtAction(Ext, VT, MVT::i1, Promote);

  // The addresses: movi and shori (SuperHDAGToDAGISel::selectSMSymbol).
  // Thread-local variables use emulated TLS.
  for (unsigned Op : {ISD::GlobalAddress, ISD::ExternalSymbol,
                      ISD::BlockAddress, ISD::ConstantPool})
    setOperationAction(Op, MVT::i32, Legal);
  setOperationAction(ISD::GlobalTLSAddress, MVT::i32, Custom);

  for (MVT VT : {MVT::i32, MVT::i64}) {
    // Branches compare two registers, or a register and a 6-bit
    // immediate. Compares (cmpeq, cmpgt, cmpgtu) give 0 or 1, and cmvne
    // makes a select.
    setOperationAction(ISD::BR_CC, VT, Legal);
    setOperationAction(ISD::SETCC, VT, Legal);
    setOperationAction(ISD::SELECT, VT, Legal);
    setOperationAction(ISD::SELECT_CC, VT, Expand);

    // No divide instruction: the divisions and remainders call the
    // library. GCC divides with the FPU; that is for a later change.
    for (unsigned Op :
         {ISD::SDIV, ISD::UDIV, ISD::SREM, ISD::UREM, ISD::SDIVREM,
          ISD::UDIVREM, ISD::SMUL_LOHI, ISD::UMUL_LOHI, ISD::ROTL, ISD::ROTR,
          ISD::CTPOP, ISD::CTLZ, ISD::CTTZ, ISD::SHL_PARTS, ISD::SRL_PARTS,
          ISD::SRA_PARTS})
      setOperationAction(Op, VT, Expand);
  }
  // A branch on a boolean is "bne c,r63". It is Legal, so that a branch
  // on a floating-point compare is not made into an FP BR_CC.
  setOperationAction(ISD::BRCOND, MVT::Other, Legal);
  setOperationAction(ISD::BR_JT, MVT::Other, Expand);
  setOperationAction(ISD::MULHS, MVT::i64, Expand);
  setOperationAction(ISD::MULHU, MVT::i64, Expand);

  // The stack.
  setOperationAction(ISD::DYNAMIC_STACKALLOC, MVT::i32, Expand);
  setOperationAction(ISD::STACKSAVE, MVT::Other, Expand);
  setOperationAction(ISD::STACKRESTORE, MVT::Other, Expand);
  setOperationAction(ISD::VAARG, MVT::Other, Expand);
  setOperationAction(ISD::VACOPY, MVT::Other, Expand);
  setOperationAction(ISD::VAEND, MVT::Other, Expand);

  // The atomic operations call the library.
  setMaxAtomicSizeInBitsSupported(0);

  // SHmedia instructions are 4 bytes. GCC aligns functions to 32 bytes;
  // 8 bytes keeps the code small.
  setMinFunctionAlignment(Align(4));
  setPrefFunctionAlignment(Align(8));
  setPrefLoopAlignment(Align(8));
  // A jump table needs the SHmedia mode bit in its entries. That comes in a
  // later change.
  setMinimumJumpTableEntries(UINT_MAX);

  MaxStoresPerMemset = 16;
  MaxStoresPerMemsetOptSize = 4;
  MaxStoresPerMemcpy = 8;
  MaxStoresPerMemcpyOptSize = 4;
  MaxStoresPerMemmove = 8;
  MaxStoresPerMemmoveOptSize = 4;
}

/// Set the operation actions of the SHmedia FPU. The FPU has separate
/// single and double instructions, so no FPSCR mode is necessary. The
/// conversions to and from integers go through the FPU registers (fmov.ls,
/// float.ls, ftrc.sl, fmov.sl), and the compares (fcmpeq, fcmpgt, fcmpge,
/// fcmpun) put 0 or 1 in a general register.
void SuperHTargetLowering::initSHmediaFP() {
  for (MVT VT : {MVT::f32, MVT::f64}) {
    // movi, shori and fmov.ls or fmov.qd (SuperHDAGToDAGISel).
    setOperationAction(ISD::ConstantFP, VT, Legal);
    // A branch on a compare becomes a compare and a branch on its result.
    setOperationAction(ISD::BR_CC, VT, Expand);
    setOperationAction(ISD::SELECT_CC, VT, Expand);
    // The FPU has no unordered-or-equal and ordered-not-equal compares.
    setCondCodeAction({ISD::SETONE, ISD::SETUEQ}, VT, Expand);
    // The C library does these (fmod, fma, sin, ...).
    for (unsigned Op :
         {ISD::FREM, ISD::FMA, ISD::FSIN, ISD::FCOS, ISD::FPOW, ISD::FEXP,
          ISD::FEXP2, ISD::FEXP10, ISD::FLOG, ISD::FLOG2, ISD::FLOG10,
          ISD::FCEIL, ISD::FFLOOR, ISD::FTRUNC, ISD::FRINT, ISD::FNEARBYINT,
          ISD::FROUND, ISD::FROUNDEVEN})
      setOperationAction(Op, VT, LibCall);
    // These become other operations or library calls.
    for (unsigned Op :
         {ISD::FCOPYSIGN, ISD::FSINCOS, ISD::FPOWI, ISD::FMINNUM, ISD::FMAXNUM,
          ISD::FMINIMUM, ISD::FMAXIMUM, ISD::FP16_TO_FP, ISD::FP_TO_FP16,
          ISD::LROUND, ISD::LLROUND, ISD::LRINT, ISD::LLRINT})
      setOperationAction(Op, VT, Expand);
  }
  // A select of a floating-point value is a select (cmvne) of its bits.
  setOperationAction(ISD::SELECT, MVT::f32, Promote);
  AddPromotedToType(ISD::SELECT, MVT::f32, MVT::i32);
  setOperationAction(ISD::SELECT, MVT::f64, Promote);
  AddPromotedToType(ISD::SELECT, MVT::f64, MVT::i64);

  // An unsigned i32 is a signed i64 (ftrc.sq, ftrc.dq, float.qs, float.qd).
  for (unsigned Op : {ISD::FP_TO_UINT, ISD::UINT_TO_FP})
    setOperationAction(Op, MVT::i32, Promote);
  for (unsigned Op : {ISD::FP_TO_UINT, ISD::UINT_TO_FP})
    setOperationAction(Op, MVT::i64, Expand);

  setLoadExtAction(ISD::EXTLOAD, MVT::f64, MVT::f32, Expand);
  setTruncStoreAction(MVT::f64, MVT::f32, Expand);
}

/// Assign the arguments with the SH-5 slot rules. Report an error for an
/// argument that SHmedia code generation does not support yet: a structure
/// of more than 8 bytes or an array.
///
/// \param VTs, Flags, OrigIdx  The parts of the arguments.
void SuperHTargetLowering::analyzeSHmediaArguments(
    CCState &State, ArrayRef<MVT> VTs, ArrayRef<ISD::ArgFlagsTy> Flags,
    ArrayRef<unsigned> OrigIdx, const SDLoc &DL, SelectionDAG &DAG) const {
  for (unsigned I = 0, E = VTs.size(); I != E; ++I) {
    const bool MultiPart = I + 1 != E && OrigIdx[I + 1] == OrigIdx[I];
    if (Flags[I].isByVal() || MultiPart) {
      DAG.getContext()->diagnose(DiagnosticInfoUnsupported(
          DAG.getMachineFunction().getFunction(),
          "SHmedia arguments of structure (more than 8 bytes) or array "
          "type are not supported yet",
          DL.getDebugLoc()));
      break;
    }
  }
  SH5Plan Plan;
  analyzeSH5Arguments(State, VTs, Flags, OrigIdx, {}, Plan);
}

/// Copy the arguments of an SHmedia function out of the registers and the
/// stack. A register argument is a copy from its register: a 64-bit
/// general register (i32 or i64), or an FPU register. A stack argument is
/// a load from its slot.
SDValue SuperHTargetLowering::lowerSHmediaFormalArguments(
    SDValue Chain, bool IsVarArg, const SmallVectorImpl<ISD::InputArg> &Ins,
    const SDLoc &DL, SelectionDAG &DAG,
    SmallVectorImpl<SDValue> &InVals) const {
  MachineFunction &MF = DAG.getMachineFunction();
  MachineFrameInfo &MFI = MF.getFrameInfo();
  MachineRegisterInfo &RegInfo = MF.getRegInfo();
  if (IsVarArg)
    DAG.getContext()->diagnose(DiagnosticInfoUnsupported(
        MF.getFunction(),
        "SHmedia functions with variable arguments are not supported yet",
        DL.getDebugLoc()));

  SmallVector<MVT, 16> VTs;
  SmallVector<ISD::ArgFlagsTy, 16> Flags;
  SmallVector<unsigned, 16> OrigIdx;
  for (const ISD::InputArg &In : Ins) {
    VTs.push_back(In.VT);
    Flags.push_back(In.Flags);
    OrigIdx.push_back(In.OrigArgIndex);
  }
  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(MF.getFunction().getCallingConv(), IsVarArg, MF, ArgLocs,
                 *DAG.getContext());
  analyzeSHmediaArguments(CCInfo, VTs, Flags, OrigIdx, DL, DAG);

  for (const CCValAssign &VA : ArgLocs) {
    // An unsupported argument (see analyzeSHmediaArguments) is undefined.
    if (VA.getLocInfo() == CCValAssign::Indirect) {
      InVals.push_back(DAG.getUNDEF(VA.getValVT()));
      continue;
    }
    SDValue V;
    if (VA.isRegLoc()) {
      Register VReg =
          RegInfo.createVirtualRegister(getRegClassFor(VA.getLocVT()));
      RegInfo.addLiveIn(VA.getLocReg(), VReg);
      V = DAG.getCopyFromReg(Chain, DL, VReg, VA.getLocVT());
    } else {
      unsigned Size = VA.getLocVT().getStoreSize();
      int FI = MFI.CreateFixedObject(Size, VA.getLocMemOffset(), true);
      V = DAG.getLoad(VA.getLocVT(), DL, Chain, DAG.getFrameIndex(FI, MVT::i32),
                      MachinePointerInfo::getFixedStack(MF, FI));
    }
    InVals.push_back(convertFromLoc(V, VA, DL, DAG));
  }
  return Chain;
}

/// Make an SHmedia call. The arguments go in r2-r9 and in the stack slots
/// above the stack pointer. SM_CALL loads the callee into tr0 (pt or
/// ptabs) and calls it with blink, which puts the return address in r18.
/// The unnamed arguments of a variable-argument call use the slots as the
/// named ones do.
SDValue
SuperHTargetLowering::lowerSHmediaCall(CallLoweringInfo &CLI,
                                       SmallVectorImpl<SDValue> &InVals) const {
  SelectionDAG &DAG = CLI.DAG;
  SDLoc &DL = CLI.DL;
  SmallVectorImpl<ISD::OutputArg> &Outs = CLI.Outs;
  SmallVectorImpl<SDValue> &OutVals = CLI.OutVals;
  SmallVectorImpl<ISD::InputArg> &Ins = CLI.Ins;
  SDValue Chain = CLI.Chain;
  SDValue Callee = CLI.Callee;
  MachineFunction &MF = DAG.getMachineFunction();
  CLI.IsTailCall = false;

  SmallVector<MVT, 16> VTs;
  SmallVector<ISD::ArgFlagsTy, 16> Flags;
  SmallVector<unsigned, 16> OrigIdx;
  for (const ISD::OutputArg &Out : Outs) {
    VTs.push_back(Out.VT);
    Flags.push_back(Out.Flags);
    OrigIdx.push_back(Out.OrigArgIndex);
  }
  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CLI.CallConv, CLI.IsVarArg, MF, ArgLocs, *DAG.getContext());
  analyzeSHmediaArguments(CCInfo, VTs, Flags, OrigIdx, DL, DAG);
  unsigned NumBytes = alignTo(CCInfo.getStackSize(), 8);

  Chain = DAG.getCALLSEQ_START(Chain, NumBytes, 0, DL);

  SmallVector<std::pair<Register, SDValue>, 8> RegsToPass;
  SmallVector<SDValue, 8> MemOps;
  SDValue SP;
  for (const CCValAssign &VA : ArgLocs) {
    if (VA.getLocInfo() == CCValAssign::Indirect)
      continue;
    SDValue Arg = convertToLoc(OutVals[VA.getValNo()], VA, DL, DAG);
    if (VA.isRegLoc()) {
      RegsToPass.push_back({VA.getLocReg(), Arg});
      continue;
    }
    if (!SP)
      SP = DAG.getCopyFromReg(Chain, DL, SH::R15, MVT::i32);
    SDValue Addr = DAG.getNode(ISD::ADD, DL, MVT::i32, SP,
                               DAG.getIntPtrConstant(VA.getLocMemOffset(), DL));
    MemOps.push_back(
        DAG.getStore(Chain, DL, Arg, Addr,
                     MachinePointerInfo::getStack(MF, VA.getLocMemOffset())));
  }
  if (!MemOps.empty())
    Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, MemOps);

  SDValue Glue;
  for (auto &[Reg, Val] : RegsToPass) {
    Chain = DAG.getCopyToReg(Chain, DL, Reg, Val, Glue);
    Glue = Chain.getValue(1);
  }

  // A direct call takes the symbol (pt); an indirect call takes the
  // register (ptabs).
  if (auto *G = dyn_cast<GlobalAddressSDNode>(Callee))
    Callee = DAG.getTargetGlobalAddress(G->getGlobal(), DL, MVT::i32,
                                        G->getOffset());
  else if (auto *S = dyn_cast<ExternalSymbolSDNode>(Callee))
    Callee = DAG.getTargetExternalSymbol(S->getSymbol(), MVT::i32);

  SmallVector<SDValue, 12> Ops = {Chain, Callee};
  for (auto &[Reg, Val] : RegsToPass)
    Ops.push_back(DAG.getRegister(Reg, Val.getValueType()));
  const TargetRegisterInfo *TRI = Subtarget.getRegisterInfo();
  Ops.push_back(
      DAG.getRegisterMask(TRI->getCallPreservedMask(MF, CLI.CallConv)));
  if (Glue)
    Ops.push_back(Glue);

  SDVTList NodeTys = DAG.getVTList(MVT::Other, MVT::Glue);
  Chain = DAG.getNode(SHISD::SM_CALL, DL, NodeTys, Ops);
  Glue = Chain.getValue(1);
  Chain = DAG.getCALLSEQ_END(Chain, NumBytes, 0, Glue, DL);
  Glue = Chain.getValue(1);

  // The result is in r2, fr0 or dr0.
  SmallVector<CCValAssign, 4> RVLocs;
  CCState RVInfo(CLI.CallConv, CLI.IsVarArg, MF, RVLocs, *DAG.getContext());
  RVInfo.AnalyzeCallResult(Ins, getRetCC());
  for (const CCValAssign &VA : RVLocs) {
    SDValue V =
        DAG.getCopyFromReg(Chain, DL, VA.getLocReg(), VA.getLocVT(), Glue);
    Chain = V.getValue(1);
    Glue = V.getValue(2);
    InVals.push_back(convertFromLoc(V, VA, DL, DAG));
  }
  return Chain;
}

/// Return from an SHmedia function: copy the result to r2, fr0 or dr0, then
/// SM_RET
/// (ptabs r18 and blink). The epilogue restores r18 before the return.
SDValue SuperHTargetLowering::lowerSHmediaReturn(
    SDValue Chain, const SmallVectorImpl<ISD::OutputArg> &Outs,
    const SmallVectorImpl<SDValue> &OutVals, const SDLoc &DL,
    SelectionDAG &DAG) const {
  MachineFunction &MF = DAG.getMachineFunction();
  SmallVector<CCValAssign, 4> RVLocs;
  CCState CCInfo(MF.getFunction().getCallingConv(), false, MF, RVLocs,
                 *DAG.getContext());
  CCInfo.AnalyzeReturn(Outs, getRetCC());

  SDValue Glue;
  SmallVector<SDValue, 4> Ops = {Chain};
  for (unsigned I = 0, E = RVLocs.size(); I != E; ++I) {
    const CCValAssign &VA = RVLocs[I];
    SDValue V = convertToLoc(OutVals[I], VA, DL, DAG);
    Chain = DAG.getCopyToReg(Chain, DL, VA.getLocReg(), V, Glue);
    Glue = Chain.getValue(1);
    Ops.push_back(DAG.getRegister(VA.getLocReg(), VA.getLocVT()));
  }
  Ops[0] = Chain;
  if (Glue)
    Ops.push_back(Glue);
  return DAG.getNode(SHISD::SM_RET, DL, MVT::Other, Ops);
}
