//===-- SuperHConstantPoolValue.h - SuperH constant pool values -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the constant pool entries that are not IR constants: the
// address of an external symbol, of a jump table, or of a basic block.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_SUPERHCONSTANTPOOLVALUE_H
#define LLVM_LIB_TARGET_SUPERH_SUPERHCONSTANTPOOLVALUE_H

#include "llvm/ADT/StringRef.h"
#include "llvm/CodeGen/MachineConstantPool.h"
#include <string>

namespace llvm {

class LLVMContext;
class MachineBasicBlock;

/// A 4-byte constant pool entry that holds an address.
class SuperHConstantPoolValue : public MachineConstantPoolValue {
public:
  enum KindTy { Symbol, JumpTable, Block };

private:
  KindTy Kind;
  std::string Sym;
  int JTI = -1;
  const MachineBasicBlock *MBB = nullptr;

  SuperHConstantPoolValue(LLVMContext &C, KindTy Kind);

public:
  /// Make an entry that holds the address of an external symbol.
  static SuperHConstantPoolValue *createSymbol(LLVMContext &C, StringRef Sym);
  /// Make an entry that holds the address of jump table JTI.
  static SuperHConstantPoolValue *createJumpTable(LLVMContext &C, int JTI);
  /// Make an entry that holds the address of a basic block.
  static SuperHConstantPoolValue *createBlock(LLVMContext &C,
                                              const MachineBasicBlock *MBB);

  KindTy getKind() const { return Kind; }
  StringRef getSymbol() const { return Sym; }
  int getJumpTableIndex() const { return JTI; }
  const MachineBasicBlock *getBlock() const { return MBB; }

  /// Return the index of an equal entry in the pool, or -1.
  int getExistingMachineCPValue(MachineConstantPool *CP,
                                Align Alignment) override;

  /// Add the fields that make two entries equal.
  void addSelectionDAGCSEId(FoldingSetNodeID &ID) override;

  /// Print the entry.
  void print(raw_ostream &O) const override;

  /// Return true if the entry is equal to Other.
  bool equals(const SuperHConstantPoolValue *Other) const;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_SUPERHCONSTANTPOOLVALUE_H
