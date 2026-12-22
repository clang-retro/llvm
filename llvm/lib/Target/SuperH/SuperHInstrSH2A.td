//===-- SuperHInstrSH2A.td - SuperH SH-2A instructions -----*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the instructions that only the SH-2A has: the 32-bit
// moves with a 12-bit displacement, movi20 and movi20s, the bit operations,
// the instructions without a delay slot (jsr/n, rts/n, rtv/n), the register
// bank instructions and the 32-bit fmov of the SH-2A FPU.
//
// The SH-2A also has shad, shld and pref of the SH-3 (FeatureDynShift),
// and the double-precision FPU of the SH-4 without fipr, ftrv, fsca, fsrra
// and frchg. Those instructions are in SuperHInstrInfo.td and
// SuperHInstrFPU.td.
//
//===----------------------------------------------------------------------===//

let Predicates = [HasSH2A] in {

//===----------------------------------------------------------------------===//
// Immediates
//===----------------------------------------------------------------------===//

let hasSideEffects = 0, isMoveImm = 1, isReMaterializable = 1,
    isAsCheapAsAMove = 1 in {
// movi20 #imm,rn: rn = the sign-extended 20-bit immediate.
def MOVI20 : F32i20<0, (outs GPR:$Rn), (ins simm20:$imm),
                    "movi20\t#$imm,$Rn">;
// movi20s #imm,rn: rn = the sign-extended 20-bit field, shifted left by 8.
def MOVI20S : F32i20<1, (outs GPR:$Rn), (ins simm20s8:$imm),
                     "movi20s\t#$imm,$Rn">;
}

//===----------------------------------------------------------------------===//
// Loads and stores with a 12-bit displacement
//===----------------------------------------------------------------------===//

let hasSideEffects = 0, mayLoad = 1 in {
def MOVB_LDD12 : F32nmd12<0b0100, (outs GPR:$Rn),
                          (ins GPR:$Rm, disp12x1:$disp),
                          "mov.b\t@($disp,$Rm),$Rn">;
def MOVW_LDD12 : F32nmd12<0b0101, (outs GPR:$Rn),
                          (ins GPR:$Rm, disp12x2:$disp),
                          "mov.w\t@($disp,$Rm),$Rn">;
def MOVL_LDD12 : F32nmd12<0b0110, (outs GPR:$Rn),
                          (ins GPR:$Rm, disp12x4:$disp),
                          "mov.l\t@($disp,$Rm),$Rn">;
// The zero-extending loads.
def MOVUB_LDD12 : F32nmd12<0b1000, (outs GPR:$Rn),
                           (ins GPR:$Rm, disp12x1:$disp),
                           "movu.b\t@($disp,$Rm),$Rn">;
def MOVUW_LDD12 : F32nmd12<0b1001, (outs GPR:$Rn),
                           (ins GPR:$Rm, disp12x2:$disp),
                           "movu.w\t@($disp,$Rm),$Rn">;
}

let hasSideEffects = 0, mayStore = 1 in {
def MOVB_STD12 : F32nmd12<0b0000, (outs),
                          (ins GPR:$Rm, GPR:$Rn, disp12x1:$disp),
                          "mov.b\t$Rm,@($disp,$Rn)">;
def MOVW_STD12 : F32nmd12<0b0001, (outs),
                          (ins GPR:$Rm, GPR:$Rn, disp12x2:$disp),
                          "mov.w\t$Rm,@($disp,$Rn)">;
def MOVL_STD12 : F32nmd12<0b0010, (outs),
                          (ins GPR:$Rm, GPR:$Rn, disp12x4:$disp),
                          "mov.l\t$Rm,@($disp,$Rn)">;
}

// The moves of r0 with post-increment and pre-decrement:
// mov.x r0,@rn+ and mov.x @-rm,r0.
multiclass SHR0IncDec<string Sz, bits<16> StOp, bits<16> LdOp> {
  let mayStore = 1, Constraints = "$Rn = $Rn_wb" in
  def _STP : Fn<StOp, (outs GPR:$Rn_wb), (ins R0C:$R0, GPR:$Rn),
                "mov." # Sz # "\t$R0,@$Rn+"> {
    bits<0> R0;
  }
  let mayLoad = 1, Constraints = "$Rm = $Rm_wb" in
  def _LDM : Fm<LdOp, (outs R0C:$R0, GPR:$Rm_wb), (ins GPR:$Rm),
                "mov." # Sz # "\t@-$Rm,$R0"> {
    bits<0> R0;
  }
}

let hasSideEffects = 0 in {
defm MOVB : SHR0IncDec<"b", 0x408b, 0x40cb>;
defm MOVW : SHR0IncDec<"w", 0x409b, 0x40db>;
defm MOVL : SHR0IncDec<"l", 0x40ab, 0x40eb>;
}

//===----------------------------------------------------------------------===//
// Bit operations
//===----------------------------------------------------------------------===//

let hasSideEffects = 0 in {
// bclr #imm,rn and bset #imm,rn clear or set one bit of rn.
let Constraints = "$Rn = $src" in {
def BCLR : Fbit<0x8600, (outs GPR:$Rn), (ins uimm3:$imm, GPR:$src),
                "bclr\t#$imm,$Rn">;
def BSET : Fbit<0x8608, (outs GPR:$Rn), (ins uimm3:$imm, GPR:$src),
                "bset\t#$imm,$Rn">;
// bst #imm,rn copies T into one bit of rn.
let Uses = [T] in
def BST : Fbit<0x8700, (outs GPR:$Rn), (ins uimm3:$imm, GPR:$src),
               "bst\t#$imm,$Rn">;
}
// bld #imm,rn copies one bit of rn into T.
let Defs = [T] in
def BLD : Fbit<0x8708, (outs), (ins uimm3:$imm, GPR:$Rn),
               "bld\t#$imm,$Rn">;
}

// The bit operations on a byte in memory: "bset.b #imm,@(disp,rn)".
class SHBitMem<bits<4> op, string Mn>
    : F32bit<op, (outs), (ins uimm3:$imm, GPR:$Rn, disp12x1:$disp),
             Mn # "\t#$imm,@($disp,$Rn)">;

let hasSideEffects = 0 in {
let mayLoad = 1, mayStore = 1 in {
def BCLRB : SHBitMem<0b0000, "bclr.b">;
def BSETB : SHBitMem<0b0001, "bset.b">;
let Uses = [T] in
def BSTB : SHBitMem<0b0010, "bst.b">;
}
let mayLoad = 1, Defs = [T] in {
def BLDB : SHBitMem<0b0011, "bld.b">;
def BLDNOTB : SHBitMem<0b1011, "bldnot.b">;
let Uses = [T] in {
def BANDB : SHBitMem<0b0100, "band.b">;
def BORB : SHBitMem<0b0101, "bor.b">;
def BXORB : SHBitMem<0b0110, "bxor.b">;
def BANDNOTB : SHBitMem<0b1100, "bandnot.b">;
def BORNOTB : SHBitMem<0b1101, "bornot.b">;
}
}
}

//===----------------------------------------------------------------------===//
// Arithmetic
//===----------------------------------------------------------------------===//

let hasSideEffects = 0, Constraints = "$Rn = $src" in {
// The saturation instructions. They also set the CS bit of SR, which code
// generation does not read.
def CLIPSB : Fn<0x4091, (outs GPR:$Rn), (ins GPR:$src), "clips.b\t$Rn">;
def CLIPSW : Fn<0x4095, (outs GPR:$Rn), (ins GPR:$src), "clips.w\t$Rn">;
def CLIPUB : Fn<0x4081, (outs GPR:$Rn), (ins GPR:$src), "clipu.b\t$Rn">;
def CLIPUW : Fn<0x4085, (outs GPR:$Rn), (ins GPR:$src), "clipu.w\t$Rn">;

// divs r0,rn and divu r0,rn: rn = rn / r0. mulr r0,rn: rn = r0 * rn.
def DIVS : Fn<0x4094, (outs GPR:$Rn), (ins R0C:$R0, GPR:$src),
              "divs\t$R0,$Rn"> {
  bits<0> R0;
}
def DIVU : Fn<0x4084, (outs GPR:$Rn), (ins R0C:$R0, GPR:$src),
              "divu\t$R0,$Rn"> {
  bits<0> R0;
}
def MULR : Fn<0x4080, (outs GPR:$Rn), (ins R0C:$R0, GPR:$src),
              "mulr\t$R0,$Rn"> {
  bits<0> R0;
}
}

let hasSideEffects = 0 in {
// movrt rn: rn = !T.
let Uses = [T] in
def MOVRT : Fn<0x0039, (outs GPR:$Rn), (ins), "movrt\t$Rn">;
// nott: T = !T.
let Uses = [T], Defs = [T] in
def NOTT : F0<0x0068, (outs), (ins), "nott">;
}

//===----------------------------------------------------------------------===//
// Calls and returns without a delay slot
//===----------------------------------------------------------------------===//

let isCall = 1, NoDelaySlot = 1, Defs = [PR] in {
def JSRN : Fm<0x404b, (outs), (ins GPR:$Rm), "jsr/n\t@$Rm">;
// jsr/n @@(disp,tbr): call the address at TBR + disp.
let Uses = [TBR], mayLoad = 1 in
def JSRN_TBR : Fd8<0x8300, (outs), (ins disp8x4:$disp),
                   "jsr/n\t@@($disp,tbr)">;
}

let isReturn = 1, isTerminator = 1, isBarrier = 1, NoDelaySlot = 1,
    hasSideEffects = 0 in {
def RTSN : F0<0x006b, (outs), (ins), "rts/n">;
// rtv/n rm: r0 = rm, and return.
def RTVN : Fm<0x007b, (outs), (ins GPR:$Rm), "rtv/n\t$Rm"> {
  let Defs = [R0];
}
}

//===----------------------------------------------------------------------===//
// System control
//===----------------------------------------------------------------------===//

let hasSideEffects = 0 in {
let Defs = [TBR] in
def LDC_TBR : Fm<0x404a, (outs), (ins GPR:$Rm), "ldc\t$Rm,tbr">;
let Uses = [TBR] in
def STC_TBR : Fn<0x004a, (outs GPR:$Rn), (ins), "stc\ttbr,$Rn">;
}

let hasSideEffects = 1 in {
// The register banks. ldbank and stbank move one entry of a bank; resbank
// restores the registers from the bank.
let mayLoad = 1 in
def LDBANK : Fm<0x40e5, (outs R0C:$R0), (ins GPR:$Rm), "ldbank\t@$Rm,$R0"> {
  bits<0> R0;
}
let mayStore = 1 in
def STBANK : Fn<0x40e1, (outs), (ins R0C:$R0, GPR:$Rn), "stbank\t$R0,@$Rn"> {
  bits<0> R0;
}
def RESBANK : F0<0x005b, (outs), (ins), "resbank">;

// The multiple-register moves. movml.l pushes r0 to rm, movmu.l pushes rm
// to r14; r15 in the field means pr. The pops are in the opposite order.
let Uses = [R15], Defs = [R15] in {
let mayStore = 1 in {
def MOVMLL_PUSH : Fm<0x40f1, (outs), (ins GPR:$Rm), "movml.l\t$Rm,@-r15">;
def MOVMUL_PUSH : Fm<0x40f0, (outs), (ins GPR:$Rm), "movmu.l\t$Rm,@-r15">;
}
let mayLoad = 1 in {
def MOVMLL_POP : Fm<0x40f5, (outs), (ins GPR:$Rm), "movml.l\t@r15+,$Rm">;
def MOVMUL_POP : Fm<0x40f4, (outs), (ins GPR:$Rm), "movmu.l\t@r15+,$Rm">;
}
}
}

} // Predicates = [HasSH2A]

//===----------------------------------------------------------------------===//
// The 32-bit fmov of the SH-2A FPU
//===----------------------------------------------------------------------===//

// The single and the pair forms have the same encoding. FPSCR.SZ selects the
// form at run time, as for the 16-bit fmov. The pair forms are in the
// decoder namespace of the double forms. decodeFMov32 selects the form that
// GNU objdump shows: the pair form for an even register field, the single
// form for an odd one.
let Uses = [FPSCR], hasSideEffects = 0 in {
let Predicates = [HasSH2AFPU], SizeMode = SZSingle,
    DecoderMethod = "decodeFMov32" in {
let mayStore = 1 in
def FMOVS_STD12 : F32nmd12<0b0011, (outs),
                           (ins FPR32:$Rm, GPR:$Rn, disp12x4:$disp),
                           "fmov\t$Rm,@($disp,$Rn)">;
let mayLoad = 1 in
def FMOVS_LDD12 : F32nmd12<0b0111, (outs FPR32:$Rn),
                           (ins GPR:$Rm, disp12x4:$disp),
                           "fmov\t@($disp,$Rm),$Rn">;
}

let Predicates = [HasSH2AFPUDouble], SizeMode = SZPair,
    DecoderNamespace = "SuperHDouble" in {
let mayStore = 1 in
def FMOVD_STD12 : F32nmd12<0b0011, (outs),
                           (ins DRXD64:$Rm, GPR:$Rn, disp12x8:$disp),
                           "fmov\t$Rm,@($disp,$Rn)">;
let mayLoad = 1 in
def FMOVD_LDD12 : F32nmd12<0b0111, (outs DRXD64:$Rn),
                           (ins GPR:$Rm, disp12x8:$disp),
                           "fmov\t@($disp,$Rm),$Rn">;
}
}

// GNU objdump shows the 32-bit forms as fmov.s and fmov.d. The assembler
// takes fmov.s and fmov.d as fmov (see the mnemonic aliases), so these
// aliases are for the printer only.
def : InstAlias<"fmov.s\t$Rm,@($disp,$Rn)",
                (FMOVS_STD12 FPR32:$Rm, GPR:$Rn, disp12x4:$disp), 1>;
def : InstAlias<"fmov.s\t@($disp,$Rm),$Rn",
                (FMOVS_LDD12 FPR32:$Rn, GPR:$Rm, disp12x4:$disp), 1>;
def : InstAlias<"fmov.d\t$Rm,@($disp,$Rn)",
                (FMOVD_STD12 DRXD64:$Rm, GPR:$Rn, disp12x8:$disp), 1>;
def : InstAlias<"fmov.d\t@($disp,$Rm),$Rn",
                (FMOVD_LDD12 DRXD64:$Rn, GPR:$Rm, disp12x8:$disp), 1>;
