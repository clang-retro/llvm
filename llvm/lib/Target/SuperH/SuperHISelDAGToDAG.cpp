//===-- SuperHISelDAGToDAG.cpp - SuperH instruction selector --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file selects the SuperH instructions for a SelectionDAG. Most of the
// selection is in SuperHPatterns.td. This file selects the constants, the
// frame addresses, the shifts by constants and the operations on T.
//
//===----------------------------------------------------------------------===//

#include "SuperH.h"
#include "SuperHSubtarget.h"
#include "SuperHTargetMachine.h"
#include "llvm/CodeGen/SelectionDAGISel.h"
#include "llvm/Support/MathExtras.h"

using namespace llvm;

#define DEBUG_TYPE "superh-isel"
#define PASS_NAME "SuperH DAG->DAG Pattern Instruction Selection"

namespace {

class SuperHDAGToDAGISel : public SelectionDAGISel {
  const SuperHSubtarget *Subtarget = nullptr;

public:
  SuperHDAGToDAGISel() = delete;

  explicit SuperHDAGToDAGISel(SuperHTargetMachine &TM, CodeGenOptLevel OL)
      : SelectionDAGISel(TM, OL) {}

  /// Read the subtarget of the function, then select it.
  bool runOnMachineFunction(MachineFunction &MF) override {
    Subtarget = &MF.getSubtarget<SuperHSubtarget>();
    return SelectionDAGISel::runOnMachineFunction(MF);
  }

  void Select(SDNode *N) override;

  /// An inline assembly memory operand is a register.
  bool SelectInlineAsmMemoryOperand(const SDValue &Op,
                                    InlineAsm::ConstraintCode ConstraintID,
                                    std::vector<SDValue> &OutOps) override;

  /// Match @(disp,rn) for a 4-byte, 2-byte or 1-byte access.
  bool selectAddrDispL(SDValue N, SDValue &Base, SDValue &Disp) {
    return selectAddrDisp(N, Base, Disp, 4, /*AllowFI=*/true);
  }
  bool selectAddrDispW(SDValue N, SDValue &Base, SDValue &Disp) {
    return selectAddrDisp(N, Base, Disp, 2, /*AllowFI=*/false);
  }
  bool selectAddrDispB(SDValue N, SDValue &Base, SDValue &Disp) {
    return selectAddrDisp(N, Base, Disp, 1, /*AllowFI=*/false);
  }
  /// Match @(disp,rn) with the 12-bit displacement of the SH-2A, for a
  /// 4-byte, 2-byte or 1-byte access.
  bool selectAddrDisp12L(SDValue N, SDValue &Base, SDValue &Disp) {
    return selectAddrDisp12(N, Base, Disp, 4, /*AllowReg=*/false);
  }
  bool selectAddrDisp12W(SDValue N, SDValue &Base, SDValue &Disp) {
    return selectAddrDisp12(N, Base, Disp, 2, /*AllowReg=*/false);
  }
  bool selectAddrDisp12B(SDValue N, SDValue &Base, SDValue &Disp) {
    return selectAddrDisp12(N, Base, Disp, 1, /*AllowReg=*/false);
  }
  /// The same for movu.w and movu.b, which have no @rn form: a plain
  /// register is @(0,rn).
  bool selectAddrDisp12UW(SDValue N, SDValue &Base, SDValue &Disp) {
    return selectAddrDisp12(N, Base, Disp, 2, /*AllowReg=*/true);
  }
  bool selectAddrDisp12UB(SDValue N, SDValue &Base, SDValue &Disp) {
    return selectAddrDisp12(N, Base, Disp, 1, /*AllowReg=*/true);
  }
  /// Match @(r0,rn).
  bool selectAddrIdx(SDValue N, SDValue &Index, SDValue &Base);
  /// Match @rn. A frame index becomes a target frame index.
  bool selectAddrReg(SDValue N, SDValue &Base);

#include "SuperHGenDAGISel.inc"

private:
  bool selectAddrDisp(SDValue N, SDValue &Base, SDValue &Disp, unsigned Size,
                      bool AllowFI);
  bool selectAddrDisp12(SDValue N, SDValue &Base, SDValue &Disp,
                        unsigned Size, bool AllowReg);
  /// Return N as a target frame index if it is a frame index.
  SDValue getBase(SDValue N);
  /// Select a 32-bit constant.
  void selectConstant(SDNode *N);
  /// Select a shift by a constant. Return false if the shift amount is not
  /// a constant.
  bool selectConstantShift(SDNode *N);
  /// Select ADDC, ADDE, SUBC and SUBE: addc and subc with T.
  void selectCarry(SDNode *N);
};

class SuperHDAGToDAGISelLegacy : public SelectionDAGISelLegacy {
public:
  static char ID;
  explicit SuperHDAGToDAGISelLegacy(SuperHTargetMachine &TM, CodeGenOptLevel OL)
      : SelectionDAGISelLegacy(ID,
                               std::make_unique<SuperHDAGToDAGISel>(TM, OL)) {}
};

} // namespace

char SuperHDAGToDAGISelLegacy::ID = 0;

INITIALIZE_PASS(SuperHDAGToDAGISelLegacy, DEBUG_TYPE, PASS_NAME, false, false)

/// Return N as a target frame index if it is a frame index.
SDValue SuperHDAGToDAGISel::getBase(SDValue N) {
  if (auto *FI = dyn_cast<FrameIndexSDNode>(N))
    return CurDAG->getTargetFrameIndex(FI->getIndex(), MVT::i32);
  return N;
}

/// Match @(disp,rn): base + constant, with a displacement from 0 to
/// 15 * Size that is a multiple of Size.
bool SuperHDAGToDAGISel::selectAddrDisp(SDValue N, SDValue &Base, SDValue &Disp,
                                        unsigned Size, bool AllowFI) {
  SDLoc DL(N);
  if (AllowFI && isa<FrameIndexSDNode>(N)) {
    Base = getBase(N);
    Disp = CurDAG->getTargetConstant(0, DL, MVT::i32);
    return true;
  }
  if (!CurDAG->isBaseWithConstantOffset(N))
    return false;
  int64_t C = cast<ConstantSDNode>(N.getOperand(1))->getSExtValue();
  if (C < 0 || C > 15 * (int64_t)Size || C % Size != 0)
    return false;
  // A zero displacement is the @rn form, except for the 4-byte access.
  if (C == 0 && Size != 4)
    return false;
  Base = getBase(N.getOperand(0));
  Disp = CurDAG->getSignedTargetConstant(C, DL, MVT::i32);
  return true;
}

/// Match @(disp,rn) with a 12-bit displacement (SH-2A): a frame index,
/// or base + constant with a displacement from 0 to 4095 * Size that is a
/// multiple of Size. If AllowReg is true, a plain register is @(0,rn).
bool SuperHDAGToDAGISel::selectAddrDisp12(SDValue N, SDValue &Base,
                                          SDValue &Disp, unsigned Size,
                                          bool AllowReg) {
  SDLoc DL(N);
  int64_t C = 0;
  if (CurDAG->isBaseWithConstantOffset(N)) {
    C = cast<ConstantSDNode>(N.getOperand(1))->getSExtValue();
    if (C < 0 || C > 4095 * (int64_t)Size || C % Size != 0)
      return false;
    N = N.getOperand(0);
  } else if (!AllowReg && !isa<FrameIndexSDNode>(N)) {
    return false;
  }
  Base = getBase(N);
  Disp = CurDAG->getSignedTargetConstant(C, DL, MVT::i32);
  return true;
}

/// Match @(r0,rn): the sum of two registers. GCC does not use this mode on
/// the SH-5 (ALLOW_INDEXED_ADDRESS), because the SH-5 adds the two 64-bit
/// registers: the sum of two 32-bit values can be outside the 32-bit
/// address space.
bool SuperHDAGToDAGISel::selectAddrIdx(SDValue N, SDValue &Index,
                                       SDValue &Base) {
  if (N.getOpcode() != ISD::ADD || Subtarget->hasSH5())
    return false;
  SDValue A = N.getOperand(0), B = N.getOperand(1);
  if (isa<ConstantSDNode>(A) || isa<ConstantSDNode>(B) ||
      isa<FrameIndexSDNode>(A) || isa<FrameIndexSDNode>(B))
    return false;
  Index = B;
  Base = A;
  return true;
}

/// Match @rn.
bool SuperHDAGToDAGISel::selectAddrReg(SDValue N, SDValue &Base) {
  Base = getBase(N);
  return true;
}

/// An inline assembly memory operand is a register.
bool SuperHDAGToDAGISel::SelectInlineAsmMemoryOperand(
    const SDValue &Op, InlineAsm::ConstraintCode ConstraintID,
    std::vector<SDValue> &OutOps) {
  switch (ConstraintID) {
  case InlineAsm::ConstraintCode::m:
    OutOps.push_back(Op);
    return false;
  default:
    return true;
  }
}

/// Select a 32-bit constant: mov #imm, or MOVi32, which the expansion after
/// register allocation makes the shortest sequence.
void SuperHDAGToDAGISel::selectConstant(SDNode *N) {
  SDLoc DL(N);
  int64_t V = cast<ConstantSDNode>(N)->getSExtValue();
  unsigned Opc = isInt<8>(V) ? SH::MOVri : SH::MOVi32;
  SDValue Imm = CurDAG->getSignedTargetConstant(V, DL, MVT::i32);
  ReplaceNode(N, CurDAG->getMachineNode(Opc, DL, MVT::i32, Imm));
}

/// Select a shift by a constant.
///
/// shl: add rn,rn (1), shll2, shll8, shll16. srl: shlr, shlr2, shlr8,
/// shlr16. sra: shar, and swap.w + exts.w for 16. On the SH-3, a mov #-n
/// and shad or shld is shorter for the counts that need three or more
/// instructions.
bool SuperHDAGToDAGISel::selectConstantShift(SDNode *N) {
  auto *C = dyn_cast<ConstantSDNode>(N->getOperand(1));
  if (!C)
    return false;
  SDLoc DL(N);
  SDValue X = N->getOperand(0);
  unsigned K = C->getZExtValue() & 31;
  unsigned Opc = N->getOpcode();
  if (K == 0) {
    ReplaceNode(N, X.getNode());
    return true;
  }

  auto Emit = [&](unsigned MOpc, SDValue V) {
    return SDValue(CurDAG->getMachineNode(MOpc, DL, MVT::i32, V), 0);
  };
  auto Dynamic = [&](unsigned MOpc, int64_t Count) {
    SDValue Amt =
        SDValue(CurDAG->getMachineNode(
                    SH::MOVri, DL, MVT::i32,
                    CurDAG->getSignedTargetConstant(Count, DL, MVT::i32)),
                0);
    return SDValue(CurDAG->getMachineNode(MOpc, DL, MVT::i32, X, Amt), 0);
  };

  // The steps of shl and srl: 16, 8, 2 and 1 bit.
  auto Steps = [](unsigned K) {
    unsigned N = 0;
    for (unsigned S : {16u, 8u})
      if (K >= S)
        K -= S, ++N;
    return N + K / 2 + (K & 1);
  };

  if (Opc == ISD::SHL || Opc == ISD::SRL) {
    bool Left = Opc == ISD::SHL;
    // srl by 31: shll puts bit 31 in T; movt reads it.
    if (!Left && K == 31) {
      SDNode *Shll =
          CurDAG->getMachineNode(SH::SHLL, DL, MVT::i32, MVT::Glue, X);
      ReplaceNode(
          N, CurDAG->getMachineNode(SH::MOVT, DL, MVT::i32, SDValue(Shll, 1)));
      return true;
    }
    if (Subtarget->hasDynShift() && Steps(K) > 2) {
      ReplaceNode(N, Dynamic(SH::SHLD, Left ? K : -(int64_t)K).getNode());
      return true;
    }
    SDValue V = X;
    unsigned R = K;
    for (unsigned S : {16u, 8u}) {
      if (R >= S) {
        V = Emit(Left ? (S == 16 ? SH::SHLL16 : SH::SHLL8)
                      : (S == 16 ? SH::SHLR16 : SH::SHLR8),
                 V);
        R -= S;
      }
    }
    for (; R >= 2; R -= 2)
      V = Emit(Left ? SH::SHLL2 : SH::SHLR2, V);
    if (R) {
      if (Left)
        V = SDValue(CurDAG->getMachineNode(SH::ADDrr, DL, MVT::i32, V, V), 0);
      else
        V = Emit(SH::SHLR, V);
    }
    ReplaceNode(N, V.getNode());
    return true;
  }

  assert(Opc == ISD::SRA);
  // sra by 31: shll puts bit 31 in T; subc rn,rn gives -T.
  if (K == 31) {
    SDNode *Shll = CurDAG->getMachineNode(SH::SHLL, DL, MVT::i32, MVT::Glue, X);
    SDValue V(Shll, 0);
    ReplaceNode(N, CurDAG->getMachineNode(SH::SUBC, DL, MVT::i32, MVT::Glue, V,
                                          V, SDValue(Shll, 1)));
    return true;
  }
  if (Subtarget->hasDynShift() && K > 1) {
    ReplaceNode(N, Dynamic(SH::SHAD, -(int64_t)K).getNode());
    return true;
  }
  SDValue V = X;
  unsigned R = K;
  if (R >= 24) {
    V = Emit(SH::SWAPW, V);
    V = Emit(SH::SWAPB, V);
    V = Emit(SH::EXTSB, V);
    R -= 24;
  } else if (R >= 16) {
    V = Emit(SH::SWAPW, V);
    V = Emit(SH::EXTSW, V);
    R -= 16;
  }
  for (; R; --R)
    V = Emit(SH::SHAR, V);
  ReplaceNode(N, V.getNode());
  return true;
}

/// Select ADDC, ADDE, SUBC and SUBE. ADDC and SUBC clear T first.
void SuperHDAGToDAGISel::selectCarry(SDNode *N) {
  SDLoc DL(N);
  unsigned Opc = N->getOpcode();
  bool IsAdd = Opc == ISD::ADDC || Opc == ISD::ADDE;
  SDValue Glue;
  if (Opc == ISD::ADDC || Opc == ISD::SUBC)
    Glue = SDValue(CurDAG->getMachineNode(SH::CLRT, DL, MVT::Glue), 0);
  else
    Glue = N->getOperand(2);
  SDValue Ops[] = {N->getOperand(0), N->getOperand(1), Glue};
  ReplaceNode(N, CurDAG->getMachineNode(IsAdd ? SH::ADDC : SH::SUBC, DL,
                                        MVT::i32, MVT::Glue, Ops));
}

/// Select a node.
void SuperHDAGToDAGISel::Select(SDNode *N) {
  if (N->isMachineOpcode()) {
    N->setNodeId(-1);
    return;
  }
  SDLoc DL(N);
  switch (N->getOpcode()) {
  case ISD::Constant:
    selectConstant(N);
    return;
  case ISD::FrameIndex: {
    int FI = cast<FrameIndexSDNode>(N)->getIndex();
    SDValue Ops[] = {CurDAG->getTargetFrameIndex(FI, MVT::i32),
                     CurDAG->getTargetConstant(0, DL, MVT::i32)};
    ReplaceNode(N, CurDAG->getMachineNode(SH::FRAMEADDR, DL, MVT::i32, Ops));
    return;
  }
  case ISD::ADD:
    // A frame index plus a constant is one FRAMEADDR.
    if (auto *FIN = dyn_cast<FrameIndexSDNode>(N->getOperand(0)))
      if (auto *C = dyn_cast<ConstantSDNode>(N->getOperand(1))) {
        SDValue Ops[] = {
            CurDAG->getTargetFrameIndex(FIN->getIndex(), MVT::i32),
            CurDAG->getSignedTargetConstant(C->getSExtValue(), DL, MVT::i32)};
        ReplaceNode(N,
                    CurDAG->getMachineNode(SH::FRAMEADDR, DL, MVT::i32, Ops));
        return;
      }
    break;
  case ISD::SHL:
  case ISD::SRL:
  case ISD::SRA:
    if (selectConstantShift(N))
      return;
    break;
  case ISD::ADDC:
  case ISD::ADDE:
  case ISD::SUBC:
  case ISD::SUBE:
    selectCarry(N);
    return;
  case SHISD::MOVNT: {
    // 1 - T: movrt on the SH-2A.
    if (Subtarget->hasSH2A()) {
      ReplaceNode(N, CurDAG->getMachineNode(SH::MOVRT, DL, MVT::i32,
                                            N->getOperand(0)));
      return;
    }
    // Else mov #-1,rn; negc rn,rn (rn = 0 - rn - T).
    SDValue M1(CurDAG->getMachineNode(
                   SH::MOVri, DL, MVT::i32,
                   CurDAG->getSignedTargetConstant(-1, DL, MVT::i32)),
               0);
    ReplaceNode(N, CurDAG->getMachineNode(SH::NEGC, DL, MVT::i32, M1,
                                          N->getOperand(0)));
    return;
  }
  default:
    break;
  }
  SelectCode(N);
}

/// Make the instruction selector.
FunctionPass *llvm::createSuperHISelDag(SuperHTargetMachine &TM,
                                        CodeGenOptLevel OptLevel) {
  return new SuperHDAGToDAGISelLegacy(TM, OptLevel);
}
