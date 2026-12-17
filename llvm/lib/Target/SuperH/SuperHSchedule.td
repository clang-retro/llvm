//===-- SuperHSchedule.td - SuperH scheduling model --------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The scheduling model of the SH-4. The SH-4 issues two instructions in a
// clock when they are in different groups.
//
//===----------------------------------------------------------------------===//

def SH4Model : SchedMachineModel {
  let IssueWidth = 2;
  let MicroOpBufferSize = 0;
  let LoadLatency = 2;
  let MispredictPenalty = 2;
  let CompleteModel = 0;
  let PostRAScheduler = 1;
}
