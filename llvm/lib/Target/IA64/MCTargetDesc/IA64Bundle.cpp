//===-- IA64Bundle.cpp - IA-64 bundle templates ---------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The bundle templates of the packer. Templates 0x06, 0x07, 0x14, 0x15, 0x1a
// and 0x1b are reserved, and the table does not have them.
//
//===----------------------------------------------------------------------===//

#include "IA64Bundle.h"
#include "llvm/Support/ErrorHandling.h"

using namespace llvm;
using namespace llvm::IA64;

static const BundleTemplate Templates[] = {
    {0x00, {UnitM, UnitI, UnitI}, 0},   {0x01, {UnitM, UnitI, UnitI}, 4},
    {0x02, {UnitM, UnitI, UnitI}, 2},   {0x03, {UnitM, UnitI, UnitI}, 6},
    {0x04, {UnitM, UnitLX, UnitLX}, 0}, {0x05, {UnitM, UnitLX, UnitLX}, 4},
    {0x08, {UnitM, UnitM, UnitI}, 0},   {0x09, {UnitM, UnitM, UnitI}, 4},
    {0x0a, {UnitM, UnitM, UnitI}, 1},   {0x0b, {UnitM, UnitM, UnitI}, 5},
    {0x0c, {UnitM, UnitF, UnitI}, 0},   {0x0d, {UnitM, UnitF, UnitI}, 4},
    {0x0e, {UnitM, UnitM, UnitF}, 0},   {0x0f, {UnitM, UnitM, UnitF}, 4},
    {0x10, {UnitM, UnitI, UnitB}, 0},   {0x11, {UnitM, UnitI, UnitB}, 4},
    {0x12, {UnitM, UnitB, UnitB}, 0},   {0x13, {UnitM, UnitB, UnitB}, 4},
    {0x16, {UnitB, UnitB, UnitB}, 0},   {0x17, {UnitB, UnitB, UnitB}, 4},
    {0x18, {UnitM, UnitM, UnitB}, 0},   {0x19, {UnitM, UnitM, UnitB}, 4},
    {0x1c, {UnitM, UnitF, UnitB}, 0},   {0x1d, {UnitM, UnitF, UnitB}, 4},
};

/// Return the table of the templates that the packer uses.
ArrayRef<BundleTemplate> llvm::IA64::getTemplates() { return Templates; }

/// Find the template with the same slots as \p T and a stop at its end.
const BundleTemplate &llvm::IA64::withEndStop(const BundleTemplate &T) {
  for (const BundleTemplate &U : Templates)
    if (U.Stops == (T.Stops | 4) && U.Slots[0] == T.Slots[0] &&
        U.Slots[1] == T.Slots[1] && U.Slots[2] == T.Slots[2])
      return U;
  llvm_unreachable("each template has a form with a stop at its end");
}
