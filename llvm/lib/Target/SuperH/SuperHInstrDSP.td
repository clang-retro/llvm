//===-- SuperHInstrDSP.td - SH-DSP instructions ------------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The SH-DSP instructions (sh-dsp, sh3-dsp, sh4al-dsp). The DSP uses the
// opcodes of the FPU: lds rm,dsr has the encoding of lds rm,fpscr, and the
// moves and the parallel instructions use the opcodes 0xf000-0xfbff. Thus
// these instructions are in the decoder namespace SuperHDSP, which the
// disassembler reads first when the CPU has the DSP.
//
// The double data transfer (DSP_DDT, 16 bits) and the parallel instruction
// (DSP_PPI, 32 bits) hold more than one operation. The assembler reads
// them, and the printer writes them, with the code in
// MCTargetDesc/SuperHDSPCodec.cpp. The assembly strings ("dsp.ddt bits",
// "dsp.ppi bits") are the form that the parser gives to the matcher.
//
//===----------------------------------------------------------------------===//

// The single data transfer: movs.w and movs.l between a DSP register and
// memory. The address register is r4, r5, r2 or r3 (bits 9-8: 0 to 3). Bits 3-2 give the
// address mode (@-rn, @rn, @rn+, @rn+r8), bit 1 the size and bit 0 the
// direction.
class FMovs<bits<4> Op, dag Outs, dag Ins, string AsmStr>
    : SHInst<Outs, Ins, AsmStr> {
  bits<2> Rn;
  bits<4> Ds;
  let Inst{15-10} = 0b111101;
  let Inst{9-8} = Rn;
  let Inst{7-4} = Ds;
  let Inst{3-0} = Op;
}

def movsaddr : RegisterOperand<MOVSAddr> {
  let EncoderMethod = "getMovsAddrOpValue";
  let DecoderMethod = "decodeMovsAddr";
}

/// The eight forms of one size. Sz is "w" or "l"; SzBit is bit 1.
multiclass SHMovs<string Sz, bit SzBit> {
  defvar N = "movs." # Sz # "\t";
  let mayLoad = 1 in {
  def _LDM : FMovs<{0b00, SzBit, 0b0}, (outs DSPR:$Ds), (ins movsaddr:$Rn),
                   N # "@-$Rn,$Ds">;
  def _LD : FMovs<{0b01, SzBit, 0b0}, (outs DSPR:$Ds), (ins movsaddr:$Rn),
                  N # "@$Rn,$Ds">;
  def _LDP : FMovs<{0b10, SzBit, 0b0}, (outs DSPR:$Ds), (ins movsaddr:$Rn),
                   N # "@$Rn+,$Ds">;
  def _LDX : FMovs<{0b11, SzBit, 0b0}, (outs DSPR:$Ds), (ins movsaddr:$Rn),
                   N # "@$Rn+r8,$Ds">;
  }
  let mayStore = 1 in {
  def _STM : FMovs<{0b00, SzBit, 0b1}, (outs), (ins DSPR:$Ds, movsaddr:$Rn),
                   N # "$Ds,@-$Rn">;
  def _ST : FMovs<{0b01, SzBit, 0b1}, (outs), (ins DSPR:$Ds, movsaddr:$Rn),
                  N # "$Ds,@$Rn">;
  def _STP : FMovs<{0b10, SzBit, 0b1}, (outs), (ins DSPR:$Ds, movsaddr:$Rn),
                   N # "$Ds,@$Rn+">;
  def _STX : FMovs<{0b11, SzBit, 0b1}, (outs), (ins DSPR:$Ds, movsaddr:$Rn),
                   N # "$Ds,@$Rn+r8">;
  }
}

// The double data transfer and the parallel instruction. The operand is
// the 10 bits of the moves (and the 16 bits of the DSP operation).
def dspddt : Operand<i32>;
def dspppi : Operand<i32>;

let DecoderNamespace = "SuperHDSP" in {

// The DSP registers: lds and sts for dsr, a0, x0, x1, y0 and y1, ldc and
// stc for mod, rs and re.
let Predicates = [HasDSP] in {
defm DSR : SHCtrlMoves<"lds", "sts", DSR, "dsr", 0x406a, 0x4066, 0x006a,
                       0x4062>;
defm DSPA0 : SHCtrlMoves<"lds", "sts", DSP_A0, "a0", 0x407a, 0x4076, 0x007a,
                         0x4072>;
defm DSPX0 : SHCtrlMoves<"lds", "sts", DSP_X0, "x0", 0x408a, 0x4086, 0x008a,
                         0x4082>;
defm DSPX1 : SHCtrlMoves<"lds", "sts", DSP_X1, "x1", 0x409a, 0x4096, 0x009a,
                         0x4092>;
defm DSPY0 : SHCtrlMoves<"lds", "sts", DSP_Y0, "y0", 0x40aa, 0x40a6, 0x00aa,
                         0x40a2>;
defm DSPY1 : SHCtrlMoves<"lds", "sts", DSP_Y1, "y1", 0x40ba, 0x40b6, 0x00ba,
                         0x40b2>;
defm MOD : SHCtrlMoves<"ldc", "stc", MOD, "mod", 0x405e, 0x4057, 0x0052,
                       0x4053>;
defm RS : SHCtrlMoves<"ldc", "stc", RS, "rs", 0x406e, 0x4067, 0x0062,
                      0x4063>;
defm RE : SHCtrlMoves<"ldc", "stc", RE, "re", 0x407e, 0x4077, 0x0072,
                      0x4073>;
}

// The repeat control: setrc sets the repeat count, ldrs and ldre set the
// start and the end address of the repeat loop. The SH4AL-DSP adds ldrc,
// and the modulo controls setdmx, setdmy and clrdmxy.
let hasSideEffects = 1 in {
let Predicates = [HasDSP] in {
def SETRC_R : Fm<0x4014, (outs), (ins GPR:$Rm), "setrc\t$Rm">;
def SETRC_I : Fi8<0x8200, (outs), (ins uimm8:$imm), "setrc\t#$imm">;
let NoDelaySlot = 1 in {
def LDRS : Fd8<0x8c00, (outs), (ins pcrel8x2:$disp), "ldrs\t$disp">;
def LDRE : Fd8<0x8e00, (outs), (ins pcrel8x2:$disp), "ldre\t$disp">;
}
}
let Predicates = [HasSH4ALDSP] in {
def LDRC_R : Fm<0x4034, (outs), (ins GPR:$Rm), "ldrc\t$Rm">;
def LDRC_I : Fi8<0x8a00, (outs), (ins uimm8:$imm), "ldrc\t#$imm">;
def CLRDMXY : F0<0x0088, (outs), (ins), "clrdmxy">;
def SETDMX : F0<0x0098, (outs), (ins), "setdmx">;
def SETDMY : F0<0x00c8, (outs), (ins), "setdmy">;
}
}

let Predicates = [HasDSP], hasSideEffects = 1 in {
defm MOVSW : SHMovs<"w", 0>;
defm MOVSL : SHMovs<"l", 1>;
}

let Predicates = [HasDSP], hasSideEffects = 1, mayLoad = 1, mayStore = 1 in {
def DSP_DDT : SHInst<(outs), (ins dspddt:$ddt), "dsp.ddt\t$ddt"> {
  bits<10> ddt;
  let Inst{15-10} = 0b111100;
  let Inst{9-0} = ddt;
  let DecoderMethod = "decodeDSPDDT";
}
def DSP_PPI : SHInst32<(outs), (ins dspppi:$ppi), "dsp.ppi\t$ppi"> {
  bits<26> ppi;
  let Inst{31-26} = 0b111110;
  let Inst{25-0} = ppi;
  let DecoderMethod = "decodeDSPPPI";
}
}

} // DecoderNamespace = "SuperHDSP"
