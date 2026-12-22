//===- SuperH.cpp - SuperH ABI implementation -----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the GCC SuperH ABI for SH-1 to SH-4A. The back end
// assigns the registers (see SuperHISelLowering.cpp). This file gives each
// argument and result the LLVM type that makes the back end use the GCC
// registers, and it implements va_arg for the GCC va_list.
//
// GCC gives a small structure the machine mode of an integer or of its
// single floating-point member. A structure with such a mode goes in
// registers like a scalar. A structure without one (BLKmode) is returned in
// memory and is passed in words.
//
// The SH-5 (SHcompact mode) uses the GCC sh64 32-bit ABI
// (SH5SuperHABIInfo). The arguments fill 8-byte slots. An aggregate of 8
// bytes or less goes as an integer with the bytes of the aggregate (the
// first byte is the most significant on a big-endian CPU). A larger
// aggregate goes by value in memory, and the back end puts its 8-byte
// words in the slots. va_list is a pointer to the next slot.
//
// Windows CE uses the Microsoft SuperH ABI (WinCESuperHABIInfo). The
// arguments fill 4-byte slots, aggregates go in words, all aggregates are
// returned in memory, variable floating-point arguments go in the integer
// registers and va_list is a pointer to the next slot.
//
//===----------------------------------------------------------------------===//

#include "ABIInfoImpl.h"
#include "TargetInfo.h"
#include "clang/CodeGen/CGFunctionInfo.h"

using namespace clang;
using namespace clang::CodeGen;

namespace {

/// The GCC machine mode class of a type.
enum class SHMode {
  Block,  ///< BLKmode: memory or words.
  Int,    ///< An integer mode of 1, 2, 4 or 8 bytes.
  Single, ///< SFmode.
  Double, ///< DFmode.
};

/// The SuperH ABI of GCC.
class SuperHABIInfo : public DefaultABIInfo {
protected:
  bool HasFPU;    ///< The CPU has an FPU (SH-2E and up).
  bool HasDouble; ///< double goes in the double registers.
  bool IsSH4;     ///< The CPU is an SH-4 (little-endian complex floats).
  bool SH4Stack;  ///< SH-4 rules for the stack arguments (SH-4 and SH-2A).
  bool LittleEndian;

public:
  /// Reads the FPU and the ISA from the target.
  SuperHABIInfo(CodeGenTypes &CGT)
      : DefaultABIInfo(CGT), HasFPU(CGT.getTarget().hasFeature("fpu")),
        HasDouble(CGT.getTarget().hasFeature("fpu-double")),
        IsSH4(CGT.getTarget().hasFeature("sh4")),
        SH4Stack(IsSH4 || CGT.getTarget().hasFeature("sh2a")),
        LittleEndian(CGT.getTarget().isLittleEndian()) {}

  /// Classifies the result and the arguments.
  void computeInfo(CGFunctionInfo &FI) const override;

  /// Loads the next variable argument.
  RValue EmitVAArg(CodeGenFunction &CGF, Address VAListAddr, QualType Ty,
                   AggValueSlot Slot) const override;

protected:
  /// Returns the classification of a small integer, enumeration or other
  /// scalar \p Ty: extended to 32 bits if it is smaller.
  ABIArgInfo classifyScalar(QualType Ty) const;

protected:
  /// Returns the GCC mode class of an aggregate type.
  SHMode getMode(QualType Ty) const;

  /// Returns the type of a single floating-point member of a structure, or
  /// null.
  const Type *getFloatMember(QualType Ty) const;

  /// Returns the LLVM type that holds a value of a mode class.
  llvm::Type *getModeType(SHMode Mode, uint64_t Bytes) const;

  /// Classifies a result.
  ABIArgInfo classifyReturnType(QualType Ty) const;

  /// Classifies an argument.
  ABIArgInfo classifyArgumentType(QualType Ty) const;

  /// Loads the next argument from the GCC va_list structure.
  Address emitStructVAArg(CodeGenFunction &CGF, Address VAListAddr,
                          QualType Ty) const;
};

} // namespace

/// Returns the type of the floating-point member of a structure that has
/// one member and the same size as the member, or null.
const Type *SuperHABIInfo::getFloatMember(QualType Ty) const {
  const Type *Elt = isSingleElementStruct(Ty, getContext());
  if (!Elt || !Elt->isRealFloatingType())
    return nullptr;
  if (getContext().getTypeSize(Elt) != getContext().getTypeSize(Ty))
    return nullptr;
  return Elt;
}

/// Returns the GCC mode class. A structure with one floating-point member
/// has the mode of the member. A structure of 1, 2, 4 or 8 bytes that is
/// aligned to its size (to 4 bytes for 8) has an integer mode. All other
/// aggregates are BLKmode.
SHMode SuperHABIInfo::getMode(QualType Ty) const {
  ASTContext &Ctx = getContext();
  uint64_t Bytes = Ctx.getTypeSize(Ty) / 8;
  if (const Type *F = getFloatMember(Ty))
    return Ctx.getTypeSize(F) == 32 ? SHMode::Single : SHMode::Double;
  uint64_t Align = Ctx.getTypeAlign(Ty) / 8;
  if ((Bytes == 1 || Bytes == 2 || Bytes == 4 || Bytes == 8) &&
      Align >= std::min<uint64_t>(Bytes, 4))
    return SHMode::Int;
  return SHMode::Block;
}

/// Returns the LLVM type for a mode class. A floating-point mode without
/// the FPU registers for it is an integer.
llvm::Type *SuperHABIInfo::getModeType(SHMode Mode, uint64_t Bytes) const {
  llvm::LLVMContext &C = getVMContext();
  if (Mode == SHMode::Single && HasFPU)
    return llvm::Type::getFloatTy(C);
  if (Mode == SHMode::Double && HasDouble)
    return llvm::Type::getDoubleTy(C);
  return llvm::IntegerType::get(C, Bytes * 8);
}

/// Extends an integer or enumeration of less than 32 bits. Other scalars
/// are direct.
ABIArgInfo SuperHABIInfo::classifyScalar(QualType Ty) const {
  if (const auto *ED = Ty->getAsEnumDecl())
    Ty = ED->getIntegerType();
  if (Ty->isIntegralOrEnumerationType() && getContext().getTypeSize(Ty) < 32)
    return ABIArgInfo::getExtend(Ty);
  return ABIArgInfo::getDirect();
}

/// Classifies a result. A BLKmode aggregate goes in memory (the address is
/// in r2). Other values go in r0 and r1, fr0 and fr1, or dr0 and dr2.
ABIArgInfo SuperHABIInfo::classifyReturnType(QualType Ty) const {
  if (Ty->isVoidType())
    return ABIArgInfo::getIgnore();
  ASTContext &Ctx = getContext();
  uint64_t Bytes = Ctx.getTypeSize(Ty) / 8;

  if (const ComplexType *CT = Ty->getAs<ComplexType>()) {
    QualType Elt = CT->getElementType();
    bool FloatClass = Elt->isRealFloatingType() &&
                      (Ctx.getTypeSize(Elt) == 32 ? HasFPU : HasDouble);
    if (FloatClass)
      return ABIArgInfo::getDirect();
    if (Bytes <= 8)
      return ABIArgInfo::getDirect(
          llvm::IntegerType::get(getVMContext(), llvm::alignTo(Bytes, 4) * 8));
    // GCC gives a 16-byte complex value a mode (DCmode or CDImode), not
    // BLKmode, so it returns the value in r0 to r3.
    return ABIArgInfo::getDirect();
  }

  if (isAggregateTypeForABI(Ty)) {
    if (Bytes == 0)
      return ABIArgInfo::getIgnore();
    SHMode Mode = getMode(Ty);
    if (Mode == SHMode::Block)
      return getNaturalAlignIndirect(Ty, getDataLayout().getAllocaAddrSpace());
    return ABIArgInfo::getDirect(getModeType(Mode, Bytes));
  }

  return classifyScalar(Ty);
}

/// Classifies an argument. A structure with a mode goes like a scalar of
/// that mode. A BLKmode structure goes in words: as an array of i32 if it
/// can go in r4-r7, else (with an FPU, more than 16 bytes) on the stack.
ABIArgInfo SuperHABIInfo::classifyArgumentType(QualType Ty) const {
  ASTContext &Ctx = getContext();
  if (CGCXXABI::RecordArgABI RAA = getRecordArgABI(Ty, getCXXABI()))
    return getNaturalAlignIndirect(Ty, getDataLayout().getAllocaAddrSpace(),
                                   RAA == CGCXXABI::RAA_DirectInMemory);

  if (isAggregateTypeForABI(Ty)) {
    uint64_t Bytes = Ctx.getTypeSize(Ty) / 8;
    if (Bytes == 0)
      return ABIArgInfo::getIgnore();
    SHMode Mode = getMode(Ty);
    if (Mode != SHMode::Block)
      return ABIArgInfo::getDirect(getModeType(Mode, Bytes));
    uint64_t Words = llvm::alignTo(Bytes, 4) / 4;
    if (!HasFPU || Words <= 4)
      return ABIArgInfo::getDirect(
          llvm::ArrayType::get(llvm::Type::getInt32Ty(getVMContext()), Words));
    return ABIArgInfo::getIndirect(CharUnits::fromQuantity(4),
                                   getDataLayout().getAllocaAddrSpace(),
                                   /*ByVal=*/true, /*Realign=*/false);
  }

  return classifyScalar(Ty);
}

/// Classifies the result and each argument.
void SuperHABIInfo::computeInfo(CGFunctionInfo &FI) const {
  if (!getCXXABI().classifyReturnType(FI))
    FI.getReturnInfo() = classifyReturnType(FI.getReturnType());
  for (CGFunctionInfoArgInfo &I : FI.arguments())
    I.info = classifyArgumentType(I.type);
}

/// Loads the next argument from the GCC va_list structure. The structure
/// has five pointers: the next and the end of the saved r4-r7, the next and
/// the end of the saved fr4-fr11, and the next stack argument. A float
/// (and with double registers a double or a complex float or double) comes
/// from the FPU area, other values from the integer area. When an area has
/// no more values, the value comes from the stack.
Address SuperHABIInfo::emitStructVAArg(CodeGenFunction &CGF, Address VAListAddr,
                                       QualType Ty) const {
  CGBuilderTy &B = CGF.Builder;
  ASTContext &Ctx = getContext();
  llvm::Type *I8 = CGF.Int8Ty;
  CharUnits Four = CharUnits::fromQuantity(4);

  uint64_t Size = Ctx.getTypeSize(Ty) / 8;
  uint64_t RSize = llvm::alignTo(Size, 4);
  QualType Eff = Ty;
  if (const Type *F = getFloatMember(Ty))
    Eff = QualType(F, 0);
  const ComplexType *CT = Eff->getAs<ComplexType>();
  bool IsComplexFloat = CT && CT->getElementType()->isRealFloatingType();
  bool PassAsFloat = HasDouble ? (Eff->isRealFloatingType() && Size <= 8) ||
                                     (IsComplexFloat && Size <= 16)
                               : Eff->isRealFloatingType() && Size == 4;

  auto Field = [&](unsigned Idx, StringRef Name) {
    return B.CreateStructGEP(VAListAddr, Idx, Name);
  };
  Address NextO = Field(0, "next_o");
  Address NextOLimit = Field(1, "next_o_limit");
  Address NextFP = Field(2, "next_fp");
  Address NextFPLimit = Field(3, "next_fp_limit");
  Address NextStack = Field(4, "next_stack");

  llvm::BasicBlock *InReg = CGF.createBasicBlock("vaarg.in_reg");
  llvm::BasicBlock *OnStack = CGF.createBasicBlock("vaarg.on_stack");
  llvm::BasicBlock *Cont = CGF.createBasicBlock("vaarg.end");
  llvm::Type *ElemTy = CGF.ConvertTypeForMem(Ty);
  CharUnits ValAlign = Four;

  Address RegAddr = Address::invalid();
  llvm::BasicBlock *RegEnd = nullptr;
  if (PassAsFloat) {
    bool IsDouble = Size == 8 && Eff->isRealFloatingType();
    llvm::Value *FP = B.CreateLoad(NextFP, "fp");
    llvm::Value *Limit = B.CreateLoad(NextFPLimit, "fp_limit");
    if (!IsDouble) {
      llvm::Value *L =
          Size > 4 ? B.CreateConstGEP1_32(I8, Limit, 4 - int(Size)) : Limit;
      llvm::BasicBlock *Next = CGF.createBasicBlock("vaarg.fp");
      B.CreateCondBr(B.CreateICmpUGE(FP, L), OnStack, Next);
      CGF.EmitBlock(Next);
    }
    if (IsDouble || Size == 16 || Ctx.getTypeAlign(Eff) > 32) {
      // Align to 8 bytes: add 4 if bit 2 is set.
      llvm::Value *Int = B.CreatePtrToInt(FP, CGF.IntPtrTy);
      llvm::Value *Pad =
          B.CreateAnd(Int, llvm::ConstantInt::get(CGF.IntPtrTy, 4));
      FP = B.CreateGEP(I8, FP, Pad, "fp.aligned");
    }
    if (IsDouble)
      B.CreateCondBr(B.CreateICmpUGE(FP, Limit), OnStack, InReg);
    else
      B.CreateBr(InReg);

    CGF.EmitBlock(InReg);
    B.CreateStore(B.CreateConstGEP1_32(I8, FP, RSize), NextFP);
    RegAddr = Address(FP, ElemTy, Four);
    if (CT && LittleEndian && IsSH4 &&
        Ctx.getTypeSize(CT->getElementType()) == 32) {
      // On a little-endian SH-4, a complex float is in the save area with
      // the imaginary part first.
      Address Tmp = CGF.CreateMemTemp(Ty, "vaarg.complex");
      llvm::Type *FTy = CGF.FloatTy;
      llvm::Value *Imag = B.CreateLoad(Address(FP, FTy, Four));
      llvm::Value *Real =
          B.CreateLoad(Address(B.CreateConstGEP1_32(I8, FP, 4), FTy, Four));
      B.CreateStore(
          Real,
          B.CreateStructGEP(Tmp.withElementType(CGF.ConvertTypeForMem(Ty)), 0));
      B.CreateStore(
          Imag,
          B.CreateStructGEP(Tmp.withElementType(CGF.ConvertTypeForMem(Ty)), 1));
      RegAddr = Tmp.withElementType(ElemTy);
      ValAlign = std::min(ValAlign, Tmp.getAlignment());
    }
    RegEnd = B.GetInsertBlock();
    B.CreateBr(Cont);
  } else {
    llvm::Value *O = B.CreateLoad(NextO, "o");
    llvm::Value *Limit = B.CreateLoad(NextOLimit, "o_limit");
    llvm::Value *ONext = B.CreateConstGEP1_32(I8, O, RSize);
    B.CreateCondBr(B.CreateICmpUGT(ONext, Limit), OnStack, InReg);

    CGF.EmitBlock(InReg);
    B.CreateStore(ONext, NextO);
    RegAddr = Address(O, ElemTy, Four);
    RegEnd = B.GetInsertBlock();
    B.CreateBr(Cont);
  }

  CGF.EmitBlock(OnStack);
  if (!PassAsFloat && Size > 4 && !SH4Stack) {
    // Before SH-4 (but not on the SH-2A), a large value on the stack ends
    // the integer area.
    B.CreateStore(B.CreateLoad(NextOLimit), NextO);
  }
  llvm::Value *S = B.CreateLoad(NextStack, "stack");
  B.CreateStore(B.CreateConstGEP1_32(I8, S, RSize), NextStack);
  Address StackAddr(S, ElemTy, Four);
  B.CreateBr(Cont);

  CGF.EmitBlock(Cont);
  Address Result =
      emitMergePHI(CGF, RegAddr, RegEnd, StackAddr, OnStack, "vaarg.addr");
  return Result.withAlignment(std::min(ValAlign, Four));
}

/// Loads the next variable argument. Without an FPU, va_list is a pointer
/// to the next word. With an FPU, va_list is the GCC structure. A C++ type
/// that must be passed in memory comes as a pointer.
RValue SuperHABIInfo::EmitVAArg(CodeGenFunction &CGF, Address VAListAddr,
                                QualType Ty, AggValueSlot Slot) const {
  bool Indirect = isAggregateTypeForABI(Ty) &&
                  getRecordArgABI(Ty, getCXXABI()) != CGCXXABI::RAA_Default;
  if (!HasFPU)
    return emitVoidPtrVAArg(CGF, VAListAddr, Ty, Indirect,
                            getContext().getTypeInfoInChars(Ty),
                            CharUnits::fromQuantity(4),
                            /*AllowHigherAlign=*/false, Slot);

  QualType ArgTy = Indirect ? getContext().getPointerType(Ty) : Ty;
  Address Addr = emitStructVAArg(CGF, VAListAddr, ArgTy);
  if (Indirect) {
    llvm::Value *Ptr = CGF.Builder.CreateLoad(Addr);
    Addr = Address(Ptr, CGF.ConvertTypeForMem(Ty),
                   getContext().getTypeAlignInChars(Ty));
  }
  return CGF.EmitLoadOfAnyValue(CGF.MakeAddrLValue(Addr, Ty), Slot);
}

namespace {
/// The Microsoft SuperH ABI of Windows CE. The back end puts the 4-byte
/// argument slots in r4-r7, fr4-fr7, dr4 and dr6, the home area and the
/// stack (see SuperHTargetLowering::analyzeWinCEArguments).
class WinCESuperHABIInfo : public SuperHABIInfo {
public:
  /// Reads the FPU and the ISA from the target.
  explicit WinCESuperHABIInfo(CodeGenTypes &CGT) : SuperHABIInfo(CGT) {}

  /// Classifies the result and the arguments. The variable arguments are
  /// the arguments after the required ones.
  void computeInfo(CGFunctionInfo &FI) const override;

  /// Loads the next variable argument: va_list points to the next slot.
  RValue EmitVAArg(CodeGenFunction &CGF, Address VAListAddr, QualType Ty,
                   AggValueSlot Slot) const override;

private:
  /// Classifies a result. Integers and pointers of up to 32 bits go in r0,
  /// float in fr0 and double in dr0 when the FPU has the type. All other
  /// values, and all aggregates, go in memory. The caller gives the address
  /// in the first argument.
  ABIArgInfo classifyWinCEReturnType(QualType Ty) const;

  /// Classifies an argument. An aggregate goes in words. A variable
  /// floating-point argument goes in integer words.
  ABIArgInfo classifyWinCEArgumentType(QualType Ty, bool IsVariadic) const;
};
} // namespace

/// Classifies a Windows CE result (see the declaration).
ABIArgInfo WinCESuperHABIInfo::classifyWinCEReturnType(QualType Ty) const {
  if (Ty->isVoidType())
    return ABIArgInfo::getIgnore();
  ASTContext &Ctx = getContext();
  uint64_t Bits = Ctx.getTypeSize(Ty);
  auto Memory = [&] {
    return getNaturalAlignIndirect(Ty, getDataLayout().getAllocaAddrSpace());
  };
  if (isAggregateTypeForABI(Ty) || Ty->isAnyComplexType())
    return Memory();
  if (Ty->isRealFloatingType()) {
    if (Bits == 32)
      return HasFPU ? ABIArgInfo::getDirect()
                    : ABIArgInfo::getDirect(
                          llvm::Type::getInt32Ty(getVMContext()));
    return HasDouble && Bits == 64 ? ABIArgInfo::getDirect() : Memory();
  }
  if (Bits > 32)
    return Memory();
  return classifyScalar(Ty);
}

/// Classifies a Windows CE argument (see the declaration).
ABIArgInfo
WinCESuperHABIInfo::classifyWinCEArgumentType(QualType Ty,
                                              bool IsVariadic) const {
  ASTContext &Ctx = getContext();
  if (CGCXXABI::RecordArgABI RAA = getRecordArgABI(Ty, getCXXABI()))
    return getNaturalAlignIndirect(Ty, getDataLayout().getAllocaAddrSpace(),
                                   RAA == CGCXXABI::RAA_DirectInMemory);
  uint64_t Bytes = Ctx.getTypeSize(Ty) / 8;
  if (isAggregateTypeForABI(Ty) || Ty->isAnyComplexType()) {
    if (Bytes == 0)
      return ABIArgInfo::getIgnore();
    uint64_t Words = llvm::alignTo(Bytes, 4) / 4;
    return ABIArgInfo::getDirect(
        llvm::ArrayType::get(llvm::Type::getInt32Ty(getVMContext()), Words));
  }
  if (Ty->isRealFloatingType() &&
      (IsVariadic || (Bytes == 4 ? !HasFPU : !HasDouble)))
    return ABIArgInfo::getDirect(
        llvm::IntegerType::get(getVMContext(), Bytes * 8));
  return classifyScalar(Ty);
}

/// Classifies the result and each argument with the Windows CE rules.
void WinCESuperHABIInfo::computeInfo(CGFunctionInfo &FI) const {
  if (!getCXXABI().classifyReturnType(FI))
    FI.getReturnInfo() = classifyWinCEReturnType(FI.getReturnType());
  unsigned Required = FI.isVariadic() ? FI.getNumRequiredArgs() : ~0u;
  unsigned Idx = 0;
  for (CGFunctionInfoArgInfo &I : FI.arguments())
    I.info = classifyWinCEArgumentType(I.type, Idx++ >= Required);
}

/// Loads the next variable argument from the 4-byte slots. A C++ type
/// that must be passed in memory comes as a pointer.
RValue WinCESuperHABIInfo::EmitVAArg(CodeGenFunction &CGF, Address VAListAddr,
                                     QualType Ty, AggValueSlot Slot) const {
  bool Indirect = isAggregateTypeForABI(Ty) &&
                  getRecordArgABI(Ty, getCXXABI()) != CGCXXABI::RAA_Default;
  return emitVoidPtrVAArg(CGF, VAListAddr, Ty, Indirect,
                          getContext().getTypeInfoInChars(Ty),
                          CharUnits::fromQuantity(4),
                          /*AllowHigherAlign=*/false, Slot);
}

namespace {
/// The SH-5 32-bit ABI of GCC sh64 in SHcompact mode. The back end assigns
/// the 8-byte slots (see SuperHTargetLowering::analyzeSH5Arguments).
class SH5SuperHABIInfo : public SuperHABIInfo {
public:
  /// Reads the FPU from the target.
  explicit SH5SuperHABIInfo(CodeGenTypes &CGT) : SuperHABIInfo(CGT) {}

  /// Classifies the result and the arguments.
  void computeInfo(CGFunctionInfo &FI) const override;

  /// Loads the next variable argument from the 8-byte slots.
  RValue EmitVAArg(CodeGenFunction &CGF, Address VAListAddr, QualType Ty,
                   AggValueSlot Slot) const override;

private:
  /// Classifies an aggregate of 8 bytes or less: its floating-point member,
  /// or an integer of its size.
  ABIArgInfo classifySmallAggregate(QualType Ty) const;

  /// Classifies a result. An aggregate of more than 8 bytes is returned in
  /// memory (the address is in r2).
  ABIArgInfo classifySH5ReturnType(QualType Ty) const;

  /// Classifies an argument. An aggregate of more than 8 bytes goes by
  /// value.
  ABIArgInfo classifySH5ArgumentType(QualType Ty) const;
};
} // namespace

/// Classifies an aggregate of 8 bytes or less. A structure with one
/// floating-point member goes like the member. Other aggregates go as an
/// integer of their size, which holds the bytes in memory order: the back
/// end puts a value of less than 8 bytes at the low end of the 64-bit
/// register, as GCC does.
ABIArgInfo SH5SuperHABIInfo::classifySmallAggregate(QualType Ty) const {
  uint64_t Bits = getContext().getTypeSize(Ty);
  if (const Type *F = getFloatMember(Ty))
    if (getContext().getTypeSize(F) == 32 ? HasFPU : HasDouble)
      return ABIArgInfo::getDirect(CGT.ConvertType(QualType(F, 0)));
  return ABIArgInfo::getDirect(llvm::IntegerType::get(getVMContext(), Bits));
}

/// Classifies an SH-5 result. GCC returns an aggregate of more than 8 bytes
/// in memory. A smaller aggregate is in r2 (64 bits), fr0 or dr0.
ABIArgInfo SH5SuperHABIInfo::classifySH5ReturnType(QualType Ty) const {
  if (Ty->isVoidType())
    return ABIArgInfo::getIgnore();
  if (isAggregateTypeForABI(Ty) || Ty->isAnyComplexType()) {
    uint64_t Bytes = getContext().getTypeSize(Ty) / 8;
    if (Bytes == 0)
      return ABIArgInfo::getIgnore();
    if (Bytes > 8)
      return getNaturalAlignIndirect(Ty, getDataLayout().getAllocaAddrSpace());
    return classifySmallAggregate(Ty);
  }
  return classifyScalar(Ty);
}

/// Classifies an SH-5 argument. An aggregate of more than 8 bytes goes by
/// value, aligned to 8 bytes: the back end copies its 8-byte words to the
/// slots.
ABIArgInfo SH5SuperHABIInfo::classifySH5ArgumentType(QualType Ty) const {
  if (CGCXXABI::RecordArgABI RAA = getRecordArgABI(Ty, getCXXABI()))
    return getNaturalAlignIndirect(Ty, getDataLayout().getAllocaAddrSpace(),
                                   RAA == CGCXXABI::RAA_DirectInMemory);
  if (isAggregateTypeForABI(Ty) || Ty->isAnyComplexType()) {
    uint64_t Bytes = getContext().getTypeSize(Ty) / 8;
    if (Bytes == 0)
      return ABIArgInfo::getIgnore();
    if (Bytes > 8)
      return ABIArgInfo::getIndirect(CharUnits::fromQuantity(8),
                                     getDataLayout().getAllocaAddrSpace(),
                                     /*ByVal=*/true, /*Realign=*/true);
    return classifySmallAggregate(Ty);
  }
  return classifyScalar(Ty);
}

/// Classifies the result and each argument.
void SH5SuperHABIInfo::computeInfo(CGFunctionInfo &FI) const {
  if (!getCXXABI().classifyReturnType(FI))
    FI.getReturnInfo() = classifySH5ReturnType(FI.getReturnType());
  for (CGFunctionInfoArgInfo &I : FI.arguments())
    I.info = classifySH5ArgumentType(I.type);
}

/// Loads the next variable argument. Each argument takes 8-byte slots. A
/// value of less than 8 bytes is at the end of its slot on a big-endian
/// CPU. A larger aggregate is in its slots (not by reference).
RValue SH5SuperHABIInfo::EmitVAArg(CodeGenFunction &CGF, Address VAListAddr,
                                   QualType Ty, AggValueSlot Slot) const {
  bool Indirect = isAggregateTypeForABI(Ty) &&
                  getRecordArgABI(Ty, getCXXABI()) != CGCXXABI::RAA_Default;
  return emitVoidPtrVAArg(CGF, VAListAddr, Ty, Indirect,
                          getContext().getTypeInfoInChars(Ty),
                          CharUnits::fromQuantity(8),
                          /*AllowHigherAlign=*/false, Slot,
                          /*ForceRightAdjust=*/true);
}

namespace {
/// The SuperH code generation information.
class SuperHTargetCodeGenInfo : public TargetCodeGenInfo {
public:
  /// Makes the information with the ABI \p Info.
  explicit SuperHTargetCodeGenInfo(std::unique_ptr<ABIInfo> Info)
      : TargetCodeGenInfo(std::move(Info)) {}
};
} // namespace

/// Makes the SuperH code generation information: the Microsoft ABI for
/// Windows CE, the GCC sh64 ABI for the SH-5, else the GCC ABI.
std::unique_ptr<TargetCodeGenInfo>
CodeGen::createSuperHTargetCodeGenInfo(CodeGenModule &CGM) {
  CodeGenTypes &CGT = CGM.getTypes();
  if (CGM.getTriple().isOSWinCE())
    return std::make_unique<SuperHTargetCodeGenInfo>(
        std::make_unique<WinCESuperHABIInfo>(CGT));
  if (CGT.getTarget().hasFeature("sh5"))
    return std::make_unique<SuperHTargetCodeGenInfo>(
        std::make_unique<SH5SuperHABIInfo>(CGT));
  return std::make_unique<SuperHTargetCodeGenInfo>(
      std::make_unique<SuperHABIInfo>(CGT));
}
