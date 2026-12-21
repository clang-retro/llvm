//===-- IA64UnwindInfo.h - IA-64 unwind descriptors -------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The unwind information of one procedure. The unwind directives (.prologue,
// .save, .fframe, .vframe, .spillsp, .spillpsp, .body, .restore, .label_state,
// .copy_state) become events.
// Each event gets the slot of the instruction that follows it. At .endp the
// events become the unwind descriptors of the software conventions
// (prologue and body regions), in the format of GNU as.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64UNWINDINFO_H
#define LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64UNWINDINFO_H

#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include <cstdint>
#include <optional>
#include <string>

namespace llvm {
namespace IA64 {

/// A register that '.save' records. The value is the 'r' field of the P7
/// "when" descriptor of the register.
enum class UnwindSaved : uint8_t {
  RP = 4,
  PFS = 6,
  Preds = 8,
  LC = 10,
  UNAT = 12,
  FPSR = 14,
};

/// Get the register that '.save' names with \p Name (ar.pfs, rp, pr, ar.lc,
/// ar.unat or ar.fpsr).
std::optional<UnwindSaved> parseUnwindSaved(StringRef Name);

/// The unwind events of one procedure, in their order.
class UnwindProc {
public:
  enum class EventKind : uint8_t {
    Prologue,
    Body,
    Save,
    FFrame,
    Restore,
    LabelState,
    CopyState,
    VFrame,
    Spill,
  };

private:
  struct Event {
    EventKind Kind;
    UnwindSaved Saved;
    /// The general register of Save, VFrame and Spill, the size of FFrame,
    /// the epilogue count of Restore, the label of LabelState and CopyState.
    uint64_t Value;
    /// The offset of Spill, as the directive gives it.
    int64_t Offset;
    /// Spill: the offset is from psp (.spillpsp), not from sp (.spillsp).
    bool PSPRel;
    /// The sequence number of the instruction that follows the event.
    uint64_t Seq;
    /// The slot of that instruction, from the start of the procedure.
    uint64_t Time = 0;
  };
  SmallVector<Event, 16> Events;
  /// The first event that has no time yet.
  size_t FirstUnresolved = 0;
  /// True if an event starts a region.
  bool HasRegion = false;

public:
  /// Record event \p Kind before the instruction with sequence number
  /// \p Seq.
  void addEvent(EventKind Kind, uint64_t Seq, uint64_t Value = 0,
                UnwindSaved Saved = UnwindSaved::PFS, int64_t Offset = 0,
                bool PSPRel = false);

  /// True if the procedure has a region, so it needs an unwind entry.
  /// GNU as writes no entry for a procedure without unwind directives.
  bool hasRegion() const { return HasRegion; }

  /// Give times to the events before the instruction with sequence number
  /// \p Seq, which is in slot \p Slot. \p Point is the slot after the
  /// previous instruction. The instructions come in sequence order.
  ///
  /// As in GNU as, a region starts at \p Point, not at \p Slot: the nops
  /// between the two instructions are in the new region. The events before
  /// a region event also get \p Point; the other events get \p Slot.
  void resolve(uint64_t Seq, uint64_t Point, uint64_t Slot);

  /// Write the unwind information block of a procedure that is \p EndSlot
  /// slots long: the header, the descriptors and the padding to 8 bytes.
  /// With \p HasPersonality, the header has the E and U handler flags, and
  /// the personality routine must follow the block. Return an error
  /// message, or an empty string.
  std::string encode(uint64_t EndSlot, bool HasPersonality,
                     SmallVectorImpl<uint8_t> &Out);
};

} // namespace IA64
} // namespace llvm

#endif // LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64UNWINDINFO_H
