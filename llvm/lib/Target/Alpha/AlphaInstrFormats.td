//===-- AlphaInstrFormats.td - Alpha instruction formats ---*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// All Alpha instructions are 32 bits. Bits 31-26 hold the major opcode. The
// formats are from the Alpha Architecture Reference Manual, section 3.3.
//
//===----------------------------------------------------------------------===//

/// The base of all Alpha instructions.
class AlphaInst<bits<6> opcode, dag outs, dag ins, string asmstr,
                list<dag> pattern = []> : Instruction {
  field bits<32> Inst;
  field bits<32> SoftFail = 0;

  let Namespace = "Alpha";
  let Size = 4;
  let OutOperandList = outs;
  let InOperandList = ins;
  let AsmString = asmstr;
  let Pattern = pattern;
  let DecoderNamespace = "Alpha";

  let Inst{31-26} = opcode;
}

/// Memory format: Ra, disp(Rb).
class MForm<bits<6> opcode, dag outs, dag ins, string asmstr>
    : AlphaInst<opcode, outs, ins, asmstr> {
  bits<5> ra;
  bits<5> rb;
  bits<16> disp;

  let Inst{25-21} = ra;
  let Inst{20-16} = rb;
  let Inst{15-0} = disp;
}

/// Memory format with a function code in the displacement field (opcode
/// 0x18): TRAPB, MB, RPCC and the other miscellaneous instructions.
class MfcForm<bits<16> func, dag outs, dag ins, string asmstr>
    : AlphaInst<0x18, outs, ins, asmstr> {
  bits<5> ra;
  bits<5> rb;

  let Inst{25-21} = ra;
  let Inst{20-16} = rb;
  let Inst{15-0} = func;
}

/// Memory format branch (opcode 0x1A): JMP, JSR, RET and JSR_COROUTINE.
class JForm<bits<2> func, dag outs, dag ins, string asmstr>
    : AlphaInst<0x1A, outs, ins, asmstr> {
  bits<5> ra;
  bits<5> rb;
  bits<14> hint;

  let Inst{25-21} = ra;
  let Inst{20-16} = rb;
  let Inst{15-14} = func;
  let Inst{13-0} = hint;
}

/// Branch format: Ra, 21-bit word displacement.
class BForm<bits<6> opcode, dag outs, dag ins, string asmstr>
    : AlphaInst<opcode, outs, ins, asmstr> {
  bits<5> ra;
  bits<21> disp;

  let Inst{25-21} = ra;
  let Inst{20-0} = disp;
}

/// Integer operate format with a register: Ra, Rb, Rc.
class OForm<bits<6> opcode, bits<7> func, dag outs, dag ins, string asmstr>
    : AlphaInst<opcode, outs, ins, asmstr> {
  bits<5> ra;
  bits<5> rb;
  bits<5> rc;

  let Inst{25-21} = ra;
  let Inst{20-16} = rb;
  let Inst{15-13} = 0;
  let Inst{12} = 0;
  let Inst{11-5} = func;
  let Inst{4-0} = rc;
}

/// Integer operate format with an 8-bit literal: Ra, #lit, Rc.
class OFormL<bits<6> opcode, bits<7> func, dag outs, dag ins, string asmstr>
    : AlphaInst<opcode, outs, ins, asmstr> {
  bits<5> ra;
  bits<8> lit;
  bits<5> rc;

  let Inst{25-21} = ra;
  let Inst{20-13} = lit;
  let Inst{12} = 1;
  let Inst{11-5} = func;
  let Inst{4-0} = rc;
}

/// Floating-point operate format: Fa, Fb, Fc.
class FPForm<bits<6> opcode, bits<11> func, dag outs, dag ins, string asmstr>
    : AlphaInst<opcode, outs, ins, asmstr> {
  bits<5> fa;
  bits<5> fb;
  bits<5> fc;

  let Inst{25-21} = fa;
  let Inst{20-16} = fb;
  let Inst{15-5} = func;
  let Inst{4-0} = fc;
}

/// A move between the integer and the floating-point registers (FIX
/// extension): Ra, Rc. Rb must be register 31.
class RegMove<bits<6> opcode, bits<11> func, dag outs, dag ins, string asmstr>
    : AlphaInst<opcode, outs, ins, asmstr> {
  bits<5> ra;
  bits<5> rc;

  let Inst{25-21} = ra;
  let Inst{20-16} = 31;
  let Inst{15-5} = func;
  let Inst{4-0} = rc;
  let hasSideEffects = 0;
}

/// PALcode format: a 26-bit function number.
class PALForm<dag outs, dag ins, string asmstr>
    : AlphaInst<0x00, outs, ins, asmstr> {
  bits<26> func;

  let Inst{25-0} = func;
}

/// A pseudo-instruction that the assembler cannot see.
class Pseudo<dag outs, dag ins, string asmstr, list<dag> pattern>
    : AlphaInst<0, outs, ins, asmstr, pattern> {
  let isPseudo = 1;
  let isCodeGenOnly = 1;
}
