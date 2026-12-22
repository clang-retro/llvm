//===-- SuperHInstrInfo.td - SuperH instructions -----------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the SH-1, SH-2, SH-2E, SH-3, SH-3E, SH-4 and SH-4A
// instructions. SuperHInstrSH2A.td gives the SH-2A instructions. The assembly strings use the GNU syntax.
//
// Instruction names:
//  - The mnemonic in capitals, with the size letter (B, W, L) after it.
//  - A suffix for the operand form:
//      rr  two registers           ri  a register and an immediate
//      LD  load from @rm           ST  store to @rn
//      LDP load from @rm+          STM store to @-rn
//      LDD load from @(disp,rm)    STD store to @(disp,rn)
//      LDX load from @(r0,rm)      STX store to @(r0,rn)
//      LDG load from @(disp,gbr)   STG store to @(disp,gbr)
//      PC  load from @(disp,pc)
//  - The double-precision forms of the FPU instructions end in _D. They
//    have the same encodings as the single forms. FPSCR.PR selects the
//    form at run time.
//
//===----------------------------------------------------------------------===//

include "SuperHInstrFormats.td"

//===----------------------------------------------------------------------===//
// Operands
//===----------------------------------------------------------------------===//

class SHAsmOperand<string N, string Pred> : AsmOperandClass {
  let Name = N;
  let PredicateMethod = Pred;
  let RenderMethod = "addExprOperands";
  let DiagnosticType = "Invalid" # N;
}

// A signed 8-bit immediate: mov, add, cmp/eq.
def SImm8AsmOperand : SHAsmOperand<"SImm8", "isSImm8">;
def simm8 : Operand<i32>, ImmLeaf<i32, [{ return isInt<8>(Imm); }]> {
  let ParserMatchClass = SImm8AsmOperand;
  let EncoderMethod = "getUImm8OpValue";
  let DecoderMethod = "decodeSImm8";
  let OperandType = "OPERAND_IMMEDIATE";
}

// An unsigned 8-bit immediate: and, or, xor, tst, trapa. The assembler also
// accepts -128 to -1, as GNU as does.
def UImm8AsmOperand : SHAsmOperand<"UImm8", "isUImm8">;
def uimm8 : Operand<i32>, ImmLeaf<i32, [{ return isUInt<8>(Imm); }]> {
  let ParserMatchClass = UImm8AsmOperand;
  let EncoderMethod = "getUImm8OpValue";
  let OperandType = "OPERAND_IMMEDIATE";
}

// A displacement in bytes. The field holds the displacement divided by the
// access size. The assembler operand classes of one access size make a
// chain (4 bits in 8 bits in 12 bits), so that the matcher tries the short
// forms first.
class SHDispAsmOperand<int Bits, int Scale, list<AsmOperandClass> Supers = []>
    : SHAsmOperand<"Disp" # Bits # "x" # Scale,
                   "isDisp<" # Bits # ", " # Scale # ">"> {
  let SuperClasses = Supers;
}

foreach Scale = [1, 2, 4, 8] in {
  def Disp12x # Scale # AsmOperand : SHDispAsmOperand<12, Scale>;
  def Disp8x # Scale # AsmOperand
      : SHDispAsmOperand<8, Scale,
                         [!cast<AsmOperandClass>("Disp12x" # Scale #
                                                 "AsmOperand")]>;
  def Disp4x # Scale # AsmOperand
      : SHDispAsmOperand<4, Scale,
                         [!cast<AsmOperandClass>("Disp8x" # Scale #
                                                 "AsmOperand")]>;
}

class SHDisp<int Bits, int Scale> : Operand<i32>,
    ImmLeaf<i32, "return Imm >= 0 && Imm <= " # !mul(!sub(!shl(1, Bits), 1),
                                                     Scale) #
                 " && (Imm % " # Scale # ") == 0;"> {
  let ParserMatchClass =
      !cast<AsmOperandClass>("Disp" # Bits # "x" # Scale # "AsmOperand");
  let EncoderMethod = "getDispOpValue<" # Scale # ">";
  let DecoderMethod = "decodeDisp<" # Scale # ">";
  let OperandType = "OPERAND_IMMEDIATE";
}

def disp4x1 : SHDisp<4, 1>;
def disp4x2 : SHDisp<4, 2>;
def disp4x4 : SHDisp<4, 4>;
def disp8x1 : SHDisp<8, 1>;
def disp8x2 : SHDisp<8, 2>;
def disp8x4 : SHDisp<8, 4>;
// The 12-bit displacements of the SH-2A 32-bit moves.
def disp12x1 : SHDisp<12, 1>;
def disp12x2 : SHDisp<12, 2>;
def disp12x4 : SHDisp<12, 4>;
def disp12x8 : SHDisp<12, 8>;

// A bit number from 0 to 7: bset, bclr, bst, bld (SH-2A).
def UImm3AsmOperand : SHAsmOperand<"UImm3", "isUImm3">;
def uimm3 : Operand<i32>, ImmLeaf<i32, [{ return isUInt<3>(Imm); }]> {
  let ParserMatchClass = UImm3AsmOperand;
  let OperandType = "OPERAND_IMMEDIATE";
}

// The 20-bit signed immediate of movi20, and of movi20s (the field shifted
// left by 8).
class SHImm20<int Shift> : Operand<i32>,
    ImmLeaf<i32, "return isShiftedInt<20, " # Shift # ">(Imm);"> {
  let ParserMatchClass =
      SHAsmOperand<"SImm20s" # Shift, "isSImm20<" # Shift # ">">;
  let EncoderMethod = "getImm20OpValue<" # Shift # ">";
  let DecoderMethod = "decodeImm20<" # Shift # ">";
  let OperandType = "OPERAND_IMMEDIATE";
}
def simm20 : SHImm20<0>;
def simm20s8 : SHImm20<8>;

// A PC-relative operand: a label, or "@(disp,pc)" with the displacement
// from the instruction. The value of an immediate operand is the target
// minus the address of the instruction.
def PCRelAsmOperand : SHAsmOperand<"PCRel", "isPCRel">;

class SHPCRel<string Kind> : Operand<OtherVT> {
  let ParserMatchClass = PCRelAsmOperand;
  let EncoderMethod = "getPCRelOpValue<SH::" # Kind # ">";
  let DecoderMethod = "decodePCRel<SH::" # Kind # ">";
  let PrintMethod = "printPCRel";
  let OperandType = "OPERAND_PCREL";
}

// bt, bf, bt/s, bf/s: PC + 4 + disp * 2, disp is 8 bits signed.
def brtarget8 : SHPCRel<"fixup_sh_branch8">;
// bra, bsr: PC + 4 + disp * 2, disp is 12 bits signed.
def brtarget12 : SHPCRel<"fixup_sh_branch12">;
// mov.w: PC + 4 + disp * 2, disp is 8 bits unsigned.
def pcrel8x2 : SHPCRel<"fixup_sh_pcrel8w"> {
  let Type = i32;
}
// mov.l, mova: (PC & ~3) + 4 + disp * 4, disp is 8 bits unsigned.
def pcrel8x4 : SHPCRel<"fixup_sh_pcrel8l"> {
  let Type = i32;
}

//===----------------------------------------------------------------------===//
// Data transfer
//===----------------------------------------------------------------------===//

let hasSideEffects = 0 in {

let isMoveReg = 1 in
def MOVrr : Fnm<0x6003, (outs GPR:$Rn), (ins GPR:$Rm), "mov\t$Rm,$Rn">;

let isMoveImm = 1, isReMaterializable = 1, isAsCheapAsAMove = 1 in
def MOVri : Fni8<0xe000, (outs GPR:$Rn), (ins simm8:$imm),
                 "mov\t#$imm,$Rn">;

let mayLoad = 1, NoDelaySlot = 1, isReMaterializable = 1 in {
def MOVW_PC : Fnd8<0x9000, (outs GPR:$Rn), (ins pcrel8x2:$disp),
                   "mov.w\t$disp,$Rn">;
def MOVL_PC : Fnd8<0xd000, (outs GPR:$Rn), (ins pcrel8x4:$disp),
                   "mov.l\t$disp,$Rn">;
}

let NoDelaySlot = 1, isReMaterializable = 1 in
def MOVA : Fd8<0xc700, (outs R0C:$R0), (ins pcrel8x4:$disp),
               "mova\t$disp,$R0"> {
  bits<0> R0;
}

def MOVT : Fn<0x0029, (outs GPR:$Rn), (ins), "movt\t$Rn"> {
  let Uses = [T];
}

def SWAPB : Fnm<0x6008, (outs GPR:$Rn), (ins GPR:$Rm), "swap.b\t$Rm,$Rn">;
def SWAPW : Fnm<0x6009, (outs GPR:$Rn), (ins GPR:$Rm), "swap.w\t$Rm,$Rn">;

let Constraints = "$Rn = $src" in
def XTRCT : Fnm<0x200d, (outs GPR:$Rn), (ins GPR:$src, GPR:$Rm),
                "xtrct\t$Rm,$Rn">;

} // hasSideEffects = 0

//===----------------------------------------------------------------------===//
// Loads and stores
//===----------------------------------------------------------------------===//

// The loads, for one access size.
multiclass SHLoads<string Sz, bits<4> Op, Operand DispG> {
  // mov.x @rm,rn
  def _LD : Fnm<!or(0x6000, Op), (outs GPR:$Rn), (ins GPR:$Rm),
                "mov." # Sz # "\t@$Rm,$Rn">;
  // mov.x @rm+,rn
  let Constraints = "$Rm = $Rm_wb" in
  def _LDP : Fnm<!or(0x6004, Op), (outs GPR:$Rn, GPR:$Rm_wb), (ins GPR:$Rm),
                 "mov." # Sz # "\t@$Rm+,$Rn">;
  // mov.x @(r0,rm),rn
  def _LDX : Fnm<!or(0x000c, Op), (outs GPR:$Rn), (ins R0C:$R0, GPR:$Rm),
                 "mov." # Sz # "\t@($R0,$Rm),$Rn"> {
    bits<0> R0;
  }
  // mov.x @(disp,gbr),r0
  let Uses = [GBR] in
  def _LDG : Fd8<!or(0xc400, !shl(Op, 8)), (outs R0C:$R0), (ins DispG:$disp),
                 "mov." # Sz # "\t@($disp,gbr),$R0"> {
    bits<0> R0;
  }
}

multiclass SHStores<string Sz, bits<4> Op, Operand DispG> {
  // mov.x rm,@rn
  def _ST : Fnm<!or(0x2000, Op), (outs), (ins GPR:$Rm, GPR:$Rn),
                "mov." # Sz # "\t$Rm,@$Rn">;
  // mov.x rm,@-rn
  let Constraints = "$Rn = $Rn_wb" in
  def _STM : Fnm<!or(0x2004, Op), (outs GPR:$Rn_wb), (ins GPR:$Rm, GPR:$Rn),
                 "mov." # Sz # "\t$Rm,@-$Rn">;
  // mov.x rm,@(r0,rn)
  def _STX : Fnm<!or(0x0004, Op), (outs), (ins GPR:$Rm, R0C:$R0, GPR:$Rn),
                 "mov." # Sz # "\t$Rm,@($R0,$Rn)"> {
    bits<0> R0;
  }
  // mov.x r0,@(disp,gbr)
  let Uses = [GBR] in
  def _STG : Fd8<!or(0xc000, !shl(Op, 8)), (outs), (ins R0C:$R0, DispG:$disp),
                 "mov." # Sz # "\t$R0,@($disp,gbr)"> {
    bits<0> R0;
  }
}

let hasSideEffects = 0, mayLoad = 1 in {
defm MOVB : SHLoads<"b", 0, disp8x1>;
defm MOVW : SHLoads<"w", 1, disp8x2>;
defm MOVL : SHLoads<"l", 2, disp8x4>;

// mov.b @(disp,rm),r0 and mov.w @(disp,rm),r0
def MOVB_LDD : Fmd4<0x8400, (outs R0C:$R0), (ins GPR:$Rm, disp4x1:$disp),
                    "mov.b\t@($disp,$Rm),$R0"> {
  bits<0> R0;
}
def MOVW_LDD : Fmd4<0x8500, (outs R0C:$R0), (ins GPR:$Rm, disp4x2:$disp),
                    "mov.w\t@($disp,$Rm),$R0"> {
  bits<0> R0;
}
// mov.l @(disp,rm),rn
def MOVL_LDD : Fnmd4<0x5000, (outs GPR:$Rn), (ins GPR:$Rm, disp4x4:$disp),
                     "mov.l\t@($disp,$Rm),$Rn">;
}

let hasSideEffects = 0, mayStore = 1 in {
defm MOVB : SHStores<"b", 0, disp8x1>;
defm MOVW : SHStores<"w", 1, disp8x2>;
defm MOVL : SHStores<"l", 2, disp8x4>;

// mov.b r0,@(disp,rn) and mov.w r0,@(disp,rn)
def MOVB_STD : Fnd4<0x8000, (outs), (ins R0C:$R0, GPR:$Rn, disp4x1:$disp),
                    "mov.b\t$R0,@($disp,$Rn)"> {
  bits<0> R0;
}
def MOVW_STD : Fnd4<0x8100, (outs), (ins R0C:$R0, GPR:$Rn, disp4x2:$disp),
                    "mov.w\t$R0,@($disp,$Rn)"> {
  bits<0> R0;
}
// mov.l rm,@(disp,rn)
def MOVL_STD : Fnmd4<0x1000, (outs), (ins GPR:$Rm, GPR:$Rn, disp4x4:$disp),
                     "mov.l\t$Rm,@($disp,$Rn)">;
}

// SH-4A: unaligned loads, and load-linked / store-conditional.
let Predicates = [HasSH4A], hasSideEffects = 0, mayLoad = 1 in {
def MOVUAL_LD : Fm<0x40a9, (outs R0C:$R0), (ins GPR:$Rm),
                   "movua.l\t@$Rm,$R0"> {
  bits<0> R0;
}
let Constraints = "$Rm = $Rm_wb" in
def MOVUAL_LDP : Fm<0x40e9, (outs R0C:$R0, GPR:$Rm_wb), (ins GPR:$Rm),
                    "movua.l\t@$Rm+,$R0"> {
  bits<0> R0;
}
}

let Predicates = [HasSH4A], hasSideEffects = 1 in {
let mayLoad = 1 in
def MOVLIL : Fm<0x0063, (outs R0C:$R0), (ins GPR:$Rm), "movli.l\t@$Rm,$R0"> {
  bits<0> R0;
}
let mayStore = 1, Defs = [T] in
def MOVCOL : Fn<0x0073, (outs), (ins R0C:$R0, GPR:$Rn), "movco.l\t$R0,@$Rn"> {
  bits<0> R0;
}
}

// The J-core J2 compare-and-swap: if @r0 equals rm, store rn to @r0 and set
// T to 1, else set T to 0. rn always gets the old value of @r0.
let Predicates = [HasJ2], mayLoad = 1, mayStore = 1, hasSideEffects = 1,
    Defs = [T], Constraints = "$Rn = $Rn_wb" in
def CASL : Fnm<0x2003, (outs GPR:$Rn_wb), (ins GPR:$Rm, GPR:$Rn, R0C:$R0),
               "cas.l\t$Rm,$Rn,@$R0"> {
  bits<0> R0;
}

//===----------------------------------------------------------------------===//
// Arithmetic
//===----------------------------------------------------------------------===//

let hasSideEffects = 0 in {

let Constraints = "$Rn = $src" in {
let isCommutable = 1 in
def ADDrr : Fnm<0x300c, (outs GPR:$Rn), (ins GPR:$src, GPR:$Rm),
                "add\t$Rm,$Rn">;
def ADDri : Fni8<0x7000, (outs GPR:$Rn), (ins GPR:$src, simm8:$imm),
                 "add\t#$imm,$Rn">;
def SUBrr : Fnm<0x3008, (outs GPR:$Rn), (ins GPR:$src, GPR:$Rm),
                "sub\t$Rm,$Rn">;

let Uses = [T], Defs = [T] in {
def ADDC : Fnm<0x300e, (outs GPR:$Rn), (ins GPR:$src, GPR:$Rm),
               "addc\t$Rm,$Rn">;
def SUBC : Fnm<0x300a, (outs GPR:$Rn), (ins GPR:$src, GPR:$Rm),
               "subc\t$Rm,$Rn">;
}
let Defs = [T] in {
def ADDV : Fnm<0x300f, (outs GPR:$Rn), (ins GPR:$src, GPR:$Rm),
               "addv\t$Rm,$Rn">;
def SUBV : Fnm<0x300b, (outs GPR:$Rn), (ins GPR:$src, GPR:$Rm),
               "subv\t$Rm,$Rn">;
}
// dt rn: rn = rn - 1, T = (rn == 0).
let Defs = [T], Predicates = [HasSH2] in
def DT : Fn<0x4010, (outs GPR:$Rn), (ins GPR:$src), "dt\t$Rn">;
} // Constraints

def NEG : Fnm<0x600b, (outs GPR:$Rn), (ins GPR:$Rm), "neg\t$Rm,$Rn">;
let Uses = [T], Defs = [T] in
def NEGC : Fnm<0x600a, (outs GPR:$Rn), (ins GPR:$Rm), "negc\t$Rm,$Rn">;

def EXTSB : Fnm<0x600e, (outs GPR:$Rn), (ins GPR:$Rm), "exts.b\t$Rm,$Rn">;
def EXTSW : Fnm<0x600f, (outs GPR:$Rn), (ins GPR:$Rm), "exts.w\t$Rm,$Rn">;
def EXTUB : Fnm<0x600c, (outs GPR:$Rn), (ins GPR:$Rm), "extu.b\t$Rm,$Rn">;
def EXTUW : Fnm<0x600d, (outs GPR:$Rn), (ins GPR:$Rm), "extu.w\t$Rm,$Rn">;

// Compares. They write T.
let Defs = [T], isCompare = 1 in {
def CMPEQri : Fi8<0x8800, (outs), (ins R0C:$R0, simm8:$imm),
                  "cmp/eq\t#$imm,$R0"> {
  bits<0> R0;
}
let isCommutable = 1 in
def CMPEQ : Fnm<0x3000, (outs), (ins GPR:$Rn, GPR:$Rm), "cmp/eq\t$Rm,$Rn">;
def CMPHS : Fnm<0x3002, (outs), (ins GPR:$Rn, GPR:$Rm), "cmp/hs\t$Rm,$Rn">;
def CMPGE : Fnm<0x3003, (outs), (ins GPR:$Rn, GPR:$Rm), "cmp/ge\t$Rm,$Rn">;
def CMPHI : Fnm<0x3006, (outs), (ins GPR:$Rn, GPR:$Rm), "cmp/hi\t$Rm,$Rn">;
def CMPGT : Fnm<0x3007, (outs), (ins GPR:$Rn, GPR:$Rm), "cmp/gt\t$Rm,$Rn">;
def CMPPZ : Fn<0x4011, (outs), (ins GPR:$Rn), "cmp/pz\t$Rn">;
def CMPPL : Fn<0x4015, (outs), (ins GPR:$Rn), "cmp/pl\t$Rn">;
let isCommutable = 1 in
def CMPSTR : Fnm<0x200c, (outs), (ins GPR:$Rn, GPR:$Rm),
                 "cmp/str\t$Rm,$Rn">;
}

// Division steps.
let Defs = [T, MQ] in {
def DIV0S : Fnm<0x2007, (outs), (ins GPR:$Rn, GPR:$Rm), "div0s\t$Rm,$Rn">;
def DIV0U : F0<0x0019, (outs), (ins), "div0u">;
}
let Uses = [T, MQ], Defs = [T, MQ], Constraints = "$Rn = $src" in
def DIV1 : Fnm<0x3004, (outs GPR:$Rn), (ins GPR:$src, GPR:$Rm),
               "div1\t$Rm,$Rn">;

// Multiplies. They write MACL (and MACH).
let isCommutable = 1 in {
let Defs = [MACL] in {
def MULSW : Fnm<0x200f, (outs), (ins GPR:$Rn, GPR:$Rm), "muls.w\t$Rm,$Rn">;
def MULUW : Fnm<0x200e, (outs), (ins GPR:$Rn, GPR:$Rm), "mulu.w\t$Rm,$Rn">;
let Predicates = [HasSH2] in
def MULL : Fnm<0x0007, (outs), (ins GPR:$Rn, GPR:$Rm), "mul.l\t$Rm,$Rn">;
}
let Defs = [MACH, MACL], Predicates = [HasSH2] in {
def DMULSL : Fnm<0x300d, (outs), (ins GPR:$Rn, GPR:$Rm),
                 "dmuls.l\t$Rm,$Rn">;
def DMULUL : Fnm<0x3005, (outs), (ins GPR:$Rn, GPR:$Rm),
                 "dmulu.l\t$Rm,$Rn">;
}
}

// Multiply and accumulate: mac.w @rm+,@rn+ and mac.l @rm+,@rn+.
let mayLoad = 1, Uses = [MACH, MACL, SBIT], Defs = [MACH, MACL],
    Constraints = "$Rm = $Rm_wb, $Rn = $Rn_wb" in {
def MAC_W : Fnm<0x400f, (outs GPR:$Rm_wb, GPR:$Rn_wb), (ins GPR:$Rm, GPR:$Rn),
               "mac.w\t@$Rm+,@$Rn+">;
let Predicates = [HasSH2] in
def MAC_L : Fnm<0x000f, (outs GPR:$Rm_wb, GPR:$Rn_wb), (ins GPR:$Rm, GPR:$Rn),
               "mac.l\t@$Rm+,@$Rn+">;
}

} // hasSideEffects = 0

//===----------------------------------------------------------------------===//
// Logic
//===----------------------------------------------------------------------===//

let hasSideEffects = 0 in {

let Constraints = "$Rn = $src", isCommutable = 1 in {
def ANDrr : Fnm<0x2009, (outs GPR:$Rn), (ins GPR:$src, GPR:$Rm),
                "and\t$Rm,$Rn">;
def ORrr : Fnm<0x200b, (outs GPR:$Rn), (ins GPR:$src, GPR:$Rm),
               "or\t$Rm,$Rn">;
def XORrr : Fnm<0x200a, (outs GPR:$Rn), (ins GPR:$src, GPR:$Rm),
                "xor\t$Rm,$Rn">;
}

let Constraints = "$R0 = $src" in {
def ANDri : Fi8<0xc900, (outs R0C:$R0), (ins R0C:$src, uimm8:$imm),
                "and\t#$imm,$R0"> {
  bits<0> R0;
}
def ORri : Fi8<0xcb00, (outs R0C:$R0), (ins R0C:$src, uimm8:$imm),
               "or\t#$imm,$R0"> {
  bits<0> R0;
}
def XORri : Fi8<0xca00, (outs R0C:$R0), (ins R0C:$src, uimm8:$imm),
                "xor\t#$imm,$R0"> {
  bits<0> R0;
}
}

def NOT : Fnm<0x6007, (outs GPR:$Rn), (ins GPR:$Rm), "not\t$Rm,$Rn">;

let Defs = [T] in {
let isCommutable = 1 in
def TSTrr : Fnm<0x2008, (outs), (ins GPR:$Rn, GPR:$Rm), "tst\t$Rm,$Rn">;
def TSTri : Fi8<0xc800, (outs), (ins R0C:$R0, uimm8:$imm), "tst\t#$imm,$R0"> {
  bits<0> R0;
}
}

} // hasSideEffects = 0

// The byte operations on @(r0,gbr).
let Uses = [GBR], hasSideEffects = 0 in {
let mayLoad = 1, Defs = [T] in
def TSTB_G : Fi8<0xcc00, (outs), (ins uimm8:$imm, R0C:$R0),
                 "tst.b\t#$imm,@($R0,gbr)"> {
  bits<0> R0;
}
let mayLoad = 1, mayStore = 1 in {
def ANDB_G : Fi8<0xcd00, (outs), (ins uimm8:$imm, R0C:$R0),
                 "and.b\t#$imm,@($R0,gbr)"> {
  bits<0> R0;
}
def XORB_G : Fi8<0xce00, (outs), (ins uimm8:$imm, R0C:$R0),
                 "xor.b\t#$imm,@($R0,gbr)"> {
  bits<0> R0;
}
def ORB_G : Fi8<0xcf00, (outs), (ins uimm8:$imm, R0C:$R0),
                "or.b\t#$imm,@($R0,gbr)"> {
  bits<0> R0;
}
}
}

// tas.b @rn: test and set. T = (byte == 0); byte |= 0x80. It is atomic.
let mayLoad = 1, mayStore = 1, hasSideEffects = 1, Defs = [T] in
def TASB : Fn<0x401b, (outs), (ins GPR:$Rn), "tas.b\t@$Rn">;

//===----------------------------------------------------------------------===//
// Shifts and rotates
//===----------------------------------------------------------------------===//

let hasSideEffects = 0, Constraints = "$Rn = $src" in {

class SHShift<bits<16> op, string Mn>
    : Fn<op, (outs GPR:$Rn), (ins GPR:$src), Mn # "\t$Rn">;

// The one-bit shifts and rotates put the bit that goes out into T.
let Defs = [T] in {
def SHLL : SHShift<0x4000, "shll">;
def SHLR : SHShift<0x4001, "shlr">;
def SHAL : SHShift<0x4020, "shal">;
def SHAR : SHShift<0x4021, "shar">;
def ROTL : SHShift<0x4004, "rotl">;
def ROTR : SHShift<0x4005, "rotr">;
}
let Uses = [T], Defs = [T] in {
def ROTCL : SHShift<0x4024, "rotcl">;
def ROTCR : SHShift<0x4025, "rotcr">;
}

def SHLL2 : SHShift<0x4008, "shll2">;
def SHLR2 : SHShift<0x4009, "shlr2">;
def SHLL8 : SHShift<0x4018, "shll8">;
def SHLR8 : SHShift<0x4019, "shlr8">;
def SHLL16 : SHShift<0x4028, "shll16">;
def SHLR16 : SHShift<0x4029, "shlr16">;

// The dynamic shifts of the SH-3 and the SH-2A: a positive rm shifts left,
// a negative rm shifts right.
let Predicates = [HasDynShift] in {
def SHAD : Fnm<0x400c, (outs GPR:$Rn), (ins GPR:$src, GPR:$Rm),
               "shad\t$Rm,$Rn">;
def SHLD : Fnm<0x400d, (outs GPR:$Rn), (ins GPR:$src, GPR:$Rm),
               "shld\t$Rm,$Rn">;
}

} // hasSideEffects = 0, Constraints

//===----------------------------------------------------------------------===//
// Branches
//===----------------------------------------------------------------------===//

let isBranch = 1, isTerminator = 1, NoDelaySlot = 1, Uses = [T],
    hasSideEffects = 0 in {
def BT : Fd8<0x8900, (outs), (ins brtarget8:$disp), "bt\t$disp">;
def BF : Fd8<0x8b00, (outs), (ins brtarget8:$disp), "bf\t$disp">;
let hasDelaySlot = 1, Predicates = [HasSH2] in {
def BTS : Fd8<0x8d00, (outs), (ins brtarget8:$disp), "bt.s\t$disp">;
def BFS : Fd8<0x8f00, (outs), (ins brtarget8:$disp), "bf.s\t$disp">;
}
}

let isBranch = 1, isTerminator = 1, isBarrier = 1, hasDelaySlot = 1,
    NoDelaySlot = 1, hasSideEffects = 0 in {
def BRA : Fd12<0xa000, (outs), (ins brtarget12:$disp), "bra\t$disp">;
let isIndirectBranch = 1 in {
def JMP : Fm<0x402b, (outs), (ins GPR:$Rm), "jmp\t@$Rm">;
// jmp through a jump table. The jump table operand keeps the table alive
// (the branch folder deletes a jump table that no instruction names). The
// MC lowering drops it, so this is a jmp.
let isCodeGenOnly = 1 in
def JMP_JT : Fm<0x402b, (outs), (ins GPR:$Rm, i32imm:$jt), "jmp\t@$Rm">;
// braf rm: PC + 4 + rm.
let Predicates = [HasSH2] in
def BRAF : Fm<0x0023, (outs), (ins GPR:$Rm), "braf\t$Rm">;
}
}

// Calls write PR (the return address).
let isCall = 1, hasDelaySlot = 1, NoDelaySlot = 1, Defs = [PR] in {
def BSR : Fd12<0xb000, (outs), (ins brtarget12:$disp), "bsr\t$disp">;
def JSR : Fm<0x400b, (outs), (ins GPR:$Rm), "jsr\t@$Rm">;
let Predicates = [HasSH2] in
def BSRF : Fm<0x0003, (outs), (ins GPR:$Rm), "bsrf\t$Rm">;
}

// rts reads PR. The use is not in the description: PR is a callee-saved
// register, so the prologue and the epilogue keep it, and a call before rts
// would make the use read a dead value. The delay slot filler knows that
// rts reads PR.
let isReturn = 1, isTerminator = 1, isBarrier = 1, hasDelaySlot = 1,
    NoDelaySlot = 1, hasSideEffects = 0 in
def RTS : F0<0x000b, (outs), (ins), "rts">;

// jmp @r0 as a return: an SH-5 SHcompact function with a 64-bit result
// returns through the return trampoline, which reads PR. Thus the delay
// slot can restore PR.
let isReturn = 1, isTerminator = 1, isBarrier = 1, hasDelaySlot = 1,
    NoDelaySlot = 1, hasSideEffects = 0, isCodeGenOnly = 1, Uses = [R0] in
def RETJMP : F0<0x402b, (outs), (ins), "jmp\t@r0">;

//===----------------------------------------------------------------------===//
// System control
//===----------------------------------------------------------------------===//

let hasSideEffects = 0 in {
let Defs = [T] in {
def CLRT : F0<0x0008, (outs), (ins), "clrt">;
def SETT : F0<0x0018, (outs), (ins), "sett">;
}
let Defs = [MACH, MACL] in
def CLRMAC : F0<0x0028, (outs), (ins), "clrmac">;
let Defs = [SBIT], Predicates = [HasSH3] in {
def CLRS : F0<0x0048, (outs), (ins), "clrs">;
def SETS : F0<0x0058, (outs), (ins), "sets">;
}
def NOP : F0<0x0009, (outs), (ins), "nop">;
}

let hasSideEffects = 1 in {
let NoDelaySlot = 1 in
def SLEEP : F0<0x001b, (outs), (ins), "sleep">;
let isReturn = 1, isTerminator = 1, isBarrier = 1, hasDelaySlot = 1,
    NoDelaySlot = 1 in
def RTE : F0<0x002b, (outs), (ins), "rte">;
let Predicates = [HasSH3] in
def LDTLB : F0<0x0038, (outs), (ins), "ldtlb">;
let NoDelaySlot = 1 in
def TRAPA : Fi8<0xc300, (outs), (ins uimm8:$imm), "trapa\t#$imm">;
}

// The moves to and from the control registers (ldc, stc) and the system
// registers (lds, sts). Each register has four forms:
//   ldc rm,reg   ldc.l @rm+,reg   stc reg,rn   stc.l reg,@-rn
multiclass SHCtrlMoves<string Ld, string St, Register Reg, string Name,
                       bits<16> LdOp, bits<16> LdPOp, bits<16> StOp,
                       bits<16> StMOp, bit Privileged = 0,
                       list<Predicate> Preds = []> {
  let Predicates = Preds in {
  let Defs = [Reg], hasSideEffects = Privileged in {
  def _LD : Fm<LdOp, (outs), (ins GPR:$Rm), Ld # "\t$Rm," # Name>;
  let mayLoad = 1, Constraints = "$Rm = $Rm_wb" in
  def _LDP : Fm<LdPOp, (outs GPR:$Rm_wb), (ins GPR:$Rm),
                Ld # ".l\t@$Rm+," # Name>;
  }
  let Uses = [Reg], hasSideEffects = Privileged in {
  def _ST : Fn<StOp, (outs GPR:$Rn), (ins), St # "\t" # Name # ",$Rn">;
  let mayStore = 1, Constraints = "$Rn = $Rn_wb" in
  def _STM : Fn<StMOp, (outs GPR:$Rn_wb), (ins GPR:$Rn),
                St # ".l\t" # Name # ",@-$Rn">;
  }
  }
}

let NoDelaySlot = 1 in
defm SR : SHCtrlMoves<"ldc", "stc", SR, "sr", 0x400e, 0x4007, 0x0002,
                      0x4003, 1>;
defm GBR : SHCtrlMoves<"ldc", "stc", GBR, "gbr", 0x401e, 0x4017, 0x0012,
                       0x4013>;
defm VBR : SHCtrlMoves<"ldc", "stc", VBR, "vbr", 0x402e, 0x4027, 0x0022,
                       0x4023, 1>;
defm SSR : SHCtrlMoves<"ldc", "stc", SSR, "ssr", 0x403e, 0x4037, 0x0032,
                       0x4033, 1, [HasSH3]>;
defm SPC : SHCtrlMoves<"ldc", "stc", SPC, "spc", 0x404e, 0x4047, 0x0042,
                       0x4043, 1, [HasSH3]>;
defm SGR : SHCtrlMoves<"ldc", "stc", SGR, "sgr", 0x403a, 0x4036, 0x003a,
                       0x4032, 1, [HasSH4]>;
defm DBR : SHCtrlMoves<"ldc", "stc", DBR, "dbr", 0x40fa, 0x40f6, 0x00fa,
                       0x40f2, 1, [HasSH4]>;
defm MACH : SHCtrlMoves<"lds", "sts", MACH, "mach", 0x400a, 0x4006, 0x000a,
                        0x4002>;
defm MACL : SHCtrlMoves<"lds", "sts", MACL, "macl", 0x401a, 0x4016, 0x001a,
                        0x4012>;
defm PR : SHCtrlMoves<"lds", "sts", PR, "pr", 0x402a, 0x4026, 0x002a,
                      0x4022>;
defm FPSCR : SHCtrlMoves<"lds", "sts", FPSCR, "fpscr", 0x406a, 0x4066,
                         0x006a, 0x4062, 0, [HasFPU]>;

// lds rm,fpul and sts fpul,rn move between the general registers and FPUL.
// FPUL is an operand, so that the register allocator sees it.
let hasSideEffects = 0, Predicates = [HasFPU] in {
def LDS_FPUL : Fm<0x405a, (outs FPULC:$fpul), (ins GPR:$Rm),
                  "lds\t$Rm,$fpul"> {
  bits<0> fpul;
}
let mayLoad = 1, Constraints = "$Rm = $Rm_wb" in
def LDS_FPUL_LDP : Fm<0x4056, (outs FPULC:$fpul, GPR:$Rm_wb), (ins GPR:$Rm),
                      "lds.l\t@$Rm+,$fpul"> {
  bits<0> fpul;
}
def STS_FPUL : Fn<0x005a, (outs GPR:$Rn), (ins FPULC:$fpul),
                  "sts\t$fpul,$Rn"> {
  bits<0> fpul;
}
let mayStore = 1, Constraints = "$Rn = $Rn_wb" in
def STS_FPUL_STM : Fn<0x4052, (outs GPR:$Rn_wb), (ins FPULC:$fpul, GPR:$Rn),
                      "sts.l\t$fpul,@-$Rn"> {
  bits<0> fpul;
}
}

// The banked registers (SH-3 and later).
let Predicates = [HasSH3], hasSideEffects = 1 in {
def LDC_BANK : Fbank<0x408e, (outs BANKR:$Rb), (ins GPR:$Rn),
                     "ldc\t$Rn,$Rb">;
let mayLoad = 1, Constraints = "$Rn = $Rn_wb" in
def LDC_BANK_LDP : Fbank<0x4087, (outs BANKR:$Rb, GPR:$Rn_wb), (ins GPR:$Rn),
                         "ldc.l\t@$Rn+,$Rb">;
def STC_BANK : Fbank<0x0082, (outs GPR:$Rn), (ins BANKR:$Rb),
                     "stc\t$Rb,$Rn">;
let mayStore = 1, Constraints = "$Rn = $Rn_wb" in
def STC_BANK_STM : Fbank<0x4083, (outs GPR:$Rn_wb), (ins BANKR:$Rb, GPR:$Rn),
                         "stc.l\t$Rb,@-$Rn">;
}

// Cache and memory control.
let hasSideEffects = 1 in {
let Predicates = [HasPref] in
def PREF : Fn<0x0083, (outs), (ins GPR:$Rn), "pref\t@$Rn">;
let Predicates = [HasSH4] in {
def OCBI : Fn<0x0093, (outs), (ins GPR:$Rn), "ocbi\t@$Rn">;
def OCBP : Fn<0x00a3, (outs), (ins GPR:$Rn), "ocbp\t@$Rn">;
def OCBWB : Fn<0x00b3, (outs), (ins GPR:$Rn), "ocbwb\t@$Rn">;
let mayStore = 1 in
def MOVCAL : Fn<0x00c3, (outs), (ins R0C:$R0, GPR:$Rn), "movca.l\t$R0,@$Rn"> {
  bits<0> R0;
}
}
let Predicates = [HasSH4A] in {
def SYNCO : F0<0x00ab, (outs), (ins), "synco">;
def PREFI : Fn<0x00d3, (outs), (ins GPR:$Rn), "prefi\t@$Rn">;
def ICBI : Fn<0x00e3, (outs), (ins GPR:$Rn), "icbi\t@$Rn">;
}
}

include "SuperHInstrFPU.td"
include "SuperHInstrSH2A.td"
include "SuperHInstrDSP.td"
include "SuperHInstrSHmedia.td"

//===----------------------------------------------------------------------===//
// Assembler aliases
//===----------------------------------------------------------------------===//

// The aliases are for the SH-1 to SH-4 syntax only: SHmedia has its own
// fmov.s and fmov.d.
def : MnemonicAlias<"bt/s", "bt.s", "gnu">;
def : MnemonicAlias<"bf/s", "bf.s", "gnu">;
def : MnemonicAlias<"fmov.s", "fmov", "gnu">;
def : MnemonicAlias<"fmov.d", "fmov", "gnu">;
def : MnemonicAlias<"tas", "tas.b", "gnu">;

include "SuperHPatterns.td"
include "SuperHPatternsSHmedia.td"
