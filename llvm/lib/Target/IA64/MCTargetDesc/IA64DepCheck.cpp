//===-- IA64DepCheck.cpp - IA-64 dependency violation checker -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The rules come from the instruction-group rules of the Itanium
// architecture. The exceptions are the ones that the architecture gives for
// compares and branches, parallel compares, moves to branch registers and
// the FP status flags.
//
//===----------------------------------------------------------------------===//

#include "IA64DepCheck.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/bit.h"
#include "llvm/ADT/StringSwitch.h"

using namespace llvm;
using namespace llvm::IA64;

/// True if \p R is a register that always holds the same value (r0, f0, f1,
/// p0): its reads and writes never conflict.
static bool isConstantReg(ResRef R) {
  switch (resClass(R)) {
  case ResClass::GR:
  case ResClass::PR:
    return resNum(R) == 0;
  case ResClass::FR:
    return resNum(R) <= 1;
  default:
    return false;
  }
}

/// Add \p R to \p List with the resources that it implies: the RSE state for
/// ar.bsp, ar.bspstore and ar.rnat, and the status flags for ar.fpsr.
template <typename ListT> static void addRes(ListT &List, ResRef R) {
  if (isConstantReg(R))
    return;
  List.push_back(R);
  if (resClass(R) != ResClass::AR)
    return;
  unsigned N = resNum(R);
  if (N == ARBSP || N == ARBSPStore || N == ARRNAT)
    List.push_back(makeRes(ResClass::RSE, 0));
  else if (N == ARFPSR)
    List.push_back(makeRes(ResClass::Flags, 0));
}

/// Add a read of \p R and of the resources that it implies.
void DepInfo::read(ResRef R) { addRes(Reads, R); }

/// Add a write of \p R and of the resources that it implies.
void DepInfo::write(ResRef R) { addRes(Writes, R); }

/// True if \p Mn (operation \p Op) is an F-unit instruction that does not
/// use the FP status field: the moves, merges, logic operations, class tests
/// and integer multiplies.
static bool isFPNonArith(StringRef Op, StringRef Mn) {
  return StringSwitch<bool>(Op)
             .Cases({"fmerge",   "fmix",   "fsxt",    "fpack", "fswap",
                     "fand",     "fandcm", "for",     "fxor",  "fselect",
                     "fpmerge",  "fclass", "fchkf",   "fsetc", "fclrf",
                     "fabs",     "fneg",   "fnegabs", "fpabs", "fpneg",
                     "fpnegabs", "mov",    "break",   "nop",   "hint",
                     "xma",      "xmpy"},
                    true)
             .Default(false) ||
         Mn.starts_with("fcvt.xf");
}

/// Add the implicit resources of mnemonic \p Mn and set the facts that the
/// exceptions use.
void DepInfo::addImplicit(StringRef Mn, bool IsF) {
  Mnemonic = Mn;
  SmallVector<StringRef, 6> Parts;
  Mn.split(Parts, '.');
  StringRef Op = Parts[0];

  if (QP)
    read(makeRes(ResClass::PR, QP));

  // Branches.
  if (Op == "br" || Op == "brl") {
    IsBranch = true;
    StringRef Kind = Parts.size() > 1 ? Parts[1] : StringRef();
    IsCall = Kind == "call";
    IsReturn = Kind == "ret";
    bool Loop = false;
    if (Kind == "cloop" || Kind == "ctop" || Kind == "cexit") {
      read(makeRes(ResClass::AR, ARLC));
      write(makeRes(ResClass::AR, ARLC));
      Loop = true;
    }
    if (Kind == "ctop" || Kind == "cexit" || Kind == "wtop" ||
        Kind == "wexit") {
      read(makeRes(ResClass::AR, AREC));
      write(makeRes(ResClass::AR, AREC));
      write(makeRes(ResClass::PR, 63));
      Loop = true;
    }
    if (IsCall)
      write(makeRes(ResClass::AR, ARPFS));
    if (IsReturn)
      read(makeRes(ResClass::AR, ARPFS));
    IsIndirectBranch =
        any_of(Reads, [](ResRef R) { return resClass(R) == ResClass::BR; });
    // An always-taken branch ends the path: the instructions after it in
    // the group run only after a jump to a label.
    EndsPath = !Loop && !QP;
    return;
  }

  // The predicate writers.
  bool WritesPR =
      any_of(Writes, [](ResRef R) { return resClass(R) == ResClass::PR; });
  IsIntPredWriter = WritesPR && !IsF;
  if (StringSwitch<bool>(Op)
          .Cases({"cmp", "cmp4", "tbit", "tnat", "tf", "fcmp", "fclass"}, true)
          .Default(false)) {
    for (size_t I = 1, E = Parts.size(); I != E; ++I) {
      StringRef C = Parts[I];
      StringRef Next = I + 1 < E ? Parts[I + 1] : StringRef();
      if (C == "unc") {
        Unc = true;
      } else if (C == "and" || C == "andcm") {
        bool Mixed = Next == "orcm";
        Par1 = Mixed ? ParType::AndOrcm1 : ParType::And;
        Par2 = Mixed ? ParType::AndOrcm2 : ParType::And;
        break;
      } else if (C == "or" || C == "orcm") {
        bool Mixed = Next == "andcm";
        Par1 = Mixed ? ParType::OrAndcm1 : ParType::Or;
        Par2 = Mixed ? ParType::OrAndcm2 : ParType::Or;
        break;
      }
    }
    MakesPair = Par1 == ParType::None;
  }

  // Moves with special rules.
  if (Op == "mov" || Op == "mov.i" || Op == "mov.m") {
    for (ResRef R : Writes) {
      IsMovToBR |= resClass(R) == ResClass::BR;
      IsMovToPFS |= R == makeRes(ResClass::AR, ARPFS);
      IsMovToPR |= resClass(R) == ResClass::PR;
    }
  }

  // The other implicit resources.
  if (Op.starts_with("cmpxchg")) {
    read(makeRes(ResClass::AR, ARCCV));
  } else if (Op == "cmp8xchg16") {
    read(makeRes(ResClass::AR, ARCCV));
    read(makeRes(ResClass::AR, ARCSD));
  } else if (Mn.starts_with("st8.spill")) {
    write(makeRes(ResClass::AR, ARUNAT));
  } else if (Mn.starts_with("ld8.fill")) {
    read(makeRes(ResClass::AR, ARUNAT));
  } else if (Op == "flushrs" || Op == "loadrs" || Op == "cover") {
    write(makeRes(ResClass::RSE, 0));
  } else if (Op == "sum" || Op == "rum" || Op == "ssm" || Op == "rsm") {
    write(makeRes(ResClass::PSR, 0));
  } else if (Op == "fchkf") {
    read(makeRes(ResClass::AR, ARFPSR));
  } else if (IsF && !isFPNonArith(Op, Mn)) {
    // The controls of ar.fpsr (and the status field) come in; the flags go
    // out.
    IsFPArith = true;
    Reads.push_back(makeRes(ResClass::AR, ARFPSR));
    write(makeRes(ResClass::Flags, 0));
  }
}

/// Return the assembly name of resource \p R for the messages.
std::string IA64::resName(ResRef R) {
  unsigned N = resNum(R);
  switch (resClass(R)) {
  case ResClass::GR:
    return "r" + std::to_string(N);
  case ResClass::FR:
    return "f" + std::to_string(N);
  case ResClass::PR:
    return "p" + std::to_string(N);
  case ResClass::BR:
    return "b" + std::to_string(N);
  case ResClass::AR: {
    StringRef Name;
    switch (N) {
    case ARBSP:
      Name = "ar.bsp";
      break;
    case ARBSPStore:
      Name = "ar.bspstore";
      break;
    case ARRNAT:
      Name = "ar.rnat";
      break;
    case ARCSD:
      Name = "ar.csd";
      break;
    case ARCCV:
      Name = "ar.ccv";
      break;
    case ARUNAT:
      Name = "ar.unat";
      break;
    case ARFPSR:
      Name = "ar.fpsr";
      break;
    case ARPFS:
      Name = "ar.pfs";
      break;
    case ARLC:
      Name = "ar.lc";
      break;
    case AREC:
      Name = "ar.ec";
      break;
    default:
      return "ar" + std::to_string(N);
    }
    return Name.str();
  }
  case ResClass::CR:
    return "cr" + std::to_string(N);
  case ResClass::Ind: {
    static const char *const Files[] = {"rr",   "dbr", "ibr", "pkr",
                                        "pmc",  "pmd", "msr", "cpuid",
                                        "dahr", "itr", "dtr"};
    return std::string(N < std::size(Files) ? Files[N] : "?") + "[]";
  }
  case ResClass::PSR:
    return "psr";
  case ResClass::RSE:
    return "the register stack";
  case ResClass::Flags:
    return "the ar.fpsr flags";
  }
  return "?";
}

/// The parallel type of the write of predicate \p P by \p D.
static ParType parTypeOf(const DepInfo &D, unsigned P) {
  if (P == D.P1)
    return D.Par1;
  if (P == D.P2)
    return D.Par2;
  return ParType::None;
}

/// True if the architecture allows the conflict of \p Old and \p New on
/// \p R in one group.
bool DepTracker::isAllowed(const DepInfo &Old, const DepInfo &New, ResRef R,
                           bool IsWAW) {
  ResClass C = resClass(R);
  if (!IsWAW) {
    // A compare (not an FP one) and a branch on its result.
    if (C == ResClass::PR && New.IsBranch && Old.IsIntPredWriter)
      return true;
    // A move to a branch register and a branch through it.
    if (C == ResClass::BR && Old.IsMovToBR && New.IsIndirectBranch)
      return true;
    // A move to ar.pfs and a return.
    if (R == makeRes(ResClass::AR, ARPFS) && Old.IsMovToPFS && New.IsReturn)
      return true;
    return false;
  }
  // Parallel compares of the same type.
  if (C == ResClass::PR) {
    ParType A = parTypeOf(Old, resNum(R)), B = parTypeOf(New, resNum(R));
    return A != ParType::None && A == B;
  }
  // FP operations accumulate the status flags.
  if (C == ResClass::Flags)
    return Old.IsFPArith && New.IsFPArith;
  // Two moves to ar.pfs: GNU as allows them.
  if (R == makeRes(ResClass::AR, ARPFS))
    return Old.IsMovToPFS && New.IsMovToPFS;
  return false;
}

/// Return the first conflict of \p New with the instructions of the group.
std::optional<DepConflict> DepTracker::check(const DepInfo &New) const {
  for (const DepInfo &Old : Group) {
    // Instructions on complementary predicates never both execute. But an
    // unc compare writes its targets also when its predicate is 0.
    bool Mutex = isMutex(Old.QP, New.QP);
    auto Skip = [&](ResRef R, bool IsWAW) {
      if (!Mutex)
        return false;
      if (resClass(R) != ResClass::PR)
        return true;
      return !Old.Unc && !(IsWAW && New.Unc);
    };
    auto Make = [&](bool IsWAW, ResRef R) {
      return DepConflict{IsWAW, R, Old.Mnemonic, Old.Loc,
                         Old.QP != 0 || New.QP != 0};
    };
    for (ResRef R : New.Reads)
      if (is_contained(Old.Writes, R) && !Skip(R, false) &&
          !isAllowed(Old, New, R, false))
        return Make(false, R);
    for (ResRef R : New.Writes)
      if (is_contained(Old.Writes, R) && !Skip(R, true) &&
          !isAllowed(Old, New, R, true))
        return Make(true, R);
  }
  return std::nullopt;
}

/// Remove all relations of predicate \p P.
void DepTracker::clearRelations(unsigned P) {
  uint64_t M = Mutex[P];
  Mutex[P] = 0;
  while (M) {
    unsigned Q = llvm::countr_zero(M);
    M &= M - 1;
    Mutex[Q] &= ~(uint64_t(1) << P);
  }
}

/// Make predicates \p A and \p B complementary.
void DepTracker::setMutex(unsigned A, unsigned B) {
  if (!A || !B || A == B)
    return;
  Mutex[A] |= uint64_t(1) << B;
  Mutex[B] |= uint64_t(1) << A;
}

/// Forget all predicate relations at the start of a path.
void DepTracker::startPath() {
  std::fill(std::begin(Mutex), std::end(Mutex), 0);
}

/// Add \p New to the group and update the predicate relations.
void DepTracker::add(const DepInfo &New) {
  // A plain compare keeps its targets complementary. Under a predicate it
  // does so only if they were complementary before, or if it is unc.
  bool WasPair = isMutex(New.P1, New.P2);
  for (ResRef R : New.Writes)
    if (resClass(R) == ResClass::PR)
      clearRelations(resNum(R));
  if (New.MakesPair && (New.Unc || !New.QP || WasPair))
    setMutex(New.P1, New.P2);
  // GNU as forgets all relations at a move to the predicates, whatever its
  // mask.
  if (New.IsMovToPR)
    std::fill(std::begin(Mutex), std::end(Mutex), 0);

  if (!New.EndsPath) {
    Group.push_back(New);
    // After a predicated branch, the next instruction runs only if the
    // branch was not taken: its predicate is 0, and the instructions on that
    // predicate (the branch too) did nothing.
    // An instruction that comes before a write of the predicate can have
    // seen it as 1, so it stays.
    if (New.IsBranch && New.QP) {
      ResRef QPRes = makeRes(ResClass::PR, New.QP);
      bool Written = false;
      for (size_t I = Group.size(); I-- != 0;) {
        Written |= is_contained(Group[I].Writes, QPRes);
        if (Group[I].QP == New.QP && !Written)
          Group.erase(Group.begin() + I);
      }
    }
    if (New.IsCall)
      for (unsigned P = 6; P <= 15; ++P)
        clearRelations(P);
    // GNU as forgets the relations after a return with a predicate.
    if (New.IsReturn)
      std::fill(std::begin(Mutex), std::end(Mutex), 0);
    return;
  }
  Group.clear();
  // A jump to a label forgets the relations, as at the label. GNU as keeps
  // them after a return.
  if (!New.IsCall && !New.IsReturn) {
    std::fill(std::begin(Mutex), std::end(Mutex), 0);
    return;
  }
  if (!New.IsCall)
    return;
  // A call can change the scratch predicates p6-p15.
  for (unsigned P = 6; P <= 15; ++P)
    clearRelations(P);
}
