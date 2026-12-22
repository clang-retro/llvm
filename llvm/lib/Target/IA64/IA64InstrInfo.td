//===- IA64InstrInfo.td - Describe the IA64 Instruction Set *- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file describes the IA64 instruction set, defining the instructions, and
// properties of the instructions which are needed for code generation, machine
// code emission, and analysis.
//
//===----------------------------------------------------------------------===//

include "IA64InstrFormats.td"

//===----------------------------------------------------------------------===//
// IA-64 specific DAG Nodes.
//===----------------------------------------------------------------------===//

// PCLR p, q - p and not q, for predicates. A parallel compare under q
// clears p. The DAG combiner makes this node from (and p, setcc) when the
// setcc has no parallel form: the setcc gets the inverse condition.
def SDT_IA64PClr : SDTypeProfile<1, 2, [SDTCisVT<0, i1>, SDTCisVT<1, i1>,
                                        SDTCisVT<2, i1>]>;
def ia64_pclr : SDNode<"IA64ISD::PCLR", SDT_IA64PClr>;

// VSHL, VSRL, VSRA v, n - shift each element of the vector v by the scalar
// n. SPLAT v - put the low element of the scalar v in each element.
def SDT_IA64VShift : SDTypeProfile<1, 2, [SDTCisVec<0>, SDTCisSameAs<0, 1>,
                                          SDTCisVT<2, i64>]>;
def ia64_vshl : SDNode<"IA64ISD::VSHL", SDT_IA64VShift>;
def ia64_vsrl : SDNode<"IA64ISD::VSRL", SDT_IA64VShift>;
def ia64_vsra : SDNode<"IA64ISD::VSRA", SDT_IA64VShift>;
// PCMPEQ, PCMPGT a, b - the masks of a == b and a > b (signed) in each
// element. The lowering of vector setcc makes them.
def ia64_pcmpeq : SDNode<"IA64ISD::PCMPEQ", SDTIntBinOp>;
def ia64_pcmpgt : SDNode<"IA64ISD::PCMPGT", SDTIntBinOp>;
def ia64_splat : SDNode<"IA64ISD::SPLAT",
                        SDTypeProfile<1, 1, [SDTCisVec<0>, SDTCisVT<1, i64>]>>;
// SETFS bits - the f32 whose single format is in bits 31-0 (setf.s).
// GETFS f - the single format of f in bits 31-0, the other bits zero
// (getf.s).
def ia64_setfs : SDNode<"IA64ISD::SETFS",
                        SDTypeProfile<1, 1, [SDTCisVT<0, f32>, SDTCisVT<1, i64>]>>;
def ia64_getfs : SDNode<"IA64ISD::GETFS",
                        SDTypeProfile<1, 1, [SDTCisVT<0, i64>, SDTCisVT<1, f32>]>>;
// FPMIN, FPMAX a, b - in each element, a < b ? a : b and b < a ? a : b.
def ia64_fpmin : SDNode<"IA64ISD::FPMIN", SDTFPBinOp>;
def ia64_fpmax : SDNode<"IA64ISD::FPMAX", SDTFPBinOp>;
// FPACK hi, lo - the pair of singles (lo, hi): lo is element 0.
def ia64_fpack : SDNode<"IA64ISD::FPACK",
                        SDTypeProfile<1, 2, [SDTCisVT<0, v2f32>,
                                             SDTCisVT<1, f32>,
                                             SDTCisVT<2, f32>]>>;

// RET_FLAG - return with a flag (glue) operand. LowerReturn emits this after
// copying the return values into place; it selects to the RET (br.ret)
// instruction below. SDNPVariadic is required so the instruction selector
// transfers the extra register operands LowerReturn glues onto this node (the
// return-value regs, e.g. r8) onto the selected RET machine instruction as
// implicit uses. Without it those registers look dead and the return-value
// copies (and everything feeding them) get eliminated, leaving just the
// 'alloc'.
def retflag : SDNode<"IA64ISD::RET_FLAG", SDTNone,
                     [SDNPHasChain, SDNPOptInGlue, SDNPVariadic]>;

// BRCALL - the IA64 call node. LowerCall builds this (chain, callee, arg-reg
// uses..., [glue]) and IA64ISelDAGToDAG selects it directly to a br.call form
// (custom-selected because br.call targets a branch register, not a GPR);
// the profile below just describes the shape for the generated node info (the
// callee is a pointer-typed target address, the arg-reg uses are variadic).
def SDT_IA64Call : SDTypeProfile<0, -1, [SDTCisVT<0, iPTR>]>;
def brcall : SDNode<"IA64ISD::BRCALL", SDT_IA64Call,
                    [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue, SDNPVariadic]>;

// TLS_TPREL / TLS_GOTLOAD - the local-exec tprel offset and the GOT-slot load
// used by the thread-local lowering (see LowerGlobalTLSAddress). Both take a
// single TargetGlobalAddress operand and produce a pointer-typed value; they
// are selected by patterns / custom selection, not built from these defs, but
// the defs are what make the nodes appear in the generated IA64ISD enum.
def SDT_IA64TlsUnary : SDTypeProfile<1, 1, [SDTCisPtrTy<0>, SDTCisPtrTy<1>]>;
def tls_tprel : SDNode<"IA64ISD::TLS_TPREL", SDT_IA64TlsUnary>;
def tls_gotload : SDNode<"IA64ISD::TLS_GOTLOAD", SDT_IA64TlsUnary>;

// Call-sequence markers are target-independent nodes (ISD::CALLSEQ_START/END)
// but each target declares them with its own operand type profile. IA-64 frame
// amounts are i64. ADJUSTCALLSTACKDOWN/UP select directly from these.
def SDT_IA64CallSeqStart : SDCallSeqStart<[SDTCisVT<0, i64>, SDTCisVT<1, i64>]>;
def SDT_IA64CallSeqEnd   : SDCallSeqEnd<[SDTCisVT<0, i64>, SDTCisVT<1, i64>]>;
def callseq_start : SDNode<"ISD::CALLSEQ_START", SDT_IA64CallSeqStart,
                           [SDNPHasChain, SDNPOutGlue]>;
def callseq_end : SDNode<"ISD::CALLSEQ_END", SDT_IA64CallSeqEnd,
                         [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue]>;

//===----------------------------------------------------------------------===//
// Instruction types
//===----------------------------------------------------------------------===//

class isA { bit A=1; } // I or M unit
class isM { bit M=1; } // M unit
class isI { bit I=1; } // I unit
class isB { bit B=1; } // B unit
class isF { bit F=1; } // F unit
class isLX { bit LX=1; } // I/B

//===----------------------------------------------------------------------===//
// Operands
//===----------------------------------------------------------------------===//

def u2imm : Operand<i8>;
def u6imm : Operand<i8>;
def s8imm : Operand<i8> {
  let PrintMethod = "printS8ImmOperand";
}
// A signed 8-bit immediate of a 64-bit operation (the A8 compares).
def s8imm64 : Operand<i64> {
  let PrintMethod = "printS8ImmOperand";
}
def s14imm  : Operand<i64> {
  let PrintMethod = "printS14ImmOperand";
}
// The increment of a post-increment load or store: -256 to 255.
def s9imm  : Operand<i64>;
def s22imm  : Operand<i64> {
  let PrintMethod = "printS22ImmOperand";
}
def u64imm  : Operand<i64> {
  let PrintMethod = "printU64ImmOperand";
}
def s64imm  : Operand<i64> {
  let PrintMethod = "printS64ImmOperand";
}

// Symbol / call-target operands carry any relocation specifier (@ltoff,
// @fptr, ...) on their MCExpr, which the default operand printer renders via
// MCAsmInfo::printSpecifierExpr; no dedicated print method is needed.
def globaladdress : Operand<i64>;
def calltarget : Operand<i64>;

//===----------------------------------------------------------------------===//
// Immediate predicates
//===----------------------------------------------------------------------===//

// The constant-materialization ladder: a 64-bit constant is realized by the
// cheapest instruction whose signed-immediate field it fits in. The three
// ranges nest (14 ⊂ 22 ⊂ 64); the AddedComplexity annotations on the
// materialization patterns below make TableGen pick the narrowest fit.

// immSExt14 - fits a signed 14-bit field (the 'adds' immediate).
def immSExt14 : PatLeaf<(i64 imm), [{
  int64_t v = (int64_t)N->getZExtValue();
  return (v <= 8191 && v >= -8192);
}]>;

// immSExt22 - fits a signed 22-bit field. 'mov r1 = imm22' is the architectural
// pseudo-op of 'addl r1 = imm22, r0' (the immediate is sign-extended to 64
// bits), so a single A-slot instruction covers this range without a full 'movl'.
def immSExt22 : PatLeaf<(i64 imm), [{
  int64_t v = (int64_t)N->getZExtValue();
  return (v < (1 << 21) && v >= -(1 << 21));
}]>;

// imm64 - matches any 64-bit constant; the unpredicated 'movl' catch-all.
def imm64 : PatLeaf<(i64 imm)>;

// is32ones - the constant 0x00000000FFFFFFFF, the mask of a 32->64 zero-extend
// ('zxt4'). Lets the i32->i64 zero-extend select to a single instruction.
def is32ones : PatLeaf<(i64 imm), [{
  return ((uint64_t)N->getZExtValue() == 0x00000000FFFFFFFFULL);
}]>;

//===----------------------------------------------------------------------===//
// Instructions
//===----------------------------------------------------------------------===//

def ADD  : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
           "add $dst = $src1, $src2",
           [(set GR:$dst, (add GR:$src1, GR:$src2))]>, isA;

def ADD1 : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
           "add $dst = $src1, $src2, 1", []>, isA;

// 'adds' (A4) is a register + signed-14-bit-immediate add. Its register
// operand r3 may be any GR, so it doubles as a general add-immediate.
let AddedComplexity = 2 in
def ADDS : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, s14imm:$imm),
           "adds $dst = $imm, $src1",
           [(set GR:$dst, (add GR:$src1, immSExt14:$imm))]>, isA;

// 'addl' (A5) carries a wider signed-22-bit immediate, but it pays for those
// extra bits with a 2-bit register field: its addend must be r0-r3 (in practice
// only r0, since r1/r2 are reserved and r3 is the lone allocatable member of
// GR03).
// Used in constant materialization only to avoid running out of GR03 registers.
// FIXME: Make this usable for general use.
def ADDL : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR03:$src1, s22imm:$imm),
           "addl $dst = $imm, $src1", []>, isA;

def MOVL : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins s64imm:$imm),
           "movl $dst = $imm",
           [(set GR:$dst, imm64:$imm)]>, isLX;

// Bare-constant materialization ladder, narrowest-fit first (AddedComplexity
// 2 > 1 > 0): 'adds rX = imm14, r0' for 14-bit values, 'addl rX = imm22, r0'
// (the 'mov rX = imm22' pseudo-op; r0 is a valid GR03 addend) for 22-bit, and
// the unpredicated 'movl' (above) as the catch-all.
let AddedComplexity = 2 in
def : Pat<(i64 immSExt14:$imm), (ADDS r0, immSExt14:$imm)>;
let AddedComplexity = 1 in
def : Pat<(i64 immSExt22:$imm), (ADDL r0, immSExt22:$imm)>;

def ADDL_GA : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, globaladdress:$imm),
           "addl $dst = $imm, $src1", []>, isA;

// movl of a relocated symbol: materializes a full 64-bit symbol-relative value
// directly in the instruction (no GOT). Hand-selected (no DAG pattern) for the
// local-exec TLS sequence - 'movl rX = @tprel(sym)' (R_IA64_TPREL64I) - which
// must use a direct relocation since local-exec by definition skips the GOT;
// the 64-bit form dodges the addl imm22/r0-r3 restriction for any tp offset.
def MOVL_GA : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins globaladdress:$imm),
           "movl $dst = $imm", []>, isLX;

def ADDL_EA : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, calltarget:$imm),
           "addl $dst = $imm, $src1", []>, isA;

def SUB  : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
           "sub $dst = $src1, $src2",
           [(set GR:$dst, (sub GR:$src1, GR:$src2))]>, isA;

def SUB1 : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
           "sub $dst = $src1, $src2, 1", []>, isA;

let Constraints = "$src1 = $dst" in {
def TPCADDIMM22 : AForm<0x03, 0x0b,
  (outs GR:$dst), (ins GR:$src1, s22imm:$imm, PR:$qp),
    "($qp) add $dst = $imm, $dst">, isA;
def TPCADDS : AForm_DAG<0x03, 0x0b,
  (outs GR:$dst), (ins GR:$src1, s14imm:$imm, PR:$qp),
    "($qp) adds $dst = $imm, $dst", []>, isA;
def TPCMPIMM8NE : AForm<0x03, 0x0b,
  (outs PR:$dst), (ins PR:$src1, s22imm:$imm, GR:$src2, PR:$qp),
    "($qp) cmp.ne $dst , p0 = $imm, $src2">, isA;
}

def SXT1 : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src), "sxt1 $dst = $src",
           [(set GR:$dst, (sext_inreg GR:$src, i8))]>, isI;
def ZXT1 : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src), "zxt1 $dst = $src",
           [(set GR:$dst, (and GR:$src, 255))]>, isI;
def SXT2 : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src), "sxt2 $dst = $src",
           [(set GR:$dst, (sext_inreg GR:$src, i16))]>, isI;
def ZXT2 : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src), "zxt2 $dst = $src",
           [(set GR:$dst, (and GR:$src, 65535))]>, isI;
def SXT4 : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src), "sxt4 $dst = $src",
           [(set GR:$dst, (sext_inreg GR:$src, i32))]>, isI;
def ZXT4 : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src), "zxt4 $dst = $src",
           [(set GR:$dst, (and GR:$src, is32ones))]>, isI;

def MIX1L : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
          "mix1.l $dst = $src1, $src2", []>, isI;
def MIX2L : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
          "mix2.l $dst = $src1, $src2", []>, isI;
def MIX4L : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
          "mix4.l $dst = $src1, $src2", []>, isI;
def MIX1R : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
          "mix1.r $dst = $src1, $src2", []>, isI;
def MIX2R : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
          "mix2.r $dst = $src1, $src2", []>, isI;
def MIX4R : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
          "mix4.r $dst = $src1, $src2", []>, isI;

def GETFSIGD : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins FP:$src),
  "getf.sig $dst = $src", []>, isM;
def SETFSIGD : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins GR:$src),
  "setf.sig $dst = $src", []>, isM;

def XMALD : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3),
  "xma.l $dst = $src1, $src2, $src3", []>, isF;
def XMAHD : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3),
  "xma.h $dst = $src1, $src2, $src3", []>, isF;
def XMAHUD : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3),
  "xma.hu $dst = $src1, $src2, $src3", []>, isF;

// IA-64 has no integer multiply unit; 'mul' is synthesized through the FP
// fixed-point multiply-add (xma) pipe. Move both operands into FP registers
// (setf.sig), multiply-add with F0 (the fixed +0.0) as the addend so the
// result is just the product - xma.l yields the low 64 bits, which is exactly
// the low-half integer 'mul' - then move the result back to a GR (getf.sig).
// The high 64 bits of a 64x64 product come from the same pipe: xma.hu for the
// unsigned high (mulhu), xma.h for the signed high (mulhs).
def : Pat<(mul GR:$src1, GR:$src2),
          (GETFSIGD (f64 (XMALD (f64 (SETFSIGD GR:$src1)),
                                (f64 (SETFSIGD GR:$src2)), (f64 F0))))>;
def : Pat<(mulhu GR:$src1, GR:$src2),
          (GETFSIGD (f64 (XMAHUD (f64 (SETFSIGD GR:$src1)),
                                 (f64 (SETFSIGD GR:$src2)), (f64 F0))))>;
def : Pat<(mulhs GR:$src1, GR:$src2),
          (GETFSIGD (f64 (XMAHD (f64 (SETFSIGD GR:$src1)),
                                (f64 (SETFSIGD GR:$src2)), (f64 F0))))>;

def AND   : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
          "and $dst = $src1, $src2",
          [(set GR:$dst, (and GR:$src1, GR:$src2))]>, isA;
def ANDCM : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
          "andcm $dst = $src1, $src2", []>, isA;
// TODO: and/andcm/or/xor/add/sub/shift immediate forms
def OR    : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
          "or $dst = $src1, $src2",
          [(set GR:$dst, (or GR:$src1, GR:$src2))]>, isA;

def pOR   : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2, PR:$qp),
          "($qp) or $dst = $src1, $src2">, isA;

// FIXME: Use both results of the comparison.
def CMPEQ : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins GR:$src1, GR:$src2),
          "cmp.eq $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc GR:$src1, GR:$src2, SETEQ))]>, isA;
def CMPGT : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins GR:$src1, GR:$src2),
          "cmp.gt $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc GR:$src1, GR:$src2, SETGT))]>, isA;
def CMPGE : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins GR:$src1, GR:$src2),
          "cmp.ge $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc GR:$src1, GR:$src2, SETGE))]>, isA;
def CMPLT : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins GR:$src1, GR:$src2),
          "cmp.lt $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc GR:$src1, GR:$src2, SETLT))]>, isA;
def CMPLE : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins GR:$src1, GR:$src2),
          "cmp.le $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc GR:$src1, GR:$src2, SETLE))]>, isA;
def CMPNE : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins GR:$src1, GR:$src2),
          "cmp.ne $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc GR:$src1, GR:$src2, SETNE))]>, isA;
def CMPLTU: AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins GR:$src1, GR:$src2),
          "cmp.ltu $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc GR:$src1, GR:$src2, SETULT))]>, isA;
def CMPGTU: AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins GR:$src1, GR:$src2),
          "cmp.gtu $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc GR:$src1, GR:$src2, SETUGT))]>, isA;
def CMPLEU: AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins GR:$src1, GR:$src2),
          "cmp.leu $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc GR:$src1, GR:$src2, SETULE))]>, isA;
def CMPGEU: AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins GR:$src1, GR:$src2),
          "cmp.geu $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc GR:$src1, GR:$src2, SETUGE))]>, isA;

// Compares with an 8-bit immediate (A8): "cmp.rel p = imm8, r3" compares
// imm8 (sign-extended) with r3. A8 has eq, lt and ltu; ne, ge and geu are
// the same instructions with the two predicate targets swapped.
foreach Rel = ["EQ", "NE", "LT", "GE", "LTU", "GEU"] in
def CMP#Rel#I : AForm<0x03, 0x0b, (outs PR:$dst), (ins s8imm64:$imm, GR:$src),
  "cmp."#!tolower(Rel)#" $dst, p0 = $imm, $src">, isA;

// An immediate in -128..127, or one whose value minus 1 is in -128..127 (for
// a < c as !(c - 1 < a)), and the value minus 1.
def immS8 : ImmLeaf<i64, [{ return isInt<8>(Imm); }]>;
def immS8Dec : ImmLeaf<i64, [{ return isInt<8>(Imm - 1); }]>;
def immS8DecNZ : ImmLeaf<i64, [{ return Imm != 0 && isInt<8>(Imm - 1); }]>;
def DecImm : SDNodeXForm<imm, [{
  return CurDAG->getSignedTargetConstant(N->getSExtValue() - 1, SDLoc(N),
                                         MVT::i64);
}]>;

// a rel c with a small constant c: the constant is the first operand of the
// A8 form, so the relation turns around.
def : Pat<(setcc GR:$a, immS8:$c, SETEQ), (CMPEQI imm:$c, GR:$a)>;
def : Pat<(setcc GR:$a, immS8:$c, SETNE), (CMPNEI imm:$c, GR:$a)>;
def : Pat<(setcc GR:$a, immS8:$c, SETGT), (CMPLTI imm:$c, GR:$a)>;
def : Pat<(setcc GR:$a, immS8:$c, SETLE), (CMPGEI imm:$c, GR:$a)>;
def : Pat<(setcc GR:$a, immS8Dec:$c, SETLT), (CMPGEI (DecImm imm:$c), GR:$a)>;
def : Pat<(setcc GR:$a, immS8Dec:$c, SETGE), (CMPLTI (DecImm imm:$c), GR:$a)>;
def : Pat<(setcc GR:$a, immS8:$c, SETUGT), (CMPLTUI imm:$c, GR:$a)>;
def : Pat<(setcc GR:$a, immS8:$c, SETULE), (CMPGEUI imm:$c, GR:$a)>;
def : Pat<(setcc GR:$a, immS8DecNZ:$c, SETULT),
          (CMPGEUI (DecImm imm:$c), GR:$a)>;
def : Pat<(setcc GR:$a, immS8DecNZ:$c, SETUGE),
          (CMPLTUI (DecImm imm:$c), GR:$a)>;

// FP compares. Each sets a predicate from an IA-64 fcmp relation. The ordered
// relations (eq/lt/le/gt/ge) are false when an operand is NaN; the negated
// relations (nlt/nle/ngt/nge) and unord are true when unordered - exactly the
// U-prefixed setcc semantics. SETONE/SETUEQ have no single relation and are
// expanded by the legalizer (setCondCodeAction) into a pair of these joined by
// the i1 and/or patterns.
def FCMPEQ : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins FP:$src1, FP:$src2),
          "fcmp.eq $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc (f64 FP:$src1), (f64 FP:$src2), SETOEQ))]>, isF;
def FCMPGT : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins FP:$src1, FP:$src2),
          "fcmp.gt $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc (f64 FP:$src1), (f64 FP:$src2), SETOGT))]>, isF;
def FCMPGE : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins FP:$src1, FP:$src2),
          "fcmp.ge $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc (f64 FP:$src1), (f64 FP:$src2), SETOGE))]>, isF;
def FCMPLT : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins FP:$src1, FP:$src2),
          "fcmp.lt $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc (f64 FP:$src1), (f64 FP:$src2), SETOLT))]>, isF;
def FCMPLE : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins FP:$src1, FP:$src2),
          "fcmp.le $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc (f64 FP:$src1), (f64 FP:$src2), SETOLE))]>, isF;
def FCMPNE : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins FP:$src1, FP:$src2),
          "fcmp.neq $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc (f64 FP:$src1), (f64 FP:$src2), SETUNE))]>, isF;
def FCMPORD : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins FP:$src1, FP:$src2),
          "fcmp.ord $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc (f64 FP:$src1), (f64 FP:$src2), SETO))]>, isF;
def FCMPUNORD : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins FP:$src1, FP:$src2),
          "fcmp.unord $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc (f64 FP:$src1), (f64 FP:$src2), SETUO))]>, isF;
def FCMPNLT : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins FP:$src1, FP:$src2),
          "fcmp.nlt $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc (f64 FP:$src1), (f64 FP:$src2), SETUGE))]>, isF;
def FCMPNLE : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins FP:$src1, FP:$src2),
          "fcmp.nle $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc (f64 FP:$src1), (f64 FP:$src2), SETUGT))]>, isF;
def FCMPNGT : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins FP:$src1, FP:$src2),
          "fcmp.ngt $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc (f64 FP:$src1), (f64 FP:$src2), SETULE))]>, isF;
def FCMPNGE : AForm_DAG<0x03, 0x0b, (outs PR:$dst), (ins FP:$src1, FP:$src2),
          "fcmp.nge $dst, p0 = $src1, $src2",
          [(set PR:$dst, (setcc (f64 FP:$src1), (f64 FP:$src2), SETULT))]>, isF;

// The "plain" (NaN-don't-care) FP conditions, which the optimizer emits when
// NaN ordering is irrelevant (e.g. comparing a folded constant). Map them to
// the ordered relations: NaN compares false, matching the hardware fcmp.
def : Pat<(setcc (f64 FP:$a), (f64 FP:$b), SETEQ), (FCMPEQ FP:$a, FP:$b)>;
def : Pat<(setcc (f64 FP:$a), (f64 FP:$b), SETGT), (FCMPGT FP:$a, FP:$b)>;
def : Pat<(setcc (f64 FP:$a), (f64 FP:$b), SETGE), (FCMPGE FP:$a, FP:$b)>;
def : Pat<(setcc (f64 FP:$a), (f64 FP:$b), SETLT), (FCMPLT FP:$a, FP:$b)>;
def : Pat<(setcc (f64 FP:$a), (f64 FP:$b), SETLE), (FCMPLE FP:$a, FP:$b)>;
def : Pat<(setcc (f64 FP:$a), (f64 FP:$b), SETNE), (FCMPNE FP:$a, FP:$b)>;

// f32 comparisons reuse the same (precision-independent) FCMP* instructions:
// the register compare looks at the full 82-bit register-format value, so a
// single-precision operand needs no separate compare. Mirror the f64 rules.
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETOEQ), (FCMPEQ FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETOGT), (FCMPGT FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETOGE), (FCMPGE FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETOLT), (FCMPLT FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETOLE), (FCMPLE FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETUNE), (FCMPNE FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETO),   (FCMPORD FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETUO),  (FCMPUNORD FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETUGE), (FCMPNLT FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETUGT), (FCMPNLE FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETULE), (FCMPNGT FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETULT), (FCMPNGE FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETEQ),  (FCMPEQ FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETGT),  (FCMPGT FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETGE),  (FCMPGE FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETLT),  (FCMPLT FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETLE),  (FCMPLE FP:$a, FP:$b)>;
def : Pat<(setcc (f32 FP:$a), (f32 FP:$b), SETNE),  (FCMPNE FP:$a, FP:$b)>;

def PCMPEQUNCR0R0 : AForm<0x03, 0x0b, (outs PR:$dst), (ins PR:$qp),
    "($qp) cmp.eq.unc $dst, p0 = r0, r0">, isA;

// Materialization of PR (i1) constants using CMPNE/CMPEQ.
def : Pat<(i1 0), (CMPNE r0, r0)>;
def : Pat<(i1 1), (CMPEQ r0, r0)>;
def : Pat<(i1 -1), (CMPEQ r0, r0)>;

let Constraints = "$bogus = $dst" in {
  def TPCMPEQR0R0 : AForm<0x03, 0x0b, (outs PR:$dst), (ins PR:$bogus, PR:$qp),
    "($qp) cmp.eq $dst, p0 = r0, r0">, isA;
  def TPCMPNER0R0 : AForm<0x03, 0x0b, (outs PR:$dst), (ins PR:$bogus, PR:$qp),
    "($qp) cmp.ne $dst, p0 = r0, r0">, isA;
}

def XOR   : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
          "xor $dst = $src1, $src2",
          [(set GR:$dst, (xor GR:$src1, GR:$src2))]>, isA;

def SHLADD: AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1,s64imm:$imm,GR:$src2),
          "shladd $dst = $src1, $imm, $src2", []>, isA;

def SHL   : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
          "shl $dst = $src1, $src2",
          [(set GR:$dst, (shl GR:$src1, GR:$src2))]>, isI;

def SHRU  : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
          "shr.u $dst = $src1, $src2",
          [(set GR:$dst, (srl GR:$src1, GR:$src2))]>, isI;

def SHRS  : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, GR:$src2),
          "shr $dst = $src1, $src2",
          [(set GR:$dst, (sra GR:$src1, GR:$src2))]>, isI;

def MOV : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$src), "mov $dst = $src">, isA;
// Restore ar.pfs from a general register: 'mov ar.pfs = rN'. ar.pfs lives in
// its own (AR) register class, so this is a distinct instruction from the
// GR->GR MOV above; copyPhysReg emits it for copies into AR_PFS.
let hasSideEffects = 1 in
def MOV_TO_AR_PFS : AForm<0x03, 0x0b, (outs AR:$dst), (ins GR:$src),
  "mov $dst = $src">, isA;
// Move a general register into a branch register: 'mov b6 = rN'. Like ar.pfs
// above, b6 is in its own (BR) class; copyPhysReg emits this for copies into it.
def MOV_TO_BR : AForm<0x03, 0x0b, (outs BR:$dst), (ins GR:$src),
  "mov $dst = $src">, isA;
def FMOV : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "mov $dst = $src">, isF; // XXX: there _is_ no fmov
def PMOV : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$src, PR:$qp),
  "($qp) mov $dst = $src">, isA;

// 'mov rN = pr' and 'mov pr = rN' read and write all the predicates, which
// the operands do not show.
let hasSideEffects = 1 in {
def SPILL_ALL_PREDICATES_TO_GR : AForm<0x03, 0x0b, (outs GR:$dst), (ins),
  "mov $dst = pr">, isI;
def FILL_ALL_PREDICATES_FROM_GR : AForm<0x03, 0x0b, (outs), (ins GR:$src),
  "mov pr = $src">, isI;
}

let Constraints = "$src2 = $dst" in {
  def CMOV : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$src2, GR:$src, QPR:$qp),
    "($qp) mov $dst = $src">, isA;
}

def PFMOV : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src, PR:$qp),
  "($qp) mov $dst = $src">, isF;

let Constraints = "$src2 = $dst" in {
  def CFMOV : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src2, FP:$src, PR:$qp),
    "($qp) mov $dst = $src">, isF;
}

// IA-64 predicates rather than branching: lower (select p, t, f) to a single
// predicated move whose *false* value enters through the tied default operand,
// predicating only the *true* arm:
//   mov dst = f  ;;  (p) mov dst = t
// The complement predicate is never needed, so no bidirectional compare is
// required; the mandatory stop after the predicate-defining cmp covers the
// def->use hazard regardless. The i1 condition is already a PR (our setcc
// yields one), so select(setcc(..), t, f) consumes the cmp we already emit.
def : Pat<(i64 (select PR:$qp, GR:$t, GR:$f)), (CMOV  GR:$f, GR:$t, PR:$qp)>;
def : Pat<(f32 (select PR:$qp, FP:$t, FP:$f)), (CFMOV FP:$f, FP:$t, PR:$qp)>;
def : Pat<(f64 (select PR:$qp, FP:$t, FP:$f)), (CFMOV FP:$f, FP:$t, PR:$qp)>;
def : Pat<(f80 (select PR:$qp, FP:$t, FP:$f)), (CFMOV FP:$f, FP:$t, PR:$qp)>;
// Selecting one predicate from two: there is no predicated predicate-move, so
// widen each arm to a 0/1 GR (the zext-PR sequence), CMOV those, and compare the
// result back to a predicate (!= 0). Mirrors the pre-removal SELECTBOOL.
def : Pat<(i1 (select PR:$qp, PR:$t, PR:$f)),
          (CMPNE (CMOV (TPCADDS (ADDS r0, 0), 1, PR:$f),
                       (TPCADDS (ADDS r0, 0), 1, PR:$t), PR:$qp),
                 r0)>;

// Call-frame setup/teardown.
// They def/use sp (r12); IA64FrameLowering::eliminateCallFramePseudoInstr reads
// the byte count from operand 0 and turns them into sp adjustments (or erases
// them).
let Defs = [r12], Uses = [r12] in {
def ADJUSTCALLSTACKDOWN : PseudoInstIA64_DAG<(outs),
                          (ins i64imm:$amt1, i64imm:$amt2),
                          "// ADJUSTCALLSTACKDOWN",
                          [(callseq_start timm:$amt1, timm:$amt2)]>;
def ADJUSTCALLSTACKUP : PseudoInstIA64_DAG<(outs),
                        (ins i64imm:$amt1, i64imm:$amt2),
                        "// ADJUSTCALLSTACKUP",
                        [(callseq_end timm:$amt1, timm:$amt2)]>;
}

let hasSideEffects = 1 in
def ALLOC : AForm<0x03, 0x0b,
  (outs GR:$dst), (ins i8imm:$inputs, i8imm:$locals, i8imm:$outputs, i8imm:$rotating),
    "alloc $dst = ar.pfs,$inputs,$locals,$outputs,$rotating">, isM;

let Constraints = "$src2 = $dst" in {
  def TCMPNE : AForm<0x03, 0x0b,
  (outs PR:$dst), (ins PR:$src2, GR:$src3, GR:$src4),
    "cmp.ne $dst, p0 = $src3, $src4">, isA;

  def TPCMPEQOR : AForm<0x03, 0x0b,
  (outs PR:$dst), (ins PR:$src2, GR:$src3, GR:$src4, PR:$qp),
    "($qp) cmp.eq.or $dst, p0 = $src3, $src4">, isA;

  def TPCMPNE : AForm<0x03, 0x0b,
  (outs PR:$dst), (ins PR:$src2, GR:$src3, GR:$src4, PR:$qp),
    "($qp) cmp.ne $dst, p0 = $src3, $src4">, isA;

  def TPCMPEQ : AForm<0x03, 0x0b,
  (outs PR:$dst), (ins PR:$src2, GR:$src3, GR:$src4, PR:$qp),
    "($qp) cmp.eq $dst, p0 = $src3, $src4">, isA;
}

// Parallel compares. An and-type compare clears its target if the relation
// is false. An or-type compare sets its target if the relation is true. Else
// the target keeps its value ($old). Compares of one type can write the same
// target in one instruction group, so a chain of conditions joined by && or
// || takes two groups: the first compare, then all the others. The relation
// is eq or ne with a register or an 8-bit immediate, or a relation of zero
// and a register ("cmp.gt.and p = r0, r3" is 0 > r3).
// ($qp) cmp.eq.or p = r0, r0 sets p if qp. ($qp) cmp.ne.and p = r0, r0
// clears p if qp. They join a predicate that is not a compare of this kind.
let Constraints = "$old = $dst" in
foreach Ty = ["AND", "OR"] in {
  defvar T = !tolower(Ty);
  let ParCmp = !if(!eq(Ty, "AND"), 1, 2) in {
    foreach Rel = ["EQ", "NE"] in {
      def CMP#Rel#_#Ty : AForm<0x03, 0x0b, (outs PR:$dst),
          (ins PR:$old, GR:$src1, GR:$src2),
          "cmp."#!tolower(Rel)#"."#T#" $dst, p0 = $src1, $src2">, isA;
      def CMP#Rel#I_#Ty : AForm<0x03, 0x0b, (outs PR:$dst),
          (ins PR:$old, s8imm64:$imm, GR:$src),
          "cmp."#!tolower(Rel)#"."#T#" $dst, p0 = $imm, $src">, isA;
    }
    foreach Rel = ["GT", "LE", "GE", "LT"] in
      def CMP#Rel#Z_#Ty : AForm<0x03, 0x0b, (outs PR:$dst),
          (ins PR:$old, GR:$src),
          "cmp."#!tolower(Rel)#"."#T#" $dst, p0 = r0, $src">, isA;
  }
}
let Constraints = "$old = $dst" in {
  let ParCmp = 1 in
  def PCLR : AForm<0x03, 0x0b, (outs PR:$dst), (ins PR:$old, PR:$qp),
    "($qp) cmp.ne.and $dst, p0 = r0, r0">, isA;
  let ParCmp = 2 in
  def PSET : AForm<0x03, 0x0b, (outs PR:$dst), (ins PR:$old, PR:$qp),
    "($qp) cmp.eq.or $dst, p0 = r0, r0">, isA;
}

/// A compare of register a and constant C with condition CC that is the
/// same as "0 Rel a".
class ZeroRel<CondCode cc, int c, string rel> {
  CondCode CC = cc;
  int C = c;
  string Rel = rel;
}

/// The patterns of the parallel compares of type Ty for the i1 operation Op.
multiclass ParCmpPats<SDNode Op, string Ty> {
  def : Pat<(Op PR:$p, (setcc GR:$a, immS8:$c, SETEQ)),
            (!cast<Instruction>("CMPEQI_"#Ty) PR:$p, imm:$c, GR:$a)>;
  def : Pat<(Op PR:$p, (setcc GR:$a, immS8:$c, SETNE)),
            (!cast<Instruction>("CMPNEI_"#Ty) PR:$p, imm:$c, GR:$a)>;
  def : Pat<(Op PR:$p, (setcc GR:$a, GR:$b, SETEQ)),
            (!cast<Instruction>("CMPEQ_"#Ty) PR:$p, GR:$a, GR:$b)>;
  def : Pat<(Op PR:$p, (setcc GR:$a, GR:$b, SETNE)),
            (!cast<Instruction>("CMPNE_"#Ty) PR:$p, GR:$a, GR:$b)>;
  // a < 0 is 0 > a, a > 0 is 0 < a, a <= 0 is 0 >= a and a >= 0 is 0 <= a.
  // a > -1 and a < 1 are the same as a >= 0 and a <= 0.
  foreach P = [ZeroRel<SETLT, 0, "GT">, ZeroRel<SETGT, 0, "LT">,
               ZeroRel<SETLE, 0, "GE">, ZeroRel<SETGE, 0, "LE">,
               ZeroRel<SETGT, -1, "LE">, ZeroRel<SETLT, 1, "GE">] in
    def : Pat<(Op PR:$p, (setcc GR:$a, (i64 P.C), P.CC)),
              (!cast<Instruction>("CMP"#P.Rel#"Z_"#Ty) PR:$p, GR:$a)>;
}
defm : ParCmpPats<and, "AND">;
defm : ParCmpPats<or, "OR">;
def : Pat<(or PR:$p, PR:$q), (PSET PR:$p, PR:$q)>;
def : Pat<(ia64_pclr PR:$p, PR:$q), (PCLR PR:$p, PR:$q)>;

def MOVSIMM14 : AForm<0x03, 0x0b, (outs GR:$dst), (ins s14imm:$imm),
  "mov $dst = $imm">, isA;
def MOVSIMM22 : AForm<0x03, 0x0b, (outs GR:$dst), (ins s22imm:$imm),
  "mov $dst = $imm">, isA;
def MOVLIMM64 : AForm<0x03, 0x0b, (outs GR:$dst), (ins s64imm:$imm),
  "movl $dst = $imm">, isLX;

def SHLI : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, u6imm:$imm),
  "shl $dst = $src1, $imm">, isI;
def SHRUI : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, u6imm:$imm),
  "shr.u $dst = $src1, $imm">, isI;
def SHRSI : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, u6imm:$imm),
  "shr $dst = $src1, $imm">, isI;

// Shifts by a constant count use the immediate forms (dep.z and extr). They
// need no register for the count.
def immU6 : ImmLeaf<i64, [{ return Imm >= 0 && Imm < 64; }]>;
def u6_xform : SDNodeXForm<imm, [{
  return CurDAG->getTargetConstant(N->getZExtValue(), SDLoc(N), MVT::i8);
}]>;
def : Pat<(shl GR:$a, (i64 immU6:$c)), (SHLI GR:$a, (u6_xform $c))>;
def : Pat<(srl GR:$a, (i64 immU6:$c)), (SHRUI GR:$a, (u6_xform $c))>;
def : Pat<(sra GR:$a, (i64 immU6:$c)), (SHRSI GR:$a, (u6_xform $c))>;

def EXTRU : AForm<0x03, 0x0b,
  (outs GR:$dst), (ins GR:$src1, u6imm:$imm1, u6imm:$imm2),
  "extr.u $dst = $src1, $imm1, $imm2">, isI;

// Extend PR into GR.
// zext/anyext set the low bit (0/1); sext fills the whole register, since for
// a 1-bit value, the bit is the sign (set -> all-ones, -1).
def : Pat<(zext PR:$src),   (TPCADDS (ADDS r0, 0),  1, PR:$src)>;
def : Pat<(anyext PR:$src), (TPCADDS (ADDS r0, 0),  1, PR:$src)>;
def : Pat<(sext PR:$src),   (TPCADDS (ADDS r0, 0), -1, PR:$src)>;

// Truncate GR into PR.
// The predicate is the low bit (extr.u, then compare != 0).
def : Pat<(i1 (trunc GR:$src)), (CMPNE (EXTRU GR:$src, 0, 1), r0)>;

def DEPZ : AForm<0x03, 0x0b,
  (outs GR:$dst), (ins GR:$src1, u6imm:$imm1, u6imm:$imm2),
  "dep.z $dst = $src1, $imm1, $imm2">, isI;

def PCMPEQOR : AForm<0x03, 0x0b, (outs PR:$dst), (ins GR:$src1, GR:$src2, PR:$qp),
  "($qp) cmp.eq.or $dst, p0 = $src1, $src2">, isA;
def PCMPEQUNC : AForm<0x03, 0x0b, (outs PR:$dst), (ins GR:$src1, GR:$src2, PR:$qp),
  "($qp) cmp.eq.unc $dst, p0 = $src1, $src2">, isA;
def PCMPNE : AForm<0x03, 0x0b, (outs PR:$dst), (ins GR:$src1, GR:$src2, PR:$qp),
  "($qp) cmp.ne $dst, p0 = $src1, $src2">, isA;

// Two-destination form of CMPEQ.
def BCMPEQ : AForm<0x03, 0x0b, (outs PR:$dst1, PR:$dst2), (ins GR:$src1, GR:$src2),
  "cmp.eq $dst1, dst2 = $src1, $src2">, isA;

// Binary logical operations (implemented using conditional assignment).
def : Pat<(i1 (and PR:$src1, PR:$src2)),
  // $dst <- $src1
  // $aux <- 1
  // if ($src2) $aux <- 0
  // if ($aux)  $dst <- 0
  (TPCMPNE (TPCMPEQ (CMPNE r0, r0), r0, r0, $src1), r0, r0,
    (TPCMPNE (CMPEQ r0, r0), r0, r0, $src2))>;
def : Pat<(i1 (xor PR:$src1, PR:$src2)),
  // $aux1 <- $src1
  // if ($src2) $aux1 <- 0
  // $aux2 <- $src2
  // if ($src1) $aux2 <- 0
  // $dst <- $p1
  // if ($aux2) $dst <- 1
  (TPCMPEQ
    (TPCMPNE (TPCMPEQ (CMPNE r0, r0), r0, r0, $src1), r0, r0, $src2),
    r0, r0,
    (TPCMPNE (TPCMPEQ (CMPNE r0, r0), r0, r0, $src2), r0, r0, $src1))>;

def ADDIMM14 : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, s14imm:$imm),
  "adds $dst = $imm, $src1">, isA;
def ADDIMM22 : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, s22imm:$imm),
  "add $dst = $imm, $src1">, isA;
def CADDIMM22 : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$src1, s22imm:$imm, PR:$qp),
  "($qp) add $dst = $imm, $src1">, isA;
def SUBIMM8 : AForm<0x03, 0x0b, (outs GR:$dst), (ins s8imm:$imm, GR:$src2),
  "sub $dst = $imm, $src2">, isA;

let mayStore = 1 in {
  def ST1 : AForm<0x03, 0x0b, (outs), (ins GR:$dstPtr, GR:$value),
    "st1 [$dstPtr] = $value">, isM;
  def ST2 : AForm<0x03, 0x0b, (outs), (ins GR:$dstPtr, GR:$value),
    "st2 [$dstPtr] = $value">, isM;
  def ST4 : AForm<0x03, 0x0b, (outs), (ins GR:$dstPtr, GR:$value),
    "st4 [$dstPtr] = $value">, isM;
  def ST8 : AForm<0x03, 0x0b, (outs), (ins GR:$dstPtr, GR:$value),
    "st8 [$dstPtr] = $value">, isM;
  def STF4 : AForm<0x03, 0x0b, (outs), (ins GR:$dstPtr, FP:$value),
    "stfs [$dstPtr] = $value">, isM;
  def STF8 : AForm<0x03, 0x0b, (outs), (ins GR:$dstPtr, FP:$value),
    "stfd [$dstPtr] = $value">, isM;
  def STF_SPILL : AForm<0x03, 0x0b, (outs), (ins GR:$dstPtr, FP:$value),
    "stf.spill [$dstPtr] = $value">, isM;
  // Store the 80-bit double-extended (long double) memory format: 10 bytes,
  // the C 'long double' object format. Distinct from stf.spill (16-byte raw
  // register format used for vreg spills).
  def STFE : AForm<0x03, 0x0b, (outs), (ins GR:$dstPtr, FP:$value),
    "stfe [$dstPtr] = $value">, isM;
}

let canFoldAsLoad = 1, mayLoad = 1 in {
  def LD1 : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$srcPtr),
    "ld1 $dst = [$srcPtr]">, isM;
  def LD2 : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$srcPtr),
    "ld2 $dst = [$srcPtr]">, isM;
  def LD4 : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$srcPtr),
    "ld4 $dst = [$srcPtr]">, isM;
  def LD8 : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$srcPtr),
    "ld8 $dst = [$srcPtr]">, isM;
  def LDF4 : AForm<0x03, 0x0b, (outs FP:$dst), (ins GR:$srcPtr),
    "ldfs $dst = [$srcPtr]">, isM;
  def LDF8 : AForm<0x03, 0x0b, (outs FP:$dst), (ins GR:$srcPtr),
    "ldfd $dst = [$srcPtr]">, isM;
  def LDF_FILL : AForm<0x03, 0x0b, (outs FP:$dst), (ins GR:$srcPtr),
    "ldf.fill $dst = [$srcPtr]">, isM;
  // Load the 80-bit double-extended (long double) memory format; see STFE.
  def LDFE : AForm<0x03, 0x0b, (outs FP:$dst), (ins GR:$srcPtr),
    "ldfe $dst = [$srcPtr]">, isM;
}

// Post-increment loads and stores: "ld8 r1 = [r3], imm9" loads from r3 and
// then adds imm9 to r3; "st8 [r3] = r2, imm9" stores and adds. The new
// address is a second result, tied to the address input. The selector makes
// them from the POST_INC indexed loads and stores of the DAG combiner.
let mayLoad = 1, Constraints = "$base = $base_wb" in {
  foreach Sz = ["1", "2", "4", "8"] in
  def LD#Sz#_POST : AForm<0x03, 0x0b, (outs GR:$dst, GR:$base_wb),
    (ins GR:$base, s9imm:$inc), "ld"#Sz#" $dst = [$base], $inc">, isM;
  def LDF4_POST : AForm<0x03, 0x0b, (outs FP:$dst, GR:$base_wb),
    (ins GR:$base, s9imm:$inc), "ldfs $dst = [$base], $inc">, isM;
  def LDF8_POST : AForm<0x03, 0x0b, (outs FP:$dst, GR:$base_wb),
    (ins GR:$base, s9imm:$inc), "ldfd $dst = [$base], $inc">, isM;
  // The speculative forms (ld.s): see LD1_S.
  foreach Sz = ["1", "2", "4", "8"] in
  def LD#Sz#_S_POST : AForm<0x03, 0x0b, (outs GR:$dst, GR:$base_wb),
    (ins GR:$base, s9imm:$inc), "ld"#Sz#".s $dst = [$base], $inc">, isM;
  def LDF4_S_POST : AForm<0x03, 0x0b, (outs FP:$dst, GR:$base_wb),
    (ins GR:$base, s9imm:$inc), "ldfs.s $dst = [$base], $inc">, isM;
  def LDF8_S_POST : AForm<0x03, 0x0b, (outs FP:$dst, GR:$base_wb),
    (ins GR:$base, s9imm:$inc), "ldfd.s $dst = [$base], $inc">, isM;
}
let mayStore = 1, Constraints = "$base = $base_wb" in {
  foreach Sz = ["1", "2", "4", "8"] in
  def ST#Sz#_POST : AForm<0x03, 0x0b, (outs GR:$base_wb),
    (ins GR:$base, GR:$value, s9imm:$inc),
    "st"#Sz#" [$base] = $value, $inc">, isM;
  def STF4_POST : AForm<0x03, 0x0b, (outs GR:$base_wb),
    (ins GR:$base, FP:$value, s9imm:$inc), "stfs [$base] = $value, $inc">, isM;
  def STF8_POST : AForm<0x03, 0x0b, (outs GR:$base_wb),
    (ins GR:$base, FP:$value, s9imm:$inc), "stfd [$base] = $value, $inc">, isM;
}

// Data prefetch: "lfetch[.excl][.hint] [r3]". lfetch does not fault, and it
// writes no register. The hint is the cache level that the line goes to:
// none (all levels), .nt1 (not L1), .nt2 (not L1 or L2), .nta (not
// temporal in any level). .excl gets the line for a write. The selector
// makes them from llvm.prefetch (IA64DAGToDAGISel::selectPrefetch): the
// locality 3, 2, 1, 0 is no hint, .nt1, .nt2, .nta.
let hasSideEffects = 1, mayLoad = 1 in
foreach Excl = ["", "_EXCL"] in
foreach Hint = ["", "_NT1", "_NT2", "_NTA"] in
def LFETCH#Excl#Hint : AForm<0x03, 0x0b, (outs), (ins GR:$addr),
  "lfetch"#!tolower(!subst("_", ".", Excl#Hint))#" [$addr]">, isM;

// Data speculation (advanced loads). IA64Speculate moves a load above the
// stores that can change its memory: "ld.a" loads early and writes an ALAT
// entry for its target register; a store to the same address removes the
// entry. "ld.c.clr" stays where the load was. If the ALAT entry is still there,
// it keeps the register value and costs nothing; else it loads again. The
// check has the target of the advanced load as a tied input, so the register
// allocator gives both the same register. IA64Speculate checks this after
// register allocation and makes the check a plain load if not.
let mayLoad = 1 in {
  def LD1_A : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$srcPtr),
    "ld1.a $dst = [$srcPtr]">, isM;
  def LD2_A : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$srcPtr),
    "ld2.a $dst = [$srcPtr]">, isM;
  def LD4_A : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$srcPtr),
    "ld4.a $dst = [$srcPtr]">, isM;
  def LD8_A : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$srcPtr),
    "ld8.a $dst = [$srcPtr]">, isM;
  def LDF4_A : AForm<0x03, 0x0b, (outs FP:$dst), (ins GR:$srcPtr),
    "ldfs.a $dst = [$srcPtr]">, isM;
  def LDF8_A : AForm<0x03, 0x0b, (outs FP:$dst), (ins GR:$srcPtr),
    "ldfd.a $dst = [$srcPtr]">, isM;
  // Speculative advanced loads (ld.sa). IA64RegionSchedule moves a load
  // above a branch with ld.sa. A fault is deferred: the load writes NaT and
  // no ALAT entry, so the check load loads again where the load was, and
  // the fault occurs only on the path that needs the load.
  foreach Sz = ["1", "2", "4", "8"] in
    def LD#Sz#_SA : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$srcPtr),
      "ld"#Sz#".sa $dst = [$srcPtr]">, isM;
  def LDF4_SA : AForm<0x03, 0x0b, (outs FP:$dst), (ins GR:$srcPtr),
    "ldfs.sa $dst = [$srcPtr]">, isM;
  def LDF8_SA : AForm<0x03, 0x0b, (outs FP:$dst), (ins GR:$srcPtr),
    "ldfd.sa $dst = [$srcPtr]">, isM;
  // Speculative loads (ld.s). The speculative stage of a pipelined while
  // loop uses them (IA64RotatingExpander): the stage runs before the loop
  // knows that its iteration exists. A fault is deferred: the load writes
  // NaT (NaTVal in an FP register), and a chk.s finds it in the next stage.
  foreach Sz = ["1", "2", "4", "8"] in
    def LD#Sz#_S : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$srcPtr),
      "ld"#Sz#".s $dst = [$srcPtr]">, isM;
  def LDF4_S : AForm<0x03, 0x0b, (outs FP:$dst), (ins GR:$srcPtr),
    "ldfs.s $dst = [$srcPtr]">, isM;
  def LDF8_S : AForm<0x03, 0x0b, (outs FP:$dst), (ins GR:$srcPtr),
    "ldfd.s $dst = [$srcPtr]">, isM;
  let Constraints = "$dst = $prev" in {
    def LD1_C : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$prev, GR:$srcPtr),
      "ld1.c.clr $dst = [$srcPtr]">, isM;
    def LD2_C : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$prev, GR:$srcPtr),
      "ld2.c.clr $dst = [$srcPtr]">, isM;
    def LD4_C : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$prev, GR:$srcPtr),
      "ld4.c.clr $dst = [$srcPtr]">, isM;
    def LD8_C : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$prev, GR:$srcPtr),
      "ld8.c.clr $dst = [$srcPtr]">, isM;
    def LDF4_C : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$prev, GR:$srcPtr),
      "ldfs.c.clr $dst = [$srcPtr]">, isM;
    def LDF8_C : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$prev, GR:$srcPtr),
      "ldfd.c.clr $dst = [$srcPtr]">, isM;
  }
}

def POPCNT : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins GR:$src),
  "popcnt $dst = $src", [(set GR:$dst, (ctpop GR:$src))]>, isI;

// Memory fence. IA-64 ld/st are unordered beyond data dependence, so every
// atomic ordering above monotonic is realised as an 'mf' barrier (the type
// legalizer / AtomicExpand reduces acquire/release/seq_cst to monotonic
// access + fence). One full fence covers all of them. The atomic_fence node
// carries chain + side-effect (but not mayLoad/mayStore), so hasSideEffects=1
// matches its inferred properties and keeps the mf from being reordered or
// deleted.
let hasSideEffects = 1 in
def MF : AForm<0x03, 0x0b, (outs), (ins), "mf">, isM;
def : Pat<(atomic_fence timm, timm), (MF)>;

// Atomic compare-and-exchange. The IA-64 cmpxchg takes its comparand from the
// ar.ccv application register, so the comparand is first moved there by
// MOV_TO_AR_CCV; the cmpxchg then atomically compares ar.ccv against the memory
// word, stores $new on a match, and returns the original word (zero-extended
// into the GR for the narrow forms). Both are selected by hand in
// IA64ISelDAGToDAG: the mov is glued immediately before the cmpxchg, and the
// ar.ccv physreg def/use makes the bundler insert the required stop between
// them. The .acq completer gives the access acquire ordering; the
// release/seq_cst side is an 'mf' the selector prepends.
let Defs = [AR_CCV], hasSideEffects = 1 in
def MOV_TO_AR_CCV : AForm<0x03, 0x0b, (outs), (ins GR:$src),
  "mov ar.ccv = $src">, isM;

// Counted loops (HardwareLoops): ar.lc holds the iteration count minus one,
// and br.cloop closes the loop. The selector makes them from the
// llvm.set.loop.iterations and llvm.loop.decrement intrinsics.
let Defs = [AR_LC], hasSideEffects = 1 in
def MOV_TO_AR_LC : AForm<0x03, 0x0b, (outs), (ins GR:$src),
  "mov ar.lc = $src">, isI;
let Uses = [AR_LC], hasSideEffects = 1 in
def MOV_FROM_AR_LC : AForm<0x03, 0x0b, (outs GR:$dst), (ins),
  "mov $dst = ar.lc">, isI;

// Software-pipelined loops with rotating registers (IA64RotatingExpander).
// br.ctop renames the rotating registers: the value in f(N) moves to f(N+1),
// and the value in p(N) moves to p(N+1). p16 then gets 1 while ar.lc is not
// zero, else 0. So stage S of the loop body runs under p(16+S).
defvar RotatingPRs = !foreach(I, !range(16, 64), !cast<Register>("p"#I));
defvar RotatingFRs = !foreach(I, !range(32, 128), !cast<Register>("F"#I));
let hasSideEffects = 1 in {
// 'mov ar.ec = rN': the number of stages of the loop.
let Defs = [AR_EC] in
def MOV_TO_AR_EC : AForm<0x03, 0x0b, (outs), (ins GR:$src),
  "mov ar.ec = $src">, isI;
// 'mov pr.rot = 0x10000': p16 = 1, p17-p63 = 0. Only stage 0 runs in the
// first iteration.
let Defs = RotatingPRs in
def MOV_TO_PR_ROT_P16 : AForm<0x03, 0x0b, (outs), (ins),
  "mov pr.rot = 0x10000">, isI;
// 'mov pr = rN, 0x10000': write p16-p63 from bits 16-63 of rN. The software
// conventions make p16-p63 preserved: the loop gives them back with this.
let Defs = RotatingPRs in
def FILL_ROTATING_PREDICATES_FROM_GR : AForm<0x03, 0x0b, (outs),
  (ins GR:$src), "mov pr = $src, 0x10000">, isI;
// 'clrrrb': set the rotating register bases to zero. It must be the last
// instruction of its instruction group.
let Defs = !listconcat(RotatingPRs, RotatingFRs) in
def CLRRRB : AForm<0x03, 0x0b, (outs), (ins), "clrrrb">, isB;
}

let mayLoad = 1, mayStore = 1, hasSideEffects = 1, Uses = [AR_CCV] in {
  def CMPXCHG1 : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$ptr, GR:$new),
    "cmpxchg1.acq $dst = [$ptr], $new, ar.ccv">, isM;
  def CMPXCHG2 : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$ptr, GR:$new),
    "cmpxchg2.acq $dst = [$ptr], $new, ar.ccv">, isM;
  def CMPXCHG4 : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$ptr, GR:$new),
    "cmpxchg4.acq $dst = [$ptr], $new, ar.ccv">, isM;
  def CMPXCHG8 : AForm<0x03, 0x0b, (outs GR:$dst), (ins GR:$ptr, GR:$new),
    "cmpxchg8.acq $dst = [$ptr], $new, ar.ccv">, isM;
}

// Double-precision (f64) arithmetic carries the .d completer (53-bit rounding);
// the unsuffixed forms below are the extended (f80) ops, and the .s forms are
// single (f32). Naming mirrors the completer: FADDD/.d, FADD/none, FADDS/.s.
def FADDD : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2),
  "fadd.d $dst = $src1, $src2",
  [(set FP:$dst, (f64 (fadd FP:$src1, FP:$src2)))]>, isF;
def FADDS : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2),
  "fadd.s $dst = $src1, $src2",
  [(set FP:$dst, (f32 (fadd FP:$src1, FP:$src2)))]>, isF;
def FSUBD : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2),
  "fsub.d $dst = $src1, $src2",
  [(set FP:$dst, (f64 (fsub FP:$src1, FP:$src2)))]>, isF;
def FSUBS : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2),
  "fsub.s $dst = $src1, $src2",
  [(set FP:$dst, (f32 (fsub FP:$src1, FP:$src2)))]>, isF;
def FMPYD : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2),
  "fmpy.d $dst = $src1, $src2",
  [(set FP:$dst, (f64 (fmul FP:$src1, FP:$src2)))]>, isF;
def FMPYS : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2),
  "fmpy.s $dst = $src1, $src2",
  [(set FP:$dst, (f32 (fmul FP:$src1, FP:$src2)))]>, isF;
// Fused multiply-add forms. These match the ISD::FMA node (a single-rounding
// a*b+c), which the DAG only forms when FP contraction is permitted, so unlike
// the pre-removal (fadd (fmul ...)) pattern they never silently fuse. fms is
// a*b-c, fnma is c-a*b (= (-a)*b+c).
def FMAD : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3),
  "fma.d $dst = $src1, $src2, $src3",
  [(set FP:$dst, (f64 (fma FP:$src1, FP:$src2, FP:$src3)))]>, isF;
def FMSD : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3),
  "fms.d $dst = $src1, $src2, $src3",
  [(set FP:$dst, (f64 (fma FP:$src1, FP:$src2, (fneg FP:$src3))))]>, isF;
def FNMAD : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3),
  "fnma.d $dst = $src1, $src2, $src3",
  [(set FP:$dst, (f64 (fma (fneg FP:$src1), FP:$src2, FP:$src3)))]>, isF;
// f32 single-rounding forms (fma.s).
def FMAS : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3),
  "fma.s $dst = $src1, $src2, $src3",
  [(set FP:$dst, (f32 (fma FP:$src1, FP:$src2, FP:$src3)))]>, isF;
def FMSS : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3),
  "fms.s $dst = $src1, $src2, $src3",
  [(set FP:$dst, (f32 (fma FP:$src1, FP:$src2, (fneg FP:$src3))))]>, isF;
def FNMAS : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3),
  "fnma.s $dst = $src1, $src2, $src3",
  [(set FP:$dst, (f32 (fma (fneg FP:$src1), FP:$src2, FP:$src3)))]>, isF;

// Operations only affecting sign do not care about width, so there is just one
// instruction for all of f32/f64/f80.
def FABS : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "fabs $dst = $src", []>, isF;
def FNEG : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "fneg $dst = $src", []>, isF;
def FNEGABS : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "fnegabs $dst = $src", []>, isF;
foreach vt = [f32, f64, f80] in {
  def : Pat<(vt (fabs vt:$src)), (FABS FP:$src)>;
  def : Pat<(vt (fneg vt:$src)), (FNEG FP:$src)>;
  def : Pat<(vt (fneg (fabs vt:$src))), (FNEGABS FP:$src)>;
}

// Extended-precision (f80 / 'long double') arithmetic. With no precision
// completer the F-unit rounds to the dynamic precision of status field sf0,
// which the SysV ABI initialises to 80-bit double-extended.
def FADD : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2),
  "fadd $dst = $src1, $src2",
  [(set FP:$dst, (f80 (fadd FP:$src1, FP:$src2)))]>, isF;
def FSUB : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2),
  "fsub $dst = $src1, $src2",
  [(set FP:$dst, (f80 (fsub FP:$src1, FP:$src2)))]>, isF;
def FMPY : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2),
  "fmpy $dst = $src1, $src2",
  [(set FP:$dst, (f80 (fmul FP:$src1, FP:$src2)))]>, isF;
def FMA : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3),
  "fma $dst = $src1, $src2, $src3",
  [(set FP:$dst, (f80 (fma FP:$src1, FP:$src2, FP:$src3)))]>, isF;
def FMS : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3),
  "fms $dst = $src1, $src2, $src3",
  [(set FP:$dst, (f80 (fma FP:$src1, FP:$src2, (fneg FP:$src3))))]>, isF;
def FNMA : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3),
  "fnma $dst = $src1, $src2, $src3",
  [(set FP:$dst, (f80 (fma (fneg FP:$src1), FP:$src2, FP:$src3)))]>, isF;

let Constraints = "$bogussrc = $dst" in {
def TCFMAS1 : AForm<0x03, 0x0b,
  (outs FP:$dst), (ins FP:$bogussrc, FP:$src1, FP:$src2, FP:$src3, PR:$qp),
    "($qp) fma.s1 $dst = $src1, $src2, $src3">, isF;
def TCFMADS0 : AForm<0x03, 0x0b,
  (outs FP:$dst), (ins FP:$bogussrc, FP:$src1, FP:$src2, FP:$src3, PR:$qp),
    "($qp) fma.d.s0 $dst = $src1, $src2, $src3">, isF;
}

def CFMAS1 : AForm<0x03, 0x0b,
  (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3, PR:$qp),
    "($qp) fma.s1 $dst = $src1, $src2, $src3">, isF;
def CFNMAS1 : AForm<0x03, 0x0b,
  (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3, PR:$qp),
    "($qp) fnma.s1 $dst = $src1, $src2, $src3">, isF;

def CFMADS1 : AForm<0x03, 0x0b,
  (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3, PR:$qp),
    "($qp) fma.d.s1 $dst = $src1, $src2, $src3">, isF;
def CFMADS0 : AForm<0x03, 0x0b,
  (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3, PR:$qp),
    "($qp) fma.d.s0 $dst = $src1, $src2, $src3">, isF;
def CFNMADS1 : AForm<0x03, 0x0b,
  (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3, PR:$qp),
    "($qp) fnma.d.s1 $dst = $src1, $src2, $src3">, isF;

def FRCPAS0 : AForm<0x03, 0x0b, (outs FP:$dstFR, PR:$dstPR), (ins FP:$src1, FP:$src2),
  "frcpa.s0 $dstFR, $dstPR = $src1, $src2">, isF;
def FRCPAS1 : AForm<0x03, 0x0b, (outs FP:$dstFR, PR:$dstPR), (ins FP:$src1, FP:$src2),
  "frcpa.s1 $dstFR, $dstPR = $src1, $src2">, isF;

def XMAL : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src1, FP:$src2, FP:$src3),
  "xma.l $dst = $src1, $src2, $src3">, isF;

def FCVTXF : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "fcvt.xf $dst = $src">, isF;
def FCVTXUF : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "fcvt.xuf $dst = $src">, isF;
def FCVTXUFS1 : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "fcvt.xuf.s1 $dst = $src">, isF;
def FCVTFX : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "fcvt.fx $dst = $src">, isF;
def FCVTFXU : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "fcvt.fxu $dst = $src">, isF;

def FCVTFXTRUNC : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "fcvt.fx.trunc $dst = $src">, isF;
def FCVTFXUTRUNC : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "fcvt.fxu.trunc $dst = $src">, isF;

def FCVTFXTRUNCS1 : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "fcvt.fx.trunc.s1 $dst = $src">, isF;
def FCVTFXUTRUNCS1 : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "fcvt.fxu.trunc.s1 $dst = $src">, isF;

def FNORMD : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "fnorm.d $dst = $src">, isF;
def FNORMS : AForm<0x03, 0x0b, (outs FP:$dst), (ins FP:$src),
  "fnorm.s $dst = $src">, isF;

// FP register<->register rounding/widening.
// Rounding uses FNORM-type instructions (FNORMD for f80->f64, FNORMS for
// f80/f64->f32).
// Widening needs no instruction as all sources of f32/f64 are correctly
// widened already.
def : Pat<(f64 (fpround  FP:$src)),         (FNORMD FP:$src)>;  // f80 -> f64
def : Pat<(f32 (fpround (f64 FP:$src))),    (FNORMS FP:$src)>;
def : Pat<(f32 (fpround (f80 FP:$src))),    (FNORMS FP:$src)>;
def : Pat<(f64 (fpextend FP:$src)),         (COPY_TO_REGCLASS FP:$src, FP)>;
def : Pat<(f80 (fpextend (f32 FP:$src))),   (COPY_TO_REGCLASS FP:$src, FP)>;
def : Pat<(f80 (fpextend (f64 FP:$src))),   (COPY_TO_REGCLASS FP:$src, FP)>;

// f80 comparisons reuse the (precision-independent) FCMP* instructions; the
// register compare looks at the full 82-bit value. Mirror the f64 SETCC rules.
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETOEQ), (FCMPEQ FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETOGT), (FCMPGT FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETOGE), (FCMPGE FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETOLT), (FCMPLT FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETOLE), (FCMPLE FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETUNE), (FCMPNE FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETO),   (FCMPORD FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETUO),  (FCMPUNORD FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETUGE), (FCMPNLT FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETUGT), (FCMPNLE FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETULE), (FCMPNGT FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETULT), (FCMPNGE FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETEQ),  (FCMPEQ FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETGT),  (FCMPGT FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETGE),  (FCMPGE FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETLT),  (FCMPLT FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETLE),  (FCMPLE FP:$a, FP:$b)>;
def : Pat<(setcc (f80 FP:$a), (f80 FP:$b), SETNE),  (FCMPNE FP:$a, FP:$b)>;

// Integer <-> floating-point conversions.
// Converted integer lands in f80 form (full 82-bit width), normalize using
// FNORM if f64/f32 requested.
// Converted float is always rounded to zero (.trunc variant of fcvt.fx).
def : Pat<(f80 (sint_to_fp GR:$src)), (FCVTXF  (SETFSIGD GR:$src))>;
def : Pat<(f80 (uint_to_fp GR:$src)), (FCVTXUF (SETFSIGD GR:$src))>;
def : Pat<(f64 (sint_to_fp GR:$src)), (FNORMD (FCVTXF (SETFSIGD GR:$src)))>;
def : Pat<(f64 (uint_to_fp GR:$src)), (FNORMD (FCVTXUF (SETFSIGD GR:$src)))>;
def : Pat<(f32 (sint_to_fp GR:$src)), (FNORMS (f64 (FCVTXF  (f64 (SETFSIGD GR:$src)))))>;
def : Pat<(f32 (uint_to_fp GR:$src)), (FNORMS (f64 (FCVTXUF (f64 (SETFSIGD GR:$src)))))>;
foreach vt = [f32, f64, f80] in {
  def : Pat<(i64 (fp_to_sint (vt FP:$src))), (GETFSIGD (FCVTFXTRUNC  FP:$src))>;
  def : Pat<(i64 (fp_to_uint (vt FP:$src))), (GETFSIGD (FCVTFXUTRUNC FP:$src))>;
}

def GETFD : AForm<0x03, 0x0b, (outs GR:$dst), (ins FP:$src),
  "getf.d $dst = $src">, isM;
def SETFD : AForm<0x03, 0x0b, (outs FP:$dst), (ins GR:$src),
  "setf.d $dst = $src">, isM;

def GETFSIG : AForm<0x03, 0x0b, (outs GR:$dst), (ins FP:$src),
  "getf.sig $dst = $src">, isM;
def SETFSIG : AForm<0x03, 0x0b, (outs FP:$dst), (ins GR:$src),
  "setf.sig $dst = $src">, isM;

// Implement f64/f32 immediates using i64 immediates.
def fpimm_bits64 : SDNodeXForm<fpimm, [{
  APFloat F = N->getValueAPF();
  bool Ignored;
  F.convert(APFloat::IEEEdouble(), APFloat::rmNearestTiesToEven, &Ignored);
  return CurDAG->getTargetConstant(F.bitcastToAPInt().getZExtValue(),
                                   SDLoc(N), MVT::i64);
}]>;
def : Pat<(f64 fpimm:$v), (SETFD (MOVL (fpimm_bits64 $v)))>;
def : Pat<(f32 fpimm:$v), (SETFD (MOVL (fpimm_bits64 $v)))>;

// Reinterpret an f64's bits as an i64 and back (getf.d / setf.d), the 64-bit
// IEEE memory form, used to pass a variadic double in a general register
// (see CC_IA64_Call_VarArgFP).
def : Pat<(i64 (bitconvert (f64 FP:$src))), (GETFD FP:$src)>;
def : Pat<(f64 (bitconvert (i64 GR:$src))), (SETFD GR:$src)>;

// Direct branches. The selector uses the IP-relative br.cond (B1): it has a
// 21-bit bundle offset (+/-16 MiB), goes in any B slot, and every Itanium runs
// it in hardware. brl.cond (X3) reaches any address, but it needs an MLX
// bundle, and Itanium 1 emulates it in software; it stays for far targets.
let isTerminator = 1, isBranch = 1 in {
  let isBarrier = 1 in
  def BR_NOTCALL : RawForm<0x03, 0xb0, (outs), (ins i64imm:$dst),
    "(p0) br.cond.sptk $dst">, isB;
  def BRCOND_NOTCALL : RawForm<0x03, 0xb0, (outs), (ins PR:$qp, i64imm:$dst),
    "($qp) br.cond.sptk $dst">, isB;
  // 'br.cloop TBB': branch while ar.lc is not zero, and decrement ar.lc.
  // 'br.cexit TBB': the exit branch of a loop with rotating registers. Like
  // br.ctop, it rotates the registers and uses ar.ec, but it branches when
  // the loop ends. The code generator does not use it.
  let Uses = [AR_LC], Defs = [AR_LC] in {
  def BR_CLOOP : RawForm<0x03, 0xb0, (outs), (ins i64imm:$dst),
    "br.cloop.sptk $dst">, isB;
  // br.cexit is taken only at the end of the loop, so it has the hint
  // "predicted not taken".
  def BR_CEXIT : RawForm<0x03, 0xb0, (outs), (ins i64imm:$dst),
    "br.cexit.spnt $dst">, isB;
  }
  // 'br.ctop TBB': the branch of a loop with rotating registers. While
  // ar.lc is not zero, decrement it and set p63; else while ar.ec is more
  // than one, decrement it and clear p63. Then rotate the registers, and
  // branch if one of the counts was decremented in the first two cases.
  let Uses = [AR_LC, AR_EC],
      Defs = !listconcat([AR_LC, AR_EC], RotatingPRs, RotatingFRs) in
  def BR_CTOP : RawForm<0x03, 0xb0, (outs), (ins i64imm:$dst),
    "br.ctop.sptk $dst">, isB;
  // '(qp) br.wtop TBB': the branch of a pipelined while loop. qp is the
  // loop condition of this iteration. If qp is 1, or else while ar.ec is
  // more than one (and then decrement ar.ec), clear p63, rotate the
  // registers and branch. At the end, decrement ar.ec, clear p63 and rotate
  // without a branch.
  let Uses = [AR_EC], Defs = !listconcat([AR_EC], RotatingPRs, RotatingFRs) in
  def BR_WTOP : RawForm<0x03, 0xb0, (outs), (ins QPR:$qp, i64imm:$dst),
    "($qp) br.wtop.sptk $dst">, isB;
  // '(qp) chk.s r, TBB': if r is NaT (an FP register: NaTVal), branch to the
  // recovery code at TBB. The first stage of a pipelined while loop after
  // the speculative stage checks the values of the speculative stage.
  def CHK_S_GR : RawForm<0x03, 0xb0, (outs), (ins QPR:$qp, GR:$src, i64imm:$dst),
    "($qp) chk.s.m $src, $dst">, isM;
  def CHK_S_FR : RawForm<0x03, 0xb0, (outs), (ins QPR:$qp, FP:$src, i64imm:$dst),
    "($qp) chk.s $src, $dst">, isM;
  // BRCOND_NOTCALL with the other branch hints: static not taken, dynamic
  // taken, dynamic not taken. IA64BranchHints puts them in place of
  // BRCOND_NOTCALL (static taken) from the branch probabilities, after all
  // other passes that examine branches.
  let isCodeGenOnly = 1 in
  foreach Hint = ["SPNT", "DPTK", "DPNT"] in
  def BRCOND_NOTCALL_#Hint : RawForm<0x03, 0xb0, (outs),
    (ins PR:$qp, i64imm:$dst), "($qp) br.cond."#!tolower(Hint)#" $dst">, isB;
  let isBarrier = 1 in
  def BRL_NOTCALL : RawForm<0x03, 0xb0, (outs), (ins i64imm:$dst),
    "(p0) brl.cond.sptk $dst">, isB;
  def BRLCOND_NOTCALL : RawForm<0x03, 0xb0, (outs), (ins PR:$qp, i64imm:$dst),
    "($qp) brl.cond.sptk $dst">, isB;
  // Indirect branch (computed goto): the target address is moved into a branch
  // register (b6) and branched to. Unconditional, so a barrier.
  let isBarrier = 1, isIndirectBranch = 1 in
  def BRINDIRECT : RawForm<0x03, 0xb0, (outs), (ins BR:$target),
    "(p0) br.cond.sptk $target">, isB;
}

let isCall = 1, /* isTerminator = 1, isBranch = 1, */
  // A non-local callee may clobber gp (r1) via an import stub; the call lowering
  // can't know that statically, so AdjustInstrPostInstrSelection adds r1 to the
  // Defs of a non-dso_local call after selection. hasPostISelHook routes the
  // call instructions through that hook.
  hasPostISelHook = 1,
  // All calls clobber non-callee-saved registers; rp (b0) leads the list:
  // br.call writes the return address into it, so every call clobbers it.
  Defs = [rp,
  r2,r3,r8,r9,r10,r11,r14,r15,r16,r17,r18,r19,r20,r21,r22,r23,r24,
  r25,r26,r27,r28,r29,r30,r31,
  p6,p7,p8,p9,p10,p11,p12,p13,p14,p15,
  F6,F7,F8,F9,F10,F11,F12,F13,F14,F15,
  F32,F33,F34,F35,F36,F37,F38,F39,F40,F41,F42,F43,F44,F45,F46,F47,F48,F49,
  F50,F51,F52,F53,F54,F55,F56,
  F57,F58,F59,F60,F61,F62,F63,F64,F65,F66,F67,F68,F69,F70,F71,F72,F73,F74,
  F75,F76,F77,F78,F79,F80,F81,
  F82,F83,F84,F85,F86,F87,F88,F89,F90,F91,F92,F93,F94,F95,F96,F97,F98,F99,
  F100,F101,F102,F103,F104,F105,
  F106,F107,F108,F109,F110,F111,F112,F113,F114,F115,F116,F117,F118,F119,
  F120,F121,F122,F123,F124,F125,F126,F127,
  out0,out1,out2,out3,out4,out5,out6,out7] in {
  def BRCALL: RawForm<0x03, 0xb0, (outs), (ins calltarget:$dst),
  "br.call.sptk rp = $dst">, isB;
  def BRCALL_IPREL_GA : RawForm<0x03, 0xb0, (outs), (ins calltarget:$dst),
  "br.call.sptk rp = $dst">, isB;
  def BRCALL_IPREL_ES : RawForm<0x03, 0xb0, (outs), (ins calltarget:$dst),
  "br.call.sptk rp = $dst">, isB;
  def BRCALL_INDIRECT : RawForm<0x03, 0xb0, (outs), (ins BR:$branchreg),
  "br.call.sptk rp = $branchreg">, isB;
  def BRLCOND_CALL : RawForm<0x03, 0xb0, (outs), (ins PR:$qp, i64imm:$dst),
    "($qp) brl.cond.call.sptk $dst">, isB;
  def BRCOND_CALL : RawForm<0x03, 0xb0, (outs), (ins PR:$qp, GR:$dst),
    "($qp) br.cond.call.sptk $dst">, isB;
}

// Return branch: br.ret reads the return pointer (b0/rp) and ar.pfs (to restore
// the caller's register stack frame). Declaring those uses lets the bundling
// pass insert the mandatory stop between the epilogue's 'mov rp = <reg>' /
// 'mov ar.pfs = <reg>' and this branch; without it br.ret could read the stale
// values from the same instruction group (and writing ar.pfs in br.ret's group
// is an RSE hazard).
let isTerminator = 1, isReturn = 1, Uses = [rp, AR_PFS] in
  def RET : AForm_DAG<0x03, 0x0b, (outs), (ins),
            "br.ret.sptk.many rp",
            [(retflag)]>, isB;

// IA-64's stop pseudo-instruction, generated by IA64Bundling pass.
def STOP : PseudoInstIA64<(outs), (ins variable_ops), ";;">;

// One 128-bit bundle (template and three slots), made by the object streamer
// (IA64ELFStreamer) from the instructions it packs. The operands are the
// template, the three 41-bit slots, and then a (kind, expression) pair for each
// fixup. Never printed: the asm path prints the instructions themselves.
def BUNDLE128 : PseudoInstIA64<(outs), (ins variable_ops), "">;

// One instruction that the assembly parser has encoded already. The operands
// are the unit (IA64::UnitKind), the slot, the L slot of an L+X instruction,
// a branch flag, and then a (kind, expression) pair for each fixup.
def RAWSLOT : PseudoInstIA64<(outs), (ins variable_ops), "">;

//===----------------------------------------------------------------------===//
// Predicated forms
//===----------------------------------------------------------------------===//
//
// Each instruction in the lists below gets a predicated form, NAME_P. It has
// the operands of NAME and a qualifying predicate as its last operand. A form
// that writes a register also reads the old value of its first result ($old,
// the first operand after the results, tied to the result): when the
// predicate is false, the register keeps that value. A result that NAME
// ties to an input already (the new address of a post-increment access)
// keeps the input. If-conversion (IA64InstrInfo::PredicateInstruction) makes these
// forms. The table IA64PredForms connects each form to its base instruction.
// The code emitter encodes the base instruction and puts the predicate in
// bits 0-5.

class IA64PredForm<Instruction base, Instruction pred, int oldIdx> {
  Instruction Base = base;
  Instruction Pred = pred;
  // The operand index of $old, or 0 if the form has none.
  bits<4> OldIdx = oldIdx;
}

def IA64PredForms : GenericTable {
  let FilterClass = "IA64PredForm";
  let Fields = ["Base", "Pred", "OldIdx"];
  let PrimaryKey = ["Base"];
  let PrimaryKeyName = "getPredFormByBase";
}

def getPredFormByPred : SearchIndex {
  let Table = IA64PredForms;
  let Key = ["Pred"];
}

/// Make NAME_P from instruction Name. Kind is 0 for an instruction that does
/// not access memory, 1 for a load and 2 for a store.
multiclass PredForm<string Name, int Kind, bit QPRDst = 0> {
  defvar B = !cast<Instruction>(Name);
  defvar NumDefs = !size(B.OutOperandList);
  defvar Dst = !if(NumDefs, "$" # !getdagname(B.OutOperandList, 0), "");
  defvar HasOld = !and(!ne(NumDefs, 0), !eq(!find(B.Constraints, Dst), -1));
  // A compare can also write a rotating predicate (QPRDst): the loop
  // condition of a pipelined while loop goes to p16.
  defvar Outs = !if(QPRDst, (outs QPR:$dst), B.OutOperandList);
  // The old value of a parallel compare is in the class of its target.
  defvar InIdx = !range(!size(B.InOperandList));
  defvar Ins = !dag(ins,
      !foreach(Idx, InIdx,
               !if(!and(QPRDst, !eq(!getdagname(B.InOperandList, Idx), "old")),
                   !cast<DAGOperand>(QPR),
                   !getdagarg<DAGOperand>(B.InOperandList, Idx))),
      !foreach(Idx, InIdx, !getdagname(B.InOperandList, Idx)));
  def _P : InstIA64<0, Outs,
      !con(!if(HasOld,
               !dag(ins, [!getdagarg<DAGOperand>(Outs, 0)], ["old"]),
               (ins)),
           Ins, (ins QPR:$qp)),
      "($qp) " # B.AsmString> {
    let Constraints = !if(HasOld,
        !if(!empty(B.Constraints), "", B.Constraints # ", ") # Dst #
            " = $old",
        B.Constraints);
    let hasSideEffects = 0;
    let mayLoad = !eq(Kind, 1);
    let mayStore = !eq(Kind, 2);
    let Uses = B.Uses;
    let Defs = B.Defs;
    let isCodeGenOnly = 1;
    let ParCmp = !cast<InstIA64>(Name).ParCmp;
  }
  def : IA64PredForm<B, !cast<Instruction>(NAME # "_P"),
                     !if(HasOld, NumDefs, 0)>;
}

foreach I = ["ADD", "ADD1", "ADDIMM14", "ADDIMM22", "ADDL", "ADDL_GA", "ADDS",
             "AND", "ANDCM", "OR", "XOR", "SUB", "SUB1", "SUBIMM8",
             "SHL", "SHLI", "SHRS", "SHRSI", "SHRU", "SHRUI", "SHLADD",
             "DEPZ", "EXTRU", "SXT1", "SXT2", "SXT4", "ZXT1", "ZXT2", "ZXT4",
             "MOV", "MOVL", "MOVLIMM64", "MOVL_GA", "MOVSIMM14", "MOVSIMM22",
             "MIX1L", "MIX1R", "MIX2L", "MIX2R", "MIX4L", "MIX4R", "POPCNT",
             "GETFD", "GETFSIG", "GETFSIGD", "SETFD", "SETFSIG", "SETFSIGD",
             "FADD", "FADDD", "FADDS", "FSUB", "FSUBD", "FSUBS",
             "FMPY", "FMPYD", "FMPYS", "FMA", "FMAD", "FMAS",
             "FMS", "FMSD", "FMSS", "FNMA", "FNMAD", "FNMAS",
             "FNEG", "FABS", "FNEGABS", "FMOV", "FNORMD", "FNORMS",
             "FCVTFX", "FCVTFXTRUNC", "FCVTFXTRUNCS1", "FCVTFXU",
             "FCVTFXUTRUNC", "FCVTFXUTRUNCS1", "FCVTXF", "FCVTXUF",
             "FCVTXUFS1", "XMAHD", "XMAHUD", "XMAL", "XMALD"] in
  defm I : PredForm<I, 0>;
foreach I = ["CMPEQ", "CMPNE", "CMPLT", "CMPLE", "CMPGT", "CMPGE",
             "CMPLTU", "CMPLEU", "CMPGTU", "CMPGEU",
             "CMPEQI", "CMPNEI", "CMPLTI", "CMPGEI", "CMPLTUI", "CMPGEUI",
             "CMPEQ_AND", "CMPNE_AND", "CMPEQI_AND", "CMPNEI_AND",
             "CMPGTZ_AND", "CMPLEZ_AND", "CMPGEZ_AND", "CMPLTZ_AND",
             "CMPEQ_OR", "CMPNE_OR", "CMPEQI_OR", "CMPNEI_OR",
             "CMPGTZ_OR", "CMPLEZ_OR", "CMPGEZ_OR", "CMPLTZ_OR",
             "FCMPEQ", "FCMPNE", "FCMPLT", "FCMPLE", "FCMPGT", "FCMPGE",
             "FCMPNLT", "FCMPNLE", "FCMPNGT", "FCMPNGE", "FCMPORD",
             "FCMPUNORD"] in
  defm I : PredForm<I, 0, 1>;
foreach I = ["LD1", "LD2", "LD4", "LD8", "LDF4", "LDF8", "LDFE",
             "LD1_POST", "LD2_POST", "LD4_POST", "LD8_POST", "LDF4_POST",
             "LDF8_POST"] in
  defm I : PredForm<I, 1>;
foreach I = ["ST1", "ST2", "ST4", "ST8", "STF4", "STF8", "STFE",
             "ST1_POST", "ST2_POST", "ST4_POST", "ST8_POST", "STF4_POST",
             "STF8_POST"] in
  defm I : PredForm<I, 2>;

// Compares with two targets: "cmp.lt p6, p7 = r8, r9" writes the relation
// to p6 and its complement to p7. If-conversion (getComplementPred) makes
// these forms for the "else" block. The two targets are mutually exclusive,
// so the stop pass lets instructions that they predicate write the same
// register in one instruction group. The table IA64PairForms connects each
// form to its one-target compare. The code emitter puts the second target
// in the predicate field that the one-target compare does not use.

class IA64PairForm<Instruction base, Instruction pair> {
  Instruction Base = base;
  Instruction Pair = pair;
}

def IA64PairForms : GenericTable {
  let FilterClass = "IA64PairForm";
  let Fields = ["Base", "Pair"];
  let PrimaryKey = ["Base"];
  let PrimaryKeyName = "getPairFormByBase";
}

def getPairFormByPair : SearchIndex {
  let Table = IA64PairForms;
  let Key = ["Pair"];
}

/// Make NAME_PAIR from the one-target compare Name.
multiclass PairForm<string Name> {
  defvar B = !cast<Instruction>(Name);
  def _PAIR : InstIA64<0, (outs PR:$dst, PR:$dst2), B.InOperandList,
                       !subst(", p0 =", ", $dst2 =", B.AsmString)> {
    let hasSideEffects = 0;
    let Uses = B.Uses;
    let isCodeGenOnly = 1;
  }
  def : IA64PairForm<B, !cast<Instruction>(NAME # "_PAIR")>;
}

foreach I = ["CMPEQ", "CMPNE", "CMPLT", "CMPLE", "CMPGT", "CMPGE",
             "CMPLTU", "CMPLEU", "CMPGTU", "CMPGEU",
             "CMPEQI", "CMPNEI", "CMPLTI", "CMPGEI", "CMPLTUI", "CMPGEUI",
             "FCMPEQ", "FCMPNE", "FCMPLT", "FCMPLE", "FCMPGT", "FCMPGE",
             "FCMPNLT", "FCMPNLE", "FCMPNGT", "FCMPNGE", "FCMPORD",
             "FCMPUNORD"] in
  defm I : PairForm<I>;

//===----------------------------------------------------------------------===//
// Integer multimedia (SIMD) instructions. Each operates on the eight bytes,
// four halfwords or two words of a general register (class GRV). The
// selector uses them for the 64-bit vector types v8i8, v4i16 and v2i32.
//===----------------------------------------------------------------------===//

/// A multimedia instruction "Asm r1 = r2, r3" with the pattern of the
/// operation Op on the vector type VT.
class MMOp<string asm, ValueType vt, SDPatternOperator op>
    : AForm_DAG<0x03, 0x0b, (outs GRV:$dst), (ins GRV:$src1, GRV:$src2),
                asm # " $dst = $src1, $src2",
                [(set GRV:$dst, (vt (op (vt GRV:$src1), (vt GRV:$src2))))]>;

// A unit: parallel add, subtract, average and compare.
def PADD1 : MMOp<"padd1", v8i8, add>, isA;
def PADD2 : MMOp<"padd2", v4i16, add>, isA;
def PADD4 : MMOp<"padd4", v2i32, add>, isA;
def PADD1_SSS : MMOp<"padd1.sss", v8i8, saddsat>, isA;
def PADD1_UUU : MMOp<"padd1.uuu", v8i8, uaddsat>, isA;
def PADD2_SSS : MMOp<"padd2.sss", v4i16, saddsat>, isA;
def PADD2_UUU : MMOp<"padd2.uuu", v4i16, uaddsat>, isA;
def PSUB1 : MMOp<"psub1", v8i8, sub>, isA;
def PSUB2 : MMOp<"psub2", v4i16, sub>, isA;
def PSUB4 : MMOp<"psub4", v2i32, sub>, isA;
def PSUB1_SSS : MMOp<"psub1.sss", v8i8, ssubsat>, isA;
def PSUB1_UUU : MMOp<"psub1.uuu", v8i8, usubsat>, isA;
def PSUB2_SSS : MMOp<"psub2.sss", v4i16, ssubsat>, isA;
def PSUB2_UUU : MMOp<"psub2.uuu", v4i16, usubsat>, isA;
def PAVG1 : MMOp<"pavg1", v8i8, avgceilu>, isA;
def PAVG2 : MMOp<"pavg2", v4i16, avgceilu>, isA;
foreach I = [0, 1, 2] in {
  defvar Sz = !cast<string>(!shl(1, I));
  defvar VT = !cast<ValueType>(!cond(!eq(I, 0): "v8i8", !eq(I, 1): "v4i16",
                                     true: "v2i32"));
  def PCMP#Sz#EQ : MMOp<"pcmp"#Sz#".eq", VT, ia64_pcmpeq>, isA;
  def PCMP#Sz#GT : MMOp<"pcmp"#Sz#".gt", VT, ia64_pcmpgt>, isA;
}

// I unit: minimum, maximum and multiply.
def PMIN1U : MMOp<"pmin1.u", v8i8, umin>, isI;
def PMAX1U : MMOp<"pmax1.u", v8i8, umax>, isI;
def PMIN2 : MMOp<"pmin2", v4i16, smin>, isI;
def PMAX2 : MMOp<"pmax2", v4i16, smax>, isI;
// The low 16 bits of each product (shift count 0).
def PMPYSHR2U : AForm_DAG<0x03, 0x0b, (outs GRV:$dst),
    (ins GRV:$src1, GRV:$src2), "pmpyshr2.u $dst = $src1, $src2, 0",
    [(set GRV:$dst, (v4i16 (mul (v4i16 GRV:$src1), (v4i16 GRV:$src2))))]>,
    isI;
// The sum of the absolute differences of the bytes, in a scalar.
def PSAD1 : AForm<0x03, 0x0b, (outs GR:$dst), (ins GRV:$src1, GRV:$src2),
    "psad1 $dst = $src1, $src2">, isI;

// Shifts of each element by the count in a general register.
/// A parallel shift "Asm r1 = r2, r3" of type VT, with count r3.
class MMShift<string asm, ValueType vt, SDNode op>
    : AForm_DAG<0x03, 0x0b, (outs GRV:$dst), (ins GRV:$src, GR:$count),
                asm # " $dst = $src, $count",
                [(set GRV:$dst, (vt (op (vt GRV:$src), GR:$count)))]>, isI;
def PSHL2 : MMShift<"pshl2", v4i16, ia64_vshl>;
def PSHL4 : MMShift<"pshl4", v2i32, ia64_vshl>;
def PSHR2 : MMShift<"pshr2", v4i16, ia64_vsra>;
def PSHR4 : MMShift<"pshr4", v2i32, ia64_vsra>;
def PSHR2U : MMShift<"pshr2.u", v4i16, ia64_vsrl>;
def PSHR4U : MMShift<"pshr4.u", v2i32, ia64_vsrl>;

// Splats: mux1 @brcst copies byte 0 to each byte, mux2 0 copies halfword
// 0 to each halfword, and mix4.r with the same register twice copies word 0.
def MUX1BRCST : AForm_DAG<0x03, 0x0b, (outs GRV:$dst), (ins GR:$src),
    "mux1 $dst = $src, @brcst", [(set GRV:$dst, (v8i8 (ia64_splat GR:$src)))]>,
    isI;
def MUX2SPLAT : AForm_DAG<0x03, 0x0b, (outs GRV:$dst), (ins GR:$src),
    "mux2 $dst = $src, 0", [(set GRV:$dst, (v4i16 (ia64_splat GR:$src)))]>,
    isI;
def : Pat<(v2i32 (ia64_splat GR:$src)),
          (COPY_TO_REGCLASS (MIX4R GR:$src, GR:$src), GRV)>;

// The bitwise operations and bitcasts use the scalar instructions. The
// selector (IA64ISelDAGToDAG) makes ld8 and st8 for vector loads and stores.
foreach VT = [v8i8, v4i16, v2i32] in {
  def : Pat<(VT (and GRV:$a, GRV:$b)),
            (COPY_TO_REGCLASS (AND (COPY_TO_REGCLASS GRV:$a, GR),
                                   (COPY_TO_REGCLASS GRV:$b, GR)), GRV)>;
  def : Pat<(VT (or GRV:$a, GRV:$b)),
            (COPY_TO_REGCLASS (OR (COPY_TO_REGCLASS GRV:$a, GR),
                                  (COPY_TO_REGCLASS GRV:$b, GR)), GRV)>;
  def : Pat<(VT (xor GRV:$a, GRV:$b)),
            (COPY_TO_REGCLASS (XOR (COPY_TO_REGCLASS GRV:$a, GR),
                                   (COPY_TO_REGCLASS GRV:$b, GR)), GRV)>;
  def : Pat<(VT (bitconvert (i64 GR:$v))), (COPY_TO_REGCLASS GR:$v, GRV)>;
  def : Pat<(i64 (bitconvert (VT GRV:$v))), (COPY_TO_REGCLASS GRV:$v, GR)>;
  foreach VT2 = [v8i8, v4i16, v2i32] in
    if !ne(VT, VT2) then
      def : Pat<(VT (bitconvert (VT2 GRV:$v))), (VT GRV:$v)>;
}

//===----------------------------------------------------------------------===//
// Parallel FP (paired single) instructions. An FP register holds two singles
// in its significand (class FPV, type v2f32): element 0 in bits 31-0 and
// element 1 in bits 63-32. setf.sig and getf.sig move the 64 bits to and from
// a general register, and ldf8 and stf8 load and store them.
//===----------------------------------------------------------------------===//

/// A paired-single instruction "Asm f1 = f2, f3" with the pattern of Op.
class PSOp<string asm, SDPatternOperator op = null_frag>
    : AForm_DAG<0x03, 0x0b, (outs FPV:$dst), (ins FPV:$src1, FPV:$src2),
                asm # " $dst = $src1, $src2",
                [(set FPV:$dst, (v2f32 (op FPV:$src1, FPV:$src2)))]>, isF;
/// A paired-single instruction "Asm f1 = f2" with the pattern of Op.
class PSUnary<string asm, SDPatternOperator op>
    : AForm_DAG<0x03, 0x0b, (outs FPV:$dst), (ins FPV:$src),
                asm # " $dst = $src",
                [(set FPV:$dst, (v2f32 (op FPV:$src)))]>, isF;
/// A paired-single multiply-add "Asm f1 = f3, f4, f2" with the pattern Pat.
class PSFma<string asm, dag pat>
    : AForm_DAG<0x03, 0x0b, (outs FPV:$dst),
                (ins FPV:$src1, FPV:$src2, FPV:$src3),
                asm # " $dst = $src1, $src2, $src3",
                [(set FPV:$dst, pat)]>, isF;

def FPMA : PSFma<"fpma", (v2f32 (any_fma FPV:$src1, FPV:$src2, FPV:$src3))>;
def FPMS : PSFma<"fpms",
    (v2f32 (any_fma FPV:$src1, FPV:$src2, (fneg FPV:$src3)))>;
def FPNMA : PSFma<"fpnma",
    (v2f32 (any_fma (fneg FPV:$src1), FPV:$src2, FPV:$src3))>;
def FPMPY : AForm_DAG<0x03, 0x0b, (outs FPV:$dst), (ins FPV:$src1, FPV:$src2),
    "fpmpy $dst = $src1, $src2",
    [(set FPV:$dst, (v2f32 (any_fmul FPV:$src1, FPV:$src2)))]>, isF;
def FPABS : PSUnary<"fpabs", fabs>;
def FPNEG : PSUnary<"fpneg", fneg>;
def FPNEGABS : PSUnary<"fpnegabs", null_frag>;
def FPCVTFXTRUNC : PSUnary<"fpcvt.fx.trunc", null_frag>;
def FPCVTFXUTRUNC : PSUnary<"fpcvt.fxu.trunc", null_frag>;
def FPMAX : PSOp<"fpmax", ia64_fpmax>;
def FPMIN : PSOp<"fpmin", ia64_fpmin>;
def FPMERGES : PSOp<"fpmerge.s">;
def FPMERGENS : PSOp<"fpmerge.ns">;
// fpack converts two register-format values to singles: f2 goes to element
// 1 and f3 to element 0.
def FPACK : AForm_DAG<0x03, 0x0b, (outs FPV:$dst), (ins FP:$src1, FP:$src2),
    "fpack $dst = $src1, $src2",
    [(set FPV:$dst, (ia64_fpack (f32 FP:$src1), (f32 FP:$src2)))]>, isF;
def FSWAP : PSOp<"fswap">;
foreach C = ["eq", "lt", "le", "unord", "neq", "nlt", "nle", "ord"] in
  def FPCMP#!toupper(C) : PSOp<"fpcmp." # C>;

// Move a single between a general register (bits 31-0) and an FP register.
def GETFS : AForm_DAG<0x03, 0x0b, (outs GR:$dst), (ins FP:$src),
    "getf.s $dst = $src", [(set GR:$dst, (ia64_getfs (f32 FP:$src)))]>, isM;
def SETFS : AForm_DAG<0x03, 0x0b, (outs FP:$dst), (ins GR:$src),
    "setf.s $dst = $src", [(set FP:$dst, (ia64_setfs GR:$src))]>, isM;

let mayLoad = 1 in
def LDF8I : AForm<0x03, 0x0b, (outs FPV:$dst), (ins GR:$srcPtr),
    "ldf8 $dst = [$srcPtr]">, isM;
let mayStore = 1 in
def STF8I : AForm<0x03, 0x0b, (outs), (ins GR:$dstPtr, FPV:$value),
    "stf8 [$dstPtr] = $value">, isM;

/// The pair (1.0, 1.0), the multiplier of a paired add or subtract.
def ps_one : OutPatFrag<(ops),
    (COPY_TO_REGCLASS (SETFSIGD (MOVL (i64 0x3f8000003f800000))), FPV)>;
def : Pat<(v2f32 (any_fadd FPV:$a, FPV:$b)), (FPMA FPV:$a, ps_one, FPV:$b)>;
def : Pat<(v2f32 (any_fsub FPV:$a, FPV:$b)), (FPMS FPV:$a, ps_one, FPV:$b)>;
def : Pat<(v2f32 (fcopysign FPV:$a, FPV:$b)), (FPMERGES FPV:$b, FPV:$a)>;
def : Pat<(v2f32 (fneg (fabs FPV:$a))), (FPNEGABS FPV:$a)>;

// Bit casts go through a general register.
def : Pat<(v2f32 (bitconvert (i64 GR:$v))),
          (COPY_TO_REGCLASS (SETFSIGD GR:$v), FPV)>;
def : Pat<(i64 (bitconvert (v2f32 FPV:$v))),
          (GETFSIGD (COPY_TO_REGCLASS FPV:$v, FP))>;
foreach VT = [v8i8, v4i16, v2i32] in {
  def : Pat<(v2f32 (bitconvert (VT GRV:$v))),
            (COPY_TO_REGCLASS (SETFSIGD (COPY_TO_REGCLASS GRV:$v, GR)), FPV)>;
  def : Pat<(VT (bitconvert (v2f32 FPV:$v))),
            (COPY_TO_REGCLASS (GETFSIGD (COPY_TO_REGCLASS FPV:$v, FP)), GRV)>;
}

/// The mask in a general register of fpcmp.Cmp of A and B.
class PSMask<Instruction cmp, dag a, dag b>
    : OutPatFrag<(ops),
      (COPY_TO_REGCLASS (GETFSIGD (COPY_TO_REGCLASS (cmp a, b), FP)), GRV)>;
multiclass PSCmp<CondCode cc, Instruction cmp, bit swap> {
  def : Pat<(v2i32 (setcc (v2f32 FPV:$a), (v2f32 FPV:$b), cc)),
            !if(swap, (PSMask<cmp, (v2f32 FPV:$b), (v2f32 FPV:$a)>),
                (PSMask<cmp, (v2f32 FPV:$a), (v2f32 FPV:$b)>))>;
}
defm : PSCmp<SETOEQ, FPCMPEQ, 0>;
defm : PSCmp<SETOLT, FPCMPLT, 0>;
defm : PSCmp<SETOLE, FPCMPLE, 0>;
defm : PSCmp<SETOGT, FPCMPLT, 1>;
defm : PSCmp<SETOGE, FPCMPLE, 1>;
defm : PSCmp<SETUO, FPCMPUNORD, 0>;
defm : PSCmp<SETO, FPCMPORD, 0>;
defm : PSCmp<SETUNE, FPCMPNEQ, 0>;
defm : PSCmp<SETUGE, FPCMPNLT, 0>;
defm : PSCmp<SETUGT, FPCMPNLE, 0>;
defm : PSCmp<SETULE, FPCMPNLT, 1>;
defm : PSCmp<SETULT, FPCMPNLE, 1>;
defm : PSCmp<SETEQ, FPCMPEQ, 0>;
defm : PSCmp<SETNE, FPCMPNEQ, 0>;
defm : PSCmp<SETLT, FPCMPLT, 0>;
defm : PSCmp<SETLE, FPCMPLE, 0>;
defm : PSCmp<SETGT, FPCMPLT, 1>;
defm : PSCmp<SETGE, FPCMPLE, 1>;

// Conversion to integers truncates.
def : Pat<(v2i32 (fp_to_sint (v2f32 FPV:$a))),
          (COPY_TO_REGCLASS
             (GETFSIGD (COPY_TO_REGCLASS (FPCVTFXTRUNC FPV:$a), FP)), GRV)>;
def : Pat<(v2i32 (fp_to_uint (v2f32 FPV:$a))),
          (COPY_TO_REGCLASS
             (GETFSIGD (COPY_TO_REGCLASS (FPCVTFXUTRUNC FPV:$a), FP)), GRV)>;
