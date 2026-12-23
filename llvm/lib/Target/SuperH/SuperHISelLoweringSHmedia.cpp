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
#include "SuperHMachineFunctionInfo.h"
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
                      ISD::BlockAddress, ISD::ConstantPool, ISD::JumpTable})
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

    // No divide instruction: a 64-bit division calls the library
    // (__divdi3, __udivdi3, __moddi3, __umoddi3).
    for (unsigned Op :
         {ISD::SDIV, ISD::UDIV, ISD::SREM, ISD::UREM, ISD::SDIVREM,
          ISD::UDIVREM, ISD::SMUL_LOHI, ISD::UMUL_LOHI, ISD::ROTL, ISD::ROTR,
          ISD::CTPOP, ISD::CTLZ, ISD::CTTZ, ISD::SHL_PARTS, ISD::SRL_PARTS,
          ISD::SRA_PARTS})
      setOperationAction(Op, VT, Expand);
  }
  // A 32-bit division uses the FPU (lowerSMDIV), as GCC does. With no FPU,
  // it calls the GCC special routine __sdivsi3_1 or __udivsi3
  // (lowerSMDIVCall). A remainder is a division, a multiply and a subtract
  // (lowerREM).
  setOperationAction(ISD::SDIV, MVT::i32, Custom);
  setOperationAction(ISD::UDIV, MVT::i32, Custom);
  setOperationAction(ISD::SREM, MVT::i32, Custom);
  setOperationAction(ISD::UREM, MVT::i32, Custom);
  // A branch on a boolean is "bne c,r63". It is Legal, so that a branch
  // on a floating-point compare is not made into an FP BR_CC.
  setOperationAction(ISD::BRCOND, MVT::Other, Legal);
  // A switch table: the entries are the addresses of the blocks (the
  // assembler sets bit 0 of a local SHmedia label). BR_JT is a load and an
  // indirect branch (ptabs and blink).
  setOperationAction(ISD::BR_JT, MVT::Other, Expand);
  setOperationAction(ISD::MULHS, MVT::i64, Expand);
  setOperationAction(ISD::MULHU, MVT::i64, Expand);

  // The stack.
  setOperationAction(ISD::DYNAMIC_STACKALLOC, MVT::i32, Expand);
  setOperationAction(ISD::STACKSAVE, MVT::Other, Expand);
  setOperationAction(ISD::STACKRESTORE, MVT::Other, Expand);
  setOperationAction(ISD::VASTART, MVT::Other, Custom);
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
  setMinimumJumpTableEntries(5);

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
  // fmac.s does a multiply and an add with two roundings.
  setOperationAction(ISD::FMULADD, MVT::f32, Legal);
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

/// Assign the arguments with the SH-5 slot rules. A structure of more than
/// 8 bytes (byval) is a memory image (see analyzeSH5Arguments): its 8-byte
/// words go in the argument registers, then in the stack slots. Report an
/// error for a value in more than one part (no C type makes one).
///
/// \param Plan  Gets the images and the save area of the function.
///
/// \param VTs, Flags, OrigIdx  The parts of the arguments.
void SuperHTargetLowering::analyzeSHmediaArguments(
    CCState &State, ArrayRef<MVT> VTs, ArrayRef<ISD::ArgFlagsTy> Flags,
    ArrayRef<unsigned> OrigIdx, ArrayRef<bool> Named, const SDLoc &DL,
    SelectionDAG &DAG, SH5Plan &Plan) const {
  for (unsigned I = 0, E = VTs.size(); I + 1 < E; ++I) {
    if (OrigIdx[I + 1] == OrigIdx[I]) {
      DAG.getContext()->diagnose(DiagnosticInfoUnsupported(
          DAG.getMachineFunction().getFunction(),
          "SHmedia arguments in more than one part are not supported",
          DL.getDebugLoc()));
      break;
    }
  }
  analyzeSH5Arguments(State, VTs, Flags, OrigIdx, Named, Plan);
}

/// Return the argument register of slot Idx (r2 to r9).
static MCRegister getSMSlotReg(unsigned Idx) {
  static const MCPhysReg SlotRegs[] = {SH::R2, SH::R3, SH::R4, SH::R5,
                                       SH::R6, SH::R7, SH::R8, SH::R9};
  return SlotRegs[Idx];
}

/// Return the slot of the argument register Reg.
static unsigned getSMSlot(MCRegister Reg) {
  for (unsigned I = 0; I != 8; ++I)
    if (getSMSlotReg(I) == Reg)
      return I;
  llvm_unreachable("not an SHmedia argument register");
}

/// Copy the arguments of an SHmedia function out of the registers and the
/// stack. A register argument is a copy from its register: a 64-bit
/// general register (i32 or i64), or an FPU register. A stack argument is
/// a load from its slot.
///
/// The save area is just below the incoming stack pointer (as GCC does
/// it). The function stores in it the register words of each structure
/// image, and the unnamed argument registers of a variable-argument
/// function. The words of a structure that is partly on the stack, and the
/// unnamed registers, are at the top of the area, so that they continue
/// into the stack slots. va_list is a pointer to the next 8-byte slot.
SDValue SuperHTargetLowering::lowerSHmediaFormalArguments(
    SDValue Chain, bool IsVarArg, const SmallVectorImpl<ISD::InputArg> &Ins,
    const SDLoc &DL, SelectionDAG &DAG,
    SmallVectorImpl<SDValue> &InVals) const {
  MachineFunction &MF = DAG.getMachineFunction();
  MachineFrameInfo &MFI = MF.getFrameInfo();
  MachineRegisterInfo &RegInfo = MF.getRegInfo();
  auto *FuncInfo = MF.getInfo<SuperHFunctionInfo>();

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
  SH5Plan Plan;
  analyzeSHmediaArguments(CCInfo, VTs, Flags, OrigIdx, {}, DL, DAG, Plan);

  // The area is aliased: the code reads the structures through IR values
  // (byval pointers), so the scheduler must keep these reads after the
  // stores.
  int AreaFI = 0;
  if (Plan.AreaSize)
    AreaFI = MFI.CreateFixedObject(Plan.AreaSize, -(int64_t)Plan.AreaSize,
                                   /*IsImmutable=*/false, /*isAliased=*/true);
  SmallVector<SDValue, 8> Stores;
  // Store the argument registers from slot First, Num registers, at Off in
  // the save area.
  auto SaveRegs = [&](unsigned First, unsigned Num, unsigned Off) {
    for (unsigned K = 0; K != Num; ++K) {
      Register VReg = RegInfo.createVirtualRegister(&SH::SMGPRRegClass);
      RegInfo.addLiveIn(getSMSlotReg(First + K), VReg);
      SDValue V = DAG.getCopyFromReg(Chain, DL, VReg, MVT::i64);
      SDValue Addr =
          DAG.getMemBasePlusOffset(DAG.getFrameIndex(AreaFI, MVT::i32),
                                   TypeSize::getFixed(Off + K * 8), DL);
      Stores.push_back(DAG.getStore(
          Chain, DL, V, Addr,
          MachinePointerInfo::getFixedStack(MF, AreaFI, Off + K * 8)));
    }
  };

  for (const CCValAssign &VA : ArgLocs) {
    if (VA.getLocInfo() == CCValAssign::Indirect) {
      // A structure: its register words go in the save area. The words on
      // the stack continue them.
      const SH5Image &Im = Plan.getImage(VA.getValNo());
      SDValue Addr;
      if (Im.NumRegs) {
        unsigned First =
            VA.isRegLoc() ? getSMSlot(VA.getLocReg()) : 8 - Im.NumRegs;
        SaveRegs(First, Im.NumRegs, Im.AreaOff);
        Addr = DAG.getMemBasePlusOffset(DAG.getFrameIndex(AreaFI, MVT::i32),
                                        TypeSize::getFixed(Im.AreaOff), DL);
      } else {
        int FI = MFI.CreateFixedObject(alignTo(Im.Size, 8),
                                       VA.getLocMemOffset(), false);
        Addr = DAG.getFrameIndex(FI, MVT::i32);
      }
      loadSH5Image(Chain, DL, DAG, Im, Ins, Addr, InVals);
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

  // va_list starts at the unnamed registers in the save area, or at the
  // first unnamed stack slot.
  if (IsVarArg) {
    int FI;
    if (Plan.NumUnnamedRegs) {
      SaveRegs(8 - Plan.NumUnnamedRegs, Plan.NumUnnamedRegs,
               Plan.UnnamedAreaOff);
      FI = MFI.CreateFixedObject(Plan.NumUnnamedRegs * 8,
                                 (int64_t)Plan.UnnamedAreaOff - Plan.AreaSize,
                                 false, /*isAliased=*/true);
    } else {
      FI = MFI.CreateFixedObject(8, CCInfo.getStackSize(), true);
    }
    FuncInfo->setVarArgsSaveIndex(FI);
  }
  if (!Stores.empty())
    Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Stores);
  return Chain;
}

/// Make an SHmedia call. The arguments go in r2-r9 and in the stack slots
/// above the stack pointer. SM_CALL loads the callee into tr0 (pt or
/// ptabs) and calls it with blink, which puts the return address in r18.
/// The unnamed arguments of a variable-argument call use the slots as the
/// named ones do (an unnamed double goes in a general register). A
/// structure of more than 8 bytes is copied to a temporary 8-byte aligned
/// object, which gives its register words (ld.q); the rest of it is copied
/// to its stack slots.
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
  SmallVector<bool, 16> Named;
  for (const ISD::OutputArg &Out : Outs) {
    VTs.push_back(Out.VT);
    Flags.push_back(Out.Flags);
    OrigIdx.push_back(Out.OrigArgIndex);
    Named.push_back(!Out.Flags.isVarArg());
  }
  SmallVector<CCValAssign, 16> ArgLocs;
  CCState CCInfo(CLI.CallConv, CLI.IsVarArg, MF, ArgLocs, *DAG.getContext());
  SH5Plan Plan;
  analyzeSHmediaArguments(CCInfo, VTs, Flags, OrigIdx, Named, DL, DAG, Plan);
  unsigned NumBytes = alignTo(CCInfo.getStackSize(), 8);

  // Copy Size bytes from Src to Dst. The copy is in the call sequence, so
  // it must not call memcpy.
  auto CopyBytes = [&](SDValue Chain, SDValue Dst, SDValue Src, unsigned Size,
                       Align SrcAlign) {
    return DAG.getMemcpy(Chain, DL, Dst, Src,
                         DAG.getConstant(Size, DL, MVT::i32), Align(8),
                         SrcAlign, /*isVol=*/false,
                         /*AlwaysInline=*/true, /*CI=*/nullptr, std::nullopt,
                         MachinePointerInfo(), MachinePointerInfo());
  };

  // The register words of the structures, from temporary objects.
  SmallVector<std::pair<Register, SDValue>, 8> RegsToPass;
  SmallVector<SDValue, 4> Copies;
  for (const CCValAssign &VA : ArgLocs) {
    if (VA.getLocInfo() != CCValAssign::Indirect)
      continue;
    const SH5Image &Im = Plan.getImage(VA.getValNo());
    if (!Im.NumRegs)
      continue;
    MachineFrameInfo &MFI = MF.getFrameInfo();
    int TmpFI = MFI.CreateStackObject(Im.NumRegs * 8, Align(8), false);
    SDValue Tmp = DAG.getFrameIndex(TmpFI, MVT::i32);
    SDValue Copy = CopyBytes(Chain, Tmp, OutVals[VA.getValNo()],
                             std::min(Im.Size, Im.NumRegs * 8),
                             Outs[VA.getValNo()].Flags.getNonZeroByValAlign());
    unsigned First = VA.isRegLoc() ? getSMSlot(VA.getLocReg()) : 8 - Im.NumRegs;
    for (unsigned K = 0; K != Im.NumRegs; ++K) {
      SDValue Word = DAG.getLoad(
          MVT::i64, DL, Copy,
          DAG.getMemBasePlusOffset(Tmp, TypeSize::getFixed(K * 8), DL),
          MachinePointerInfo::getFixedStack(MF, TmpFI, K * 8));
      Copies.push_back(Word.getValue(1));
      RegsToPass.push_back({getSMSlotReg(First + K), Word});
    }
  }
  if (!Copies.empty())
    Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Copies);

  Chain = DAG.getCALLSEQ_START(Chain, NumBytes, 0, DL);

  SmallVector<SDValue, 8> MemOps;
  SDValue SP;
  auto StackAddr = [&](int64_t Off) {
    if (!SP)
      SP = DAG.getCopyFromReg(Chain, DL, SH::R15, MVT::i32);
    return DAG.getNode(ISD::ADD, DL, MVT::i32, SP,
                       DAG.getIntPtrConstant(Off, DL));
  };
  for (const CCValAssign &VA : ArgLocs) {
    if (VA.getLocInfo() == CCValAssign::Indirect) {
      // The words of a structure after its register words.
      const SH5Image &Im = Plan.getImage(VA.getValNo());
      if (VA.isRegLoc())
        continue;
      SDValue Src = DAG.getMemBasePlusOffset(
          OutVals[VA.getValNo()], TypeSize::getFixed(Im.NumRegs * 8), DL);
      MemOps.push_back(CopyBytes(
          Chain, StackAddr(VA.getLocMemOffset()), Src, Im.Size - Im.NumRegs * 8,
          commonAlignment(Outs[VA.getValNo()].Flags.getNonZeroByValAlign(),
                          Im.NumRegs * 8)));
      continue;
    }
    SDValue Arg = convertToLoc(OutVals[VA.getValNo()], VA, DL, DAG);
    if (VA.isRegLoc()) {
      RegsToPass.push_back({VA.getLocReg(), Arg});
      continue;
    }
    MemOps.push_back(
        DAG.getStore(Chain, DL, Arg, StackAddr(VA.getLocMemOffset()),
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

/// A 32-bit division with the FPU: the two operands become doubles (exact),
/// fdiv.d divides them, and ftrc rounds the quotient toward zero. The result
/// is exact: for a = q * b + r with 0 < r < b < 2^32, the gap between a / b
/// and q + 1 is at least 1 / b, more than half a unit of the last place of
/// a double near q. An unsigned operand goes through a 64-bit integer, so
/// that it stays positive.
SDValue SuperHTargetLowering::lowerSMDIV(SDValue Op, SelectionDAG &DAG) const {
  if (!Subtarget.hasFPRegs())
    return lowerSMDIVCall(Op, DAG);
  SDLoc DL(Op);
  bool Signed = Op.getOpcode() == ISD::SDIV;
  auto ToDouble = [&](SDValue V) {
    if (!Signed)
      V = DAG.getNode(ISD::ZERO_EXTEND, DL, MVT::i64, V);
    return DAG.getNode(ISD::SINT_TO_FP, DL, MVT::f64, V);
  };
  SDValue Q = DAG.getNode(ISD::FDIV, DL, MVT::f64, ToDouble(Op.getOperand(0)),
                          ToDouble(Op.getOperand(1)));
  if (Signed)
    return DAG.getNode(ISD::FP_TO_SINT, DL, MVT::i32, Q);
  Q = DAG.getNode(ISD::FP_TO_SINT, DL, MVT::i64, Q);
  return DAG.getNode(ISD::TRUNCATE, DL, MVT::i32, Q);
}

/// A 32-bit division with no FPU: a call to a GCC special routine
/// ("sfunc"), as "gcc -m5-32media-nofpu -mdiv=call" does. The operands are
/// in r4 and r5, and the quotient is in r0. The routine changes only the
/// registers that GCC names (sh.md, "udivsi3_i1_media" and
/// "divsi3_i1_media"), so the values in the other registers stay live
/// across the call:
///   __udivsi3:   r0, r18, r20, r21, r22, tr0, tr1 and tr2.
///   __sdivsi3_1: r0, r1, r18, r20, r21 and tr0.
/// compiler-rt has the routines in superh/shmedia_divsi3.S.
SDValue SuperHTargetLowering::lowerSMDIVCall(SDValue Op,
                                             SelectionDAG &DAG) const {
  SDLoc DL(Op);
  MachineFunction &MF = DAG.getMachineFunction();
  bool Signed = Op.getOpcode() == ISD::SDIV;
  static const MCPhysReg UDivClobbers[] = {SH::R0,  SH::R18, SH::R20, SH::R21,
                                           SH::R22, SH::TR0, SH::TR1, SH::TR2};
  static const MCPhysReg SDivClobbers[] = {SH::R0,  SH::R1,  SH::R18,
                                           SH::R20, SH::R21, SH::TR0};
  ArrayRef<MCPhysReg> Clobbers =
      Signed ? ArrayRef(SDivClobbers) : ArrayRef(UDivClobbers);

  // The mask keeps all registers, except the clobbers and their aliases.
  const TargetRegisterInfo *TRI = Subtarget.getRegisterInfo();
  uint32_t *Mask = MF.allocateRegMask();
  for (unsigned Reg = 1, E = TRI->getNumRegs(); Reg != E; ++Reg)
    Mask[Reg / 32] |= 1u << (Reg % 32);
  for (MCPhysReg Reg : Clobbers)
    for (MCRegAliasIterator AI(Reg, TRI, /*IncludeSelf=*/true); AI.isValid();
         ++AI)
      Mask[*AI / 32] &= ~(1u << (*AI % 32));

  // The operands are 32-bit values, sign-extended in the 64-bit registers.
  SDValue Chain = DAG.getCALLSEQ_START(DAG.getEntryNode(), 0, 0, DL);
  SDValue A = DAG.getNode(ISD::SIGN_EXTEND, DL, MVT::i64, Op.getOperand(0));
  SDValue B = DAG.getNode(ISD::SIGN_EXTEND, DL, MVT::i64, Op.getOperand(1));
  Chain = DAG.getCopyToReg(Chain, DL, SH::R4, A, SDValue());
  Chain = DAG.getCopyToReg(Chain, DL, SH::R5, B, Chain.getValue(1));
  SDValue Callee = DAG.getTargetExternalSymbol(
      Signed ? "__sdivsi3_1" : "__udivsi3", MVT::i32);
  SDValue Ops[] = {Chain,
                   Callee,
                   DAG.getRegister(SH::R4, MVT::i64),
                   DAG.getRegister(SH::R5, MVT::i64),
                   DAG.getRegisterMask(Mask),
                   Chain.getValue(1)};
  Chain = DAG.getNode(SHISD::SM_CALL, DL, DAG.getVTList(MVT::Other, MVT::Glue),
                      Ops);
  Chain = DAG.getCALLSEQ_END(Chain, 0, 0, Chain.getValue(1), DL);
  SDValue Q =
      DAG.getCopyFromReg(Chain, DL, SH::R0, MVT::i64, Chain.getValue(1));
  return DAG.getNode(ISD::TRUNCATE, DL, MVT::i32, Q);
}
