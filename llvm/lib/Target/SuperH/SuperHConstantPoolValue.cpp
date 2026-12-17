//===-- SuperHConstantPoolValue.cpp - SuperH constant pool values ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SuperHConstantPoolValue.h"
#include "llvm/ADT/FoldingSet.h"
#include "llvm/CodeGen/MachineBasicBlock.h"
#include "llvm/IR/Type.h"
#include "llvm/Support/raw_ostream.h"

using namespace llvm;

/// Make an entry of a 32-bit pointer type.
SuperHConstantPoolValue::SuperHConstantPoolValue(LLVMContext &C, KindTy Kind)
    : MachineConstantPoolValue(PointerType::get(C, 0)), Kind(Kind) {}

/// Make an entry that holds the address of an external symbol.
SuperHConstantPoolValue *SuperHConstantPoolValue::createSymbol(LLVMContext &C,
                                                               StringRef Sym) {
  auto *V = new SuperHConstantPoolValue(C, Symbol);
  V->Sym = Sym.str();
  return V;
}

/// Make an entry that holds the address of jump table JTI.
SuperHConstantPoolValue *
SuperHConstantPoolValue::createJumpTable(LLVMContext &C, int JTI) {
  auto *V = new SuperHConstantPoolValue(C, JumpTable);
  V->JTI = JTI;
  return V;
}

/// Make an entry that holds the address of a basic block.
SuperHConstantPoolValue *
SuperHConstantPoolValue::createBlock(LLVMContext &C,
                                     const MachineBasicBlock *MBB) {
  auto *V = new SuperHConstantPoolValue(C, Block);
  V->MBB = MBB;
  return V;
}

/// Return true if the entry is equal to Other.
bool SuperHConstantPoolValue::equals(
    const SuperHConstantPoolValue *Other) const {
  return Kind == Other->Kind && Sym == Other->Sym && JTI == Other->JTI &&
         MBB == Other->MBB;
}

/// Return the index of an equal entry in the pool, or -1.
int SuperHConstantPoolValue::getExistingMachineCPValue(MachineConstantPool *CP,
                                                       Align Alignment) {
  const std::vector<MachineConstantPoolEntry> &Constants = CP->getConstants();
  for (unsigned I = 0, E = Constants.size(); I != E; ++I) {
    if (!Constants[I].isMachineConstantPoolEntry() ||
        Constants[I].getAlign() < Alignment)
      continue;
    auto *V =
        static_cast<SuperHConstantPoolValue *>(Constants[I].Val.MachineCPVal);
    if (equals(V))
      return I;
  }
  return -1;
}

/// Add the fields that make two entries equal.
void SuperHConstantPoolValue::addSelectionDAGCSEId(FoldingSetNodeID &ID) {
  ID.AddInteger(Kind);
  ID.AddString(Sym);
  ID.AddInteger(JTI);
  ID.AddPointer(MBB);
}

/// Print the entry.
void SuperHConstantPoolValue::print(raw_ostream &O) const {
  switch (Kind) {
  case Symbol:
    O << Sym;
    break;
  case JumpTable:
    O << "jump-table#" << JTI;
    break;
  case Block:
    O << "%bb." << MBB->getNumber();
    break;
  }
}
