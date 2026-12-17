//===-- AlphaSelectionDAGInfo.h - Alpha SelectionDAG info -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the Alpha target nodes of the SelectionDAG. TableGen makes
// the node enumeration and the node descriptions from AlphaPatterns.td.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_ALPHA_ALPHASELECTIONDAGINFO_H
#define LLVM_LIB_TARGET_ALPHA_ALPHASELECTIONDAGINFO_H

#include "llvm/CodeGen/SelectionDAGTargetInfo.h"

#define GET_SDNODE_ENUM
#include "AlphaGenSDNodeInfo.inc"

namespace llvm {

/// The descriptions of the Alpha target nodes.
class AlphaSelectionDAGInfo : public SelectionDAGGenTargetInfo {
public:
  /// Make the information from the TableGen tables.
  AlphaSelectionDAGInfo();
  ~AlphaSelectionDAGInfo() override;
};

} // namespace llvm

#endif // LLVM_LIB_TARGET_ALPHA_ALPHASELECTIONDAGINFO_H
