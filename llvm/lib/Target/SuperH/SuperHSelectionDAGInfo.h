//===-- SuperHSelectionDAGInfo.h - SuperH SelectionDAG info -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH SelectionDAG nodes. TableGen makes the node
// descriptions from SuperHInstrInfo.td.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_SUPERH_SUPERHSELECTIONDAGINFO_H
#define LLVM_LIB_TARGET_SUPERH_SUPERHSELECTIONDAGINFO_H

#include "llvm/CodeGen/SelectionDAGTargetInfo.h"

#define GET_SDNODE_ENUM
#include "SuperHGenSDNodeInfo.inc"

namespace llvm {

/// The SelectionDAG node descriptions of SuperH.
class SuperHSelectionDAGInfo : public SelectionDAGGenTargetInfo {
public:
  /// Make the node descriptions from the TableGen tables.
  SuperHSelectionDAGInfo();

  ~SuperHSelectionDAGInfo() override;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_SUPERH_SUPERHSELECTIONDAGINFO_H
