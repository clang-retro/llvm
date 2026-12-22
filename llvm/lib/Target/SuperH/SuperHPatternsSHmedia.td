//===-- SuperHPatternsSHmedia.td - SHmedia selection -------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The SelectionDAG nodes, the pseudo instructions and the selection patterns
// of the SH-5 in SHmedia mode (GCC -m5-32media).
//
// The general registers are 64 bits. An i32 value is always sign-extended to
// 64 bits in its register, as in GCC. Thus the 64-bit logical operations,
// compares and conditional moves also operate on i32 values, and a sign
// extension from i32 to i64 is a copy. The ".l" instructions (add.l,
// shlli.l, ...) give a sign-extended 32-bit result.
//
// A branch or a call needs a branch target register (pt, ptabs). The
// pseudo instructions below use tr0, and the asm printer writes the two
// instructions (for example "pt .L2,tr0" and "beq r2,r3,tr0").
//
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// SelectionDAG nodes
//===----------------------------------------------------------------------===//

// A call. The operand is the callee: a symbol or a register.
def SHSMcall : SDNode<"SHISD::SM_CALL", SDTypeProfile<0, -1, []>,
                      [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue,
                       SDNPVariadic]>;
// A return through r18.
def SHSMret : SDNode<"SHISD::SM_RET", SDTNone,
                     [SDNPHasChain, SDNPOptInGlue, SDNPVariadic]>;

//===----------------------------------------------------------------------===//
// Operands and immediates
//===----------------------------------------------------------------------===//

// The condition of SM_BCC and SM_BCCI (SHmedia::CondCode in SuperH.h).
def smcond : Operand<i32>;

// A branch target for the pseudo instructions.
def smbrtarget : Operand<OtherVT>;
// The callee of SM_CALL: a symbol.
def smcallsym : Operand<i32>;

// An immediate that fits an instruction field (the "smp" leaves of the
// patterns; the "sm" operands are in SuperHInstrSHmedia.td).
def smpimm6 : PatLeaf<(imm), [{ return isInt<6>(N->getSExtValue()); }]>;
def smpimm10 : PatLeaf<(imm), [{ return isInt<10>(N->getSExtValue()); }]>;
def smpuimm5 : PatLeaf<(imm), [{ return isUInt<5>(N->getZExtValue()); }]>;
def smpuimm6 : PatLeaf<(imm), [{ return isUInt<6>(N->getZExtValue()); }]>;

// The immediate as a 64-bit target constant: the operands of the SHmedia
// instructions are i64.
def SMImm64 : SDNodeXForm<imm, [{
  return CurDAG->getSignedTargetConstant(N->getSExtValue(), SDLoc(N),
                                         MVT::i64);
}]>;

// The address of a load or a store: a register plus a displacement that
// is a multiple of the access size, with 10 bits after the scale.
def smaddr1 : ComplexPattern<iPTR, 2, "selectSMAddr1", [add, frameindex]>;
def smaddr2 : ComplexPattern<iPTR, 2, "selectSMAddr2", [add, frameindex]>;
def smaddr4 : ComplexPattern<iPTR, 2, "selectSMAddr4", [add, frameindex]>;
def smaddr8 : ComplexPattern<iPTR, 2, "selectSMAddr8", [add, frameindex]>;

//===----------------------------------------------------------------------===//
// Pseudo instructions
//===----------------------------------------------------------------------===//

// A pseudo instruction of SHmedia code generation. The asm printer
// expands it.
class SMCodeGenPseudo<dag outs, dag ins, int size, list<dag> pattern = []>
    : SHPseudo<outs, ins, pattern> {
  let Size = size;
  let SHmedia = 1;
  let Predicates = [InSHmedia];
}

let Defs = [TR0] in {
// "pt label,tr0" and "blink tr0,r63".
let isBranch = 1, isTerminator = 1, isBarrier = 1, hasSideEffects = 0 in
def SM_BR : SMCodeGenPseudo<(outs), (ins smbrtarget:$dst), 8,
                            [(br bb:$dst)]>;

// "pt label,tr0" and a conditional branch: beq, bne, bgt, bge, bgtu or
// bgeu ($cc) with two registers, or beqi or bnei with an immediate.
let isBranch = 1, isTerminator = 1, hasSideEffects = 0 in {
def SM_BCC : SMCodeGenPseudo<(outs),
                             (ins smcond:$cc, SMGPR:$a, SMGPR:$b,
                                  smbrtarget:$dst), 8>;
def SM_BCCI : SMCodeGenPseudo<(outs),
                              (ins smcond:$cc, SMGPR:$a, smsimm6:$imm,
                                   smbrtarget:$dst), 8>;
}

// "ptabs rn,tr0" and "blink tr0,r63".
let isBranch = 1, isTerminator = 1, isBarrier = 1, isIndirectBranch = 1,
    hasSideEffects = 0 in
def SM_BRIND : SMCodeGenPseudo<(outs), (ins SMGPR:$r), 8,
                               [(brind i32:$r)]>;

// A call: "pt sym,tr0" (or "ptabs rn,tr0") and "blink tr0,r18".
let isCall = 1, Defs = [TR0, R18], Uses = [R15] in {
def SM_CALL : SMCodeGenPseudo<(outs), (ins smcallsym:$dst), 8>;
def SM_CALLR : SMCodeGenPseudo<(outs), (ins SMGPR:$r), 8>;
}

// A return: "ptabs r18,tr0" and "blink tr0,r63". The pseudo does not name
// r18 as a use: r18 is callee-saved, so the prologue and the epilogue keep
// its value when the function changes it (as RISC-V does with ra).
let isReturn = 1, isTerminator = 1, isBarrier = 1 in
def SM_RET : SMCodeGenPseudo<(outs), (ins), 8, [(SHSMret)]>;
} // Defs = [TR0]

// "blink tr,r63": a branch through a target register that the branch target
// load pass loaded with "pt label,tr" before the loop. $dst is the label.
let isBranch = 1, isTerminator = 1, isBarrier = 1, hasSideEffects = 0 in
def SM_BRT : SMCodeGenPseudo<(outs), (ins TRC:$tr, smbrtarget:$dst), 4>;

// The address of a frame object plus an offset, as add.l (addi.l when the
// offset fits).
def SM_FRAMEADDR : SMCodeGenPseudo<(outs SMGPR:$rd),
                                   (ins i32imm:$fi, i32imm:$off), 4>;

//===----------------------------------------------------------------------===//
// Patterns
//===----------------------------------------------------------------------===//

let Predicates = [InSHmedia] in {

// Calls.
def : Pat<(SHSMcall tglobaladdr:$f), (SM_CALL tglobaladdr:$f)>;
def : Pat<(SHSMcall texternalsym:$f), (SM_CALL texternalsym:$f)>;
def : Pat<(SHSMcall i32:$r), (SM_CALLR $r)>;

// The operations of the two widths. Op32 is the ".l" form when the 64-bit
// form does not give a sign-extended result.
multiclass SMBinary<SDPatternOperator Node, Instruction Op64,
                    Instruction Op32> {
  def : Pat<(Node i64:$a, i64:$b), (Op64 $a, $b)>;
  def : Pat<(Node i32:$a, i32:$b), (Op32 $a, $b)>;
}
multiclass SMBinaryImm<SDPatternOperator Node, PatLeaf Imm, Instruction Op64,
                       Instruction Op32> {
  def : Pat<(Node i64:$a, Imm:$i), (Op64 $a, (SMImm64 $i))>;
  def : Pat<(Node i32:$a, Imm:$i), (Op32 $a, (SMImm64 $i))>;
}

defm : SMBinary<add, SM_ADD, SM_ADD_L>;
defm : SMBinary<sub, SM_SUB, SM_SUB_L>;
defm : SMBinary<and, SM_AND, SM_AND>;
defm : SMBinary<or, SM_OR, SM_OR>;
defm : SMBinary<xor, SM_XOR, SM_XOR>;
defm : SMBinaryImm<add, smpimm10, SM_ADDI, SM_ADDI_L>;
defm : SMBinaryImm<and, smpimm10, SM_ANDI, SM_ANDI>;
defm : SMBinaryImm<or, smpimm10, SM_ORI, SM_ORI>;
defm : SMBinaryImm<xor, smpimm6, SM_XORI, SM_XORI>;

// 0 - a, and a & ~b.
def : Pat<(sub (i64 0), i64:$a), (SM_SUB (i64 R63), $a)>;
def : Pat<(sub (i32 0), i32:$a), (SM_SUB_L (i32 R63), $a)>;
def : Pat<(and i64:$a, (not i64:$b)), (SM_ANDC $a, $b)>;
def : Pat<(and i32:$a, (not i32:$b)), (SM_ANDC $a, $b)>;

// Shifts. The shift amount is i32 for the two widths.
def : Pat<(shl i64:$a, (i32 smpuimm6:$i)), (SM_SHLLI $a, (SMImm64 $i))>;
def : Pat<(srl i64:$a, (i32 smpuimm6:$i)), (SM_SHLRI $a, (SMImm64 $i))>;
def : Pat<(sra i64:$a, (i32 smpuimm6:$i)), (SM_SHARI $a, (SMImm64 $i))>;
def : Pat<(shl i32:$a, (i32 smpuimm5:$i)), (SM_SHLLI_L $a, (SMImm64 $i))>;
def : Pat<(srl i32:$a, (i32 smpuimm5:$i)), (SM_SHLRI_L $a, (SMImm64 $i))>;
def : Pat<(sra i32:$a, (i32 smpuimm5:$i)), (SM_SHARI_L $a, (SMImm64 $i))>;
def : Pat<(shl i64:$a, i32:$b), (SM_SHLLD $a, $b)>;
def : Pat<(srl i64:$a, i32:$b), (SM_SHLRD $a, $b)>;
def : Pat<(sra i64:$a, i32:$b), (SM_SHARD $a, $b)>;
def : Pat<(shl i32:$a, i32:$b), (SM_SHLLD_L $a, $b)>;
def : Pat<(srl i32:$a, i32:$b), (SM_SHLRD_L $a, $b)>;
def : Pat<(sra i32:$a, i32:$b), (SM_SHARD_L $a, $b)>;

// Multiply. muls.l and mulu.l multiply the low 32 bits of the operands and
// give the 64-bit product. The high part of a 32-bit product is the
// product shifted right by 32 (shari also sign-extends it).
def : Pat<(mul i32:$a, i32:$b), (SM_ADD_L (SM_MULS_L $a, $b), (i32 R63))>;
def : Pat<(mulhs i32:$a, i32:$b), (SM_SHARI (SM_MULS_L $a, $b), 32)>;
def : Pat<(mulhu i32:$a, i32:$b), (SM_SHARI (SM_MULU_L $a, $b), 32)>;
// A 64-bit product: lo(a) * lo(b) + ((hi(a) * lo(b) + lo(a) * hi(b)) << 32).
def : Pat<(mul i64:$a, i64:$b),
          (SM_ADD (SM_MULU_L $a, $b),
                  (SM_SHLLI (SM_ADD (SM_MULS_L (SM_SHARI $a, 32), $b),
                                    (SM_MULS_L $a, (SM_SHARI $b, 32))),
                            32))>;

// Extensions. An i32 value is sign-extended in its register.
def : Pat<(i64 (sext i32:$a)), (COPY_TO_REGCLASS $a, SMGPR)>;
def : Pat<(i64 (anyext i32:$a)), (COPY_TO_REGCLASS $a, SMGPR)>;
def : Pat<(i64 (zext i32:$a)), (SM_ADDZ_L $a, (i64 R63))>;
def : Pat<(i32 (trunc i64:$a)), (SM_ADD_L $a, (i64 R63))>;
def : Pat<(sext_inreg i64:$a, i32), (SM_ADD_L $a, (i64 R63))>;
def : Pat<(and i64:$a, 0xffffffff), (SM_ADDZ_L $a, (i64 R63))>;
foreach VT = [i32, i64] in {
def : Pat<(sext_inreg VT:$a, i8), (SM_SHARI (SM_SHLLI $a, 56), 56)>;
def : Pat<(sext_inreg VT:$a, i16), (SM_SHARI (SM_SHLLI $a, 48), 48)>;
def : Pat<(sext_inreg VT:$a, i1), (SM_SHARI (SM_SHLLI $a, 63), 63)>;
def : Pat<(and VT:$a, 0xffff), (SM_SHLRI (SM_SHLLI $a, 48), 48)>;
}

// Byte reverse. A 32-bit value is in the high half after byterev.
def : Pat<(bswap i64:$a), (SM_BYTEREV $a)>;
def : Pat<(bswap i32:$a), (SM_SHARI (SM_BYTEREV $a), 32)>;

// Compares give 0 or 1 (i32). cmpgtu also orders sign-extended i32 values
// as unsigned values.
multiclass SMSetCC<ValueType VT> {
  def : Pat<(i32 (seteq VT:$a, 0)), (SM_CMPEQ $a, (VT R63))>;
  def : Pat<(i32 (setne VT:$a, 0)), (SM_CMPGTU $a, (VT R63))>;
  def : Pat<(i32 (seteq VT:$a, VT:$b)), (SM_CMPEQ $a, $b)>;
  def : Pat<(i32 (setne VT:$a, VT:$b)), (SM_XORI (SM_CMPEQ $a, $b), 1)>;
  def : Pat<(i32 (setgt VT:$a, VT:$b)), (SM_CMPGT $a, $b)>;
  def : Pat<(i32 (setlt VT:$a, VT:$b)), (SM_CMPGT $b, $a)>;
  def : Pat<(i32 (setle VT:$a, VT:$b)), (SM_XORI (SM_CMPGT $a, $b), 1)>;
  def : Pat<(i32 (setge VT:$a, VT:$b)), (SM_XORI (SM_CMPGT $b, $a), 1)>;
  def : Pat<(i32 (setugt VT:$a, VT:$b)), (SM_CMPGTU $a, $b)>;
  def : Pat<(i32 (setult VT:$a, VT:$b)), (SM_CMPGTU $b, $a)>;
  def : Pat<(i32 (setule VT:$a, VT:$b)), (SM_XORI (SM_CMPGTU $a, $b), 1)>;
  def : Pat<(i32 (setuge VT:$a, VT:$b)), (SM_XORI (SM_CMPGTU $b, $a), 1)>;
}
defm : SMSetCC<i32>;
defm : SMSetCC<i64>;

// select: cmvne copies the true value when the condition is not zero.
def : Pat<(select i32:$c, i32:$t, i32:$f), (SM_CMVNE $c, $t, $f)>;
def : Pat<(select i32:$c, i64:$t, i64:$f), (SM_CMVNE $c, $t, $f)>;

// Branches. The condition codes are SHmedia::CondCode: EQ 0, NE 1, GT 2,
// GE 3, GTU 4 and GEU 5. A "less than" swaps the operands.
multiclass SMBranch<ValueType VT> {
  def : Pat<(brcc SETEQ, VT:$a, smpimm6:$i, bb:$d),
            (SM_BCCI 0, $a, (SMImm64 $i), bb:$d)>;
  def : Pat<(brcc SETNE, VT:$a, smpimm6:$i, bb:$d),
            (SM_BCCI 1, $a, (SMImm64 $i), bb:$d)>;
  def : Pat<(brcc SETEQ, VT:$a, VT:$b, bb:$d), (SM_BCC 0, $a, $b, bb:$d)>;
  def : Pat<(brcc SETNE, VT:$a, VT:$b, bb:$d), (SM_BCC 1, $a, $b, bb:$d)>;
  def : Pat<(brcc SETGT, VT:$a, VT:$b, bb:$d), (SM_BCC 2, $a, $b, bb:$d)>;
  def : Pat<(brcc SETGE, VT:$a, VT:$b, bb:$d), (SM_BCC 3, $a, $b, bb:$d)>;
  def : Pat<(brcc SETUGT, VT:$a, VT:$b, bb:$d), (SM_BCC 4, $a, $b, bb:$d)>;
  def : Pat<(brcc SETUGE, VT:$a, VT:$b, bb:$d), (SM_BCC 5, $a, $b, bb:$d)>;
  def : Pat<(brcc SETLT, VT:$a, VT:$b, bb:$d), (SM_BCC 2, $b, $a, bb:$d)>;
  def : Pat<(brcc SETLE, VT:$a, VT:$b, bb:$d), (SM_BCC 3, $b, $a, bb:$d)>;
  def : Pat<(brcc SETULT, VT:$a, VT:$b, bb:$d), (SM_BCC 4, $b, $a, bb:$d)>;
  def : Pat<(brcc SETULE, VT:$a, VT:$b, bb:$d), (SM_BCC 5, $b, $a, bb:$d)>;
  // A compare with zero uses r63.
  def : Pat<(brcc SETGT, VT:$a, 0, bb:$d), (SM_BCC 2, $a, (VT R63), bb:$d)>;
  def : Pat<(brcc SETLT, VT:$a, 0, bb:$d), (SM_BCC 2, (VT R63), $a, bb:$d)>;
  def : Pat<(brcc SETGE, VT:$a, 0, bb:$d), (SM_BCC 3, $a, (VT R63), bb:$d)>;
  def : Pat<(brcc SETLE, VT:$a, 0, bb:$d), (SM_BCC 3, (VT R63), $a, bb:$d)>;
}
defm : SMBranch<i32>;
defm : SMBranch<i64>;
// A branch on a boolean (for example a floating-point compare).
def : Pat<(brcond i32:$c, bb:$d), (SM_BCC 1, $c, (i32 R63), bb:$d)>;

// Loads. ld.l, ld.w and ld.b sign-extend; ld.uw and ld.ub zero-extend. The
// address is a base register (i32) and a displacement (i64).
multiclass SMLoad<PatFrag Node, ComplexPattern Addr, Operand Disp,
                  Instruction Inst> {
  def : Pat<(i32 (Node (Addr i32:$b, Disp:$d))), (Inst $b, Disp:$d)>;
  def : Pat<(i64 (Node (Addr i32:$b, Disp:$d))), (Inst $b, Disp:$d)>;
}
defm : SMLoad<sextloadi8, smaddr1, smsimm10, SM_LD_B>;
defm : SMLoad<zextloadi8, smaddr1, smsimm10, SM_LD_UB>;
defm : SMLoad<extloadi8, smaddr1, smsimm10, SM_LD_UB>;
defm : SMLoad<sextloadi16, smaddr2, smsimm10x2, SM_LD_W>;
defm : SMLoad<zextloadi16, smaddr2, smsimm10x2, SM_LD_UW>;
defm : SMLoad<extloadi16, smaddr2, smsimm10x2, SM_LD_UW>;
def : Pat<(i32 (load (smaddr4 i32:$b, smsimm10x4:$d))),
          (SM_LD_L $b, smsimm10x4:$d)>;
def : Pat<(i64 (sextloadi32 (smaddr4 i32:$b, smsimm10x4:$d))),
          (SM_LD_L $b, smsimm10x4:$d)>;
def : Pat<(i64 (extloadi32 (smaddr4 i32:$b, smsimm10x4:$d))),
          (SM_LD_L $b, smsimm10x4:$d)>;
def : Pat<(i64 (zextloadi32 (smaddr4 i32:$b, smsimm10x4:$d))),
          (SM_ADDZ_L (SM_LD_L $b, smsimm10x4:$d), (i64 R63))>;
def : Pat<(i64 (load (smaddr8 i32:$b, smsimm10x8:$d))),
          (SM_LD_Q $b, smsimm10x8:$d)>;

// Stores. A store of a part of a register stores its low bytes.
multiclass SMStore<PatFrag Node, ComplexPattern Addr, Operand Disp,
                   Instruction Inst> {
  def : Pat<(Node i32:$v, (Addr i32:$b, Disp:$d)), (Inst $b, Disp:$d, $v)>;
  def : Pat<(Node i64:$v, (Addr i32:$b, Disp:$d)), (Inst $b, Disp:$d, $v)>;
}
defm : SMStore<truncstorei8, smaddr1, smsimm10, SM_ST_B>;
defm : SMStore<truncstorei16, smaddr2, smsimm10x2, SM_ST_W>;
def : Pat<(store i32:$v, (smaddr4 i32:$b, smsimm10x4:$d)),
          (SM_ST_L $b, smsimm10x4:$d, $v)>;
def : Pat<(truncstorei32 i64:$v, (smaddr4 i32:$b, smsimm10x4:$d)),
          (SM_ST_L $b, smsimm10x4:$d, $v)>;
def : Pat<(store i64:$v, (smaddr8 i32:$b, smsimm10x8:$d)),
          (SM_ST_Q $b, smsimm10x8:$d, $v)>;

//===----------------------------------------------------------------------===//
// Floating point (SuperHTargetLowering::initSHmediaFP)
//===----------------------------------------------------------------------===//

// The arithmetic of each precision.
multiclass SMFPArith<ValueType VT, Instruction Add, Instruction Sub,
                     Instruction Mul, Instruction Div, Instruction Neg,
                     Instruction Abs, Instruction Sqrt> {
  def : Pat<(fadd VT:$a, VT:$b), (Add $a, $b)>;
  def : Pat<(fsub VT:$a, VT:$b), (Sub $a, $b)>;
  def : Pat<(fmul VT:$a, VT:$b), (Mul $a, $b)>;
  def : Pat<(fdiv VT:$a, VT:$b), (Div $a, $b)>;
  def : Pat<(fneg VT:$a), (Neg $a)>;
  def : Pat<(fabs VT:$a), (Abs $a)>;
  def : Pat<(fsqrt VT:$a), (Sqrt $a)>;
}
defm : SMFPArith<f32, SM_FADD_S, SM_FSUB_S, SM_FMUL_S, SM_FDIV_S, SM_FNEG_S,
                 SM_FABS_S, SM_FSQRT_S>;
defm : SMFPArith<f64, SM_FADD_D, SM_FSUB_D, SM_FMUL_D, SM_FDIV_D, SM_FNEG_D,
                 SM_FABS_D, SM_FSQRT_D>;
// fmac.s fr_g,fr_h,fr_f: fr_f = fr_g * fr_h + fr_f, with two roundings.
def : Pat<(fmuladd f32:$a, f32:$b, f32:$c), (SM_FMAC_S $a, $b, $c)>;

// The compares give 0 or 1 in a general register. The FPU has "equal",
// "greater than", "greater or equal" and "unordered". The other conditions
// swap the operands or invert the result (xori 1). SETONE and SETUEQ are
// expanded.
multiclass SMFPSetCC<ValueType VT, Instruction Eq, Instruction Gt,
                     Instruction Ge, Instruction Un> {
  foreach CC = [SETOEQ, SETEQ] in
  def : Pat<(i32 (setcc VT:$a, VT:$b, CC)), (Eq $a, $b)>;
  foreach CC = [SETOGT, SETGT] in
  def : Pat<(i32 (setcc VT:$a, VT:$b, CC)), (Gt $a, $b)>;
  foreach CC = [SETOGE, SETGE] in
  def : Pat<(i32 (setcc VT:$a, VT:$b, CC)), (Ge $a, $b)>;
  foreach CC = [SETOLT, SETLT] in
  def : Pat<(i32 (setcc VT:$a, VT:$b, CC)), (Gt $b, $a)>;
  foreach CC = [SETOLE, SETLE] in
  def : Pat<(i32 (setcc VT:$a, VT:$b, CC)), (Ge $b, $a)>;
  def : Pat<(i32 (setcc VT:$a, VT:$b, SETUO)), (Un $a, $b)>;
  def : Pat<(i32 (setcc VT:$a, VT:$b, SETO)), (SM_XORI (Un $a, $b), 1)>;
  foreach CC = [SETUNE, SETNE] in
  def : Pat<(i32 (setcc VT:$a, VT:$b, CC)), (SM_XORI (Eq $a, $b), 1)>;
  def : Pat<(i32 (setcc VT:$a, VT:$b, SETUGT)), (SM_XORI (Ge $b, $a), 1)>;
  def : Pat<(i32 (setcc VT:$a, VT:$b, SETUGE)), (SM_XORI (Gt $b, $a), 1)>;
  def : Pat<(i32 (setcc VT:$a, VT:$b, SETULT)), (SM_XORI (Ge $a, $b), 1)>;
  def : Pat<(i32 (setcc VT:$a, VT:$b, SETULE)), (SM_XORI (Gt $a, $b), 1)>;

  // A branch on an inverted compare is "beq" on the compare.
  foreach CC = [SETUNE, SETNE] in
  def : Pat<(brcond (i32 (setcc VT:$a, VT:$b, CC)), bb:$d),
            (SM_BCC 0, (Eq $a, $b), (i32 R63), bb:$d)>;
  def : Pat<(brcond (i32 (setcc VT:$a, VT:$b, SETO)), bb:$d),
            (SM_BCC 0, (Un $a, $b), (i32 R63), bb:$d)>;
  def : Pat<(brcond (i32 (setcc VT:$a, VT:$b, SETUGT)), bb:$d),
            (SM_BCC 0, (Ge $b, $a), (i32 R63), bb:$d)>;
  def : Pat<(brcond (i32 (setcc VT:$a, VT:$b, SETUGE)), bb:$d),
            (SM_BCC 0, (Gt $b, $a), (i32 R63), bb:$d)>;
  def : Pat<(brcond (i32 (setcc VT:$a, VT:$b, SETULT)), bb:$d),
            (SM_BCC 0, (Ge $a, $b), (i32 R63), bb:$d)>;
  def : Pat<(brcond (i32 (setcc VT:$a, VT:$b, SETULE)), bb:$d),
            (SM_BCC 0, (Gt $a, $b), (i32 R63), bb:$d)>;
}
defm : SMFPSetCC<f32, SM_FCMPEQ_S, SM_FCMPGT_S, SM_FCMPGE_S, SM_FCMPUN_S>;
defm : SMFPSetCC<f64, SM_FCMPEQ_D, SM_FCMPGT_D, SM_FCMPGE_D, SM_FCMPUN_D>;

// The conversions. An integer goes to an FPU register (fmov.ls for 32
// bits, fmov.qd for 64 bits), then float.* converts it. ftrc.* gives an
// integer in an FPU register; fmov.sl (sign-extended) or fmov.dq moves it
// to a general register.
def : Pat<(f32 (sint_to_fp i32:$a)), (SM_FLOAT_LS (SM_FMOV_LS $a))>;
def : Pat<(f64 (sint_to_fp i32:$a)), (SM_FLOAT_LD (SM_FMOV_LS $a))>;
def : Pat<(f32 (sint_to_fp i64:$a)), (SM_FLOAT_QS (SM_FMOV_QD $a))>;
def : Pat<(f64 (sint_to_fp i64:$a)), (SM_FLOAT_QD (SM_FMOV_QD $a))>;
def : Pat<(i32 (fp_to_sint f32:$a)), (SM_FMOV_SL (SM_FTRC_SL $a))>;
def : Pat<(i32 (fp_to_sint f64:$a)), (SM_FMOV_SL (SM_FTRC_DL $a))>;
def : Pat<(i64 (fp_to_sint f32:$a)), (SM_FMOV_DQ (SM_FTRC_SQ $a))>;
def : Pat<(i64 (fp_to_sint f64:$a)), (SM_FMOV_DQ (SM_FTRC_DQ $a))>;
def : Pat<(f64 (fpextend f32:$a)), (SM_FCNV_SD $a)>;
def : Pat<(f32 (fpround f64:$a)), (SM_FCNV_DS $a)>;

// The bits of a value in the other register file.
def : Pat<(f32 (bitconvert i32:$a)), (SM_FMOV_LS $a)>;
def : Pat<(i32 (bitconvert f32:$a)), (SM_FMOV_SL $a)>;
def : Pat<(f64 (bitconvert i64:$a)), (SM_FMOV_QD $a)>;
def : Pat<(i64 (bitconvert f64:$a)), (SM_FMOV_DQ $a)>;

// Loads and stores: fld.s, fld.d, fst.s and fst.d.
def : Pat<(f32 (load (smaddr4 i32:$b, smsimm10x4:$d))),
          (SM_FLD_S $b, smsimm10x4:$d)>;
def : Pat<(f64 (load (smaddr8 i32:$b, smsimm10x8:$d))),
          (SM_FLD_D $b, smsimm10x8:$d)>;
def : Pat<(store f32:$v, (smaddr4 i32:$b, smsimm10x4:$d)),
          (SM_FST_S $b, smsimm10x4:$d, $v)>;
def : Pat<(store f64:$v, (smaddr8 i32:$b, smsimm10x8:$d)),
          (SM_FST_D $b, smsimm10x8:$d, $v)>;

} // Predicates = [InSHmedia]
