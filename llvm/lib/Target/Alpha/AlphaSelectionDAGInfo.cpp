//===-- AlphaSelectionDAGInfo.cpp - Alpha SelectionDAG info ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "AlphaSelectionDAGInfo.h"

#define GET_SDNODE_DESC
#include "AlphaGenSDNodeInfo.inc"

using namespace llvm;

/// Make the information from the TableGen tables.
AlphaSelectionDAGInfo::AlphaSelectionDAGInfo()
    : SelectionDAGGenTargetInfo(AlphaGenSDNodeInfo) {}

/// Destroy the information.
AlphaSelectionDAGInfo::~AlphaSelectionDAGInfo() = default;
