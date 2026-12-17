//===-- IA64DepCheck.h - IA-64 dependency violation checker -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The instructions of one IA-64 instruction group execute as if in parallel.
// Thus an instruction must not read a resource that an earlier instruction
// of the same group writes (RAW), and two instructions of a group must not
// write the same resource (WAW). The architecture gives some exceptions,
// such as a compare and a branch on its predicate.
//
// DepInfo holds the resources that one instruction reads and writes.
// DepTracker keeps the writes of the open group and the mutual exclusion of
// the predicates, and finds the first conflict of a new instruction. The
// assembly parser uses it to give warnings (explicit mode) or to put a stop
// before the instruction (auto mode).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64DEPCHECK_H
#define LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64DEPCHECK_H

#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/SMLoc.h"
#include <cstdint>
#include <optional>
#include <string>

namespace llvm {
namespace IA64 {

/// A class of resources. A resource is a class and a number.
enum class ResClass : uint8_t {
  GR,    // General registers r0-r127.
  FR,    // FP registers f0-f127.
  PR,    // Predicate registers p0-p63.
  BR,    // Branch registers b0-b7.
  AR,    // Application registers ar0-ar127.
  CR,    // Control registers cr0-cr127.
  Ind,   // Indirect register files (IndFile gives the number).
  PSR,   // The processor status register (number 0).
  RSE,   // The register stack engine state (number 0).
  Flags, // The status flags of ar.fpsr (number 0).
};

/// The indirect register files.
enum IndFile : uint8_t {
  IndRR,
  IndDBR,
  IndIBR,
  IndPKR,
  IndPMC,
  IndPMD,
  IndMSR,
  IndCPUID,
  IndDAHR,
  IndITR,
  IndDTR,
};

/// One resource: the class in the high byte, the number in the low byte.
using ResRef = uint16_t;

/// Make the resource \p Num of class \p C.
constexpr ResRef makeRes(ResClass C, unsigned Num) {
  return ResRef(unsigned(C) << 8 | (Num & 0xff));
}
/// The class of resource \p R.
constexpr ResClass resClass(ResRef R) { return ResClass(R >> 8); }
/// The number of resource \p R.
constexpr unsigned resNum(ResRef R) { return R & 0xff; }

/// The application registers that have special rules.
enum : unsigned {
  ARBSP = 17,
  ARBSPStore = 18,
  ARRNAT = 19,
  ARCSD = 25,
  ARCCV = 32,
  ARUNAT = 36,
  ARFPSR = 40,
  ARPFS = 64,
  ARLC = 65,
  AREC = 66,
};

/// The role of a predicate target of a parallel compare: and (also andcm),
/// or (also orcm), or the first or second target of or.andcm and and.orcm.
/// Compares can write one predicate in a group only in the same role.
enum class ParType : uint8_t {
  None,
  And,
  Or,
  OrAndcm1,
  OrAndcm2,
  AndOrcm1,
  AndOrcm2
};

/// The resources of one instruction and the facts that the exceptions use.
struct DepInfo {
  /// The mnemonic, for the messages.
  StringRef Mnemonic;
  /// The location of the instruction, for the messages.
  SMLoc Loc;
  /// The qualifying predicate.
  unsigned QP = 0;
  SmallVector<ResRef, 8> Reads;
  SmallVector<ResRef, 4> Writes;
  /// The predicate targets and their parallel roles, for compares.
  unsigned P1 = 0, P2 = 0;
  ParType Par1 = ParType::None, Par2 = ParType::None;
  /// A compare that makes P1 and P2 complements (no parallel type).
  bool MakesPair = false;
  /// The compare type is unc: P1 and P2 are written also when QP is 0.
  bool Unc = false;
  /// A branch (B unit or brl).
  bool IsBranch = false;
  /// A branch through a branch register.
  bool IsIndirectBranch = false;
  /// A return (br.ret).
  bool IsReturn = false;
  /// A call (br.call or brl.call).
  bool IsCall = false;
  /// A branch that is always taken (no counted loop and QP is p0).
  bool EndsPath = false;
  /// Writes predicates and is not on the F unit (cmp, tbit, tnat, tf,
  /// mov pr).
  bool IsIntPredWriter = false;
  /// mov to a branch register.
  bool IsMovToBR = false;
  /// mov to ar.pfs.
  bool IsMovToPFS = false;
  /// mov to pr or pr.rot.
  bool IsMovToPR = false;
  /// An FP operation that reads the controls of ar.fpsr and sets its flags.
  bool IsFPArith = false;

  /// Add a read of \p R, unless \p R is a constant register.
  void read(ResRef R);
  /// Add a write of \p R, unless \p R is a constant register.
  void write(ResRef R);
  /// Add the reads and writes that follow from the mnemonic \p Mn, whose
  /// unit is the F unit if \p IsF, and set the facts of the exceptions.
  void addImplicit(StringRef Mn, bool IsF);
};

/// A dependency violation.
struct DepConflict {
  /// RAW or WAW.
  bool IsWAW;
  /// The resource.
  ResRef Res;
  /// The earlier instruction of the group.
  StringRef OtherMnemonic;
  SMLoc OtherLoc;
  /// Either instruction has a qualifying predicate.
  bool Predicated;
};

/// Return the name of resource \p R, such as "r2", "ar.lc" or "rr[]".
std::string resName(ResRef R);

/// The instruction group and the predicate relations of the assembler.
class DepTracker {
  /// The instructions of the open group.
  SmallVector<DepInfo, 16> Group;
  /// Mutex[P] has bit Q set if P and Q are never both 1.
  uint64_t Mutex[64] = {};

  /// Remove the relations of predicate \p P.
  void clearRelations(unsigned P);
  /// True if a conflict of \p Old and \p New on \p R is allowed.
  static bool isAllowed(const DepInfo &Old, const DepInfo &New, ResRef R,
                        bool IsWAW);

public:
  /// Return the first conflict of \p New with the open group.
  std::optional<DepConflict> check(const DepInfo &New) const;
  /// Add \p New to the open group and update the predicate relations.
  void add(const DepInfo &New);
  /// End the open group (a stop).
  void endGroup() { Group.clear(); }
  /// Start a new path (a label): forget the predicate relations. The group
  /// continues: a stop ends it.
  void startPath();
  /// Make predicates \p A and \p B mutually exclusive (.pred.rel "mutex").
  void setMutex(unsigned A, unsigned B);
  /// Forget the relations of predicate \p P (.pred.rel "clear").
  void forget(unsigned P) { clearRelations(P); }
  /// True if \p A and \p B are mutually exclusive.
  bool isMutex(unsigned A, unsigned B) const {
    return A && B && (Mutex[A] >> B & 1);
  }
};

} // namespace IA64
} // namespace llvm

#endif // LLVM_LIB_TARGET_IA64_MCTARGETDESC_IA64DEPCHECK_H
