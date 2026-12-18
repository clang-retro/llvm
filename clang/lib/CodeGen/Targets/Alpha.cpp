//===- Alpha.cpp - DEC Alpha ABI implementation ---------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the DEC Alpha calling standard as Windows NT uses it.
// The back end assigns the registers (see AlphaCallingConv.td): the first
// six argument slots go in a0-a5 or f16-f21 by position, the other slots go
// on the stack, and each slot has 8 bytes.
//
// An aggregate goes in slots as if it were in memory, so this file passes it
// as an array of i64. An aggregate result goes in memory. A 32-bit integer is
// always sign-extended to 64 bits, also when it is unsigned.
//
// va_list is the structure { char *__base; int __offset; }. __base points to
// the saved a0 slot, and the stack arguments follow it. The back end saves
// f16-f21 in the 48 bytes below the saved a0-a5.
//
//===----------------------------------------------------------------------===//

#include "ABIInfoImpl.h"
#include "TargetInfo.h"
#include "clang/CodeGen/CGFunctionInfo.h"

using namespace clang;
using namespace clang::CodeGen;

namespace {

/// The size of an argument slot in bytes.
constexpr unsigned SlotBytes = 8;

/// The size of the register part of the argument area (six slots).
constexpr unsigned RegAreaBytes = 6 * SlotBytes;

/// The DEC Alpha calling standard.
class AlphaABIInfo : public DefaultABIInfo {
public:
  /// Makes the ABI information.
  AlphaABIInfo(CodeGenTypes &CGT) : DefaultABIInfo(CGT) {}

  /// Classifies the result and the arguments.
  void computeInfo(CGFunctionInfo &FI) const override;

  /// Loads the next variable argument.
  RValue EmitVAArg(CodeGenFunction &CGF, Address VAListAddr, QualType Ty,
                   AggValueSlot Slot) const override;

private:
  /// Classifies a result.
  ABIArgInfo classifyReturnType(QualType Ty) const;

  /// Classifies an argument.
  ABIArgInfo classifyArgumentType(QualType Ty) const;

  /// Classifies a scalar result or argument: small integers are extended
  /// to 64 bits by their sign, and 32-bit integers are sign-extended.
  ABIArgInfo classifyScalar(QualType Ty) const;

  /// Returns the address of the slot at Offset. When IsFP is true and the
  /// slot is one of the first six, the address is in the save area of
  /// f16-f21.
  llvm::Value *emitSlotAddress(CodeGenFunction &CGF, llvm::Value *Base,
                               llvm::Value *Offset, bool IsFP) const;

  /// Loads a floating-point value of type FTy from the slot at Offset. A
  /// float in the save area of f16-f21 has the register format (a double),
  /// so it is converted.
  llvm::Value *emitFPSlotLoad(CodeGenFunction &CGF, llvm::Value *Base,
                              llvm::Value *Offset, llvm::Type *FTy) const;
};

} // namespace

ABIArgInfo AlphaABIInfo::classifyScalar(QualType Ty) const {
  if (const auto *ED = Ty->getAsEnumDecl())
    Ty = ED->getIntegerType();
  if (Ty->isIntegralOrEnumerationType()) {
    uint64_t Bits = getContext().getTypeSize(Ty);
    if (Bits < 32)
      return ABIArgInfo::getExtend(Ty);
    if (Bits == 32)
      return ABIArgInfo::getSignExtend(Ty);
  }
  return ABIArgInfo::getDirect();
}

/// Classifies a result. An aggregate goes in memory, and the caller gives
/// its address as a hidden first argument. A complex value goes in f0 and
/// f1, or in v0. Other values go in v0 or f0.
ABIArgInfo AlphaABIInfo::classifyReturnType(QualType Ty) const {
  if (Ty->isVoidType())
    return ABIArgInfo::getIgnore();
  if (Ty->isAnyComplexType())
    return ABIArgInfo::getDirect();
  if (isAggregateTypeForABI(Ty)) {
    if (getContext().getTypeSize(Ty) == 0)
      return ABIArgInfo::getIgnore();
    return getNaturalAlignIndirect(Ty, getDataLayout().getAllocaAddrSpace());
  }
  return classifyScalar(Ty);
}

/// Classifies an argument. An aggregate goes in slots as an array of i64. A
/// C++ type that cannot be copied as bytes goes in memory, and its address
/// goes in a slot.
ABIArgInfo AlphaABIInfo::classifyArgumentType(QualType Ty) const {
  if (CGCXXABI::RecordArgABI RAA = getRecordArgABI(Ty, getCXXABI()))
    return getNaturalAlignIndirect(Ty, getDataLayout().getAllocaAddrSpace(),
                                   RAA == CGCXXABI::RAA_DirectInMemory);
  if (Ty->isAnyComplexType())
    return ABIArgInfo::getDirect();
  if (isAggregateTypeForABI(Ty)) {
    uint64_t Bytes = getContext().getTypeSize(Ty) / 8;
    if (Bytes == 0)
      return ABIArgInfo::getIgnore();
    uint64_t Slots = llvm::alignTo(Bytes, SlotBytes) / SlotBytes;
    return ABIArgInfo::getDirect(llvm::ArrayType::get(
        llvm::Type::getInt64Ty(getVMContext()), Slots));
  }
  return classifyScalar(Ty);
}

void AlphaABIInfo::computeInfo(CGFunctionInfo &FI) const {
  if (!getCXXABI().classifyReturnType(FI))
    FI.getReturnInfo() = classifyReturnType(FI.getReturnType());
  for (CGFunctionInfoArgInfo &I : FI.arguments())
    I.info = classifyArgumentType(I.type);
}

llvm::Value *AlphaABIInfo::emitSlotAddress(CodeGenFunction &CGF,
                                           llvm::Value *Base,
                                           llvm::Value *Offset,
                                           bool IsFP) const {
  CGBuilderTy &B = CGF.Builder;
  if (IsFP) {
    // The f16-f21 save area is 48 bytes below the a0-a5 save area.
    llvm::Value *InRegs = B.CreateICmpSLT(
        Offset, llvm::ConstantInt::get(CGF.Int32Ty, RegAreaBytes), "in_regs");
    Offset = B.CreateSelect(
        InRegs,
        B.CreateSub(Offset, llvm::ConstantInt::get(CGF.Int32Ty, RegAreaBytes)),
        Offset, "fp_offset");
  }
  return B.CreateGEP(CGF.Int8Ty, Base, Offset, "slot");
}

llvm::Value *AlphaABIInfo::emitFPSlotLoad(CodeGenFunction &CGF,
                                          llvm::Value *Base,
                                          llvm::Value *Offset,
                                          llvm::Type *FTy) const {
  CGBuilderTy &B = CGF.Builder;
  CharUnits Align = CharUnits::fromQuantity(SlotBytes);
  llvm::Value *Addr = emitSlotAddress(CGF, Base, Offset, /*IsFP=*/true);
  if (FTy->isDoubleTy())
    return B.CreateLoad(Address(Addr, FTy, Align));
  // A float from a register was saved in the register format (a double). A
  // float on the stack is in the first 4 bytes of its slot.
  llvm::Value *InRegs = B.CreateICmpSLT(
      Offset, llvm::ConstantInt::get(CGF.Int32Ty, RegAreaBytes));
  llvm::Value *FromReg = B.CreateFPTrunc(
      B.CreateLoad(Address(Addr, CGF.DoubleTy, Align)), FTy);
  llvm::Value *FromStack = B.CreateLoad(Address(Addr, FTy, Align));
  return B.CreateSelect(InRegs, FromReg, FromStack);
}

/// Loads the next variable argument and advances __offset by the slots of
/// the argument. A float, a double or a complex of these comes from the
/// f16-f21 save area while it is in the first six slots.
RValue AlphaABIInfo::EmitVAArg(CodeGenFunction &CGF, Address VAListAddr,
                               QualType Ty, AggValueSlot Slot) const {
  CGBuilderTy &B = CGF.Builder;
  ASTContext &Ctx = getContext();
  bool Indirect = isAggregateTypeForABI(Ty) &&
                  getRecordArgABI(Ty, getCXXABI()) != CGCXXABI::RAA_Default;

  Address BaseField = B.CreateStructGEP(VAListAddr, 0, "base_p");
  Address OffsetField = B.CreateStructGEP(VAListAddr, 1, "offset_p");
  llvm::Value *Base = B.CreateLoad(BaseField, "base");
  llvm::Value *Offset = B.CreateLoad(OffsetField, "offset");

  uint64_t Bytes = Indirect ? SlotBytes : Ctx.getTypeSize(Ty) / 8;
  uint64_t Advance = std::max<uint64_t>(llvm::alignTo(Bytes, SlotBytes),
                                        SlotBytes);
  B.CreateStore(
      B.CreateAdd(Offset, llvm::ConstantInt::get(CGF.Int32Ty, Advance)),
      OffsetField);

  if (!Indirect && Ty->isRealFloatingType() && Bytes <= SlotBytes)
    return RValue::get(
        emitFPSlotLoad(CGF, Base, Offset, CGF.ConvertTypeForMem(Ty)));

  if (const ComplexType *CT = Ty->getAs<ComplexType>()) {
    QualType EltTy = CT->getElementType();
    if (EltTy->isRealFloatingType() && Ctx.getTypeSize(EltTy) <= 64) {
      llvm::Type *FTy = CGF.ConvertTypeForMem(EltTy);
      llvm::Value *Real = emitFPSlotLoad(CGF, Base, Offset, FTy);
      llvm::Value *Imag = emitFPSlotLoad(
          CGF, Base,
          B.CreateAdd(Offset, llvm::ConstantInt::get(CGF.Int32Ty, SlotBytes)),
          FTy);
      return RValue::getComplex(Real, Imag);
    }
  }

  llvm::Value *SlotPtr = emitSlotAddress(CGF, Base, Offset, /*IsFP=*/false);
  CharUnits SlotAlign = CharUnits::fromQuantity(SlotBytes);
  Address Addr = Address::invalid();
  if (Indirect) {
    llvm::Value *Ptr =
        B.CreateLoad(Address(SlotPtr, CGF.DefaultPtrTy, SlotAlign), "indirect");
    Addr = Address(Ptr, CGF.ConvertTypeForMem(Ty),
                   Ctx.getTypeAlignInChars(Ty));
  } else {
    Addr = Address(SlotPtr, CGF.ConvertTypeForMem(Ty),
                   std::min(SlotAlign, Ctx.getTypeAlignInChars(Ty)));
  }
  return CGF.EmitLoadOfAnyValue(CGF.MakeAddrLValue(Addr, Ty), Slot);
}

namespace {
/// The DEC Alpha code generation information.
class AlphaTargetCodeGenInfo : public TargetCodeGenInfo {
public:
  /// Makes the information with the Alpha calling standard.
  AlphaTargetCodeGenInfo(CodeGenTypes &CGT)
      : TargetCodeGenInfo(std::make_unique<AlphaABIInfo>(CGT)) {}
};
} // namespace

/// Makes the DEC Alpha code generation information.
std::unique_ptr<TargetCodeGenInfo>
CodeGen::createAlphaTargetCodeGenInfo(CodeGenModule &CGM) {
  return std::make_unique<AlphaTargetCodeGenInfo>(CGM.getTypes());
}
