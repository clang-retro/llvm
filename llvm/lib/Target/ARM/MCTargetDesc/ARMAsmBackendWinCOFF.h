//===-- ARMAsmBackendWinCOFF.h - ARM Asm Backend WinCOFF --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_ARM_MCTARGETDESC_ARMASMBACKENDWINCOFF_H
#define LLVM_LIB_TARGET_ARM_MCTARGETDESC_ARMASMBACKENDWINCOFF_H

#include "ARMAsmBackend.h"
#include "llvm/MC/MCObjectWriter.h"

namespace llvm {
class ARMAsmBackendWinCOFF : public ARMAsmBackend {
  bool IsWinCE;

public:
  /// Makes the back end for Windows NT on ARM, or for Windows CE when
  /// \p IsWinCE is true.
  ARMAsmBackendWinCOFF(const Target &T, bool IsWinCE)
      : ARMAsmBackend(T, llvm::endianness::little), IsWinCE(IsWinCE) {}
  std::unique_ptr<MCObjectTargetWriter>
  createObjectTargetWriter() const override {
    return createARMWinCOFFObjectWriter(IsWinCE);
  }
};
} // namespace llvm

#endif // LLVM_LIB_TARGET_ARM_MCTARGETDESC_ARMASMBACKENDWINCOFF_H
