//===-- SuperHInstrFormats.td - SuperH instruction formats -*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// All SuperH instructions are 16 bits. A format class takes the 16-bit
// opcode with the operand fields set to zero, and puts the operand fields
// into the encoding. The field names agree with the operand names of the
// instructions: Rn (bits 11-8), Rm (bits 11-8 or 7-4), disp and imm.
//
//===----------------------------------------------------------------------===//

// The FPSCR mode that an instruction needs. The mode pass reads these
// fields (TSFlags) and puts mode changes in the code.
class FPPrecision<bits<2> V> { bits<2> Value = V; }
def FPNone : FPPrecision<0>;   // Does not use FPSCR.PR.
def FPSingle : FPPrecision<1>; // Needs FPSCR.PR = 0.
def FPDouble : FPPrecision<2>; // Needs FPSCR.PR = 1.

class FPSize<bits<2> V> { bits<2> Value = V; }
def SZNone : FPSize<0>;   // Does not use FPSCR.SZ.
def SZSingle : FPSize<1>; // Needs FPSCR.SZ = 0 (fmov of one register).
def SZPair : FPSize<2>;   // Needs FPSCR.SZ = 1 (fmov of a pair).

class SHInst<dag outs, dag ins, string asmstr, list<dag> pattern = []>
    : Instruction {
  let Namespace = "SH";
  let OutOperandList = outs;
  let InOperandList = ins;
  let AsmString = asmstr;
  let Pattern = pattern;
  let Size = 2;
  let DecoderNamespace = "SuperH";

  field bits<16> Inst;
  field bits<16> SoftFail = 0;

  // The instruction cannot be in a delay slot: it changes the PC or it
  // reads the PC.
  bit NoDelaySlot = 0;
  FPPrecision Precision = FPNone;
  FPSize SizeMode = SZNone;

  let TSFlags{0} = NoDelaySlot;
  let TSFlags{2-1} = Precision.Value;
  let TSFlags{4-3} = SizeMode.Value;
}

// No operand fields: "nop", "rts", "clrt".
class F0<bits<16> op, dag outs, dag ins, string asmstr,
         list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  let Inst = op;
}

// One register in bits 11-8: "dt rn", "jsr @rm".
class Fn<bits<16> op, dag outs, dag ins, string asmstr,
         list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<4> Rn;
  let Inst{15-12} = op{15-12};
  let Inst{11-8} = Rn;
  let Inst{7-0} = op{7-0};
}

class Fm<bits<16> op, dag outs, dag ins, string asmstr,
         list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<4> Rm;
  let Inst{15-12} = op{15-12};
  let Inst{11-8} = Rm;
  let Inst{7-0} = op{7-0};
}

// Two registers: rn in bits 11-8 and rm in bits 7-4: "add rm,rn".
class Fnm<bits<16> op, dag outs, dag ins, string asmstr,
          list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<4> Rn;
  bits<4> Rm;
  let Inst{15-12} = op{15-12};
  let Inst{11-8} = Rn;
  let Inst{7-4} = Rm;
  let Inst{3-0} = op{3-0};
}

// A register in bits 7-4 and a 4-bit displacement:
// "mov.b @(disp,rm),r0", "mov.w r0,@(disp,rn)".
class Fmd4<bits<16> op, dag outs, dag ins, string asmstr,
           list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<4> Rm;
  bits<4> disp;
  let Inst{15-8} = op{15-8};
  let Inst{7-4} = Rm;
  let Inst{3-0} = disp;
}

class Fnd4<bits<16> op, dag outs, dag ins, string asmstr,
           list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<4> Rn;
  bits<4> disp;
  let Inst{15-8} = op{15-8};
  let Inst{7-4} = Rn;
  let Inst{3-0} = disp;
}

// Two registers and a 4-bit displacement: "mov.l @(disp,rm),rn".
class Fnmd4<bits<16> op, dag outs, dag ins, string asmstr,
            list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<4> Rn;
  bits<4> Rm;
  bits<4> disp;
  let Inst{15-12} = op{15-12};
  let Inst{11-8} = Rn;
  let Inst{7-4} = Rm;
  let Inst{3-0} = disp;
}

// An 8-bit immediate: "and #imm,r0", "trapa #imm".
class Fi8<bits<16> op, dag outs, dag ins, string asmstr,
          list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<8> imm;
  let Inst{15-8} = op{15-8};
  let Inst{7-0} = imm;
}

// An 8-bit displacement: "bt label", "mov.l @(disp,gbr),r0".
class Fd8<bits<16> op, dag outs, dag ins, string asmstr,
          list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<8> disp;
  let Inst{15-8} = op{15-8};
  let Inst{7-0} = disp;
}

// A register and an 8-bit immediate: "mov #imm,rn", "add #imm,rn".
class Fni8<bits<16> op, dag outs, dag ins, string asmstr,
           list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<4> Rn;
  bits<8> imm;
  let Inst{15-12} = op{15-12};
  let Inst{11-8} = Rn;
  let Inst{7-0} = imm;
}

// A register and an 8-bit displacement: "mov.l label,rn".
class Fnd8<bits<16> op, dag outs, dag ins, string asmstr,
           list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<4> Rn;
  bits<8> disp;
  let Inst{15-12} = op{15-12};
  let Inst{11-8} = Rn;
  let Inst{7-0} = disp;
}

// A 12-bit displacement: "bra label", "bsr label".
class Fd12<bits<16> op, dag outs, dag ins, string asmstr,
           list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<12> disp;
  let Inst{15-12} = op{15-12};
  let Inst{11-0} = disp;
}

// A general register in bits 11-8 and a banked register in bits 6-4:
// "stc rm_bank,rn", "ldc rm,rn_bank".
class Fbank<bits<16> op, dag outs, dag ins, string asmstr,
            list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<4> Rn;
  bits<3> Rb;
  let Inst{15-12} = op{15-12};
  let Inst{11-8} = Rn;
  let Inst{7} = op{7};
  let Inst{6-4} = Rb;
  let Inst{3-0} = op{3-0};
}

// Double registers: drn in bits 11-9 and drm in bits 7-5. Bits 8 and 4 are
// zero.
class Fdd<bits<16> op, dag outs, dag ins, string asmstr,
          list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<4> Rn;
  bits<4> Rm;
  let Inst{15-12} = op{15-12};
  let Inst{11-9} = Rn{3-1};
  let Inst{8} = 0;
  let Inst{7-5} = Rm{3-1};
  let Inst{4} = 0;
  let Inst{3-0} = op{3-0};
}

// One double register in bits 11-9; bit 8 is zero.
class Fd<bits<16> op, dag outs, dag ins, string asmstr,
         list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<4> Rn;
  let Inst{15-12} = op{15-12};
  let Inst{11-9} = Rn{3-1};
  let Inst{8-0} = op{8-0};
}

// Vector registers: "fipr fvm,fvn" (fvn in bits 11-10, fvm in bits 9-8)
// and "ftrv xmtrx,fvn".
class Fvv<bits<16> op, dag outs, dag ins, string asmstr,
          list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<2> Rn;
  bits<2> Rm;
  let Inst{15-12} = op{15-12};
  let Inst{11-10} = Rn;
  let Inst{9-8} = Rm;
  let Inst{7-0} = op{7-0};
}

class Fv<bits<16> op, dag outs, dag ins, string asmstr,
         list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<2> Rn;
  let Inst{15-12} = op{15-12};
  let Inst{11-10} = Rn;
  let Inst{9-0} = op{9-0};
}

// A pseudo instruction. Passes after instruction selection expand it.
class SHPseudo<dag outs, dag ins, list<dag> pattern = []>
    : SHInst<outs, ins, "", pattern> {
  let isPseudo = 1;
  let isCodeGenOnly = 1;
  let Size = 0;
}
