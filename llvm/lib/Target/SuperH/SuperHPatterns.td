//===-- SuperHPatterns.td - SuperH selection patterns ------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SuperH SelectionDAG nodes, the pseudo instructions of
// the code generator and the selection patterns.
//
// T, the condition bit, is a glue value in the DAG: a compare node gives
// glue, and the node that reads T (a branch, movt, a select) takes it.
//
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// SelectionDAG nodes
//===----------------------------------------------------------------------===//

def SDT_SHCall : SDTypeProfile<0, -1, [SDTCisVT<0, i32>]>;
def SDT_SHCallSeqStart : SDCallSeqStart<[SDTCisVT<0, i32>,
                                         SDTCisVT<1, i32>]>;
def SDT_SHCallSeqEnd : SDCallSeqEnd<[SDTCisVT<0, i32>, SDTCisVT<1, i32>]>;
def SDT_SHCmp : SDTypeProfile<0, 2, [SDTCisSameAs<0, 1>]>;
def SDT_SHCmp1 : SDTypeProfile<0, 1, [SDTCisVT<0, i32>]>;
def SDT_SHBrCond : SDTypeProfile<0, 1, [SDTCisVT<0, OtherVT>]>;
def SDT_SHGetT : SDTypeProfile<1, 0, [SDTCisVT<0, i32>]>;
def SDT_SHSelect : SDTypeProfile<1, 2, [SDTCisSameAs<0, 1>,
                                        SDTCisSameAs<1, 2>]>;

// A call: the address of the callee in a register, then the argument
// registers.
def SHcall : SDNode<"SHISD::CALL", SDT_SHCall,
                    [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue,
                     SDNPVariadic]>;
// A return: rts.
def SHret : SDNode<"SHISD::RET", SDTNone,
                   [SDNPHasChain, SDNPOptInGlue, SDNPVariadic]>;
// An SH-5 SHcompact return through the return trampoline: jmp @r0. r0
// holds the address of the trampoline.
def SHret_tramp : SDNode<"SHISD::RET_TRAMP", SDTNone,
                         [SDNPHasChain, SDNPOptInGlue, SDNPVariadic]>;
def SHcallseq_start : SDNode<"ISD::CALLSEQ_START", SDT_SHCallSeqStart,
                             [SDNPHasChain, SDNPOutGlue]>;
def SHcallseq_end : SDNode<"ISD::CALLSEQ_END", SDT_SHCallSeqEnd,
                           [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue]>;

// The address of a constant pool entry, for the PC-relative loads (mov.w,
// mov.l) and for mova.
def SHpcrel : SDNode<"SHISD::PCREL", SDTIntUnaryOp>;
// Jump through a table: the target address and the jump table.
def SHbrjt : SDNode<"SHISD::BR_JT",
                    SDTypeProfile<0, 2, [SDTCisVT<0, i32>, SDTCisVT<1, i32>]>,
                    [SDNPHasChain]>;

// The compares. Each one gives T as glue.
def SHcmpeq : SDNode<"SHISD::CMPEQ", SDT_SHCmp, [SDNPOutGlue]>;
def SHcmphs : SDNode<"SHISD::CMPHS", SDT_SHCmp, [SDNPOutGlue]>;
def SHcmpge : SDNode<"SHISD::CMPGE", SDT_SHCmp, [SDNPOutGlue]>;
def SHcmphi : SDNode<"SHISD::CMPHI", SDT_SHCmp, [SDNPOutGlue]>;
def SHcmpgt : SDNode<"SHISD::CMPGT", SDT_SHCmp, [SDNPOutGlue]>;
def SHcmppz : SDNode<"SHISD::CMPPZ", SDT_SHCmp1, [SDNPOutGlue]>;
def SHcmppl : SDNode<"SHISD::CMPPL", SDT_SHCmp1, [SDNPOutGlue]>;
def SHtst : SDNode<"SHISD::TST", SDT_SHCmp, [SDNPOutGlue]>;
def SHfcmpeq : SDNode<"SHISD::FCMPEQ", SDT_SHCmp, [SDNPOutGlue]>;
def SHfcmpgt : SDNode<"SHISD::FCMPGT", SDT_SHCmp, [SDNPOutGlue]>;

// Branches on T: bt and bf.
def SHbt : SDNode<"SHISD::BT", SDT_SHBrCond, [SDNPHasChain, SDNPInGlue]>;
def SHbf : SDNode<"SHISD::BF", SDT_SHBrCond, [SDNPHasChain, SDNPInGlue]>;

// T as an integer (movt), and 1 - T.
def SHmovt : SDNode<"SHISD::MOVT", SDT_SHGetT, [SDNPInGlue]>;
def SHmovnt : SDNode<"SHISD::MOVNT", SDT_SHGetT, [SDNPInGlue]>;

// The 16 x 16 unsigned multiply of the SH-1 (mulu.w).
def SHmuluw : SDNode<"SHISD::MULUW", SDTIntBinOp, [SDNPCommutative]>;

// The J2 compare-and-swap (cas.l): the operands are the address, the
// compare value and the new value. The result is the old value. T is the
// glue output.
def SHcasl : SDNode<"SHISD::CASL",
                    SDTypeProfile<1, 3, [SDTCisVT<0, i32>, SDTCisVT<1, i32>,
                                         SDTCisVT<2, i32>, SDTCisVT<3, i32>]>,
                    [SDNPHasChain, SDNPOutGlue, SDNPMayLoad, SDNPMayStore,
                     SDNPMemOperand]>;

// T ? op1 : op2.
def SHselect : SDNode<"SHISD::SELECT", SDT_SHSelect, [SDNPInGlue]>;

//===----------------------------------------------------------------------===//
// Address operands
//===----------------------------------------------------------------------===//

// @(disp,rn): a base register (or a frame index) and a displacement that
// fits the access size.
def addrDispL : ComplexPattern<iPTR, 2, "selectAddrDispL",
                               [add, or, frameindex]>;
def addrDispW : ComplexPattern<iPTR, 2, "selectAddrDispW", [add, or]>;
def addrDispB : ComplexPattern<iPTR, 2, "selectAddrDispB", [add, or]>;
// @(disp,rn) with the 12-bit displacement of the SH-2A. A frame index
// matches with a zero displacement; for movu.b and movu.w a plain register
// does too.
def addrDisp12L : ComplexPattern<iPTR, 2, "selectAddrDisp12L",
                                 [add, or, frameindex]>;
def addrDisp12W : ComplexPattern<iPTR, 2, "selectAddrDisp12W",
                                 [add, or, frameindex]>;
def addrDisp12B : ComplexPattern<iPTR, 2, "selectAddrDisp12B",
                                 [add, or, frameindex]>;
def addrDisp12UW : ComplexPattern<iPTR, 2, "selectAddrDisp12UW", [], [], -5>;
def addrDisp12UB : ComplexPattern<iPTR, 2, "selectAddrDisp12UB", [], [], -5>;
// @(r0,rn): two registers.
def addrIdx : ComplexPattern<iPTR, 2, "selectAddrIdx", [add]>;
// @rn: a register or a frame index.
def addrReg : ComplexPattern<iPTR, 1, "selectAddrReg", [], [], -10>;

//===----------------------------------------------------------------------===//
// Pseudo instructions
//===----------------------------------------------------------------------===//

let Defs = [R15], Uses = [R15], hasSideEffects = 1 in {
def ADJCALLSTACKDOWN : SHPseudo<(outs), (ins i32imm:$amt1, i32imm:$amt2),
                                [(SHcallseq_start timm:$amt1, timm:$amt2)]>;
def ADJCALLSTACKUP : SHPseudo<(outs), (ins i32imm:$amt1, i32imm:$amt2),
                              [(SHcallseq_end timm:$amt1, timm:$amt2)]>;
}

// The immediate leaves of the patterns below.
// The bit numbers of bset and bclr: a value with one bit set in bits 0 to
// 7, and a value with one bit clear in bits 0 to 7.
def SHBitNum : SDNodeXForm<imm, [{
  return CurDAG->getTargetConstant(llvm::countr_zero(uint32_t(N->getZExtValue())),
                                   SDLoc(N), MVT::i32);
}]>;
def SHNotBitNum : SDNodeXForm<imm, [{
  return CurDAG->getTargetConstant(llvm::countr_zero(~uint32_t(N->getZExtValue())),
                                   SDLoc(N), MVT::i32);
}]>;
def shbit : ImmLeaf<i32, [{
  return isPowerOf2_32(uint32_t(Imm)) && uint32_t(Imm) < 256;
}], SHBitNum>;
def shnotbit : ImmLeaf<i32, [{
  return isPowerOf2_32(~uint32_t(Imm)) && ~uint32_t(Imm) < 256;
}], SHNotBitNum>;
// The constants that fldi0 and fldi1 make.
def shfp0 : FPImmLeaf<f32, [{ return Imm.isPosZero(); }]>;
def shfp1 : FPImmLeaf<f32, [{ return Imm.isExactlyValue(1.0); }]>;
def shfpneg0 : FPImmLeaf<f32, [{ return Imm.isNegZero(); }]>;
def shfpneg1 : FPImmLeaf<f32, [{ return Imm.isExactlyValue(-1.0); }]>;

// The instructions and patterns below are for the SH-1 to SH-4 (and the
// SH-5 in SHcompact mode). SuperHPatternsSHmedia.td has the SHmedia ones.
let Predicates = [NotSHmedia] in {

// A constant pool entry in the code: the constant island pass puts them
// after the instructions that use them.
let isNotDuplicable = 1, hasSideEffects = 0 in
def CONSTPOOL_ENTRY : SHPseudo<(outs), (ins i32imm:$instid, i32imm:$cpidx,
                                            i32imm:$size), []>;

// The address of a frame object plus an offset.
let isReMaterializable = 1, isAsCheapAsAMove = 1, hasSideEffects = 0 in
def FRAMEADDR : SHPseudo<(outs GPR:$Rn), (ins i32imm:$fi, i32imm:$off), []>;

// A 32-bit constant. The expansion uses the shortest sequence (mov #imm,
// two instructions, or a load from the constant pool).
let isReMaterializable = 1, isAsCheapAsAMove = 1, hasSideEffects = 0,
    isMoveImm = 1 in
def MOVi32 : SHPseudo<(outs GPR:$Rn), (ins i32imm:$imm), []>;

// The multiplies, with the result in a general register. The custom
// inserter adds the sts from MACL or MACH.
let usesCustomInserter = 1, hasSideEffects = 0, Defs = [MACH, MACL] in {
let isCommutable = 1 in {
def MULUW_P : SHPseudo<(outs GPR:$Rn), (ins GPR:$Rm, GPR:$Rk), []>;
def MULSW_P : SHPseudo<(outs GPR:$Rn), (ins GPR:$Rm, GPR:$Rk), []>;
}
let Predicates = [HasSH2, NotSHmedia], isCommutable = 1 in {
def MULL_P : SHPseudo<(outs GPR:$Rn), (ins GPR:$Rm, GPR:$Rk),
                      [(set GPR:$Rn, (mul GPR:$Rm, GPR:$Rk))]>;
def MULHS_P : SHPseudo<(outs GPR:$Rn), (ins GPR:$Rm, GPR:$Rk),
                       [(set GPR:$Rn, (mulhs GPR:$Rm, GPR:$Rk))]>;
def MULHU_P : SHPseudo<(outs GPR:$Rn), (ins GPR:$Rm, GPR:$Rk),
                       [(set GPR:$Rn, (mulhu GPR:$Rm, GPR:$Rk))]>;
def SMULLOHI_P : SHPseudo<(outs GPR:$lo, GPR:$hi), (ins GPR:$Rm, GPR:$Rk),
    [(set GPR:$lo, GPR:$hi, (smullohi GPR:$Rm, GPR:$Rk))]>;
def UMULLOHI_P : SHPseudo<(outs GPR:$lo, GPR:$hi), (ins GPR:$Rm, GPR:$Rk),
    [(set GPR:$lo, GPR:$hi, (umullohi GPR:$Rm, GPR:$Rk))]>;
}
}

// T ? $t : $f. The custom inserter makes a branch.
let usesCustomInserter = 1, Uses = [T], hasSideEffects = 0 in {
def SELECT_T : SHPseudo<(outs GPR:$Rn), (ins GPR:$t, GPR:$f),
                        [(set GPR:$Rn, (SHselect GPR:$t, GPR:$f))]>;
def SELECT_T_F32 : SHPseudo<(outs FPR32:$Rn), (ins FPR32:$t, FPR32:$f),
                            [(set FPR32:$Rn, (SHselect FPR32:$t, FPR32:$f))]>;
def SELECT_T_F64 : SHPseudo<(outs DR64:$Rn), (ins DR64:$t, DR64:$f),
                            [(set DR64:$Rn, (SHselect DR64:$t, DR64:$f))]>;
}

// 64-bit floating-point loads and stores, with FPSCR.SZ = 0. The expansion
// uses two fmov.s and @rn+ or @-rn; it gives the address register back
// its value.
let Uses = [FPSCR], hasSideEffects = 0 in {
let mayLoad = 1 in
def FLOAD_D : SHPseudo<(outs DR64:$Rn), (ins GPR:$Rm), []>;
let mayStore = 1 in
def FSTORE_D : SHPseudo<(outs), (ins DR64:$Rm, GPR:$Rn), []>;
}
// The spills of FPUL.
let hasSideEffects = 0 in {
let mayLoad = 1 in
def FPUL_LOAD : SHPseudo<(outs FPULC:$fpul), (ins GPR:$Rm), []>;
let mayStore = 1 in
def FPUL_STORE : SHPseudo<(outs), (ins FPULC:$fpul, GPR:$Rn), []>;
}

// A change of FPSCR.PR. The FPSCR mode pass adds them; the expansion uses
// fpchg (SH-4A) or a read, xor and write of FPSCR with two free registers.
let Defs = [FPSCR], Uses = [FPSCR], hasSideEffects = 0 in
def FPSCR_TOGGLE_PR : SHPseudo<(outs GPR:$tmp1, GPR:$tmp2), (ins), []>;

//===----------------------------------------------------------------------===//
// Calls, returns and branches
//===----------------------------------------------------------------------===//

def : Pat<(SHcall GPR:$fn), (JSR GPR:$fn)>;
def : Pat<(SHret), (RTS)>;
def : Pat<(SHret_tramp), (RETJMP)>;
def : Pat<(br bb:$dst), (BRA bb:$dst)>;
def : Pat<(brind GPR:$dst), (JMP GPR:$dst)>;
def : Pat<(SHbrjt GPR:$dst, tjumptable:$jt), (JMP_JT GPR:$dst, tjumptable:$jt)>;
def : Pat<(SHbt bb:$dst), (BT bb:$dst)>;
def : Pat<(SHbf bb:$dst), (BF bb:$dst)>;

//===----------------------------------------------------------------------===//
// Moves and constants
//===----------------------------------------------------------------------===//

let AddedComplexity = 10 in {
def : Pat<(i32 (load (SHpcrel tconstpool:$cp))), (MOVL_PC tconstpool:$cp)>;
def : Pat<(i32 (sextloadi16 (SHpcrel tconstpool:$cp))),
          (MOVW_PC tconstpool:$cp)>;
def : Pat<(i32 (extloadi16 (SHpcrel tconstpool:$cp))),
          (MOVW_PC tconstpool:$cp)>;
}
def : Pat<(SHpcrel tconstpool:$cp), (COPY_TO_REGCLASS (MOVA tconstpool:$cp), GPR)>;

def : Pat<(SHmovt), (MOVT)>;
def : Pat<(SHmuluw GPR:$a, GPR:$b), (MULUW_P GPR:$a, GPR:$b)>;

//===----------------------------------------------------------------------===//
// Arithmetic and logic
//===----------------------------------------------------------------------===//

def : Pat<(add GPR:$a, GPR:$b), (ADDrr GPR:$a, GPR:$b)>;
def : Pat<(add GPR:$a, simm8:$i), (ADDri GPR:$a, simm8:$i)>;
def : Pat<(sub GPR:$a, GPR:$b), (SUBrr GPR:$a, GPR:$b)>;
def : Pat<(ineg GPR:$a), (NEG GPR:$a)>;

def : Pat<(and GPR:$a, GPR:$b), (ANDrr GPR:$a, GPR:$b)>;
def : Pat<(or GPR:$a, GPR:$b), (ORrr GPR:$a, GPR:$b)>;
def : Pat<(xor GPR:$a, GPR:$b), (XORrr GPR:$a, GPR:$b)>;
def : Pat<(not GPR:$a), (NOT GPR:$a)>;

// and #imm, or #imm and xor #imm use r0.
let AddedComplexity = 5 in {
def : Pat<(and GPR:$a, uimm8:$i), (COPY_TO_REGCLASS (ANDri (COPY_TO_REGCLASS GPR:$a, R0C), uimm8:$i), GPR)>;
def : Pat<(or GPR:$a, uimm8:$i), (COPY_TO_REGCLASS (ORri (COPY_TO_REGCLASS GPR:$a, R0C), uimm8:$i), GPR)>;
def : Pat<(xor GPR:$a, uimm8:$i), (COPY_TO_REGCLASS (XORri (COPY_TO_REGCLASS GPR:$a, R0C), uimm8:$i), GPR)>;
}

// Extensions.
let AddedComplexity = 10 in {
def : Pat<(and GPR:$a, 0xff), (EXTUB GPR:$a)>;
def : Pat<(and GPR:$a, 0xffff), (EXTUW GPR:$a)>;
}
def : Pat<(sext_inreg GPR:$a, i8), (EXTSB GPR:$a)>;
def : Pat<(sext_inreg GPR:$a, i16), (EXTSW GPR:$a)>;

// Byte swaps and rotates.
def : Pat<(bswap GPR:$a), (SWAPB (SWAPW (SWAPB GPR:$a)))>;
def : Pat<(rotl GPR:$a, (i32 1)), (ROTL GPR:$a)>;
def : Pat<(rotl GPR:$a, (i32 31)), (ROTR GPR:$a)>;
def : Pat<(rotl GPR:$a, (i32 16)), (SWAPW GPR:$a)>;
def : Pat<(rotr GPR:$a, (i32 1)), (ROTR GPR:$a)>;
def : Pat<(rotr GPR:$a, (i32 31)), (ROTL GPR:$a)>;
def : Pat<(rotr GPR:$a, (i32 16)), (SWAPW GPR:$a)>;

// The dynamic shifts of the SH-3 and the SH-2A. A negative count shifts
// right.
let Predicates = [HasDynShift, NotSHmedia] in {
def : Pat<(shl GPR:$a, GPR:$n), (SHLD GPR:$a, GPR:$n)>;
def : Pat<(srl GPR:$a, GPR:$n), (SHLD GPR:$a, (NEG GPR:$n))>;
def : Pat<(sra GPR:$a, GPR:$n), (SHAD GPR:$a, (NEG GPR:$n))>;
}

//===----------------------------------------------------------------------===//
// Compares
//===----------------------------------------------------------------------===//

let AddedComplexity = 10 in {
def : Pat<(SHcmpeq GPR:$a, simm8:$i), (CMPEQri (COPY_TO_REGCLASS GPR:$a, R0C), simm8:$i)>;
def : Pat<(SHtst GPR:$a, uimm8:$i), (TSTri (COPY_TO_REGCLASS GPR:$a, R0C), uimm8:$i)>;
}
def : Pat<(SHcmpeq GPR:$a, GPR:$b), (CMPEQ GPR:$a, GPR:$b)>;
def : Pat<(SHcmphs GPR:$a, GPR:$b), (CMPHS GPR:$a, GPR:$b)>;
def : Pat<(SHcmpge GPR:$a, GPR:$b), (CMPGE GPR:$a, GPR:$b)>;
def : Pat<(SHcmphi GPR:$a, GPR:$b), (CMPHI GPR:$a, GPR:$b)>;
def : Pat<(SHcmpgt GPR:$a, GPR:$b), (CMPGT GPR:$a, GPR:$b)>;
def : Pat<(SHcmppz GPR:$a), (CMPPZ GPR:$a)>;
def : Pat<(SHcmppl GPR:$a), (CMPPL GPR:$a)>;
def : Pat<(SHtst GPR:$a, GPR:$b), (TSTrr GPR:$a, GPR:$b)>;

//===----------------------------------------------------------------------===//
// Loads and stores
//===----------------------------------------------------------------------===//

// The 32-bit loads and stores.
def : Pat<(i32 (load (addrDispL GPR:$b, disp4x4:$d))),
          (MOVL_LDD GPR:$b, disp4x4:$d)>;
def : Pat<(i32 (load (addrIdx GPR:$i, GPR:$b))),
          (MOVL_LDX (COPY_TO_REGCLASS GPR:$i, R0C), GPR:$b)>;
def : Pat<(i32 (load (addrReg GPR:$b))), (MOVL_LD GPR:$b)>;
def : Pat<(store GPR:$v, (addrDispL GPR:$b, disp4x4:$d)),
          (MOVL_STD GPR:$v, GPR:$b, disp4x4:$d)>;
def : Pat<(store GPR:$v, (addrIdx GPR:$i, GPR:$b)),
          (MOVL_STX GPR:$v, (COPY_TO_REGCLASS GPR:$i, R0C), GPR:$b)>;
def : Pat<(store GPR:$v, (addrReg GPR:$b)), (MOVL_ST GPR:$v, GPR:$b)>;

// The 8-bit and 16-bit loads sign-extend.
multiclass SHExtLoads<PatFrag LdFrag, Instruction LDD, Instruction LDX,
                      Instruction LD, ComplexPattern Disp, Operand DispOp> {
  def : Pat<(i32 (LdFrag (Disp GPR:$b, DispOp:$d))), (COPY_TO_REGCLASS (LDD GPR:$b, DispOp:$d), GPR)>;
  def : Pat<(i32 (LdFrag (addrIdx GPR:$i, GPR:$b))), (LDX (COPY_TO_REGCLASS GPR:$i, R0C), GPR:$b)>;
  def : Pat<(i32 (LdFrag (addrReg GPR:$b))), (LD GPR:$b)>;
}
defm : SHExtLoads<sextloadi8, MOVB_LDD, MOVB_LDX, MOVB_LD, addrDispB,
                  disp4x1>;
defm : SHExtLoads<extloadi8, MOVB_LDD, MOVB_LDX, MOVB_LD, addrDispB, disp4x1>;
defm : SHExtLoads<sextloadi16, MOVW_LDD, MOVW_LDX, MOVW_LD, addrDispW,
                  disp4x2>;
defm : SHExtLoads<extloadi16, MOVW_LDD, MOVW_LDX, MOVW_LD, addrDispW,
                  disp4x2>;

// A zero-extending load is a load and an extu.
def : Pat<(i32 (zextloadi8 (addrReg GPR:$b))), (EXTUB (MOVB_LD GPR:$b))>;
def : Pat<(i32 (zextloadi8 (addrDispB GPR:$b, disp4x1:$d))),
          (EXTUB (MOVB_LDD GPR:$b, disp4x1:$d))>;
def : Pat<(i32 (zextloadi8 (addrIdx GPR:$i, GPR:$b))),
          (EXTUB (MOVB_LDX (COPY_TO_REGCLASS GPR:$i, R0C), GPR:$b))>;
def : Pat<(i32 (zextloadi16 (addrReg GPR:$b))), (EXTUW (MOVW_LD GPR:$b))>;
def : Pat<(i32 (zextloadi16 (addrDispW GPR:$b, disp4x2:$d))),
          (EXTUW (MOVW_LDD GPR:$b, disp4x2:$d))>;
def : Pat<(i32 (zextloadi16 (addrIdx GPR:$i, GPR:$b))),
          (EXTUW (MOVW_LDX (COPY_TO_REGCLASS GPR:$i, R0C), GPR:$b))>;

multiclass SHTruncStores<PatFrag StFrag, Instruction STD, Instruction STX,
                         Instruction ST, ComplexPattern Disp, Operand DispOp> {
  def : Pat<(StFrag GPR:$v, (Disp GPR:$b, DispOp:$d)),
            (STD (COPY_TO_REGCLASS GPR:$v, R0C), GPR:$b, DispOp:$d)>;
  def : Pat<(StFrag GPR:$v, (addrIdx GPR:$i, GPR:$b)),
            (STX GPR:$v, (COPY_TO_REGCLASS GPR:$i, R0C), GPR:$b)>;
  def : Pat<(StFrag GPR:$v, (addrReg GPR:$b)), (ST GPR:$v, GPR:$b)>;
}
defm : SHTruncStores<truncstorei8, MOVB_STD, MOVB_STX, MOVB_ST, addrDispB,
                     disp4x1>;
defm : SHTruncStores<truncstorei16, MOVW_STD, MOVW_STX, MOVW_ST, addrDispW,
                     disp4x2>;

// The atomic loads and stores of 32 bits and less. An aligned mov is
// atomic, so these are the usual loads and stores. Only targets that set
// the maximum atomic size to 32 bits (Windows CE, J2) make these nodes.
def : Pat<(i32 (atomic_load_asext_8 (addrReg GPR:$b))), (MOVB_LD GPR:$b)>;
def : Pat<(i32 (atomic_load_zext_8 (addrReg GPR:$b))),
          (EXTUB (MOVB_LD GPR:$b))>;
def : Pat<(i32 (atomic_load_asext_16 (addrReg GPR:$b))), (MOVW_LD GPR:$b)>;
def : Pat<(i32 (atomic_load_zext_16 (addrReg GPR:$b))),
          (EXTUW (MOVW_LD GPR:$b))>;
def : Pat<(i32 (atomic_load_nonext_32 (addrReg GPR:$b))), (MOVL_LD GPR:$b)>;
def : Pat<(atomic_store_8 GPR:$v, (addrReg GPR:$b)), (MOVB_ST GPR:$v, GPR:$b)>;
def : Pat<(atomic_store_16 GPR:$v, (addrReg GPR:$b)),
          (MOVW_ST GPR:$v, GPR:$b)>;
def : Pat<(atomic_store_32 GPR:$v, (addrReg GPR:$b)),
          (MOVL_ST GPR:$v, GPR:$b)>;

// A fence only stops the compiler from moving memory operations. The
// SH-2, SH-3 and SH-4 have one processor and do memory operations in
// program order.
def : Pat<(atomic_fence (timm), (timm)), (MEMBARRIER)>;

// The J2 compare-and-swap. cas.l returns the old value of the memory word.
// The address must be in r0. The other atomic operations of the J2 are
// loops of cas.l, which the atomic expand pass makes.
let Predicates = [HasJ2, NotSHmedia] in
def : Pat<(SHcasl GPR:$b, GPR:$cmp, GPR:$new),
          (CASL GPR:$cmp, GPR:$new, GPR:$b)>;

//===----------------------------------------------------------------------===//
// SH-2A
//===----------------------------------------------------------------------===//


let Predicates = [HasSH2A, NotSHmedia] in {
// The 12-bit displacements. The 16-bit forms come first when the
// displacement fits them (AddedComplexity = -1 puts these patterns after
// them). A plain register uses the @rn forms.
let AddedComplexity = -1 in {
def : Pat<(i32 (load (addrDisp12L GPR:$b, disp12x4:$d))),
          (MOVL_LDD12 GPR:$b, disp12x4:$d)>;
def : Pat<(store GPR:$v, (addrDisp12L GPR:$b, disp12x4:$d)),
          (MOVL_STD12 GPR:$v, GPR:$b, disp12x4:$d)>;
def : Pat<(i32 (sextloadi16 (addrDisp12W GPR:$b, disp12x2:$d))),
          (MOVW_LDD12 GPR:$b, disp12x2:$d)>;
def : Pat<(i32 (extloadi16 (addrDisp12W GPR:$b, disp12x2:$d))),
          (MOVW_LDD12 GPR:$b, disp12x2:$d)>;
def : Pat<(i32 (sextloadi8 (addrDisp12B GPR:$b, disp12x1:$d))),
          (MOVB_LDD12 GPR:$b, disp12x1:$d)>;
def : Pat<(i32 (extloadi8 (addrDisp12B GPR:$b, disp12x1:$d))),
          (MOVB_LDD12 GPR:$b, disp12x1:$d)>;
def : Pat<(truncstorei16 GPR:$v, (addrDisp12W GPR:$b, disp12x2:$d)),
          (MOVW_STD12 GPR:$v, GPR:$b, disp12x2:$d)>;
def : Pat<(truncstorei8 GPR:$v, (addrDisp12B GPR:$b, disp12x1:$d)),
          (MOVB_STD12 GPR:$v, GPR:$b, disp12x1:$d)>;
}

// movu.b and movu.w zero-extend: one instruction in place of a load and an
// extu, also for @rn (a zero displacement).
let AddedComplexity = 20 in {
def : Pat<(i32 (zextloadi8 (addrDisp12UB GPR:$b, disp12x1:$d))),
          (MOVUB_LDD12 GPR:$b, disp12x1:$d)>;
def : Pat<(i32 (zextloadi16 (addrDisp12UW GPR:$b, disp12x2:$d))),
          (MOVUW_LDD12 GPR:$b, disp12x2:$d)>;
}

// divs and divu divide rn by r0.
def : Pat<(sdiv GPR:$a, GPR:$b), (DIVS (COPY_TO_REGCLASS GPR:$b, R0C), GPR:$a)>;
def : Pat<(udiv GPR:$a, GPR:$b), (DIVU (COPY_TO_REGCLASS GPR:$b, R0C), GPR:$a)>;

// mulr r0,rn: a multiply without MACL.
let AddedComplexity = 1 in
def : Pat<(mul GPR:$a, GPR:$b), (MULR (COPY_TO_REGCLASS GPR:$b, R0C), GPR:$a)>;

// bset and bclr set or clear one of bits 0 to 7 without r0.
let AddedComplexity = 15 in {
def : Pat<(or GPR:$a, shbit:$i), (BSET (SHBitNum $i), GPR:$a)>;
def : Pat<(and GPR:$a, shnotbit:$i), (BCLR (SHNotBitNum $i), GPR:$a)>;
}
}

// fmov.s with a 12-bit displacement.
let Predicates = [HasSH2AFPU, NotSHmedia], AddedComplexity = -1 in {
def : Pat<(f32 (load (addrDisp12L GPR:$b, disp12x4:$d))),
          (FMOVS_LDD12 GPR:$b, disp12x4:$d)>;
def : Pat<(store FPR32:$v, (addrDisp12L GPR:$b, disp12x4:$d)),
          (FMOVS_STD12 FPR32:$v, GPR:$b, disp12x4:$d)>;
}

//===----------------------------------------------------------------------===//
// Floating point
//===----------------------------------------------------------------------===//

let Predicates = [HasFPU, NotSHmedia] in {
def : Pat<(f32 (load (addrIdx GPR:$i, GPR:$b))), (FMOVS_LDX (COPY_TO_REGCLASS GPR:$i, R0C), GPR:$b)>;
def : Pat<(f32 (load (addrReg GPR:$b))), (FMOVS_LD GPR:$b)>;
def : Pat<(store FPR32:$v, (addrIdx GPR:$i, GPR:$b)),
          (FMOVS_STX FPR32:$v, (COPY_TO_REGCLASS GPR:$i, R0C), GPR:$b)>;
def : Pat<(store FPR32:$v, (addrReg GPR:$b)), (FMOVS_ST FPR32:$v, GPR:$b)>;
let AddedComplexity = 10 in
def : Pat<(f32 (load (SHpcrel tconstpool:$cp))),
          (FMOVS_LD (MOVA tconstpool:$cp))>;

def : Pat<(f32 shfp0), (FLDI0)>;
def : Pat<(f32 shfp1), (FLDI1)>;
def : Pat<(f32 shfpneg0), (FNEG (FLDI0))>;
def : Pat<(f32 shfpneg1), (FNEG (FLDI1))>;

def : Pat<(fadd FPR32:$a, FPR32:$b), (FADD FPR32:$a, FPR32:$b)>;
def : Pat<(fsub FPR32:$a, FPR32:$b), (FSUB FPR32:$a, FPR32:$b)>;
def : Pat<(fmul FPR32:$a, FPR32:$b), (FMUL FPR32:$a, FPR32:$b)>;
def : Pat<(fdiv FPR32:$a, FPR32:$b), (FDIV FPR32:$a, FPR32:$b)>;
def : Pat<(fneg FPR32:$a), (FNEG FPR32:$a)>;
def : Pat<(fabs FPR32:$a), (FABS FPR32:$a)>;
def : Pat<(fma FPR32:$a, FPR32:$b, FPR32:$c), (FMAC (COPY_TO_REGCLASS FPR32:$a, FR0C), FPR32:$b, FPR32:$c)>;

def : Pat<(SHfcmpeq FPR32:$a, FPR32:$b), (FCMPEQ FPR32:$a, FPR32:$b)>;
def : Pat<(SHfcmpgt FPR32:$a, FPR32:$b), (FCMPGT FPR32:$a, FPR32:$b)>;

def : Pat<(f32 (sint_to_fp GPR:$a)), (FLOAT (LDS_FPUL GPR:$a))>;
def : Pat<(i32 (fp_to_sint FPR32:$a)), (STS_FPUL (FTRC FPR32:$a))>;
def : Pat<(f32 (bitconvert GPR:$a)), (FSTS (LDS_FPUL GPR:$a))>;
def : Pat<(i32 (bitconvert FPR32:$a)), (STS_FPUL (FLDS FPR32:$a))>;
}

let Predicates = [HasFSQRT, NotSHmedia] in
def : Pat<(fsqrt FPR32:$a), (FSQRT FPR32:$a)>;

let Predicates = [HasFPUDouble, NotSHmedia] in {
def : Pat<(f64 (load (addrReg GPR:$b))), (FLOAD_D GPR:$b)>;
def : Pat<(store DR64:$v, (addrReg GPR:$b)), (FSTORE_D DR64:$v, GPR:$b)>;
let AddedComplexity = 10 in
def : Pat<(f64 (load (SHpcrel tconstpool:$cp))),
          (FLOAD_D (MOVA tconstpool:$cp))>;

def : Pat<(fadd DR64:$a, DR64:$b), (FADD_D DR64:$a, DR64:$b)>;
def : Pat<(fsub DR64:$a, DR64:$b), (FSUB_D DR64:$a, DR64:$b)>;
def : Pat<(fmul DR64:$a, DR64:$b), (FMUL_D DR64:$a, DR64:$b)>;
def : Pat<(fdiv DR64:$a, DR64:$b), (FDIV_D DR64:$a, DR64:$b)>;
def : Pat<(fneg DR64:$a), (FNEG_D DR64:$a)>;
def : Pat<(fabs DR64:$a), (FABS_D DR64:$a)>;
def : Pat<(fsqrt DR64:$a), (FSQRT_D DR64:$a)>;

def : Pat<(SHfcmpeq DR64:$a, DR64:$b), (FCMPEQ_D DR64:$a, DR64:$b)>;
def : Pat<(SHfcmpgt DR64:$a, DR64:$b), (FCMPGT_D DR64:$a, DR64:$b)>;

def : Pat<(f64 (sint_to_fp GPR:$a)), (FLOAT_D (LDS_FPUL GPR:$a))>;
def : Pat<(i32 (fp_to_sint DR64:$a)), (STS_FPUL (FTRC_D DR64:$a))>;
def : Pat<(f64 (fpextend FPR32:$a)), (FCNVSD (FLDS FPR32:$a))>;
def : Pat<(f32 (fpround DR64:$a)), (FSTS (FCNVDS DR64:$a))>;
}

} // Predicates = [NotSHmedia]
