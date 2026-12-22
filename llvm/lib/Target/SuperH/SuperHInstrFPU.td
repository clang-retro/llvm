//===-- SuperHInstrFPU.td - SuperH FPU instructions --------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives the FPU instructions of the SH-2E, SH-3E, SH-4, SH-4A and
// SH-2A. The SH-2A FPU has the double-precision instructions and the pair
// moves of the SH-4, but not fipr, ftrv, fsca, fsrra and frchg.
//
// FPSCR.PR selects single (0) or double (1) precision, and FPSCR.SZ selects
// moves of one register (0) or of a register pair (1). The double forms and
// the pair moves have the same encodings as the single forms. They are in
// their own decoder namespace, so the disassembler shows the single forms,
// as GNU objdump does.
//
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// Single precision and single moves
//===----------------------------------------------------------------------===//

let Predicates = [HasFPU], Uses = [FPSCR], hasSideEffects = 0 in {

let SizeMode = SZSingle in {
let isMoveReg = 1 in
def FMOV : Fnm<0xf00c, (outs FPR32:$Rn), (ins FPR32:$Rm), "fmov\t$Rm,$Rn">;

let mayLoad = 1 in {
def FMOVS_LD : Fnm<0xf008, (outs FPR32:$Rn), (ins GPR:$Rm),
                   "fmov\t@$Rm,$Rn">;
let Constraints = "$Rm = $Rm_wb" in
def FMOVS_LDP : Fnm<0xf009, (outs FPR32:$Rn, GPR:$Rm_wb), (ins GPR:$Rm),
                    "fmov\t@$Rm+,$Rn">;
def FMOVS_LDX : Fnm<0xf006, (outs FPR32:$Rn), (ins R0C:$R0, GPR:$Rm),
                    "fmov\t@($R0,$Rm),$Rn"> {
  bits<0> R0;
}
}
let mayStore = 1 in {
def FMOVS_ST : Fnm<0xf00a, (outs), (ins FPR32:$Rm, GPR:$Rn),
                   "fmov\t$Rm,@$Rn">;
let Constraints = "$Rn = $Rn_wb" in
def FMOVS_STM : Fnm<0xf00b, (outs GPR:$Rn_wb), (ins FPR32:$Rm, GPR:$Rn),
                    "fmov\t$Rm,@-$Rn">;
def FMOVS_STX : Fnm<0xf007, (outs), (ins FPR32:$Rm, R0C:$R0, GPR:$Rn),
                    "fmov\t$Rm,@($R0,$Rn)"> {
  bits<0> R0;
}
}
} // SizeMode = SZSingle

// flds and fsts move a register to or from FPUL. They do not use the mode.
def FLDS : Fm<0xf01d, (outs FPULC:$fpul), (ins FPR32:$Rm), "flds\t$Rm,$fpul"> {
  bits<0> fpul;
}
def FSTS : Fn<0xf00d, (outs FPR32:$Rn), (ins FPULC:$fpul), "fsts\t$fpul,$Rn"> {
  bits<0> fpul;
}

let Precision = FPSingle in {
let isReMaterializable = 1, isAsCheapAsAMove = 1 in {
def FLDI0 : Fn<0xf08d, (outs FPR32:$Rn), (ins), "fldi0\t$Rn">;
def FLDI1 : Fn<0xf09d, (outs FPR32:$Rn), (ins), "fldi1\t$Rn">;
}

let Constraints = "$Rn = $src" in {
def FABS : Fn<0xf05d, (outs FPR32:$Rn), (ins FPR32:$src), "fabs\t$Rn">;
def FNEG : Fn<0xf04d, (outs FPR32:$Rn), (ins FPR32:$src), "fneg\t$Rn">;
let Predicates = [HasFSQRT] in
def FSQRT : Fn<0xf06d, (outs FPR32:$Rn), (ins FPR32:$src), "fsqrt\t$Rn">;

let isCommutable = 1 in {
def FADD : Fnm<0xf000, (outs FPR32:$Rn), (ins FPR32:$src, FPR32:$Rm),
               "fadd\t$Rm,$Rn">;
def FMUL : Fnm<0xf002, (outs FPR32:$Rn), (ins FPR32:$src, FPR32:$Rm),
               "fmul\t$Rm,$Rn">;
}
def FSUB : Fnm<0xf001, (outs FPR32:$Rn), (ins FPR32:$src, FPR32:$Rm),
               "fsub\t$Rm,$Rn">;
def FDIV : Fnm<0xf003, (outs FPR32:$Rn), (ins FPR32:$src, FPR32:$Rm),
               "fdiv\t$Rm,$Rn">;
// fmac fr0,frm,frn: frn = fr0 * frm + frn.
def FMAC : Fnm<0xf00e, (outs FPR32:$Rn), (ins FR0C:$FR0, FPR32:$Rm, FPR32:$src),
               "fmac\t$FR0,$Rm,$Rn"> {
  bits<0> FR0;
}
}

let Defs = [T] in {
let isCommutable = 1 in
def FCMPEQ : Fnm<0xf004, (outs), (ins FPR32:$Rn, FPR32:$Rm),
                 "fcmp/eq\t$Rm,$Rn">;
def FCMPGT : Fnm<0xf005, (outs), (ins FPR32:$Rn, FPR32:$Rm),
                 "fcmp/gt\t$Rm,$Rn">;
}

def FLOAT : Fn<0xf02d, (outs FPR32:$Rn), (ins FPULC:$fpul),
               "float\t$fpul,$Rn"> {
  bits<0> fpul;
}
def FTRC : Fm<0xf03d, (outs FPULC:$fpul), (ins FPR32:$Rm), "ftrc\t$Rm,$fpul"> {
  bits<0> fpul;
}
} // Precision = FPSingle

} // Predicates = [HasFPU]

//===----------------------------------------------------------------------===//
// SH-4: double precision, pair moves and vector instructions
//===----------------------------------------------------------------------===//

let Predicates = [HasFPUDouble], Uses = [FPSCR], hasSideEffects = 0 in {

let Precision = FPDouble, DecoderNamespace = "SuperHDouble" in {
let Constraints = "$Rn = $src" in {
def FABS_D : Fd<0xf05d, (outs DR64:$Rn), (ins DR64:$src), "fabs\t$Rn">;
def FNEG_D : Fd<0xf04d, (outs DR64:$Rn), (ins DR64:$src), "fneg\t$Rn">;
def FSQRT_D : Fd<0xf06d, (outs DR64:$Rn), (ins DR64:$src), "fsqrt\t$Rn">;

let isCommutable = 1 in {
def FADD_D : Fdd<0xf000, (outs DR64:$Rn), (ins DR64:$src, DR64:$Rm),
                 "fadd\t$Rm,$Rn">;
def FMUL_D : Fdd<0xf002, (outs DR64:$Rn), (ins DR64:$src, DR64:$Rm),
                 "fmul\t$Rm,$Rn">;
}
def FSUB_D : Fdd<0xf001, (outs DR64:$Rn), (ins DR64:$src, DR64:$Rm),
                 "fsub\t$Rm,$Rn">;
def FDIV_D : Fdd<0xf003, (outs DR64:$Rn), (ins DR64:$src, DR64:$Rm),
                 "fdiv\t$Rm,$Rn">;
}

let Defs = [T] in {
let isCommutable = 1 in
def FCMPEQ_D : Fdd<0xf004, (outs), (ins DR64:$Rn, DR64:$Rm),
                   "fcmp/eq\t$Rm,$Rn">;
def FCMPGT_D : Fdd<0xf005, (outs), (ins DR64:$Rn, DR64:$Rm),
                   "fcmp/gt\t$Rm,$Rn">;
}

def FLOAT_D : Fd<0xf02d, (outs DR64:$Rn), (ins FPULC:$fpul),
                 "float\t$fpul,$Rn"> {
  bits<0> fpul;
}
def FTRC_D : Fd<0xf03d, (outs FPULC:$fpul), (ins DR64:$Rn),
                "ftrc\t$Rn,$fpul"> {
  bits<0> fpul;
}
} // Precision = FPDouble, DecoderNamespace

// fcnvsd and fcnvds have encodings of their own; they need PR = 1.
let Precision = FPDouble in {
def FCNVSD : Fd<0xf0ad, (outs DR64:$Rn), (ins FPULC:$fpul),
                "fcnvsd\t$fpul,$Rn"> {
  bits<0> fpul;
}
def FCNVDS : Fd<0xf0bd, (outs FPULC:$fpul), (ins DR64:$Rn),
                "fcnvds\t$Rn,$fpul"> {
  bits<0> fpul;
}
}

// The pair moves. A register field holds drN (bit 0 clear) or xdN (bit 0
// set).
let SizeMode = SZPair, DecoderNamespace = "SuperHDouble" in {
let isMoveReg = 1 in
def FMOV_D : Fnm<0xf00c, (outs DRXD64:$Rn), (ins DRXD64:$Rm),
                 "fmov\t$Rm,$Rn">;
let mayLoad = 1 in {
def FMOVD_LD : Fnm<0xf008, (outs DRXD64:$Rn), (ins GPR:$Rm),
                   "fmov\t@$Rm,$Rn">;
let Constraints = "$Rm = $Rm_wb" in
def FMOVD_LDP : Fnm<0xf009, (outs DRXD64:$Rn, GPR:$Rm_wb), (ins GPR:$Rm),
                    "fmov\t@$Rm+,$Rn">;
def FMOVD_LDX : Fnm<0xf006, (outs DRXD64:$Rn), (ins R0C:$R0, GPR:$Rm),
                    "fmov\t@($R0,$Rm),$Rn"> {
  bits<0> R0;
}
}
let mayStore = 1 in {
def FMOVD_ST : Fnm<0xf00a, (outs), (ins DRXD64:$Rm, GPR:$Rn),
                   "fmov\t$Rm,@$Rn">;
let Constraints = "$Rn = $Rn_wb" in
def FMOVD_STM : Fnm<0xf00b, (outs GPR:$Rn_wb), (ins DRXD64:$Rm, GPR:$Rn),
                    "fmov\t$Rm,@-$Rn">;
def FMOVD_STX : Fnm<0xf007, (outs), (ins DRXD64:$Rm, R0C:$R0, GPR:$Rn),
                    "fmov\t$Rm,@($R0,$Rn)"> {
  bits<0> R0;
}
}
} // SizeMode = SZPair

// Vector instructions. They need PR = 0. The SH-2A FPU does not have them.
let Precision = FPSingle, Predicates = [HasSH4FPU] in {
// fipr fvm,fvn: fr[n+3] = dot product of fvm and fvn.
def FIPR : Fvv<0xf0ed, (outs FV128:$Rn), (ins FV128:$src, FV128:$Rm),
               "fipr\t$Rm,$Rn"> {
  let Constraints = "$Rn = $src";
}
// ftrv xmtrx,fvn: fvn = xmtrx * fvn.
let Uses = [FPSCR, XMTRX] in
def FTRV : Fv<0xf1fd, (outs FV128:$Rn), (ins FV128:$src),
              "ftrv\txmtrx,$Rn"> {
  let Constraints = "$Rn = $src";
}
// fsca fpul,drn: frn = sin, frn+1 = cos of the angle in FPUL.
def FSCA : Fd<0xf0fd, (outs DR64:$Rn), (ins FPULC:$fpul),
              "fsca\t$fpul,$Rn"> {
  bits<0> fpul;
}
// fsrra frn: frn = 1 / sqrt(frn).
def FSRRA : Fn<0xf07d, (outs FPR32:$Rn), (ins FPR32:$src), "fsrra\t$Rn"> {
  let Constraints = "$Rn = $src";
}
}

// The mode changes. frchg swaps the register banks.
let Defs = [FPSCR] in {
def FSCHG : F0<0xf3fd, (outs), (ins), "fschg">;
let Predicates = [HasSH4FPU] in
def FRCHG : F0<0xfbfd, (outs), (ins), "frchg">;
let Predicates = [HasFPCHG] in
def FPCHG : F0<0xf7fd, (outs), (ins), "fpchg">;
}

} // Predicates = [HasFPUDouble]
