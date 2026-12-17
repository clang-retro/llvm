//===- PPCWinCOFFStreamer.cpp - COFF streamer for Windows NT on PowerPC ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The COFF object streamer for Windows NT on PowerPC. It is the generic COFF
// streamer: the target code needs no special directives.
//
//===----------------------------------------------------------------------===//

#include "PPCMCTargetDesc.h"
#include "llvm/MC/MCAsmBackend.h"
#include "llvm/MC/MCCodeEmitter.h"
#include "llvm/MC/MCObjectWriter.h"
#include "llvm/MC/MCWinCOFFStreamer.h"

using namespace llvm;

/// Make the COFF object streamer for Windows NT on PowerPC.
MCStreamer *llvm::createPPCWinCOFFStreamer(
    MCContext &C, std::unique_ptr<MCAsmBackend> &&AB,
    std::unique_ptr<MCObjectWriter> &&OW, std::unique_ptr<MCCodeEmitter> &&CE) {
  return new MCWinCOFFStreamer(C, std::move(AB), std::move(CE), std::move(OW));
}
