//===-- SuperHSelectionDAGInfo.cpp - SuperH SelectionDAG info -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SuperHSelectionDAGInfo.h"

#define GET_SDNODE_DESC
#include "SuperHGenSDNodeInfo.inc"

using namespace llvm;

/// Make the node descriptions from the TableGen tables.
SuperHSelectionDAGInfo::SuperHSelectionDAGInfo()
    : SelectionDAGGenTargetInfo(SuperHGenSDNodeInfo) {}

SuperHSelectionDAGInfo::~SuperHSelectionDAGInfo() = default;
