//===-- AlphaISelDAGToDAG.cpp - Alpha instruction selector ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file selects the Alpha instructions from the SelectionDAG. The
// patterns of AlphaPatterns.td do most of the work. This file selects the
// memory operands, the frame addresses and the constants.
//
//===----------------------------------------------------------------------===//

#include "Alpha.h"
#include "AlphaSubtarget.h"
#include "AlphaTargetMachine.h"
#include "llvm/CodeGen/SelectionDAGISel.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;

#define DEBUG_TYPE "alpha-isel"
#define PASS_NAME "Alpha DAG->DAG Pattern Instruction Selection"

namespace {

/// The Alpha instruction selector.
class AlphaDAGToDAGISel : public SelectionDAGISel {
  const AlphaSubtarget *Subtarget = nullptr;

public:
  AlphaDAGToDAGISel() = delete;

  /// Make the selector.
  explicit AlphaDAGToDAGISel(AlphaTargetMachine &TM, CodeGenOptLevel OL)
      : SelectionDAGISel(TM, OL) {}

  /// Read the subtarget of the function, then select it.
  bool runOnMachineFunction(MachineFunction &MF) override {
    Subtarget = &MF.getSubtarget<AlphaSubtarget>();
    return SelectionDAGISel::runOnMachineFunction(MF);
  }

  /// Select a node.
  void Select(SDNode *N) override;

  /// An inline assembly memory operand is "0(reg)".
  bool SelectInlineAsmMemoryOperand(const SDValue &Op,
                                    InlineAsm::ConstraintCode ConstraintID,
                                    std::vector<SDValue> &OutOps) override;

  /// Match a memory operand: a base register and a signed 16-bit
  /// displacement.
  bool selectAddrRI(SDValue N, SDValue &Base, SDValue &Disp);

private:
  SDNode *makeConstant(int64_t Value, MVT VT, const SDLoc &DL);
  SDNode *addImmediate(SDValue Src, int64_t Value, MVT VT, const SDLoc &DL);
  SDNode *makeMemInst(unsigned Opc, SDValue Base, int64_t Disp, MVT VT,
                      const SDLoc &DL);

#include "AlphaGenDAGISel.inc"
};

/// The pass wrapper of the selector.
class AlphaDAGToDAGISelLegacy : public SelectionDAGISelLegacy {
public:
  static char ID;
  /// Make the pass.
  explicit AlphaDAGToDAGISelLegacy(AlphaTargetMachine &TM, CodeGenOptLevel OL)
      : SelectionDAGISelLegacy(ID,
                               std::make_unique<AlphaDAGToDAGISel>(TM, OL)) {}
};

} // namespace

char AlphaDAGToDAGISelLegacy::ID = 0;

INITIALIZE_PASS(AlphaDAGToDAGISelLegacy, DEBUG_TYPE, PASS_NAME, false, false)

/// Return N as a target frame index if it is a frame index.
static SDValue getBase(SDValue N, SelectionDAG &DAG) {
  if (auto *FI = dyn_cast<FrameIndexSDNode>(N))
    return DAG.getTargetFrameIndex(FI->getIndex(), N.getValueType());
  return N;
}

/// Match a memory operand. The forms are: a frame index; a value plus a
/// signed 16-bit constant (an ADD, or an OR of disjoint bits); %lo(sym) plus
/// the high part of an address; any other value, with a zero displacement.
bool AlphaDAGToDAGISel::selectAddrRI(SDValue N, SDValue &Base, SDValue &Disp) {
  SDLoc DL(N);
  // An ADD, or an OR that the DAG made from an ADD of a disjoint value.
  if (CurDAG->isBaseWithConstantOffset(N))
    if (auto *C = dyn_cast<ConstantSDNode>(N.getOperand(1)))
      if (isInt<16>(C->getSExtValue())) {
        Base = getBase(N.getOperand(0), *CurDAG);
        Disp = CurDAG->getSignedTargetConstant(C->getSExtValue(), DL, MVT::i64);
        return true;
      }
  if (N.getOpcode() == AlphaISD::LO) {
    Base = N.getOperand(0);
    Disp = N.getOperand(1);
    return true;
  }
  Base = getBase(N, *CurDAG);
  Disp = CurDAG->getTargetConstant(0, DL, MVT::i64);
  return true;
}

/// An inline assembly memory operand is a register with a zero
/// displacement.
bool AlphaDAGToDAGISel::SelectInlineAsmMemoryOperand(
    const SDValue &Op, InlineAsm::ConstraintCode ConstraintID,
    std::vector<SDValue> &OutOps) {
  switch (ConstraintID) {
  case InlineAsm::ConstraintCode::m:
  case InlineAsm::ConstraintCode::o:
    OutOps.push_back(Op);
    return false;
  default:
    return true;
  }
}

/// Make the memory-format instruction Opc (LDA or LDAH): "Disp(Base)".
SDNode *AlphaDAGToDAGISel::makeMemInst(unsigned Opc, SDValue Base, int64_t Disp,
                                       MVT VT, const SDLoc &DL) {
  return CurDAG->getMachineNode(
      Opc, DL, VT, CurDAG->getSignedTargetConstant(Disp, DL, MVT::i64), Base);
}

/// Add a signed 32-bit value to Src with LDAH and LDA. If the high part is
/// 0x8000, which LDAH cannot hold, two LDAH instructions add 0x4000 each.
SDNode *AlphaDAGToDAGISel::addImmediate(SDValue Src, int64_t Value, MVT VT,
                                        const SDLoc &DL) {
  int64_t Lo = SignExtend64<16>(Value);
  int64_t Hi = (Value - Lo) >> 16;
  SDNode *Result = nullptr;
  if (Hi == 0x8000) {
    Result = makeMemInst(Alpha::LDAH, Src, 0x4000, VT, DL);
    Src = SDValue(Result, 0);
    Hi = 0x4000;
  }
  if (Hi != 0) {
    Result = makeMemInst(Alpha::LDAH, Src, Hi, VT, DL);
    Src = SDValue(Result, 0);
  }
  if (Lo != 0 || !Result)
    Result = makeMemInst(Alpha::LDA, Src, Lo, VT, DL);
  return Result;
}

/// Make a constant. A signed 32-bit value uses LDAH and LDA from zero. A
/// larger value makes its high 32 bits, shifts them left by 32, then adds
/// the sign-extended low 32 bits.
SDNode *AlphaDAGToDAGISel::makeConstant(int64_t Value, MVT VT,
                                        const SDLoc &DL) {
  SDValue Zero = CurDAG->getRegister(Alpha::R31, VT);
  if (isInt<32>(Value))
    return addImmediate(Zero, Value, VT, DL);
  int64_t Low = SignExtend64<32>(Value);
  int64_t High = int64_t(uint64_t(Value) - uint64_t(Low)) >> 32;
  SDNode *H = CurDAG->getMachineNode(
      Alpha::SLLi, DL, VT, SDValue(makeConstant(High, VT, DL), 0),
      CurDAG->getTargetConstant(32, DL, MVT::i64));
  return Low == 0 ? H : addImmediate(SDValue(H, 0), Low, VT, DL);
}

/// Select a node. The constants and the frame addresses are here. The
/// patterns select the other nodes.
void AlphaDAGToDAGISel::Select(SDNode *N) {
  if (N->isMachineOpcode()) {
    N->setNodeId(-1);
    return;
  }
  SDLoc DL(N);
  MVT VT = N->getSimpleValueType(0);
  switch (N->getOpcode()) {
  case ISD::Constant: {
    int64_t Value = cast<ConstantSDNode>(N)->getSExtValue();
    // Zero is the zero register.
    if (Value == 0) {
      ReplaceUses(SDValue(N, 0), CurDAG->getCopyFromReg(CurDAG->getEntryNode(),
                                                        DL, Alpha::R31, VT));
      CurDAG->RemoveDeadNode(N);
      return;
    }
    ReplaceNode(N, makeConstant(Value, VT, DL));
    return;
  }
  case ISD::FrameIndex:
    ReplaceNode(
        N, makeMemInst(Alpha::LDA, getBase(SDValue(N, 0), *CurDAG), 0, VT, DL));
    return;
  case ISD::ADD:
  case ISD::OR:
    // A frame index plus a constant is one LDA.
    if (isa<FrameIndexSDNode>(N->getOperand(0)) &&
        CurDAG->isBaseWithConstantOffset(SDValue(N, 0)))
      if (auto *C = dyn_cast<ConstantSDNode>(N->getOperand(1)))
        if (isInt<16>(C->getSExtValue())) {
          ReplaceNode(N, makeMemInst(Alpha::LDA,
                                     getBase(N->getOperand(0), *CurDAG),
                                     C->getSExtValue(), VT, DL));
          return;
        }
    break;
  default:
    break;
  }
  SelectCode(N);
}

/// Make the instruction selector.
FunctionPass *llvm::createAlphaISelDag(AlphaTargetMachine &TM,
                                       CodeGenOptLevel OptLevel) {
  return new AlphaDAGToDAGISelLegacy(TM, OptLevel);
}
