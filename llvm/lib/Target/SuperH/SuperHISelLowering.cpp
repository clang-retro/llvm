//===-- SuperHISelLowering.cpp - SuperH DAG lowering ----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file lowers LLVM code to the SuperH SelectionDAG. It uses the GCC
// calling convention:
//
//  - Integer arguments in r4-r7, single-precision arguments in fr4-fr11,
//    double-precision arguments in dr4-dr10.
//  - On the SH-4 in little-endian mode, a single-precision argument with
//    index I goes in fr(4 + (I ^ 1)).
//  - An argument of more than one word goes in registers as a whole or on
//    the stack as a whole when the CPU has an FPU. Without an FPU, the
//    first words can go in registers and the remaining words on the stack.
//  - The address of a returned structure is in r2.
//  - Results in r0 and r1, fr0, or dr0.
//
//===----------------------------------------------------------------------===//

#include "SuperHISelLowering.h"
#include "SuperHConstantPoolValue.h"
#include "SuperHMachineFunctionInfo.h"
#include "SuperHSubtarget.h"
#include "SuperHTargetMachine.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/CodeGen/CallingConvLower.h"
#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstrBuilder.h"
#include "llvm/CodeGen/MachineJumpTableInfo.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/DiagnosticInfo.h"
#include "llvm/IR/Function.h"
#include "llvm/Support/ErrorHandling.h"

using namespace llvm;

#define DEBUG_TYPE "superh-lower"

#define GET_CALLING_CONV_IMPL
#include "SuperHGenCallingConv.inc"

/// Set the legal types and the actions of the operations.
SuperHTargetLowering::SuperHTargetLowering(const TargetMachine &TM,
                                           const SuperHSubtarget &STI)
    : TargetLowering(TM, STI), Subtarget(STI) {
  // SHmedia mode has its own registers and operations.
  if (STI.inSHmedia()) {
    initSHmedia();
    return;
  }
  addRegisterClass(MVT::i32, &SH::GPRRegClass);
  if (STI.hasFPRegs())
    addRegisterClass(MVT::f32, &SH::FPR32RegClass);
  if (STI.hasDoubleRegs())
    addRegisterClass(MVT::f64, &SH::DR64RegClass);
  computeRegisterProperties(STI.getRegisterInfo());

  setStackPointerRegisterToSaveRestore(SH::R15);
  setBooleanContents(ZeroOrOneBooleanContent);
  setSchedulingPreference(Sched::RegPressure);

  // Loads of i1 are loads of i8.
  for (MVT VT : MVT::integer_valuetypes())
    for (auto Ext : {ISD::EXTLOAD, ISD::ZEXTLOAD, ISD::SEXTLOAD})
      setLoadExtAction(Ext, VT, MVT::i1, Promote);

  // Addresses.
  setOperationAction(ISD::GlobalAddress, MVT::i32, Custom);
  setOperationAction(ISD::ExternalSymbol, MVT::i32, Custom);
  setOperationAction(ISD::BlockAddress, MVT::i32, Custom);
  setOperationAction(ISD::JumpTable, MVT::i32, Custom);
  setOperationAction(ISD::ConstantPool, MVT::i32, Custom);
  // Emulated TLS (Windows CE) calls __emutls_get_address.
  setOperationAction(ISD::GlobalTLSAddress, MVT::i32, Custom);

  // Branches and compares. A compare sets T; branches and selects read T.
  setOperationAction(ISD::BR_CC, MVT::i32, Expand);
  setOperationAction(ISD::BR_CC, MVT::f32, Expand);
  setOperationAction(ISD::BR_CC, MVT::f64, Expand);
  setOperationAction(ISD::BRCOND, MVT::Other, Custom);
  setOperationAction(ISD::BR_JT, MVT::Other, Custom);
  setOperationAction(ISD::SETCC, MVT::i32, Custom);
  setOperationAction(ISD::SETCC, MVT::f32, Custom);
  setOperationAction(ISD::SETCC, MVT::f64, Custom);
  for (MVT VT : {MVT::i32, MVT::f32, MVT::f64}) {
    setOperationAction(ISD::SELECT, VT, Custom);
    setOperationAction(ISD::SELECT_CC, VT, Expand);
  }

  // The floating-point compares: fcmp/eq and fcmp/gt are false when an
  // operand is a NaN. The other conditions are a swap, an inversion, or
  // two compares.
  for (MVT VT : {MVT::f32, MVT::f64}) {
    for (auto CC : {ISD::SETOGE, ISD::SETOLE, ISD::SETONE, ISD::SETUEQ,
                    ISD::SETUGT, ISD::SETULT, ISD::SETO, ISD::SETUO})
      setCondCodeAction(CC, VT, Expand);
  }

  // 64-bit add and subtract use addc and subc with T.
  for (auto Op : {ISD::ADDC, ISD::ADDE, ISD::SUBC, ISD::SUBE})
    setOperationAction(Op, MVT::i32, Legal);

  // Multiply and divide. The divisions call __sdivsi3 and __udivsi3, except
  // on the SH-2A; a remainder is a division, a multiply and a subtract, as
  // GCC does.
  if (STI.hasSH2()) {
    setOperationAction(ISD::MUL, MVT::i32, Legal);
    setOperationAction(ISD::MULHS, MVT::i32, Legal);
    setOperationAction(ISD::MULHU, MVT::i32, Legal);
    setOperationAction(ISD::SMUL_LOHI, MVT::i32, Legal);
    setOperationAction(ISD::UMUL_LOHI, MVT::i32, Legal);
  } else {
    setOperationAction(ISD::MUL, MVT::i32, Custom);
    setOperationAction(ISD::MULHS, MVT::i32, Expand);
    setOperationAction(ISD::MULHU, MVT::i32, Expand);
    setOperationAction(ISD::SMUL_LOHI, MVT::i32, Expand);
    setOperationAction(ISD::UMUL_LOHI, MVT::i32, Expand);
  }
  // The SH-2A has divs and divu, as GCC uses them.
  const auto DivAction = STI.hasSH2A() ? Legal : Expand;
  setOperationAction(ISD::SDIV, MVT::i32, DivAction);
  setOperationAction(ISD::UDIV, MVT::i32, DivAction);
  setOperationAction(ISD::SREM, MVT::i32, Custom);
  setOperationAction(ISD::UREM, MVT::i32, Custom);
  setOperationAction(ISD::SDIVREM, MVT::i32, Expand);
  setOperationAction(ISD::UDIVREM, MVT::i32, Expand);

  // Shifts. The SH-3 has dynamic shifts. The SH-1 and SH-2 shift by
  // constants only; a variable shift calls a library routine.
  for (auto Op : {ISD::SHL, ISD::SRL, ISD::SRA})
    setOperationAction(Op, MVT::i32, Custom);
  setOperationAction(ISD::ROTL, MVT::i32, Custom);
  setOperationAction(ISD::ROTR, MVT::i32, Custom);
  setOperationAction(ISD::SHL_PARTS, MVT::i32, Expand);
  setOperationAction(ISD::SRL_PARTS, MVT::i32, Expand);
  setOperationAction(ISD::SRA_PARTS, MVT::i32, Expand);

  setOperationAction(ISD::BSWAP, MVT::i32, Legal);
  setOperationAction(ISD::CTPOP, MVT::i32, Expand);
  setOperationAction(ISD::CTLZ, MVT::i32, Expand);
  setOperationAction(ISD::CTTZ, MVT::i32, Expand);
  setOperationAction(ISD::SIGN_EXTEND_INREG, MVT::i1, Expand);

  // Floating point.
  for (MVT VT : {MVT::f32, MVT::f64}) {
    if (!isTypeLegal(VT))
      continue;
    for (auto Op :
         {ISD::FREM,       ISD::FSIN,       ISD::FCOS,      ISD::FSINCOS,
          ISD::FPOW,       ISD::FEXP,       ISD::FEXP2,     ISD::FLOG,
          ISD::FLOG2,      ISD::FLOG10,     ISD::FCOPYSIGN, ISD::FMINNUM,
          ISD::FMAXNUM,    ISD::FCEIL,      ISD::FFLOOR,    ISD::FTRUNC,
          ISD::FRINT,      ISD::FNEARBYINT, ISD::FROUND,    ISD::FROUNDEVEN,
          ISD::FP16_TO_FP, ISD::FP_TO_FP16, ISD::FMINIMUM,  ISD::FMAXIMUM})
      setOperationAction(Op, VT, Expand);
    setOperationAction(ISD::FMA, VT, VT == MVT::f32 ? Legal : Expand);
    setOperationAction(ISD::ConstantFP, VT, Expand);
    setOperationAction(ISD::FP_TO_UINT, MVT::i32, Expand);
    setOperationAction(ISD::UINT_TO_FP, MVT::i32, Expand);
  }
  // fsqrt is on the SH-3E, the SH-4 and the SH-2A, but not on the SH-2E.
  if (isTypeLegal(MVT::f32) && !Subtarget.hasDynShift())
    setOperationAction(ISD::FSQRT, MVT::f32, Expand);
  if (isTypeLegal(MVT::f64)) {
    setLoadExtAction(ISD::EXTLOAD, MVT::f64, MVT::f32, Expand);
    setTruncStoreAction(MVT::f64, MVT::f32, Expand);
    setOperationAction(ISD::BITCAST, MVT::i64, Expand);
    setOperationAction(ISD::BITCAST, MVT::f64, Expand);
  }

  // The stack and variable arguments.
  setOperationAction(ISD::DYNAMIC_STACKALLOC, MVT::i32, Expand);
  setOperationAction(ISD::STACKSAVE, MVT::Other, Expand);
  setOperationAction(ISD::STACKRESTORE, MVT::Other, Expand);
  setOperationAction(ISD::VASTART, MVT::Other, Custom);
  setOperationAction(ISD::VAARG, MVT::Other, Expand);
  // A va_list that is a pointer is copied like a pointer.
  setOperationAction(ISD::VACOPY, MVT::Other,
                     STI.usesPointerVAList() ? Expand : Custom);
  setOperationAction(ISD::VAEND, MVT::Other, Expand);
  setOperationAction(ISD::FRAMEADDR, MVT::i32, Custom);
  setOperationAction(ISD::RETURNADDR, MVT::i32, Custom);

  // The atomic operations call the library (the SH-4 has no atomic
  // read-modify-write instruction).
  if (STI.isTargetWinCE()) {
    // Windows CE runs on one processor. An aligned load or store of 32 bits
    // or less is atomic. The read-modify-write operations call the
    // __sync_* routines, which the CE runtime makes with
    // InterlockedCompareExchange of coredll.dll.
    setMaxAtomicSizeInBitsSupported(32);
    for (MVT VT : {MVT::i8, MVT::i16, MVT::i32}) {
      setOperationAction(ISD::ATOMIC_LOAD, VT, Legal);
      setOperationAction(ISD::ATOMIC_STORE, VT, Legal);
      for (unsigned Op :
           {ISD::ATOMIC_SWAP, ISD::ATOMIC_CMP_SWAP, ISD::ATOMIC_LOAD_ADD,
            ISD::ATOMIC_LOAD_SUB, ISD::ATOMIC_LOAD_AND, ISD::ATOMIC_LOAD_OR,
            ISD::ATOMIC_LOAD_XOR, ISD::ATOMIC_LOAD_NAND, ISD::ATOMIC_LOAD_MIN,
            ISD::ATOMIC_LOAD_MAX, ISD::ATOMIC_LOAD_UMIN,
            ISD::ATOMIC_LOAD_UMAX})
        setOperationAction(Op, VT, LibCall);
    }
    // The 8-bit and 16-bit atomic loads extend like the usual loads.
    setAtomicLoadExtAction({ISD::EXTLOAD, ISD::SEXTLOAD, ISD::ZEXTLOAD},
                           MVT::i32, {MVT::i8, MVT::i16}, Legal);
  } else if (STI.hasJ2()) {
    // The J2 has cas.l. An aligned load or store of 32 bits or less is
    // atomic. The atomic expand pass makes the read-modify-write operations
    // into cas.l loops, and the 8-bit and 16-bit compare-and-swap into a
    // 32-bit cas.l with a mask.
    setMaxAtomicSizeInBitsSupported(32);
    setMinCmpXchgSizeInBits(32);
    for (MVT VT : {MVT::i8, MVT::i16, MVT::i32}) {
      setOperationAction(ISD::ATOMIC_LOAD, VT, Legal);
      setOperationAction(ISD::ATOMIC_STORE, VT, Legal);
    }
    // cas.l sets T to the result of the compare, so the success bit needs
    // no second compare.
    setOperationAction(ISD::ATOMIC_CMP_SWAP, MVT::i32, Custom);
    setOperationAction(ISD::ATOMIC_CMP_SWAP_WITH_SUCCESS, MVT::i32, Custom);
    setAtomicLoadExtAction({ISD::EXTLOAD, ISD::SEXTLOAD, ISD::ZEXTLOAD},
                           MVT::i32, {MVT::i8, MVT::i16}, Legal);
  } else {
    setMaxAtomicSizeInBitsSupported(0);
  }

  setMinFunctionAlignment(Align(2));
  setPrefFunctionAlignment(Align(4));
  setPrefLoopAlignment(Align(4));
  setMinimumJumpTableEntries(5);

  MaxStoresPerMemset = 16;
  MaxStoresPerMemsetOptSize = 4;
  MaxStoresPerMemcpy = 8;
  MaxStoresPerMemcpyOptSize = 4;
  MaxStoresPerMemmove = 8;
  MaxStoresPerMemmoveOptSize = 4;
}

//===----------------------------------------------------------------------===//
// Operation lowering
//===----------------------------------------------------------------------===//

/// Lower the address of a thread-local variable. Only the emulated model
/// (__emutls_get_address) is supported.
SDValue SuperHTargetLowering::lowerGlobalTLSAddress(SDValue Op,
                                                    SelectionDAG &DAG) const {
  if (DAG.getTarget().useEmulatedTLS())
    return LowerToTLSEmulatedModel(cast<GlobalAddressSDNode>(Op), DAG);
  DAG.getContext()->emitError(
      "thread-local variables need emulated TLS on SuperH");
  return DAG.getUNDEF(Op.getValueType());
}

/// Lower the operations that have the Custom action.
SDValue SuperHTargetLowering::LowerOperation(SDValue Op,
                                             SelectionDAG &DAG) const {
  switch (Op.getOpcode()) {
  case ISD::GlobalAddress:
    return lowerGlobalAddress(Op, DAG);
  case ISD::GlobalTLSAddress:
    return lowerGlobalTLSAddress(Op, DAG);
  case ISD::ExternalSymbol:
    return lowerExternalSymbol(Op, DAG);
  case ISD::BlockAddress:
    return lowerBlockAddress(Op, DAG);
  case ISD::JumpTable:
    return lowerJumpTable(Op, DAG);
  case ISD::ConstantPool:
    return lowerConstantPool(Op, DAG);
  case ISD::SETCC:
    return lowerSETCC(Op, DAG);
  case ISD::SELECT:
    return lowerSELECT(Op, DAG);
  case ISD::BRCOND:
    return lowerBRCOND(Op, DAG);
  case ISD::BR_JT:
    return lowerBR_JT(Op, DAG);
  case ISD::ATOMIC_CMP_SWAP:
  case ISD::ATOMIC_CMP_SWAP_WITH_SUCCESS:
    return lowerATOMIC_CMP_SWAP(Op, DAG);
  case ISD::SREM:
  case ISD::UREM:
    return lowerREM(Op, DAG);
  case ISD::SDIV:
  case ISD::UDIV:
    return lowerSMDIV(Op, DAG);
  case ISD::MUL:
    return lowerMUL(Op, DAG);
  case ISD::SHL:
  case ISD::SRL:
  case ISD::SRA:
    return lowerShift(Op, DAG);
  case ISD::ROTL:
  case ISD::ROTR:
    return lowerRotate(Op, DAG);
  case ISD::VASTART:
    return lowerVASTART(Op, DAG);
  case ISD::VACOPY:
    return lowerVACOPY(Op, DAG);
  case ISD::FRAMEADDR:
    return lowerFRAMEADDR(Op, DAG);
  case ISD::RETURNADDR:
    return lowerRETURNADDR(Op, DAG);
  default:
    llvm_unreachable("unexpected operation to lower");
  }
}

/// No target combines yet.
SDValue SuperHTargetLowering::PerformDAGCombine(SDNode *N,
                                                DAGCombinerInfo &DCI) const {
  return SDValue();
}

/// Load an address from the constant pool. Sym is a target constant pool
/// node.
SDValue SuperHTargetLowering::loadAddress(SDValue Sym, const SDLoc &DL,
                                          SelectionDAG &DAG) const {
  MachineFunction &MF = DAG.getMachineFunction();
  SDValue Addr = DAG.getNode(SHISD::PCREL, DL, MVT::i32, Sym);
  return DAG.getLoad(MVT::i32, DL, DAG.getEntryNode(), Addr,
                     MachinePointerInfo::getConstantPool(MF), Align(4),
                     MachineMemOperand::MOInvariant |
                         MachineMemOperand::MODereferenceable);
}

/// Report an error for position-independent code, which the code generator
/// does not make yet.
static void checkStatic(const TargetMachine &TM, SelectionDAG &DAG,
                        const SDLoc &DL) {
  if (TM.isPositionIndependent())
    DAG.getContext()->diagnose(DiagnosticInfoUnsupported(
        DAG.getMachineFunction().getFunction(),
        "SuperH position-independent code is not supported yet",
        DL.getDebugLoc()));
}

/// The address of a global is a constant pool entry. The entry holds the
/// global plus the offset, so one load gives the address.
SDValue SuperHTargetLowering::lowerGlobalAddress(SDValue Op,
                                                 SelectionDAG &DAG) const {
  SDLoc DL(Op);
  checkStatic(getTargetMachine(), DAG, DL);
  auto *N = cast<GlobalAddressSDNode>(Op);
  const GlobalValue *GV = N->getGlobal();
  int64_t Offset = N->getOffset();
  Constant *C = const_cast<GlobalValue *>(GV);
  if (Offset != 0) {
    LLVMContext &Ctx = *DAG.getContext();
    // The offset can be negative.
    C = ConstantExpr::getPtrAdd(
        C, ConstantInt::getSigned(Type::getInt32Ty(Ctx), Offset));
  }
  SDValue CP = DAG.getTargetConstantPool(C, MVT::i32, Align(4));
  return loadAddress(CP, DL, DAG);
}

/// The address of an external symbol is a constant pool entry.
SDValue SuperHTargetLowering::lowerExternalSymbol(SDValue Op,
                                                  SelectionDAG &DAG) const {
  SDLoc DL(Op);
  checkStatic(getTargetMachine(), DAG, DL);
  const char *Sym = cast<ExternalSymbolSDNode>(Op)->getSymbol();
  auto *CPV = SuperHConstantPoolValue::createSymbol(*DAG.getContext(), Sym);
  SDValue CP = DAG.getTargetConstantPool(CPV, MVT::i32, Align(4));
  return loadAddress(CP, DL, DAG);
}

/// The address of a basic block is a constant pool entry.
SDValue SuperHTargetLowering::lowerBlockAddress(SDValue Op,
                                                SelectionDAG &DAG) const {
  SDLoc DL(Op);
  checkStatic(getTargetMachine(), DAG, DL);
  const BlockAddress *BA = cast<BlockAddressSDNode>(Op)->getBlockAddress();
  SDValue CP = DAG.getTargetConstantPool(const_cast<BlockAddress *>(BA),
                                         MVT::i32, Align(4));
  return loadAddress(CP, DL, DAG);
}

/// The address of a jump table is a constant pool entry.
SDValue SuperHTargetLowering::lowerJumpTable(SDValue Op,
                                             SelectionDAG &DAG) const {
  SDLoc DL(Op);
  checkStatic(getTargetMachine(), DAG, DL);
  int JTI = cast<JumpTableSDNode>(Op)->getIndex();
  auto *CPV = SuperHConstantPoolValue::createJumpTable(*DAG.getContext(), JTI);
  SDValue CP = DAG.getTargetConstantPool(CPV, MVT::i32, Align(4));
  return loadAddress(CP, DL, DAG);
}

/// A constant pool entry is PC-relative. mova gives its address.
SDValue SuperHTargetLowering::lowerConstantPool(SDValue Op,
                                                SelectionDAG &DAG) const {
  auto *N = cast<ConstantPoolSDNode>(Op);
  SDValue CP;
  if (N->isMachineConstantPoolEntry())
    CP = DAG.getTargetConstantPool(N->getMachineCPVal(), MVT::i32,
                                   N->getAlign(), N->getOffset());
  else
    CP = DAG.getTargetConstantPool(N->getConstVal(), MVT::i32, N->getAlign(),
                                   N->getOffset());
  return DAG.getNode(SHISD::PCREL, SDLoc(Op), MVT::i32, CP);
}

/// Jump through a table: load the entry, then jmp.
SDValue SuperHTargetLowering::lowerBR_JT(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  SDValue Chain = Op.getOperand(0);
  SDValue Table = Op.getOperand(1);
  SDValue Index = Op.getOperand(2);
  SDValue Offset = DAG.getNode(ISD::SHL, DL, MVT::i32, Index,
                               DAG.getConstant(2, DL, MVT::i32));
  SDValue Addr = DAG.getNode(ISD::ADD, DL, MVT::i32, Table, Offset);
  SDValue Target =
      DAG.getLoad(MVT::i32, DL, Chain, Addr,
                  MachinePointerInfo::getJumpTable(DAG.getMachineFunction()));
  // The jump table operand of JMP_JT keeps the table alive.
  int JTI = cast<JumpTableSDNode>(Table)->getIndex();
  return DAG.getNode(SHISD::BR_JT, DL, MVT::Other, Target.getValue(1), Target,
                     DAG.getTargetJumpTable(JTI, MVT::i32));
}

/// Make the compare instruction for (LHS CC RHS) and return its glue.
/// Invert is true when the condition holds for T = 0.
SDValue SuperHTargetLowering::emitCompare(SDValue LHS, SDValue RHS,
                                          ISD::CondCode CC, const SDLoc &DL,
                                          SelectionDAG &DAG,
                                          bool &Invert) const {
  Invert = false;
  unsigned Opc = 0;
  bool Swap = false;
  bool IsFP = LHS.getValueType().isFloatingPoint();

  if (IsFP) {
    switch (CC) {
    case ISD::SETOEQ:
    case ISD::SETEQ:
      Opc = SHISD::FCMPEQ;
      break;
    case ISD::SETUNE:
    case ISD::SETNE:
      Opc = SHISD::FCMPEQ;
      Invert = true;
      break;
    case ISD::SETOGT:
    case ISD::SETGT:
      Opc = SHISD::FCMPGT;
      break;
    case ISD::SETULE:
    case ISD::SETLE:
      Opc = SHISD::FCMPGT;
      Invert = true;
      break;
    case ISD::SETOLT:
    case ISD::SETLT:
      Opc = SHISD::FCMPGT;
      Swap = true;
      break;
    case ISD::SETUGE:
    case ISD::SETGE:
      Opc = SHISD::FCMPGT;
      Swap = true;
      Invert = true;
      break;
    default:
      llvm_unreachable("unexpected floating-point condition");
    }
    // fcmp/gt frm,frn: T = frn > frm. The node operands are (frn, frm).
    if (Swap)
      std::swap(LHS, RHS);
    return DAG.getNode(Opc, DL, MVT::Glue, LHS, RHS);
  }

  // Compares with zero: cmp/pz, cmp/pl and tst.
  if (isNullConstant(RHS)) {
    switch (CC) {
    case ISD::SETGE:
      return DAG.getNode(SHISD::CMPPZ, DL, MVT::Glue, LHS);
    case ISD::SETLT:
      Invert = true;
      return DAG.getNode(SHISD::CMPPZ, DL, MVT::Glue, LHS);
    case ISD::SETGT:
      return DAG.getNode(SHISD::CMPPL, DL, MVT::Glue, LHS);
    case ISD::SETLE:
      Invert = true;
      return DAG.getNode(SHISD::CMPPL, DL, MVT::Glue, LHS);
    case ISD::SETEQ:
    case ISD::SETNE:
      Invert = CC == ISD::SETNE;
      // (a & b) == 0 is tst.
      if (LHS.getOpcode() == ISD::AND && LHS.hasOneUse())
        return DAG.getNode(SHISD::TST, DL, MVT::Glue, LHS.getOperand(0),
                           LHS.getOperand(1));
      return DAG.getNode(SHISD::TST, DL, MVT::Glue, LHS, LHS);
    default:
      break;
    }
  }

  switch (CC) {
  case ISD::SETEQ:
    Opc = SHISD::CMPEQ;
    break;
  case ISD::SETNE:
    Opc = SHISD::CMPEQ;
    Invert = true;
    break;
  case ISD::SETGT:
    Opc = SHISD::CMPGT;
    break;
  case ISD::SETLE:
    Opc = SHISD::CMPGT;
    Invert = true;
    break;
  case ISD::SETLT:
    Opc = SHISD::CMPGT;
    Swap = true;
    break;
  case ISD::SETGE:
    Opc = SHISD::CMPGE;
    break;
  case ISD::SETUGT:
    Opc = SHISD::CMPHI;
    break;
  case ISD::SETULE:
    Opc = SHISD::CMPHI;
    Invert = true;
    break;
  case ISD::SETULT:
    Opc = SHISD::CMPHI;
    Swap = true;
    break;
  case ISD::SETUGE:
    Opc = SHISD::CMPHS;
    break;
  default:
    llvm_unreachable("unexpected integer condition");
  }
  if (Swap)
    std::swap(LHS, RHS);
  // cmp/eq #imm,r0 takes the immediate as the second operand.
  if (Opc == SHISD::CMPEQ && isa<ConstantSDNode>(LHS))
    std::swap(LHS, RHS);
  return DAG.getNode(Opc, DL, MVT::Glue, LHS, RHS);
}

/// A compare that gives an integer: the compare, then movt (T) or the
/// inverse of T.
SDValue SuperHTargetLowering::lowerSETCC(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  bool Invert;
  SDValue Glue = emitCompare(Op.getOperand(0), Op.getOperand(1),
                             cast<CondCodeSDNode>(Op.getOperand(2))->get(), DL,
                             DAG, Invert);
  return DAG.getNode(Invert ? SHISD::MOVNT : SHISD::MOVT, DL, MVT::i32, Glue);
}

/// Return the glue of a compare that is true when Cond is true. Cond is a
/// SETCC, or an integer that is tested against zero.
/// Returns true if emitCompare makes a floating-point condition with one
/// fcmp/eq or fcmp/gt. The others need the legalizer to expand them.
static bool isNativeFPCond(ISD::CondCode CC) {
  switch (CC) {
  case ISD::SETOEQ:
  case ISD::SETEQ:
  case ISD::SETUNE:
  case ISD::SETNE:
  case ISD::SETOGT:
  case ISD::SETGT:
  case ISD::SETULE:
  case ISD::SETLE:
  case ISD::SETOLT:
  case ISD::SETLT:
  case ISD::SETUGE:
  case ISD::SETGE:
    return true;
  default:
    return false;
  }
}

static SDValue getConditionGlue(const SuperHTargetLowering &TLI, SDValue Cond,
                                const SDLoc &DL, SelectionDAG &DAG,
                                bool &Invert) {
  // T is already set (for example by cas.l): use it, with no movt.
  if ((Cond.getOpcode() == SHISD::MOVT || Cond.getOpcode() == SHISD::MOVNT) &&
      Cond.hasOneUse()) {
    Invert = Cond.getOpcode() == SHISD::MOVNT;
    return Cond.getOperand(0);
  }
  if (Cond.getOpcode() == ISD::SETCC && Cond.hasOneUse() &&
      (!Cond.getOperand(0).getValueType().isFloatingPoint() ||
       isNativeFPCond(cast<CondCodeSDNode>(Cond.getOperand(2))->get())))
    return TLI.emitCompare(Cond.getOperand(0), Cond.getOperand(1),
                           cast<CondCodeSDNode>(Cond.getOperand(2))->get(), DL,
                           DAG, Invert);
  // tst c,c gives T = (c == 0): the condition is true when T is 0.
  Invert = true;
  return DAG.getNode(SHISD::TST, DL, MVT::Glue, Cond, Cond);
}

/// select c, t, f: a compare and a SELECT on T.
SDValue SuperHTargetLowering::lowerSELECT(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  bool Invert;
  SDValue Glue = getConditionGlue(*this, Op.getOperand(0), DL, DAG, Invert);
  SDValue T = Op.getOperand(1), F = Op.getOperand(2);
  if (Invert)
    std::swap(T, F);
  return DAG.getNode(SHISD::SELECT, DL, Op.getValueType(), T, F, Glue);
}

/// brcond c, dest: a compare and bt or bf.
SDValue SuperHTargetLowering::lowerBRCOND(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  bool Invert;
  SDValue Glue = getConditionGlue(*this, Op.getOperand(1), DL, DAG, Invert);
  return DAG.getNode(Invert ? SHISD::BF : SHISD::BT, DL, MVT::Other,
                     Op.getOperand(0), Op.getOperand(2), Glue);
}

/// A J2 compare-and-swap: cas.l. The old value is the result. cas.l sets
/// T when it stores, so the success bit is movt of T.
SDValue SuperHTargetLowering::lowerATOMIC_CMP_SWAP(SDValue Op,
                                                   SelectionDAG &DAG) const {
  SDLoc DL(Op);
  auto *N = cast<AtomicSDNode>(Op);
  SDValue Ops[] = {N->getChain(), N->getBasePtr(), N->getOperand(2),
                   N->getOperand(3)};
  SDVTList VTs = DAG.getVTList(MVT::i32, MVT::Other, MVT::Glue);
  SDValue Cas = DAG.getMemIntrinsicNode(SHISD::CASL, DL, VTs, Ops, MVT::i32,
                                        N->getMemOperand());
  if (Op.getOpcode() == ISD::ATOMIC_CMP_SWAP)
    return DAG.getMergeValues({Cas, Cas.getValue(1)}, DL);
  SDValue Ok = DAG.getNode(SHISD::MOVT, DL, Op.getValue(1).getValueType(),
                           Cas.getValue(2));
  return DAG.getMergeValues({Cas, Ok, Cas.getValue(1)}, DL);
}

/// A remainder: a - (a / b) * b.
SDValue SuperHTargetLowering::lowerREM(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  SDValue A = Op.getOperand(0), B = Op.getOperand(1);
  unsigned DivOpc = Op.getOpcode() == ISD::SREM ? ISD::SDIV : ISD::UDIV;
  SDValue Q = DAG.getNode(DivOpc, DL, MVT::i32, A, B);
  SDValue P = DAG.getNode(ISD::MUL, DL, MVT::i32, Q, B);
  return DAG.getNode(ISD::SUB, DL, MVT::i32, A, P);
}

/// The SH-1 has only 16 x 16 multiplies (mulu.w). A 32-bit multiply is
///   lo(a) * lo(b) + ((hi(a) * lo(b) + lo(a) * hi(b)) << 16).
SDValue SuperHTargetLowering::lowerMUL(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  SDValue A = Op.getOperand(0), B = Op.getOperand(1);
  SDValue C16 = DAG.getConstant(16, DL, MVT::i32);
  SDValue Lo = DAG.getNode(SHISD::MULUW, DL, MVT::i32, A, B);
  SDValue AH = DAG.getNode(ISD::SRL, DL, MVT::i32, A, C16);
  SDValue BH = DAG.getNode(ISD::SRL, DL, MVT::i32, B, C16);
  SDValue M1 = DAG.getNode(SHISD::MULUW, DL, MVT::i32, AH, B);
  SDValue M2 = DAG.getNode(SHISD::MULUW, DL, MVT::i32, A, BH);
  SDValue Mid = DAG.getNode(ISD::ADD, DL, MVT::i32, M1, M2);
  Mid = DAG.getNode(ISD::SHL, DL, MVT::i32, Mid, C16);
  return DAG.getNode(ISD::ADD, DL, MVT::i32, Lo, Mid);
}

/// Shifts. A shift by a constant is legal (the instruction selector picks
/// the instructions). A variable shift is legal on the SH-3 and the SH-2A
/// (shad, shld).
/// On the SH-1 and SH-2 it calls __ashlsi3, __lshrsi3 or __ashrsi3.
SDValue SuperHTargetLowering::lowerShift(SDValue Op, SelectionDAG &DAG) const {
  if (isa<ConstantSDNode>(Op.getOperand(1)) || Subtarget.hasDynShift())
    return Op;
  RTLIB::Libcall LC = Op.getOpcode() == ISD::SHL   ? RTLIB::SHL_I32
                      : Op.getOpcode() == ISD::SRL ? RTLIB::SRL_I32
                                                   : RTLIB::SRA_I32;
  MakeLibCallOptions CallOptions;
  SDValue Ops[2] = {Op.getOperand(0), Op.getOperand(1)};
  return makeLibCall(DAG, LC, MVT::i32, Ops, CallOptions, SDLoc(Op)).first;
}

/// Rotates by 1, 16 and 31 are instructions (rotl, rotr, swap.w). Other
/// rotates are two shifts and an or.
SDValue SuperHTargetLowering::lowerRotate(SDValue Op, SelectionDAG &DAG) const {
  if (auto *C = dyn_cast<ConstantSDNode>(Op.getOperand(1))) {
    uint64_t N = C->getZExtValue() & 31;
    if (N == 1 || N == 16 || N == 31)
      return Op;
  }
  SDLoc DL(Op);
  SDValue X = Op.getOperand(0), N = Op.getOperand(1);
  SDValue C31 = DAG.getConstant(31, DL, MVT::i32);
  SDValue Amt = DAG.getNode(ISD::AND, DL, MVT::i32, N, C31);
  SDValue Rev = DAG.getNode(
      ISD::AND, DL, MVT::i32,
      DAG.getNode(ISD::SUB, DL, MVT::i32, DAG.getConstant(0, DL, MVT::i32), N),
      C31);
  bool Left = Op.getOpcode() == ISD::ROTL;
  SDValue A = DAG.getNode(Left ? ISD::SHL : ISD::SRL, DL, MVT::i32, X, Amt);
  SDValue B = DAG.getNode(Left ? ISD::SRL : ISD::SHL, DL, MVT::i32, X, Rev);
  return DAG.getNode(ISD::OR, DL, MVT::i32, A, B);
}

/// The frame address: r14, or r15 if the function has no frame pointer.
SDValue SuperHTargetLowering::lowerFRAMEADDR(SDValue Op,
                                             SelectionDAG &DAG) const {
  MachineFrameInfo &MFI = DAG.getMachineFunction().getFrameInfo();
  MFI.setFrameAddressIsTaken(true);
  SDLoc DL(Op);
  unsigned Depth = Op.getConstantOperandVal(0);
  SDValue FrameAddr =
      DAG.getCopyFromReg(DAG.getEntryNode(), DL, SH::R14, MVT::i32);
  if (Depth != 0)
    DAG.getContext()->diagnose(DiagnosticInfoUnsupported(
        DAG.getMachineFunction().getFunction(),
        "__builtin_frame_address with a nonzero depth is not supported",
        DL.getDebugLoc()));
  return FrameAddr;
}

/// The return address: the value of PR at the function entry.
SDValue SuperHTargetLowering::lowerRETURNADDR(SDValue Op,
                                              SelectionDAG &DAG) const {
  MachineFunction &MF = DAG.getMachineFunction();
  MF.getFrameInfo().setReturnAddressIsTaken(true);
  SDLoc DL(Op);
  if (Op.getConstantOperandVal(0) != 0) {
    DAG.getContext()->diagnose(DiagnosticInfoUnsupported(
        MF.getFunction(),
        "__builtin_return_address with a nonzero depth is not supported",
        DL.getDebugLoc()));
    return DAG.getConstant(0, DL, MVT::i32);
  }
  Register Reg = MF.addLiveIn(SH::PR, &SH::GPRRegClass);
  return DAG.getCopyFromReg(DAG.getEntryNode(), DL, Reg, MVT::i32);
}

//===----------------------------------------------------------------------===//
// Calling convention
//===----------------------------------------------------------------------===//

static const MCPhysReg IntArgRegs[] = {SH::R4, SH::R5, SH::R6, SH::R7};
static const MCPhysReg FPArgRegs[] = {SH::FR4, SH::FR5, SH::FR6,  SH::FR7,
                                      SH::FR8, SH::FR9, SH::FR10, SH::FR11};
static const MCPhysReg DPArgRegs[] = {SH::DR4, SH::DR6, SH::DR8, SH::DR10};

/// Assign the argument parts with the Windows CE rules. The arguments fill
/// 4-byte slots in order, with no alignment. The caller keeps a 16-byte home
/// area for the first four slots, so the stack arguments start at offset 16.
/// An integer word in the first four slots goes in r4-r7. A float in slot N
/// (N < 4) goes in frN+4, and a double in slots N and N+1 (N even) goes in
/// drN+4. Other words of the first four slots go in the home area. The
/// structure result address is the first argument (r4). NumIntRegs returns
/// the count of r4-r7 that the named arguments use, for va_start.
void SuperHTargetLowering::analyzeWinCEArguments(
    CCState &State, ArrayRef<MVT> VTs, ArrayRef<ISD::ArgFlagsTy> Flags,
    unsigned &NumIntRegs) const {
  static const MCPhysReg SlotFPRegs[] = {SH::FR4, SH::FR5, SH::FR6, SH::FR7};
  static const MCPhysReg SlotDPRegs[] = {SH::DR4, SH::DR6};
  const bool HasFPU = Subtarget.hasFPRegs();
  // The home area: the memory of slots 0 to 3.
  State.AllocateStack(16, Align(4));
  unsigned Slot = 0;

  for (unsigned I = 0, E = VTs.size(); I != E; ++I) {
    MVT VT = VTs[I];
    ISD::ArgFlagsTy F = Flags[I];
    if (F.isByVal()) {
      // clang passes structures as words, so this is only for IR input.
      unsigned Words = alignTo(F.getByValSize(), 4) / 4;
      if (Slot < 4)
        Slot = 4;
      int64_t Off = State.AllocateStack(Words * 4, Align(4));
      State.addLoc(CCValAssign::getMem(I, VT, Off, VT, CCValAssign::Full));
      Slot += Words;
      continue;
    }
    unsigned Words = VT.getStoreSize() > 4 ? 2 : 1;
    // The memory of the slot: the home area or the stack.
    int64_t Off =
        Slot < 4 ? int64_t(Slot) * 4 : State.AllocateStack(Words * 4, Align(4));
    if (Slot < 4 && Slot + Words > 4)
      State.AllocateStack((Slot + Words - 4) * 4, Align(4));

    if (VT == MVT::f32 && HasFPU) {
      if (Slot < 4)
        State.addLoc(CCValAssign::getReg(I, VT, SlotFPRegs[Slot], VT,
                                         CCValAssign::Full));
      else
        State.addLoc(CCValAssign::getMem(I, VT, Off, VT, CCValAssign::Full));
    } else if (VT == MVT::f64) {
      if (Slot % 2 == 0 && Slot + 2 <= 4)
        State.addLoc(CCValAssign::getReg(I, VT, SlotDPRegs[Slot / 2], VT,
                                         CCValAssign::Full));
      else
        State.addLoc(CCValAssign::getMem(I, VT, Off, VT, CCValAssign::Full));
    } else {
      // An integer word, or a float without an FPU.
      CCValAssign::LocInfo Info = CCValAssign::Full;
      if (VT != MVT::i32)
        Info = VT == MVT::f32 ? CCValAssign::BCvt
               : F.isSExt()   ? CCValAssign::SExt
               : F.isZExt()   ? CCValAssign::ZExt
                              : CCValAssign::AExt;
      if (Slot < 4)
        State.addLoc(
            CCValAssign::getReg(I, VT, IntArgRegs[Slot], MVT::i32, Info));
      else
        State.addLoc(CCValAssign::getMem(I, VT, Off, MVT::i32, Info));
    }
    Slot += Words;
  }
  NumIntRegs = std::min(Slot, 4u);
}

/// Return the image whose first part is ValNo.
const SuperHTargetLowering::SH5Image &
SuperHTargetLowering::SH5Plan::getImage(unsigned ValNo) const {
  for (const SH5Image &Im : Images)
    if (Im.ValNo == ValNo)
      return Im;
  llvm_unreachable("no SH-5 image for this argument");
}

/// Return the first bit of the cookie field of argument register Idx (0 is
/// r2). r2-r5 have 3-bit fields at bits 29, 26, 23 and 20; r6-r9 have
/// 4-bit fields at bits 16, 12, 8 and 4.
static unsigned getSH5FieldShift(unsigned Idx) {
  return Idx < 4 ? 29 - 3 * Idx : 16 - 4 * (Idx - 4);
}

/// Return the offset of a value of Size bytes in its first 8-byte word. A
/// value of less than 8 bytes is at the end of the word on a big-endian
/// CPU, as GCC puts it.
unsigned SuperHTargetLowering::getSH5Pad(unsigned Size) const {
  return !Subtarget.isLittleEndian() && Size < 8 ? 8 - Size : 0;
}

/// Assign the argument parts with the SH-5 32-bit ABI rules (GCC sh64,
/// SHcompact mode). Each argument takes one 8-byte slot: the first eight
/// slots are r2-r9, and the other slots are on the stack. A named float or
/// double also goes in the next free fr0-fr11 (a double in a pair; a float
/// uses the odd half of the last pair if it is free) and its slot stays
/// unused. When the FPU registers are full, a floating-point argument uses
/// its slot. A value of 4 bytes or less is in the high-address half of a
/// stack slot on a big-endian CPU. The structure result address is in r2.
///
/// A value of more than 4 bytes in general registers (a 64-bit integer, a
/// double, a structure) needs the full 64-bit registers. SHcompact code
/// cannot write them, so the value is an image in memory:
///  - in registers: the call trampoline loads the words of the image into
///    the registers (cookie fields 2, ..., 2, 3). The incoming-argument
///    trampoline stores them in the save area and puts the address in the
///    first register (the same fields).
///  - partly in registers: the call trampoline loads the first words, and
///    the other words are the first stack slots. The incoming-argument
///    trampoline stores the registers at the top of the save area (the
///    "last N registers" field), just below the stack words.
///  - on the stack: the image is in the stack slots.
/// The unnamed argument registers of a variable-argument function also go
/// at the top of the save area, so that va_list is a pointer to 8-byte
/// slots.
void SuperHTargetLowering::analyzeSH5Arguments(
    CCState &State, ArrayRef<MVT> VTs, ArrayRef<ISD::ArgFlagsTy> Flags,
    ArrayRef<unsigned> OrigIdx, ArrayRef<bool> Named, SH5Plan &Plan) const {
  static const MCPhysReg SlotRegs[] = {SH::R2, SH::R3, SH::R4, SH::R5,
                                       SH::R6, SH::R7, SH::R8, SH::R9};
  static const MCPhysReg FPRegs[] = {SH::FR0, SH::FR1, SH::FR2,  SH::FR3,
                                     SH::FR4, SH::FR5, SH::FR6,  SH::FR7,
                                     SH::FR8, SH::FR9, SH::FR10, SH::FR11};
  static const MCPhysReg DPRegs[] = {SH::DR0, SH::DR2, SH::DR4,
                                     SH::DR6, SH::DR8, SH::DR10};
  const unsigned NumSlotRegs = std::size(SlotRegs);
  const unsigned NumFP = std::size(FPRegs);
  const bool HasFPU = Subtarget.hasFPRegs();
  const bool BigEndian = !Subtarget.isLittleEndian();
  unsigned Slot = 0, FPCount = 0;
  // The odd half of a pair that a float left free, or 0.
  MCPhysReg FreeSingle = 0;
  // The registers that the incoming trampoline stores at the top of the
  // save area.
  unsigned PushRegs = 0;

  // Take the next slot: a register, or 8 bytes of stack. A 4-byte value
  // in a stack slot is at offset 4 on a big-endian CPU.
  auto TakeStack = [&](unsigned ValNo, MVT VT, MVT LocVT,
                       CCValAssign::LocInfo Info) {
    ++Slot;
    int64_t Off = State.AllocateStack(8, Align(8));
    if (BigEndian && LocVT.getStoreSize() == 4)
      Off += 4;
    State.addLoc(CCValAssign::getMem(ValNo, VT, Off, LocVT, Info));
  };
  auto TakeSlot = [&](unsigned ValNo, MVT VT, MVT LocVT,
                      CCValAssign::LocInfo Info) {
    if (Slot < NumSlotRegs)
      State.addLoc(
          CCValAssign::getReg(ValNo, VT, SlotRegs[Slot++], LocVT, Info));
    else
      TakeStack(ValNo, VT, LocVT, Info);
  };
  // Keep the slot of an argument that is in an FPU register. A stack slot
  // stays in the argument area, so that the next arguments are at the
  // correct offsets.
  auto SkipSlot = [&]() {
    if (Slot++ >= NumSlotRegs)
      State.AllocateStack(8, Align(8));
  };
  // Assign a value of Size bytes that goes as a memory image (see above).
  // Its location is the first register, or the stack offset of its stack
  // words. The location has the Indirect kind.
  auto TakeImage = [&](unsigned ValNo, unsigned NumParts, unsigned Size) {
    MVT VT = VTs[ValNo];
    unsigned Words = alignTo(Size, 8) / 8;
    SH5Image Im = {ValNo, NumParts, Size, 0, Plan.AreaSize};
    if (Slot < NumSlotRegs) {
      Im.NumRegs = std::min(Words, NumSlotRegs - Slot);
      Plan.AreaSize += Im.NumRegs * 8;
      for (unsigned K = 0; K != Im.NumRegs; ++K) {
        uint32_t Field = K + 1 == Im.NumRegs ? 3 : 2;
        Plan.CallCookie |= Field << getSH5FieldShift(Slot + K);
        if (Im.NumRegs == Words)
          Plan.IncomingCookie |= Field << getSH5FieldShift(Slot + K);
      }
    }
    if (Im.NumRegs == Words) {
      State.addLoc(CCValAssign::getReg(ValNo, VT, SlotRegs[Slot], MVT::i32,
                                       CCValAssign::Indirect));
    } else {
      // The rest of the image is in the first stack slots.
      if (Im.NumRegs)
        PushRegs = Im.NumRegs;
      int64_t Off =
          State.AllocateStack(alignTo(Size, 8) - Im.NumRegs * 8, Align(8));
      State.addLoc(
          CCValAssign::getMem(ValNo, VT, Off, MVT::i32, CCValAssign::Indirect));
    }
    Slot += Words;
    Plan.Images.push_back(Im);
  };

  for (unsigned I = 0, E = VTs.size(); I != E;) {
    // Find the parts of this argument.
    unsigned End = I + 1;
    while (End != E && OrigIdx[End] == OrigIdx[I] && VTs[End] == VTs[I])
      ++End;
    MVT VT = VTs[I];
    ISD::ArgFlagsTy F = Flags[I];
    bool IsNamed = Named.empty() || Named[I];

    if (F.isByVal()) {
      TakeImage(I, 1, F.getByValSize());
      I = End;
      continue;
    }
    if (End - I > 1) {
      TakeImage(I, End - I, (End - I) * VT.getStoreSize());
      I = End;
      continue;
    }

    if (VT == MVT::f32 && HasFPU && IsNamed) {
      if (FreeSingle) {
        State.addLoc(
            CCValAssign::getReg(I, VT, FreeSingle, VT, CCValAssign::Full));
        FreeSingle = 0;
        SkipSlot();
      } else if (FPCount < NumFP) {
        State.addLoc(
            CCValAssign::getReg(I, VT, FPRegs[FPCount], VT, CCValAssign::Full));
        FPCount += 2;
        if (FPCount < NumFP)
          FreeSingle = FPRegs[FPCount - 1];
        SkipSlot();
      } else {
        TakeSlot(I, VT, VT, CCValAssign::Full);
      }
      I = End;
      continue;
    }
    if (VT == MVT::f64) {
      assert(Subtarget.hasDoubleRegs() && "f64 is not a legal type");
      if (IsNamed && FPCount < NumFP) {
        State.addLoc(CCValAssign::getReg(I, VT, DPRegs[FPCount / 2], VT,
                                         CCValAssign::Full));
        FPCount += 2;
        SkipSlot();
      } else if (Slot < NumSlotRegs && Subtarget.inSHmedia()) {
        // SHmedia code writes the full register (fmov.dq).
        TakeSlot(I, VT, MVT::i64, CCValAssign::BCvt);
      } else if (Slot < NumSlotRegs) {
        TakeImage(I, 1, 8);
      } else {
        TakeStack(I, VT, VT, CCValAssign::Full);
      }
      I = End;
      continue;
    }

    // An integer, a pointer or (without an FPU, or unnamed) a float: one
    // slot. In SHmedia mode, a 64-bit integer is one part (i64).
    MVT LocVT = VT == MVT::i64 ? MVT::i64 : MVT::i32;
    CCValAssign::LocInfo Info = CCValAssign::Full;
    if (VT == MVT::f32)
      Info = CCValAssign::BCvt;
    else if (VT != LocVT)
      Info = F.isSExt()   ? CCValAssign::SExt
             : F.isZExt() ? CCValAssign::ZExt
                          : CCValAssign::AExt;
    TakeSlot(I, VT, LocVT, Info);
    I = End;
  }

  // The unnamed argument registers of a variable-argument function.
  if (State.isVarArg() && Slot < NumSlotRegs) {
    Plan.NumUnnamedRegs = NumSlotRegs - Slot;
    Plan.UnnamedAreaOff = Plan.AreaSize;
    Plan.AreaSize += Plan.NumUnnamedRegs * 8;
    PushRegs = Plan.NumUnnamedRegs;
  }
  // The "last N registers" field has 3 bits: the eighth register is r2
  // with field 1.
  if (PushRegs == NumSlotRegs)
    Plan.IncomingCookie |= (1u << getSH5FieldShift(0)) | (7u << 1);
  else
    Plan.IncomingCookie |= PushRegs << 1;
}

/// Assign the argument parts with the GCC rules. A group is the parts of one
/// original argument. NumIntRegs and NumFPRegs return the counts of r4-r7
/// and fr4-fr11 that the arguments use, for va_start.
void SuperHTargetLowering::analyzeArguments(CCState &State, ArrayRef<MVT> VTs,
                                            ArrayRef<ISD::ArgFlagsTy> Flags,
                                            ArrayRef<unsigned> OrigIdx,
                                            unsigned &NumIntRegs,
                                            unsigned &NumFPRegs) const {
  if (Subtarget.isTargetWinCE()) {
    analyzeWinCEArguments(State, VTs, Flags, NumIntRegs);
    NumFPRegs = 0;
    return;
  }
  assert(!Subtarget.hasSH5() && "the SH-5 uses analyzeSH5Arguments");
  const bool HasFPU = Subtarget.hasFPRegs();
  // GCC uses the SH-4 rules for the stack arguments on the SH-4 and on the
  // SH-2A (TARGET_SH4 || TARGET_SH2A). It swaps the singles only on a
  // little-endian SH-4.
  const bool IsSH4 = Subtarget.hasSH4() || Subtarget.hasSH2A();
  const bool SwapSingles = Subtarget.hasSH4() && Subtarget.isLittleEndian();
  unsigned IntCount = 0, FPCount = 0;

  for (unsigned I = 0, E = VTs.size(); I != E;) {
    // Find the parts of this argument.
    unsigned End = I + 1;
    while (End != E && OrigIdx[End] == OrigIdx[I] && VTs[End] == VTs[I])
      ++End;
    unsigned NumParts = End - I;
    MVT VT = VTs[I];
    ISD::ArgFlagsTy F = Flags[I];

    if (F.isSRet() && NumParts == 1) {
      State.addLoc(CCValAssign::getReg(I, VT, SH::R2, VT, CCValAssign::Full));
      I = End;
      continue;
    }
    if (F.isNest()) {
      State.addLoc(CCValAssign::getReg(I, VT, SH::R3, VT, CCValAssign::Full));
      I = End;
      continue;
    }
    if (F.isByVal()) {
      unsigned Size = alignTo(F.getByValSize(), 4);
      int64_t Off = State.AllocateStack(Size, Align(4));
      State.addLoc(CCValAssign::getMem(I, VT, Off, VT, CCValAssign::Full));
      if (!IsSH4)
        IntCount += Size / 4;
      I = End;
      continue;
    }

    // Floating point in the FPU registers.
    if (VT == MVT::f32 && HasFPU) {
      bool InReg = FPCount < 8;
      if (InReg) {
        unsigned Idx = SwapSingles ? FPCount ^ 1 : FPCount;
        State.addLoc(
            CCValAssign::getReg(I, VT, FPArgRegs[Idx], VT, CCValAssign::Full));
      } else {
        int64_t Off = State.AllocateStack(4, Align(4));
        State.addLoc(CCValAssign::getMem(I, VT, Off, VT, CCValAssign::Full));
      }
      if (InReg || !IsSH4)
        ++FPCount;
      I = End;
      continue;
    }
    if (VT == MVT::f64) {
      assert(Subtarget.hasDoubleRegs() && "f64 is not a legal type");
      unsigned Start = FPCount < 8 ? alignTo(FPCount, 2) : FPCount;
      bool InReg = Start + 2 <= 8;
      if (InReg) {
        State.addLoc(CCValAssign::getReg(I, VT, DPArgRegs[Start / 2], VT,
                                         CCValAssign::Full));
        FPCount = Start + 2;
      } else {
        int64_t Off = State.AllocateStack(8, Align(4));
        State.addLoc(CCValAssign::getMem(I, VT, Off, VT, CCValAssign::Full));
      }
      I = End;
      continue;
    }

    // Integers: NumParts words. With an FPU, the argument goes in registers
    // only as a whole. Without an FPU, the first words can go in registers.
    unsigned Start = IntCount;
    bool InReg = HasFPU ? Start + NumParts <= 4 : Start < 4;
    for (unsigned P = 0; P != NumParts; ++P) {
      MVT PVT = VTs[I + P];
      MVT LocVT = MVT::i32;
      CCValAssign::LocInfo Info = CCValAssign::Full;
      if (PVT != MVT::i32) {
        // Small integers are promoted to i32, as GCC does.
        Info = Flags[I + P].isSExt()   ? CCValAssign::SExt
               : Flags[I + P].isZExt() ? CCValAssign::ZExt
                                       : CCValAssign::AExt;
        if (PVT == MVT::f32)
          Info = CCValAssign::BCvt;
      }
      if (InReg && Start + P < 4)
        State.addLoc(CCValAssign::getReg(I + P, PVT, IntArgRegs[Start + P],
                                         LocVT, Info));
      else
        State.addLoc(CCValAssign::getMem(
            I + P, PVT, State.AllocateStack(4, Align(4)), LocVT, Info));
    }
    if (InReg || !IsSH4)
      IntCount = Start + NumParts;
    I = End;
  }
  NumIntRegs = std::min(IntCount, 4u);
  NumFPRegs = std::min(FPCount, 8u);
}

/// Return the return value convention of the subtarget.
CCAssignFn *SuperHTargetLowering::getRetCC() const {
  if (Subtarget.inSHmedia())
    return RetCC_SuperH_SHmedia;
  if (Subtarget.hasSH5())
    return RetCC_SuperH_SH5;
  return Subtarget.isTargetWinCE() ? RetCC_SuperH_WinCE : RetCC_SuperH;
}

/// Return true if the result fits the return registers.
bool SuperHTargetLowering::CanLowerReturn(
    CallingConv::ID CallConv, MachineFunction &MF, bool IsVarArg,
    const SmallVectorImpl<ISD::OutputArg> &Outs, LLVMContext &Context,
    const Type *RetTy) const {
  SmallVector<CCValAssign, 4> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, RVLocs, Context);
  return CCInfo.CheckReturn(Outs, getRetCC());
}

/// Copy a value from a location to its type.
SDValue SuperHTargetLowering::convertFromLoc(SDValue V, const CCValAssign &VA,
                                             const SDLoc &DL,
                                             SelectionDAG &DAG) {
  switch (VA.getLocInfo()) {
  case CCValAssign::Full:
    return V;
  case CCValAssign::BCvt:
    return DAG.getNode(ISD::BITCAST, DL, VA.getValVT(), V);
  case CCValAssign::SExt:
    V = DAG.getNode(ISD::AssertSext, DL, VA.getLocVT(), V,
                    DAG.getValueType(VA.getValVT()));
    return DAG.getNode(ISD::TRUNCATE, DL, VA.getValVT(), V);
  case CCValAssign::ZExt:
    V = DAG.getNode(ISD::AssertZext, DL, VA.getLocVT(), V,
                    DAG.getValueType(VA.getValVT()));
    return DAG.getNode(ISD::TRUNCATE, DL, VA.getValVT(), V);
  case CCValAssign::AExt:
    return DAG.getNode(ISD::TRUNCATE, DL, VA.getValVT(), V);
  default:
    llvm_unreachable("unexpected location");
  }
}

/// Copy a value from its type to a location.
SDValue SuperHTargetLowering::convertToLoc(SDValue V, const CCValAssign &VA,
                                           const SDLoc &DL, SelectionDAG &DAG) {
  switch (VA.getLocInfo()) {
  case CCValAssign::Full:
    return V;
  case CCValAssign::BCvt:
    return DAG.getNode(ISD::BITCAST, DL, VA.getLocVT(), V);
  case CCValAssign::SExt:
    return DAG.getNode(ISD::SIGN_EXTEND, DL, VA.getLocVT(), V);
  case CCValAssign::ZExt:
    return DAG.getNode(ISD::ZERO_EXTEND, DL, VA.getLocVT(), V);
  case CCValAssign::AExt:
    return DAG.getNode(ISD::ANY_EXTEND, DL, VA.getLocVT(), V);
  default:
    llvm_unreachable("unexpected location");
  }
}

/// Return the register class of a location type.
static const TargetRegisterClass *getRegClassFor(MVT VT) {
  switch (VT.SimpleTy) {
  case MVT::f32:
    return &SH::FPR32RegClass;
  case MVT::f64:
    return &SH::DR64RegClass;
  default:
    return &SH::GPRRegClass;
  }
}

/// Copy the arguments out of the registers and the stack.
SDValue SuperHTargetLowering::LowerFormalArguments(
    SDValue Chain, CallingConv::ID CallConv, bool IsVarArg,
    const SmallVectorImpl<ISD::InputArg> &Ins, const SDLoc &DL,
    SelectionDAG &DAG, SmallVectorImpl<SDValue> &InVals) const {
  if (Subtarget.inSHmedia())
    return lowerSHmediaFormalArguments(Chain, IsVarArg, Ins, DL, DAG, InVals);
  if (Subtarget.hasSH5())
    return lowerSH5FormalArguments(Chain, IsVarArg, Ins, DL, DAG, InVals);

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
  CCState CCInfo(CallConv, IsVarArg, MF, ArgLocs, *DAG.getContext());
  unsigned NumIntRegs, NumFPRegs;
  analyzeArguments(CCInfo, VTs, Flags, OrigIdx, NumIntRegs, NumFPRegs);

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
        InVals.push_back(DAG.getFrameIndex(FI, MVT::i32));
        continue;
      }
      unsigned Size = VA.getLocVT().getStoreSize();
      int FI = MFI.CreateFixedObject(Size, VA.getLocMemOffset(), true);
      SDValue FIN = DAG.getFrameIndex(FI, MVT::i32);
      V = DAG.getLoad(VA.getLocVT(), DL, Chain, FIN,
                      MachinePointerInfo::getFixedStack(MF, FI));
    }
    InVals.push_back(convertFromLoc(V, VA, DL, DAG));
  }

  if (IsVarArg) {
    FuncInfo->setNumNamedIntRegs(NumIntRegs);
    FuncInfo->setNumNamedFPRegs(NumFPRegs);
    saveVarArgRegisters(Chain, DL, DAG, NumIntRegs, NumFPRegs,
                        CCInfo.getStackSize());
  }
  return Chain;
}

/// Write the memory image of an SH-5 argument at Addr: the bytes of a
/// structure (at the end of the first word if it is small, on a big-endian
/// CPU), or the parts of the value in the order of the memory.
SDValue SuperHTargetLowering::storeSH5Image(
    SDValue Chain, const SDLoc &DL, SelectionDAG &DAG, const SH5Image &Im,
    ArrayRef<SDValue> Vals, ArrayRef<ISD::OutputArg> Outs, SDValue Addr,
    unsigned Limit) const {
  ISD::ArgFlagsTy F = Outs[Im.ValNo].Flags;
  if (F.isByVal()) {
    SDValue Dst = DAG.getMemBasePlusOffset(
        Addr, TypeSize::getFixed(getSH5Pad(Im.Size)), DL);
    // The copy is in the call sequence, so it must not be a call to
    // memcpy: copy inline.
    return DAG.getMemcpy(
        Chain, DL, Dst, Vals[Im.ValNo],
        DAG.getConstant(std::min(Im.Size, Limit), DL, MVT::i32),
        commonAlignment(Align(8), getSH5Pad(Im.Size)), F.getNonZeroByValAlign(),
        /*isVol=*/false,
        /*AlwaysInline=*/true, /*CI=*/nullptr, std::nullopt,
        MachinePointerInfo(), MachinePointerInfo());
  }
  SmallVector<SDValue, 4> Stores;
  unsigned PartSize = Outs[Im.ValNo].VT.getStoreSize();
  for (unsigned P = 0; P != Im.NumParts; ++P) {
    SDValue PAddr =
        DAG.getMemBasePlusOffset(Addr, TypeSize::getFixed(P * PartSize), DL);
    Stores.push_back(DAG.getStore(Chain, DL, Vals[Im.ValNo + P], PAddr,
                                  MachinePointerInfo()));
  }
  return DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Stores);
}

/// Read the value of an SH-5 argument from its memory image at Addr: the
/// address of a structure, or the loads of the parts.
void SuperHTargetLowering::loadSH5Image(
    SDValue Chain, const SDLoc &DL, SelectionDAG &DAG, const SH5Image &Im,
    ArrayRef<ISD::InputArg> Ins, SDValue Addr,
    SmallVectorImpl<SDValue> &InVals) const {
  if (Ins[Im.ValNo].Flags.isByVal()) {
    InVals.push_back(DAG.getMemBasePlusOffset(
        Addr, TypeSize::getFixed(getSH5Pad(Im.Size)), DL));
    return;
  }
  MVT VT = Ins[Im.ValNo].VT;
  unsigned PartSize = VT.getStoreSize();
  for (unsigned P = 0; P != Im.NumParts; ++P) {
    SDValue PAddr =
        DAG.getMemBasePlusOffset(Addr, TypeSize::getFixed(P * PartSize), DL);
    InVals.push_back(
        DAG.getLoad(VT, DL, Chain, PAddr, MachinePointerInfo(), Align(4)));
  }
}

/// Copy the arguments of an SH-5 function. A value in registers comes out
/// of its registers. A memory image (see analyzeSH5Arguments) is in the
/// save area or on the stack: the prologue calls the incoming-argument
/// trampoline with the cookie of the function, which stores the registers.
SDValue SuperHTargetLowering::lowerSH5FormalArguments(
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
  analyzeSH5Arguments(CCInfo, VTs, Flags, OrigIdx, {}, Plan);

  // The save area is just below the incoming stack pointer. The prologue
  // allocates it before it pushes the callee-saved registers.
  int AreaFI = 0;
  if (Plan.AreaSize) {
    AreaFI = MFI.CreateFixedObject(Plan.AreaSize, -(int64_t)Plan.AreaSize,
                                   /*IsImmutable=*/false);
    FuncInfo->setVarArgsAreaSize(Plan.AreaSize);
    FuncInfo->setSH5IncomingCookie(Plan.IncomingCookie);
  }
  auto AreaAddr = [&](unsigned Off) {
    return DAG.getMemBasePlusOffset(DAG.getFrameIndex(AreaFI, MVT::i32),
                                    TypeSize::getFixed(Off), DL);
  };

  for (const CCValAssign &VA : ArgLocs) {
    if (VA.getLocInfo() == CCValAssign::Indirect) {
      const SH5Image &Im = Plan.getImage(VA.getValNo());
      SDValue Addr;
      if (VA.isRegLoc()) {
        // The trampoline put the address of the stored words in the first
        // register.
        Register VReg = RegInfo.createVirtualRegister(&SH::GPRRegClass);
        RegInfo.addLiveIn(VA.getLocReg(), VReg);
        Addr = DAG.getCopyFromReg(Chain, DL, VReg, MVT::i32);
      } else if (Im.NumRegs) {
        // The words in registers are at the top of the save area, just
        // below the stack words.
        Addr = AreaAddr(Im.AreaOff);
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
      SDValue FIN = DAG.getFrameIndex(FI, MVT::i32);
      V = DAG.getLoad(VA.getLocVT(), DL, Chain, FIN,
                      MachinePointerInfo::getFixedStack(MF, FI));
    }
    InVals.push_back(convertFromLoc(V, VA, DL, DAG));
  }

  // va_list is a pointer to the 8-byte slots of the unnamed arguments: the
  // unnamed registers at the top of the save area, then the stack.
  if (IsVarArg) {
    int FI = Plan.NumUnnamedRegs
                 ? MFI.CreateFixedObject(
                       Plan.NumUnnamedRegs * 8,
                       (int64_t)Plan.UnnamedAreaOff - Plan.AreaSize, false)
                 : MFI.CreateFixedObject(4, CCInfo.getStackSize(), true);
    FuncInfo->setVarArgsSaveIndex(FI);
  }
  return Chain;
}

/// Return true when the FPU save area of the unnamed registers must be
/// aligned at run time. This is true when the FPU has double registers and
/// at least one fp register is unnamed.
bool SuperHTargetLowering::needsVarArgsSaveAlign(unsigned NumFP) const {
  return Subtarget.hasDoubleRegs() && NumFP != 0;
}

/// Return the start address of the FPU save area of the unnamed registers.
///
/// The va_arg code aligns a double by its absolute address (fp + (fp & 4)),
/// as GCC does. Thus the save area must have the same alignment as the GCC
/// buffer: when the count of unnamed fp registers is odd, the start is
/// (addr | 4). Otherwise the start is ((addr + 4) & -8). Then each pair of
/// unnamed fp registers that holds a double is 8-byte aligned.
SDValue SuperHTargetLowering::getVarArgsSaveBase(SelectionDAG &DAG,
                                                 const SDLoc &DL, int FI,
                                                 unsigned NumFP) const {
  SDValue Addr = DAG.getFrameIndex(FI, MVT::i32);
  if (!needsVarArgsSaveAlign(NumFP))
    return Addr;
  if (NumFP & 1)
    return DAG.getNode(ISD::OR, DL, MVT::i32, Addr,
                       DAG.getConstant(4, DL, MVT::i32));
  SDValue Plus4 = DAG.getNode(ISD::ADD, DL, MVT::i32, Addr,
                              DAG.getConstant(4, DL, MVT::i32));
  return DAG.getNode(ISD::AND, DL, MVT::i32, Plus4,
                     DAG.getSignedConstant(-8, DL, MVT::i32));
}

/// Save the unnamed argument registers of a variable-argument function.
///
/// With an FPU, va_list is the GCC structure of five pointers. The save area
/// holds the unnamed fr4-fr11 (as the memory image of dr4-dr10 on the
/// SH-4), then the unnamed r4-r7.
///
/// Without an FPU, va_list is a pointer. The unnamed r4-r7 are saved just
/// below the stack arguments, so that the pointer walks through all the
/// arguments.
void SuperHTargetLowering::saveVarArgRegisters(SDValue &Chain, const SDLoc &DL,
                                               SelectionDAG &DAG,
                                               unsigned NumIntRegs,
                                               unsigned NumFPRegs,
                                               unsigned StackArgSize) const {
  MachineFunction &MF = DAG.getMachineFunction();
  MachineFrameInfo &MFI = MF.getFrameInfo();
  MachineRegisterInfo &RegInfo = MF.getRegInfo();
  auto *FuncInfo = MF.getInfo<SuperHFunctionInfo>();
  SmallVector<SDValue, 12> Stores;

  // The first unnamed stack argument.
  FuncInfo->setVarArgsStackIndex(MFI.CreateFixedObject(4, StackArgSize, true));

  unsigned NumInt = 4 - NumIntRegs;
  if (Subtarget.isTargetWinCE()) {
    // The caller's home area holds the slots of r4-r7. The unnamed
    // registers go there, so the slots and the stack arguments are one
    // array.
    if (NumInt == 0) {
      FuncInfo->setVarArgsSaveIndex(FuncInfo->getVarArgsStackIndex());
      return;
    }
    int FI = MFI.CreateFixedObject(NumInt * 4, NumIntRegs * 4, true);
    FuncInfo->setVarArgsSaveIndex(FI);
    SDValue Base = DAG.getFrameIndex(FI, MVT::i32);
    for (unsigned I = 0; I != NumInt; ++I) {
      Register VReg = RegInfo.createVirtualRegister(&SH::GPRRegClass);
      RegInfo.addLiveIn(IntArgRegs[NumIntRegs + I], VReg);
      SDValue V = DAG.getCopyFromReg(Chain, DL, VReg, MVT::i32);
      SDValue Addr =
          DAG.getMemBasePlusOffset(Base, TypeSize::getFixed(I * 4), DL);
      Stores.push_back(
          DAG.getStore(Chain, DL, V, Addr,
                       MachinePointerInfo::getFixedStack(MF, FI, I * 4)));
    }
    Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Stores);
    return;
  }
  if (!Subtarget.hasFPRegs()) {
    if (NumInt == 0) {
      FuncInfo->setVarArgsSaveIndex(FuncInfo->getVarArgsStackIndex());
      return;
    }
    // The registers go just below the incoming stack pointer, so the save
    // area and the stack arguments are one array. The stack arguments must
    // start at offset 0 for this, which is true when a register is free.
    int FI = MFI.CreateFixedObject(NumInt * 4, -(int64_t)NumInt * 4, true);
    FuncInfo->setVarArgsSaveIndex(FI);
    FuncInfo->setVarArgsAreaSize(NumInt * 4);
    SDValue Base = DAG.getFrameIndex(FI, MVT::i32);
    for (unsigned I = 0; I != NumInt; ++I) {
      Register VReg = RegInfo.createVirtualRegister(&SH::GPRRegClass);
      RegInfo.addLiveIn(IntArgRegs[NumIntRegs + I], VReg);
      SDValue V = DAG.getCopyFromReg(Chain, DL, VReg, MVT::i32);
      SDValue Addr =
          DAG.getMemBasePlusOffset(Base, TypeSize::getFixed(I * 4), DL);
      Stores.push_back(
          DAG.getStore(Chain, DL, V, Addr,
                       MachinePointerInfo::getFixedStack(MF, FI, I * 4)));
    }
    Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Stores);
    return;
  }

  // The FPU form: [unnamed fp registers][unnamed integer registers].
  unsigned NumFP = 8 - NumFPRegs;
  unsigned Size = (NumFP + NumInt) * 4;
  // The va_arg code aligns doubles by absolute address, so the buffer gets
  // 4 extra bytes and a dynamic alignment (see getVarArgsSaveBase).
  if (needsVarArgsSaveAlign(NumFP))
    Size += 4;
  int FI = MFI.CreateStackObject(std::max(Size, 4u), Align(4), false);
  FuncInfo->setVarArgsSaveIndex(FI);
  SDValue Base = getVarArgsSaveBase(DAG, DL, FI, NumFP);
  // The start of the save area can move by 4 bytes at run time, so give
  // the stores no fixed offset.
  auto SlotInfo = [&](unsigned Off) {
    return needsVarArgsSaveAlign(NumFP)
               ? MachinePointerInfo::getUnknownStack(MF)
               : MachinePointerInfo::getFixedStack(MF, FI, Off);
  };
  const bool Swap = Subtarget.hasSH4() && Subtarget.isLittleEndian();
  for (unsigned I = 0; I != NumFP; ++I) {
    // The word at offset 4 * I is fr(4 + NumFPRegs + I), with the words
    // of each pair swapped in little-endian mode: the memory image of drN
    // is the low word (frN+1) first.
    unsigned Reg = NumFPRegs + I;
    if (Swap)
      Reg ^= 1;
    Register VReg = RegInfo.createVirtualRegister(&SH::FPR32RegClass);
    RegInfo.addLiveIn(FPArgRegs[Reg], VReg);
    SDValue V = DAG.getCopyFromReg(Chain, DL, VReg, MVT::f32);
    SDValue Addr =
        DAG.getMemBasePlusOffset(Base, TypeSize::getFixed(I * 4), DL);
    Stores.push_back(DAG.getStore(Chain, DL, V, Addr, SlotInfo(I * 4)));
  }
  for (unsigned I = 0; I != NumInt; ++I) {
    Register VReg = RegInfo.createVirtualRegister(&SH::GPRRegClass);
    RegInfo.addLiveIn(IntArgRegs[NumIntRegs + I], VReg);
    SDValue V = DAG.getCopyFromReg(Chain, DL, VReg, MVT::i32);
    unsigned Off = (NumFP + I) * 4;
    SDValue Addr = DAG.getMemBasePlusOffset(Base, TypeSize::getFixed(Off), DL);
    Stores.push_back(DAG.getStore(Chain, DL, V, Addr, SlotInfo(Off)));
  }
  if (!Stores.empty())
    Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Stores);
}

/// va_start. Without an FPU, va_list is a pointer to the first unnamed
/// argument. With an FPU, va_list is the GCC structure:
///   __va_next_o, __va_next_o_limit, __va_next_fp, __va_next_fp_limit,
///   __va_next_stack.
SDValue SuperHTargetLowering::lowerVASTART(SDValue Op,
                                           SelectionDAG &DAG) const {
  MachineFunction &MF = DAG.getMachineFunction();
  auto *FuncInfo = MF.getInfo<SuperHFunctionInfo>();
  SDLoc DL(Op);
  SDValue Chain = Op.getOperand(0);
  SDValue VAList = Op.getOperand(1);
  const Value *SV = cast<SrcValueSDNode>(Op.getOperand(2))->getValue();

  if (Subtarget.usesPointerVAList()) {
    SDValue Save = DAG.getFrameIndex(FuncInfo->getVarArgsSaveIndex(), MVT::i32);
    return DAG.getStore(Chain, DL, Save, VAList, MachinePointerInfo(SV));
  }

  unsigned NumFP = 8 - FuncInfo->getNumNamedFPRegs();
  SDValue Save =
      getVarArgsSaveBase(DAG, DL, FuncInfo->getVarArgsSaveIndex(), NumFP);
  unsigned NumInt = 4 - FuncInfo->getNumNamedIntRegs();
  SDValue FPLimit =
      DAG.getMemBasePlusOffset(Save, TypeSize::getFixed(NumFP * 4), DL);
  SDValue OLimit = DAG.getMemBasePlusOffset(
      Save, TypeSize::getFixed((NumFP + NumInt) * 4), DL);
  SDValue Stack = DAG.getFrameIndex(FuncInfo->getVarArgsStackIndex(), MVT::i32);
  SDValue Fields[5] = {FPLimit, OLimit, Save, FPLimit, Stack};
  SmallVector<SDValue, 5> Stores;
  for (unsigned I = 0; I != 5; ++I) {
    SDValue Addr =
        DAG.getMemBasePlusOffset(VAList, TypeSize::getFixed(I * 4), DL);
    Stores.push_back(DAG.getStore(Chain, DL, Fields[I], Addr,
                                  MachinePointerInfo(SV, I * 4)));
  }
  return DAG.getNode(ISD::TokenFactor, DL, MVT::Other, Stores);
}

/// va_copy of the GCC structure: copy its 20 bytes.
SDValue SuperHTargetLowering::lowerVACOPY(SDValue Op, SelectionDAG &DAG) const {
  SDLoc DL(Op);
  const Value *DstSV = cast<SrcValueSDNode>(Op.getOperand(3))->getValue();
  const Value *SrcSV = cast<SrcValueSDNode>(Op.getOperand(4))->getValue();
  return DAG.getMemcpy(Op.getOperand(0), DL, Op.getOperand(1), Op.getOperand(2),
                       DAG.getConstant(20, DL, MVT::i32), Align(4), Align(4),
                       /*isVolatile=*/false,
                       /*AlwaysInline=*/true, /*CI=*/nullptr, std::nullopt,
                       MachinePointerInfo(DstSV), MachinePointerInfo(SrcSV));
}

/// Make a call: assign the arguments, store the stack arguments, copy the
/// register arguments, load the address of the callee and jsr.
SDValue
SuperHTargetLowering::LowerCall(CallLoweringInfo &CLI,
                                SmallVectorImpl<SDValue> &InVals) const {
  if (Subtarget.inSHmedia())
    return lowerSHmediaCall(CLI, InVals);
  SelectionDAG &DAG = CLI.DAG;
  SDLoc &DL = CLI.DL;
  SmallVectorImpl<ISD::OutputArg> &Outs = CLI.Outs;
  SmallVectorImpl<SDValue> &OutVals = CLI.OutVals;
  SmallVectorImpl<ISD::InputArg> &Ins = CLI.Ins;
  SDValue Chain = CLI.Chain;
  SDValue Callee = CLI.Callee;
  MachineFunction &MF = DAG.getMachineFunction();
  MachineFrameInfo &MFI = MF.getFrameInfo();
  const bool SH5 = Subtarget.hasSH5();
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
  if (SH5) {
    analyzeSH5Arguments(CCInfo, VTs, Flags, OrigIdx, Named, Plan);
  } else {
    unsigned NumIntRegs, NumFPRegs;
    analyzeArguments(CCInfo, VTs, Flags, OrigIdx, NumIntRegs, NumFPRegs);
  }
  unsigned NumBytes = CCInfo.getStackSize();

  // An SH-5 call with a 64-bit result in general registers goes through
  // the call trampoline, which splits the result into r2 and r3.
  bool PairResult = false;
  if (SH5) {
    SmallVector<CCValAssign, 4> RVLocs;
    CCState RVInfo(CLI.CallConv, CLI.IsVarArg, MF, RVLocs, *DAG.getContext());
    RVInfo.AnalyzeCallResult(Ins, getRetCC());
    PairResult = isSH5PairResult(RVLocs);
  }
  uint32_t Cookie = Plan.CallCookie | (PairResult ? 1 : 0);

  Chain = DAG.getCALLSEQ_START(Chain, NumBytes, 0, DL);

  SmallVector<std::pair<Register, SDValue>, 8> RegsToPass;
  SmallVector<SDValue, 8> MemOps;
  SDValue SP;
  auto StackAddr = [&](int64_t Off) {
    if (!SP)
      SP = DAG.getCopyFromReg(Chain, DL, SH::R15, MVT::i32);
    return DAG.getMemBasePlusOffset(SP, TypeSize::getFixed(Off), DL);
  };
  for (const CCValAssign &VA : ArgLocs) {
    SDValue Arg = OutVals[VA.getValNo()];
    ISD::ArgFlagsTy F = Outs[VA.getValNo()].Flags;
    if (VA.getLocInfo() == CCValAssign::Indirect) {
      // An SH-5 memory image. The words for the registers are in a frame
      // object of the caller; the call trampoline loads them.
      const SH5Image &Im = Plan.getImage(VA.getValNo());
      if (!Im.NumRegs) {
        MemOps.push_back(storeSH5Image(Chain, DL, DAG, Im, OutVals, Outs,
                                       StackAddr(VA.getLocMemOffset()),
                                       Im.Size));
        continue;
      }
      unsigned RegBytes = Im.NumRegs * 8;
      int FI = MFI.CreateStackObject(RegBytes, Align(8), false);
      SDValue Tmp = DAG.getFrameIndex(FI, MVT::i32);
      MemOps.push_back(
          storeSH5Image(Chain, DL, DAG, Im, OutVals, Outs, Tmp, RegBytes));
      // A partial image starts in the register NumRegs before the end.
      static const MCPhysReg SlotRegs[] = {SH::R2, SH::R3, SH::R4, SH::R5,
                                           SH::R6, SH::R7, SH::R8, SH::R9};
      Register Reg =
          VA.isRegLoc() ? VA.getLocReg() : Register(SlotRegs[8 - Im.NumRegs]);
      RegsToPass.push_back({Reg, Tmp});
      if (!VA.isRegLoc()) {
        // Only a structure goes partly in registers. Copy its bytes after
        // the registers to the first stack slots.
        assert(F.isByVal() && "a partial image must be a structure");
        MemOps.push_back(DAG.getMemcpy(
            Chain, DL, StackAddr(VA.getLocMemOffset()),
            DAG.getMemBasePlusOffset(Arg, TypeSize::getFixed(RegBytes), DL),
            DAG.getConstant(Im.Size - RegBytes, DL, MVT::i32), Align(8),
            commonAlignment(F.getNonZeroByValAlign(), RegBytes),
            /*isVolatile=*/false, /*AlwaysInline=*/true, /*CI=*/nullptr,
            std::nullopt, MachinePointerInfo(), MachinePointerInfo()));
      }
      continue;
    }
    if (VA.isRegLoc()) {
      RegsToPass.push_back({VA.getLocReg(), convertToLoc(Arg, VA, DL, DAG)});
      continue;
    }
    SDValue Addr = StackAddr(VA.getLocMemOffset());
    if (F.isByVal()) {
      SDValue Size = DAG.getConstant(F.getByValSize(), DL, MVT::i32);
      // The copy is in the call sequence, so it must not be a call to
      // memcpy: copy inline.
      MemOps.push_back(DAG.getMemcpy(
          Chain, DL, Addr, Arg, Size, F.getNonZeroByValAlign(), Align(4),
          /*isVolatile=*/false, /*AlwaysInline=*/true, /*CI=*/nullptr,
          std::nullopt, MachinePointerInfo(), MachinePointerInfo()));
      continue;
    }
    MemOps.push_back(DAG.getStore(Chain, DL, convertToLoc(Arg, VA, DL, DAG),
                                  Addr, MachinePointerInfo()));
  }
  if (!MemOps.empty())
    Chain = DAG.getNode(ISD::TokenFactor, DL, MVT::Other, MemOps);

  // The address of the callee is a constant pool entry.
  if (auto *G = dyn_cast<GlobalAddressSDNode>(Callee))
    Callee = lowerGlobalAddress(
        DAG.getGlobalAddress(G->getGlobal(), DL, MVT::i32, G->getOffset()),
        DAG);
  else if (auto *S = dyn_cast<ExternalSymbolSDNode>(Callee))
    Callee = lowerExternalSymbol(
        DAG.getExternalSymbol(S->getSymbol(), MVT::i32), DAG);

  // An SH-5 call with a cookie calls the call trampoline with the callee
  // in r0 and the cookie in r1.
  if (Cookie) {
    RegsToPass.push_back({SH::R0, Callee});
    RegsToPass.push_back(
        {SH::R1, DAG.getConstant(SignExtend64<32>(Cookie), DL, MVT::i32)});
    Callee = lowerExternalSymbol(
        DAG.getExternalSymbol("__GCC_shcompact_call_trampoline", MVT::i32),
        DAG);
  }

  SDValue InGlue;
  for (auto &[Reg, V] : RegsToPass) {
    Chain = DAG.getCopyToReg(Chain, DL, Reg, V, InGlue);
    InGlue = Chain.getValue(1);
  }

  SmallVector<SDValue, 12> Ops = {Chain, Callee};
  for (auto &[Reg, V] : RegsToPass)
    Ops.push_back(DAG.getRegister(Reg, V.getValueType()));
  const auto *TRI = Subtarget.getRegisterInfo();
  // The call trampoline keeps the return address in r10 for a 64-bit
  // result.
  Ops.push_back(DAG.getRegisterMask(
      PairResult ? TRI->getSH5RetTrampPreservedMask(MF)
                 : TRI->getCallPreservedMask(MF, CLI.CallConv)));
  if (InGlue)
    Ops.push_back(InGlue);

  Chain =
      DAG.getNode(SHISD::CALL, DL, DAG.getVTList(MVT::Other, MVT::Glue), Ops);
  InGlue = Chain.getValue(1);
  Chain = DAG.getCALLSEQ_END(Chain, NumBytes, 0, InGlue, DL);
  InGlue = Chain.getValue(1);
  return lowerCallResult(Chain, InGlue, CLI.CallConv, CLI.IsVarArg, Ins, DL,
                         DAG, InVals);
}

/// Return true if an SH-5 result is in r2 and r3: a 64-bit integer, or a
/// double without an FPU. The 64-bit r2 holds it, so it goes through the
/// trampolines.
bool SuperHTargetLowering::isSH5PairResult(ArrayRef<CCValAssign> RVLocs) const {
  return Subtarget.hasSH5() && RVLocs.size() > 1;
}

/// Copy the results of a call out of the return registers.
SDValue SuperHTargetLowering::lowerCallResult(
    SDValue Chain, SDValue InGlue, CallingConv::ID CallConv, bool IsVarArg,
    const SmallVectorImpl<ISD::InputArg> &Ins, const SDLoc &DL,
    SelectionDAG &DAG, SmallVectorImpl<SDValue> &InVals) const {
  SmallVector<CCValAssign, 4> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, DAG.getMachineFunction(), RVLocs,
                 *DAG.getContext());
  CCInfo.AnalyzeCallResult(Ins, getRetCC());
  for (const CCValAssign &VA : RVLocs) {
    SDValue V =
        DAG.getCopyFromReg(Chain, DL, VA.getLocReg(), VA.getLocVT(), InGlue);
    Chain = V.getValue(1);
    InGlue = V.getValue(2);
    InVals.push_back(convertFromLoc(V, VA, DL, DAG));
  }
  return Chain;
}

/// Copy the results to the return registers and return with rts.
SDValue
SuperHTargetLowering::LowerReturn(SDValue Chain, CallingConv::ID CallConv,
                                  bool IsVarArg,
                                  const SmallVectorImpl<ISD::OutputArg> &Outs,
                                  const SmallVectorImpl<SDValue> &OutVals,
                                  const SDLoc &DL, SelectionDAG &DAG) const {
  MachineFunction &MF = DAG.getMachineFunction();
  if (MF.getFunction().hasFnAttribute("interrupt"))
    DAG.getContext()->diagnose(DiagnosticInfoUnsupported(
        MF.getFunction(), "SuperH interrupt handlers are not supported yet",
        DL.getDebugLoc()));
  if (Subtarget.inSHmedia())
    return lowerSHmediaReturn(Chain, Outs, OutVals, DL, DAG);

  SmallVector<CCValAssign, 4> RVLocs;
  CCState CCInfo(CallConv, IsVarArg, MF, RVLocs, *DAG.getContext());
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
  // An SH-5 function returns a 64-bit result through the return
  // trampoline, which joins r2 and r3 into the 64-bit r2. The epilogue
  // keeps r0.
  unsigned Opc = SHISD::RET;
  if (isSH5PairResult(RVLocs)) {
    SDValue Tramp = lowerExternalSymbol(
        DAG.getExternalSymbol("__GCC_shcompact_return_trampoline", MVT::i32),
        DAG);
    Chain = DAG.getCopyToReg(Chain, DL, SH::R0, Tramp, Glue);
    Glue = Chain.getValue(1);
    Ops.push_back(DAG.getRegister(SH::R0, MVT::i32));
    Opc = SHISD::RET_TRAMP;
  }
  Ops[0] = Chain;
  if (Glue)
    Ops.push_back(Glue);
  return DAG.getNode(Opc, DL, MVT::Other, Ops);
}

//===----------------------------------------------------------------------===//
// Custom inserters
//===----------------------------------------------------------------------===//

/// Expand the pseudo instructions that need new blocks or physical
/// registers.
MachineBasicBlock *SuperHTargetLowering::EmitInstrWithCustomInserter(
    MachineInstr &MI, MachineBasicBlock *MBB) const {
  const TargetInstrInfo &TII = *Subtarget.getInstrInfo();
  DebugLoc DL = MI.getDebugLoc();
  switch (MI.getOpcode()) {
  case SH::SELECT_T:
  case SH::SELECT_T_F32:
  case SH::SELECT_T_F64:
    return emitSelect(MI, MBB);
  case SH::MULL_P:
  case SH::MULUW_P:
  case SH::MULSW_P:
  case SH::MULHS_P:
  case SH::MULHU_P: {
    // The multiply writes MACL (MACH for the high half); sts copies it.
    unsigned Opc;
    MCRegister Src = SH::MACL;
    switch (MI.getOpcode()) {
    case SH::MULL_P:
      Opc = SH::MULL;
      break;
    case SH::MULUW_P:
      Opc = SH::MULUW;
      break;
    case SH::MULSW_P:
      Opc = SH::MULSW;
      break;
    case SH::MULHS_P:
      Opc = SH::DMULSL;
      Src = SH::MACH;
      break;
    default:
      Opc = SH::DMULUL;
      Src = SH::MACH;
      break;
    }
    BuildMI(*MBB, MI, DL, TII.get(Opc))
        .add(MI.getOperand(1))
        .add(MI.getOperand(2));
    BuildMI(*MBB, MI, DL, TII.get(TargetOpcode::COPY),
            MI.getOperand(0).getReg())
        .addReg(Src);
    MI.eraseFromParent();
    return MBB;
  }
  case SH::SMULLOHI_P:
  case SH::UMULLOHI_P: {
    unsigned Opc = MI.getOpcode() == SH::SMULLOHI_P ? SH::DMULSL : SH::DMULUL;
    BuildMI(*MBB, MI, DL, TII.get(Opc))
        .add(MI.getOperand(2))
        .add(MI.getOperand(3));
    BuildMI(*MBB, MI, DL, TII.get(TargetOpcode::COPY),
            MI.getOperand(0).getReg())
        .addReg(SH::MACL);
    BuildMI(*MBB, MI, DL, TII.get(TargetOpcode::COPY),
            MI.getOperand(1).getReg())
        .addReg(SH::MACH);
    MI.eraseFromParent();
    return MBB;
  }
  default:
    llvm_unreachable("unexpected instruction with a custom inserter");
  }
}

/// Expand a SELECT on T into a branch:
///
///   ThisMBB:  bt SinkMBB    (T: the result is the true value)
///   FalseMBB: (fall through)
///   SinkMBB:  phi
MachineBasicBlock *
SuperHTargetLowering::emitSelect(MachineInstr &MI,
                                 MachineBasicBlock *ThisMBB) const {
  const TargetInstrInfo &TII = *Subtarget.getInstrInfo();
  DebugLoc DL = MI.getDebugLoc();
  MachineFunction *MF = ThisMBB->getParent();
  const BasicBlock *BB = ThisMBB->getBasicBlock();
  MachineFunction::iterator It = ++ThisMBB->getIterator();

  MachineBasicBlock *FalseMBB = MF->CreateMachineBasicBlock(BB);
  MachineBasicBlock *SinkMBB = MF->CreateMachineBasicBlock(BB);
  MF->insert(It, FalseMBB);
  MF->insert(It, SinkMBB);

  SinkMBB->splice(SinkMBB->begin(), ThisMBB,
                  std::next(MachineBasicBlock::iterator(MI)), ThisMBB->end());
  SinkMBB->transferSuccessorsAndUpdatePHIs(ThisMBB);
  ThisMBB->addSuccessor(FalseMBB);
  ThisMBB->addSuccessor(SinkMBB);
  FalseMBB->addSuccessor(SinkMBB);

  BuildMI(ThisMBB, DL, TII.get(SH::BT)).addMBB(SinkMBB);

  BuildMI(*SinkMBB, SinkMBB->begin(), DL, TII.get(SH::PHI),
          MI.getOperand(0).getReg())
      .addReg(MI.getOperand(1).getReg())
      .addMBB(ThisMBB)
      .addReg(MI.getOperand(2).getReg())
      .addMBB(FalseMBB);
  MI.eraseFromParent();
  return SinkMBB;
}

//===----------------------------------------------------------------------===//
// Other hooks
//===----------------------------------------------------------------------===//

/// Return true if the addressing mode is legal: @rn, @(disp,rn) with a
/// displacement that fits the access size, and @(r0,rn).
bool SuperHTargetLowering::isLegalAddressingMode(const DataLayout &DL,
                                                 const AddrMode &AM, Type *Ty,
                                                 unsigned AS,
                                                 Instruction *I) const {
  if (AM.BaseGV)
    return false;
  unsigned Size = Ty->isSized() ? DL.getTypeStoreSize(Ty) : 4;
  // SHmedia: a register plus a 10-bit displacement times the size. The
  // indexed forms (ldx) are not used, as in GCC without
  // -mindexed-addressing.
  // A base register alone is always legal.
  if (Subtarget.inSHmedia()) {
    if (AM.Scale != 0)
      return false;
    if (AM.BaseOffs == 0)
      return true;
    if (Size != 1 && Size != 2 && Size != 4 && Size != 8)
      return false;
    return AM.BaseOffs % Size == 0 && isInt<10>(AM.BaseOffs / Size);
  }
  if (AM.Scale == 0) {
    if (AM.BaseOffs == 0)
      return true;
    // @(disp,rn): 4 bits times the size, for 1, 2 and 4 bytes. The byte
    // and word forms use r0 for the data, but they are legal.
    if (Ty->isFloatingPointTy())
      return false;
    if (Size != 1 && Size != 2 && Size != 4)
      return false;
    return AM.BaseOffs >= 0 && AM.BaseOffs <= 15 * (int64_t)Size &&
           AM.BaseOffs % Size == 0;
  }
  // @(r0,rn): base + index, no offset. Not on the SH-5 (see selectAddrIdx).
  return !Subtarget.hasSH5() && AM.Scale == 1 && AM.HasBaseReg &&
         AM.BaseOffs == 0 && Size <= 4;
}

/// On the J2, makes each atomic read-modify-write operation a cas.l loop.
/// The other CPUs use the default of the base class.
TargetLowering::AtomicExpansionKind
SuperHTargetLowering::shouldExpandAtomicRMWInIR(const AtomicRMWInst *AI) const {
  if (Subtarget.hasJ2())
    return AtomicExpansionKind::CmpXChg;
  return TargetLowering::shouldExpandAtomicRMWInIR(AI);
}

/// Returns true for f32 on a CPU with an FPU: fmac is one instruction. With
/// no FPU, a fused operation is a call to fmaf, which is slower than the
/// soft-float multiply and add. The SHmedia fmac.s rounds the product (the
/// GNU simulator does this), so it is not a fused operation. There, a
/// multiply-add that can be fused or not (llvm.fmuladd) is ISD::FMULADD,
/// which becomes fmac.s.
bool SuperHTargetLowering::isFMAFasterThanFMulAndFAdd(const MachineFunction &MF,
                                                      EVT VT) const {
  return VT == MVT::f32 && Subtarget.hasFPU() && !Subtarget.inSHmedia();
}

/// Returns true in SHmedia code for an integer constant C = (2^n +- 1) * 2^k:
/// the multiply becomes one or two shifts and an add or a subtract (shlli,
/// add), as in GCC. These have a shorter latency than muls.l, and there is
/// no constant to load. The SHcompact multiply (mul.l) is fast, so it stays.
bool SuperHTargetLowering::decomposeMulByConstant(LLVMContext &Context, EVT VT,
                                                  SDValue C) const {
  auto *N = dyn_cast<ConstantSDNode>(C);
  if (!Subtarget.inSHmedia() || !N || !VT.isScalarInteger())
    return false;
  APInt M = N->getAPIntValue().abs();
  if (M.ule(2))
    return false;
  M.lshrInPlace(M.countr_zero());
  return (M - 1).isPowerOf2() || (M + 1).isPowerOf2();
}

/// A truncate of an i32 to a smaller integer is free.
bool SuperHTargetLowering::isLegalAddImmediate(int64_t Imm) const {
  return Subtarget.inSHmedia() ? isInt<10>(Imm) : isInt<8>(Imm);
}

bool SuperHTargetLowering::isLegalICmpImmediate(int64_t Imm) const {
  return Subtarget.inSHmedia() ? isInt<6>(Imm) : isInt<8>(Imm);
}

bool SuperHTargetLowering::isSExtCheaperThanZExt(EVT SrcVT, EVT DstVT) const {
  if (Subtarget.inSHmedia() && SrcVT == MVT::i32)
    return true;
  return SrcVT == MVT::i8 || SrcVT == MVT::i16;
}

bool SuperHTargetLowering::isTruncateFree(Type *Ty1, Type *Ty2) const {
  if (!Ty1->isIntegerTy() || !Ty2->isIntegerTy())
    return false;
  return Ty1->getPrimitiveSizeInBits() <= 32 &&
         Ty2->getPrimitiveSizeInBits() < Ty1->getPrimitiveSizeInBits();
}

/// A truncate of an i32 to a smaller integer is free.
bool SuperHTargetLowering::isTruncateFree(EVT VT1, EVT VT2) const {
  if (!VT1.isInteger() || !VT2.isInteger())
    return false;
  return VT1.getSizeInBits() <= 32 && VT2.getSizeInBits() < VT1.getSizeInBits();
}

/// The inline assembly constraints: r (general register), f (floating-
/// point register), z (r0), d (double register).
SuperHTargetLowering::ConstraintType
SuperHTargetLowering::getConstraintType(StringRef Constraint) const {
  if (Constraint.size() == 1) {
    switch (Constraint[0]) {
    case 'r':
    case 'f':
    case 'z':
    case 'd':
      return C_RegisterClass;
    default:
      break;
    }
  }
  return TargetLowering::getConstraintType(Constraint);
}

/// Return the register class of an inline assembly constraint.
std::pair<unsigned, const TargetRegisterClass *>
SuperHTargetLowering::getRegForInlineAsmConstraint(
    const TargetRegisterInfo *TRI, StringRef Constraint, MVT VT) const {
  if (Constraint.size() == 1) {
    switch (Constraint[0]) {
    case 'r':
      return {0U, &SH::GPRRegClass};
    case 'z':
      return {SH::R0, &SH::R0CRegClass};
    case 'f':
      if (VT == MVT::f64 && Subtarget.hasDoubleRegs())
        return {0U, &SH::DR64RegClass};
      if (Subtarget.hasFPRegs())
        return {0U, &SH::FPR32RegClass};
      break;
    case 'd':
      if (Subtarget.hasDoubleRegs())
        return {0U, &SH::DR64RegClass};
      break;
    default:
      break;
    }
  }
  return TargetLowering::getRegForInlineAsmConstraint(TRI, Constraint, VT);
}

/// Return the register of a named global register variable.
Register
SuperHTargetLowering::getRegisterByName(const char *RegName, LLT VT,
                                        const MachineFunction &MF) const {
  Register Reg = StringSwitch<Register>(RegName)
                     .Cases({"r15", "sp"}, SH::R15)
                     .Case("r14", SH::R14)
                     .Case("gbr", SH::GBR)
                     .Default(Register());
  if (Reg)
    return Reg;
  report_fatal_error(
      Twine("invalid register name \"" + StringRef(RegName) + "\""));
}
