//===- Directives.h ---------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_OMF_DIRECTIVES_H
#define LLD_OMF_DIRECTIVES_H

#include "lld/Common/LLVM.h"
#include "llvm/ADT/SmallVector.h"

namespace lld::omf {
/// Expand the response files (@file) of a command line, and change the
/// directives of the Watcom linkers in it into omf-ld options.
///
/// \param args The command line without the program name. Changed in place.
void expandArgs(llvm::SmallVectorImpl<const char *> &args);

/// Get the NE segment flags of a segment attribute word of the Watcom
/// linkers, such as "preload" or "moveable".
///
/// \param word  The attribute, or an abbreviation of it.
/// \param set   Set to the flags that the attribute sets.
/// \param clear Set to the flags that the attribute clears.
/// \returns False if the word is not an attribute.
bool segmentAttribute(llvm::StringRef word, uint16_t &set, uint16_t &clear);
} // namespace lld::omf

#endif
