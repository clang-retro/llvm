//===-- SuperHInstrFormats.td - SuperH instruction formats -*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The SuperH instructions are 16 bits. The SH-2A also has 32-bit
// instructions. A format class takes the opcode with the operand fields set
// to zero, and puts the operand fields into the encoding. The field names agree with the operand names of the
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

// The parts that all instructions have. The subclasses give the size and
// the encoding field.
class SHInstBase<dag outs, dag ins, string asmstr, list<dag> pattern>
    : Instruction {
  let Namespace = "SH";
  let OutOperandList = outs;
  let InOperandList = ins;
  let AsmString = asmstr;
  let Pattern = pattern;
  let DecoderNamespace = "SuperH";
  let AsmVariantName = "gnu";

  // The instruction cannot be in a delay slot: it changes the PC or it
  // reads the PC.
  bit NoDelaySlot = 0;
  FPPrecision Precision = FPNone;
  FPSize SizeMode = SZNone;
  // An SH-5 SHmedia instruction: one 32-bit word in the byte order of the
  // data.
  bit SHmedia = 0;
  // The SHmedia field at bits 15-10 is a copy of the field at bits 25-20
  // ("fabs.s frg,frf"). The encoder writes the copy; the decoder ignores it.
  bit ReusePrev = 0;

  let TSFlags{0} = NoDelaySlot;
  let TSFlags{2-1} = Precision.Value;
  let TSFlags{4-3} = SizeMode.Value;
  let TSFlags{5} = SHmedia;
  let TSFlags{6} = ReusePrev;
}

// A 16-bit instruction.
class SHInst<dag outs, dag ins, string asmstr, list<dag> pattern = []>
    : SHInstBase<outs, ins, asmstr, pattern> {
  let Size = 2;
  field bits<16> Inst;
  field bits<16> SoftFail = 0;
}

// A 32-bit instruction of the SH-2A. Bits 31-16 are the first 16-bit word
// in memory. A 32-bit instruction cannot be in a delay slot.
class SHInst32<dag outs, dag ins, string asmstr, list<dag> pattern = []>
    : SHInstBase<outs, ins, asmstr, pattern> {
  let Size = 4;
  let NoDelaySlot = 1;
  field bits<32> Inst;
  field bits<32> SoftFail = 0;
}

// An SH-5 SHmedia instruction. The operand fields are at bits 25-20,
// 19-10 (or 15-10) and 9-4. Bits 31-26 and 19-16 are the opcode.
class SMInst<dag outs, dag ins, string asmstr, list<dag> pattern = []>
    : SHInstBase<outs, ins, asmstr, pattern> {
  let Size = 4;
  let SHmedia = 1;
  let DecoderNamespace = "SHmedia";
  let AsmVariantName = "shmedia";
  let Predicates = [InSHmedia];
  field bits<32> Inst;
  field bits<32> SoftFail = 0;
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

// A register in bits 7-4 and a 3-bit bit number: "bset #imm,rn".
class Fbit<bits<16> op, dag outs, dag ins, string asmstr,
           list<dag> pattern = []>
    : SHInst<outs, ins, asmstr, pattern> {
  bits<4> Rn;
  bits<3> imm;
  let Inst{15-8} = op{15-8};
  let Inst{7-4} = Rn;
  let Inst{3} = op{3};
  let Inst{2-0} = imm;
}

//===----------------------------------------------------------------------===//
// The 32-bit formats of the SH-2A
//===----------------------------------------------------------------------===//

// Two registers and a 12-bit displacement:
//   0011 nnnn mmmm 0001 oooo dddd dddd dddd
// "mov.l rm,@(disp,rn)", "mov.l @(disp,rm),rn". The operation is in bits
// 15-12.
class F32nmd12<bits<4> op, dag outs, dag ins, string asmstr,
               list<dag> pattern = []>
    : SHInst32<outs, ins, asmstr, pattern> {
  bits<4> Rn;
  bits<4> Rm;
  bits<12> disp;
  let Inst{31-28} = 0b0011;
  let Inst{27-24} = Rn;
  let Inst{23-20} = Rm;
  let Inst{19-16} = 0b0001;
  let Inst{15-12} = op;
  let Inst{11-0} = disp;
}

// A bit operation on a byte in memory:
//   0011 nnnn 0iii 1001 oooo dddd dddd dddd
// "bset.b #imm,@(disp,rn)".
class F32bit<bits<4> op, dag outs, dag ins, string asmstr,
             list<dag> pattern = []>
    : SHInst32<outs, ins, asmstr, pattern> {
  bits<4> Rn;
  bits<3> imm;
  bits<12> disp;
  let Inst{31-28} = 0b0011;
  let Inst{27-24} = Rn;
  let Inst{23} = 0;
  let Inst{22-20} = imm;
  let Inst{19-16} = 0b1001;
  let Inst{15-12} = op;
  let Inst{11-0} = disp;
}

// A 20-bit immediate:
//   0000 nnnn iiii 000s iiii iiii iiii iiii
// Bits 23-20 are bits 19-16 of the immediate. "movi20 #imm,rn" (s = 0) and
// "movi20s #imm,rn" (s = 1).
class F32i20<bit s, dag outs, dag ins, string asmstr,
             list<dag> pattern = []>
    : SHInst32<outs, ins, asmstr, pattern> {
  bits<4> Rn;
  bits<20> imm;
  let Inst{31-28} = 0b0000;
  let Inst{27-24} = Rn;
  let Inst{23-20} = imm{19-16};
  let Inst{19-17} = 0b000;
  let Inst{16} = s;
  let Inst{15-0} = imm{15-0};
}

// A pseudo instruction. Passes after instruction selection expand it.
class SHPseudo<dag outs, dag ins, list<dag> pattern = []>
    : SHInst<outs, ins, "", pattern> {
  let isPseudo = 1;
  let isCodeGenOnly = 1;
  let Size = 0;
}
