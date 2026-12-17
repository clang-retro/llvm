//===- IA64InstrFormats.td - IA64 Instruction Formats -----*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  These classes are the base classes for every instruction defined in
//  IA64InstrInfo.td. The backend is assembly-only (there is no MCCodeEmitter),
//  so the instruction-encoding fields (the 'Inst' bits) are not consumed by
//  anything; only the operand lists, asm strings, and instruction flags matter.
//
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// Instruction format superclass
//===----------------------------------------------------------------------===//

class InstIA64<bits<4> op, dag OOL, dag IOL, string asmstr> : Instruction {
  field bits<41> Inst;
  let Namespace = "IA64";
  let OutOperandList = OOL;
  let InOperandList = IOL;
  let AsmString = asmstr;

  let Inst{40-37} = op;

  // The type of a parallel compare: 0 if the instruction is not one, 1 for
  // an and-type compare and 2 for an or-type compare. Two parallel compares
  // of the same type can write the same predicate in one instruction group.
  bits<2> ParCmp = 0;
  let TSFlags{1-0} = ParCmp;
}

class AForm<bits<4> opcode, bits<6> qpReg, dag OOL, dag IOL, string asmstr> :
  InstIA64<opcode, OOL, IOL, asmstr> {

  let Inst{5-0} = qpReg;
  // An AForm instruction has no pattern, so TableGen cannot infer its
  // properties. It has no side effects; a load or a store sets mayLoad or
  // mayStore, and the few instructions with side effects set them again.
  let hasSideEffects = 0;
}

class AForm_DAG<bits<4> opcode, bits<6> qpReg, dag OOL, dag IOL, string asmstr,
      list<dag> pattern> :
  InstIA64<opcode, OOL, IOL, asmstr> {

  let Pattern = pattern;
  let Inst{5-0} = qpReg;
  // No side effects, as for AForm. TableGen checks this against the pattern.
  let hasSideEffects = 0;
}

class RawForm<bits<4> opcode, bits<26> rest, dag OOL, dag IOL, string asmstr> :
  InstIA64<opcode, OOL, IOL, asmstr> {
    let Inst{25-0} = rest;
}

// Pseudo instructions.
class PseudoInstIA64<dag OOL, dag IOL, string nm> : InstIA64<0, OOL, IOL, nm>  {
}

class PseudoInstIA64_DAG<dag OOL, dag IOL, string nm, list<dag> pattern>
  : InstIA64<0, OOL, IOL, nm> {
  let Pattern = pattern;
}
