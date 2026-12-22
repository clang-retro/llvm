//===-- SuperHInstrSHmedia.td - SH-5 SHmedia instructions --*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The SH-5 SHmedia instructions. Each instruction is one 32-bit word. The
// operand fields are at bits 25-20, 15-10 (or 19-10, or 25-10) and 9-4.
// The names and the syntax agree with GNU as (binutils 2.30, the last
// release with the SH-5). The instructions are for the assembler, the
// disassembler and code generation (SuperHPatternsSHmedia.td has the
// selection patterns). Each instruction gives its memory and side effects.
//
// A name with "/l" or "/u" gives the branch prediction bit (likely or
// unlikely). The name without the suffix is the same as "/l".
//
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// Operands
//===----------------------------------------------------------------------===//

// An immediate of Bits bits. The field holds the value divided by Scale.
class SMImmAsmOperand<int Bits, int Scale, bit Signed>
    : SHAsmOperand<"SMImm" # !if(Signed, "S", "U") # Bits # "x" # Scale,
                   "isSMImm<" # Bits # ", " # Scale # ", " # Signed # ">">;

class SMImm<int Bits, int Scale, bit Signed> : Operand<i64> {
  let ParserMatchClass = SMImmAsmOperand<Bits, Scale, Signed>;
  let EncoderMethod = "getSMImmOpValue<" # Bits # ", " # Scale # ">";
  let DecoderMethod = "decodeSMImm<" # Bits # ", " # Scale # ", " #
                      Signed # ">";
  let OperandType = "OPERAND_IMMEDIATE";
}

def smuimm5 : SMImm<5, 1, 0>;
def smuimm6 : SMImm<6, 1, 0>;
def smsimm6 : SMImm<6, 1, 1>;
def smsimm6x32 : SMImm<6, 32, 1>;
def smsimm10 : SMImm<10, 1, 1>;
def smsimm10x2 : SMImm<10, 2, 1>;
def smsimm10x4 : SMImm<10, 4, 1>;
def smsimm10x8 : SMImm<10, 8, 1>;

// The immediate of movi: a constant from -32768 to 32767, or an
// expression. GNU as makes movi and shori (SM_MOVI32) for a larger
// constant. For a symbol, the assembler first makes one movi and changes it
// to movi and shori if the value is not a constant that fits (see
// SuperHAsmBackend::fixupNeedsRelaxationAdvanced).
def SMMovi32AsmOperand : SHAsmOperand<"SMMovi32", "isSMMovi32">;
def SMMovi16AsmOperand : SHAsmOperand<"SMMovi16", "isSMMovi16"> {
  let SuperClasses = [SMMovi32AsmOperand];
}
def smmovi16 : Operand<i64> {
  let ParserMatchClass = SMMovi16AsmOperand;
  let EncoderMethod = "getSMImm16OpValue<true>";
  let DecoderMethod = "decodeSMImm<16, 1, 1>";
  let OperandType = "OPERAND_IMMEDIATE";
}
def smmovi32 : Operand<i64> {
  let ParserMatchClass = SMMovi32AsmOperand;
  let OperandType = "OPERAND_IMMEDIATE";
}

// The immediate of shori: a constant from 0 to 65535, or an expression.
def SMShori16AsmOperand : SHAsmOperand<"SMShori16", "isSMShori16">;
def smshori16 : Operand<i64> {
  let ParserMatchClass = SMShori16AsmOperand;
  let EncoderMethod = "getSMImm16OpValue<false>";
  let DecoderMethod = "decodeSMImm<16, 1, 0>";
  let OperandType = "OPERAND_IMMEDIATE";
}

// A PC-relative target of pta, ptb and pt: a label or ".+N". The field is
// the offset from the instruction divided by 4.
def SMPCRelAsmOperand : SHAsmOperand<"SMPCRel", "isSMPCRel">;
def smpcrel16 : Operand<i64> {
  let ParserMatchClass = SMPCRelAsmOperand;
  let EncoderMethod = "getSMPCRelOpValue";
  let DecoderMethod = "decodeSMPCRel";
  let PrintMethod = "printPCRel";
  let OperandType = "OPERAND_PCREL";
}

// A control register of getcon and putcon: a name (sr, ssr, ...) or crN.
def SMCRegAsmOperand : AsmOperandClass {
  let Name = "SMCReg";
  let ParserMethod = "parseSMCReg";
  let RenderMethod = "addExprOperands";
  let PredicateMethod = "isSMCReg";
}
def smcreg : Operand<i64> {
  let ParserMatchClass = SMCRegAsmOperand;
  let PrintMethod = "printSMCReg";
  let EncoderMethod = "getSMImmOpValue<6, 1>";
  let DecoderMethod = "decodeSMImm<6, 1, 0>";
}

// A vector register fvN. The field is N; the register encoding is N / 4.
def smfv : RegisterOperand<SMFVR> {
  let EncoderMethod = "getSMFVOpValue";
  let DecoderMethod = "decodeSMFV";
}

// A pair of single-precision registers fpN. It is the same register as drN,
// with the name fpN.
def SMFPAsmOperand : AsmOperandClass {
  let Name = "SMFP";
  let ParserMethod = "parseSMFP";
  let RenderMethod = "addRegOperands";
  let PredicateMethod = "isSMFP";
}
def smfp : RegisterOperand<SMDPR> {
  let ParserMatchClass = SMFPAsmOperand;
  let PrintMethod = "printSMFP";
}

//===----------------------------------------------------------------------===//
// Instructions
//===----------------------------------------------------------------------===//

def SM_ADD : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "add\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000000;
  let Inst{19-16} = 0b1001;
  let Inst{3-0} = 0b0000;
}
def SM_ADD_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "add.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000000;
  let Inst{19-16} = 0b1000;
  let Inst{3-0} = 0b0000;
}
def SM_ADDI : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm10:$imm), "addi\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110100;
  let Inst{3-0} = 0b0000;
}
def SM_ADDI_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm10:$imm), "addi.l\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110101;
  let Inst{3-0} = 0b0000;
}
def SM_ADDZ_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "addz.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000000;
  let Inst{19-16} = 0b1100;
  let Inst{3-0} = 0b0000;
}
def SM_ALLOCO : SMInst<(outs ), (ins SMGPR:$rm, smsimm6x32:$imm), "alloco\t$rm,$imm"> {
  let hasSideEffects = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  let Inst{31-26} = 0b111000;
  let Inst{19-16} = 0b0100;
  let Inst{9-0} = 0b1111110000;
}
def SM_AND : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "and\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000001;
  let Inst{19-16} = 0b1011;
  let Inst{3-0} = 0b0000;
}
def SM_ANDC : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "andc\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000001;
  let Inst{19-16} = 0b1111;
  let Inst{3-0} = 0b0000;
}
def SM_ANDI : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm10:$imm), "andi\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110110;
  let Inst{3-0} = 0b0000;
}
def SM_BEQ_L : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "beq/l\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b0001;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
}
def SM_BEQ : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "beq\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b0001;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_BEQ_U : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "beq/u\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b0001;
  let Inst{9-7} = 0b000;
  let Inst{3-0} = 0b0000;
}
def SM_BEQI_L : SMInst<(outs ), (ins SMGPR:$rm, smsimm6:$imm, TRC:$tra), "beqi/l\t$rm,$imm,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111001;
  let Inst{19-16} = 0b0001;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
}
def SM_BEQI : SMInst<(outs ), (ins SMGPR:$rm, smsimm6:$imm, TRC:$tra), "beqi\t$rm,$imm,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111001;
  let Inst{19-16} = 0b0001;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_BEQI_U : SMInst<(outs ), (ins SMGPR:$rm, smsimm6:$imm, TRC:$tra), "beqi/u\t$rm,$imm,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111001;
  let Inst{19-16} = 0b0001;
  let Inst{9-7} = 0b000;
  let Inst{3-0} = 0b0000;
}
def SM_BGE_L : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bge/l\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b0011;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
}
def SM_BGE : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bge\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b0011;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_BGE_U : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bge/u\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b0011;
  let Inst{9-7} = 0b000;
  let Inst{3-0} = 0b0000;
}
def SM_BGEU_L : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bgeu/l\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b1011;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
}
def SM_BGEU : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bgeu\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b1011;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_BGEU_U : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bgeu/u\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b1011;
  let Inst{9-7} = 0b000;
  let Inst{3-0} = 0b0000;
}
def SM_BGT_L : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bgt/l\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b0111;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
}
def SM_BGT : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bgt\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b0111;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_BGT_U : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bgt/u\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b0111;
  let Inst{9-7} = 0b000;
  let Inst{3-0} = 0b0000;
}
def SM_BGTU_L : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bgtu/l\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b1111;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
}
def SM_BGTU : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bgtu\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b1111;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_BGTU_U : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bgtu/u\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b1111;
  let Inst{9-7} = 0b000;
  let Inst{3-0} = 0b0000;
}
def SM_BLINK : SMInst<(outs SMGPR:$rd), (ins TRC:$trb), "blink\t$trb,$rd"> {
  let hasSideEffects = 1;
  bits<3> trb;
  let Inst{22-20} = trb;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-23} = 0b010001000;
  let Inst{19-10} = 0b0001111111;
  let Inst{3-0} = 0b0000;
}
def SM_BNE_L : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bne/l\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b0101;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
}
def SM_BNE : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bne\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b0101;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_BNE_U : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, TRC:$tra), "bne/u\t$rm,$rn,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b011001;
  let Inst{19-16} = 0b0101;
  let Inst{9-7} = 0b000;
  let Inst{3-0} = 0b0000;
}
def SM_BNEI_L : SMInst<(outs ), (ins SMGPR:$rm, smsimm6:$imm, TRC:$tra), "bnei/l\t$rm,$imm,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111001;
  let Inst{19-16} = 0b0101;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
}
def SM_BNEI : SMInst<(outs ), (ins SMGPR:$rm, smsimm6:$imm, TRC:$tra), "bnei\t$rm,$imm,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111001;
  let Inst{19-16} = 0b0101;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_BNEI_U : SMInst<(outs ), (ins SMGPR:$rm, smsimm6:$imm, TRC:$tra), "bnei/u\t$rm,$imm,$tra"> {
  let hasSideEffects = 0;
  let isBranch = 1;
  let isTerminator = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111001;
  let Inst{19-16} = 0b0101;
  let Inst{9-7} = 0b000;
  let Inst{3-0} = 0b0000;
}
def SM_BRK : SMInst<(outs ), (ins ), "brk"> {
  let hasSideEffects = 1;
  let Inst = 0x6ff5fff0;
}
def SM_BYTEREV : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm), "byterev\t$rm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000000;
  let Inst{19-10} = 0b1111111111;
  let Inst{3-0} = 0b0000;
}
def SM_CMPEQ : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "cmpeq\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000000;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
}
def SM_CMPGT : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "cmpgt\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000000;
  let Inst{19-16} = 0b0011;
  let Inst{3-0} = 0b0000;
}
def SM_CMPGTU : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "cmpgtu\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000000;
  let Inst{19-16} = 0b0111;
  let Inst{3-0} = 0b0000;
}
def SM_CMVEQ : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn, SMGPR:$rd_in), "cmveq\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001000;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
  let Constraints = "$rd = $rd_in";
}
def SM_CMVNE : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn, SMGPR:$rd_in), "cmvne\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001000;
  let Inst{19-16} = 0b0101;
  let Inst{3-0} = 0b0000;
  let Constraints = "$rd = $rd_in";
}
def SM_FABS_D : SMInst<(outs SMDPR:$drf), (ins SMDPR:$drg), "fabs.d\t$drg,$drf"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b000110;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FABS_S : SMInst<(outs SMFPR:$frf), (ins SMFPR:$frg), "fabs.s\t$frg,$frf"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b000110;
  let Inst{19-16} = 0b0000;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FADD_D : SMInst<(outs SMDPR:$drf), (ins SMDPR:$drg, SMDPR:$drh), "fadd.d\t$drg,$drh,$drf"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> drh;
  let Inst{15-10} = drh;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b001101;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
}
def SM_FADD_S : SMInst<(outs SMFPR:$frf), (ins SMFPR:$frg, SMFPR:$frh), "fadd.s\t$frg,$frh,$frf"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frh;
  let Inst{15-10} = frh;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b001101;
  let Inst{19-16} = 0b0000;
  let Inst{3-0} = 0b0000;
}
def SM_FCMPEQ_D : SMInst<(outs SMGPR:$rd), (ins SMDPR:$drg, SMDPR:$drh), "fcmpeq.d\t$drg,$drh,$rd"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> drh;
  let Inst{15-10} = drh;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001100;
  let Inst{19-16} = 0b1001;
  let Inst{3-0} = 0b0000;
}
def SM_FCMPEQ_S : SMInst<(outs SMGPR:$rd), (ins SMFPR:$frg, SMFPR:$frh), "fcmpeq.s\t$frg,$frh,$rd"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frh;
  let Inst{15-10} = frh;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001100;
  let Inst{19-16} = 0b1000;
  let Inst{3-0} = 0b0000;
}
def SM_FCMPGE_D : SMInst<(outs SMGPR:$rd), (ins SMDPR:$drg, SMDPR:$drh), "fcmpge.d\t$drg,$drh,$rd"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> drh;
  let Inst{15-10} = drh;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001100;
  let Inst{19-16} = 0b1111;
  let Inst{3-0} = 0b0000;
}
def SM_FCMPGE_S : SMInst<(outs SMGPR:$rd), (ins SMFPR:$frg, SMFPR:$frh), "fcmpge.s\t$frg,$frh,$rd"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frh;
  let Inst{15-10} = frh;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001100;
  let Inst{19-16} = 0b1110;
  let Inst{3-0} = 0b0000;
}
def SM_FCMPGT_D : SMInst<(outs SMGPR:$rd), (ins SMDPR:$drg, SMDPR:$drh), "fcmpgt.d\t$drg,$drh,$rd"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> drh;
  let Inst{15-10} = drh;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001100;
  let Inst{19-16} = 0b1101;
  let Inst{3-0} = 0b0000;
}
def SM_FCMPGT_S : SMInst<(outs SMGPR:$rd), (ins SMFPR:$frg, SMFPR:$frh), "fcmpgt.s\t$frg,$frh,$rd"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frh;
  let Inst{15-10} = frh;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001100;
  let Inst{19-16} = 0b1100;
  let Inst{3-0} = 0b0000;
}
def SM_FCMPUN_D : SMInst<(outs SMGPR:$rd), (ins SMDPR:$drg, SMDPR:$drh), "fcmpun.d\t$drg,$drh,$rd"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> drh;
  let Inst{15-10} = drh;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001100;
  let Inst{19-16} = 0b1011;
  let Inst{3-0} = 0b0000;
}
def SM_FCMPUN_S : SMInst<(outs SMGPR:$rd), (ins SMFPR:$frg, SMFPR:$frh), "fcmpun.s\t$frg,$frh,$rd"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frh;
  let Inst{15-10} = frh;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001100;
  let Inst{19-16} = 0b1010;
  let Inst{3-0} = 0b0000;
}
def SM_FCNV_DS : SMInst<(outs SMFPR:$frf), (ins SMDPR:$drg), "fcnv.ds\t$drg,$frf"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b001110;
  let Inst{19-16} = 0b0111;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FCNV_SD : SMInst<(outs SMDPR:$drf), (ins SMFPR:$frg), "fcnv.sd\t$frg,$drf"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b001110;
  let Inst{19-16} = 0b0110;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FDIV_D : SMInst<(outs SMDPR:$drf), (ins SMDPR:$drg, SMDPR:$drh), "fdiv.d\t$drg,$drh,$drf"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> drh;
  let Inst{15-10} = drh;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b001101;
  let Inst{19-16} = 0b0101;
  let Inst{3-0} = 0b0000;
}
def SM_FDIV_S : SMInst<(outs SMFPR:$frf), (ins SMFPR:$frg, SMFPR:$frh), "fdiv.s\t$frg,$frh,$frf"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frh;
  let Inst{15-10} = frh;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b001101;
  let Inst{19-16} = 0b0100;
  let Inst{3-0} = 0b0000;
}
def SM_FGETSCR : SMInst<(outs SMFPR:$frf), (ins ), "fgetscr\t$frf"> {
  let hasSideEffects = 1;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-10} = 0b0001111111110010111111;
  let Inst{3-0} = 0b0000;
}
def SM_FIPR_S : SMInst<(outs SMFPR:$frf), (ins smfv:$fvg, smfv:$fvh), "fipr.s\t$fvg,$fvh,$frf"> {
  let hasSideEffects = 0;
  bits<6> fvg;
  let Inst{25-20} = fvg;
  bits<6> fvh;
  let Inst{15-10} = fvh;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b000101;
  let Inst{19-16} = 0b0110;
  let Inst{3-0} = 0b0000;
}
def SM_FLD_D : SMInst<(outs SMDPR:$drf), (ins SMGPR:$rm, smsimm10x8:$imm), "fld.d\t$rm,$imm,$drf"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b100111;
  let Inst{3-0} = 0b0000;
}
def SM_FLD_P : SMInst<(outs smfp:$fpf), (ins SMGPR:$rm, smsimm10x8:$imm), "fld.p\t$rm,$imm,$fpf"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> fpf;
  let Inst{9-4} = fpf;
  let Inst{31-26} = 0b100110;
  let Inst{3-0} = 0b0000;
}
def SM_FLD_S : SMInst<(outs SMFPR:$frf), (ins SMGPR:$rm, smsimm10x4:$imm), "fld.s\t$rm,$imm,$frf"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b100101;
  let Inst{3-0} = 0b0000;
}
def SM_FLDX_D : SMInst<(outs SMDPR:$drf), (ins SMGPR:$rm, SMGPR:$rn), "fldx.d\t$rm,$rn,$drf"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b000111;
  let Inst{19-16} = 0b1001;
  let Inst{3-0} = 0b0000;
}
def SM_FLDX_P : SMInst<(outs smfp:$fpf), (ins SMGPR:$rm, SMGPR:$rn), "fldx.p\t$rm,$rn,$fpf"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> fpf;
  let Inst{9-4} = fpf;
  let Inst{31-26} = 0b000111;
  let Inst{19-16} = 0b1101;
  let Inst{3-0} = 0b0000;
}
def SM_FLDX_S : SMInst<(outs SMFPR:$frf), (ins SMGPR:$rm, SMGPR:$rn), "fldx.s\t$rm,$rn,$frf"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b000111;
  let Inst{19-16} = 0b1000;
  let Inst{3-0} = 0b0000;
}
def SM_FLOAT_LD : SMInst<(outs SMDPR:$drf), (ins SMFPR:$frg), "float.ld\t$frg,$drf"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b001110;
  let Inst{19-16} = 0b1110;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FLOAT_LS : SMInst<(outs SMFPR:$frf), (ins SMFPR:$frg), "float.ls\t$frg,$frf"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b001110;
  let Inst{19-16} = 0b1100;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FLOAT_QD : SMInst<(outs SMDPR:$drf), (ins SMDPR:$drg), "float.qd\t$drg,$drf"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b001110;
  let Inst{19-16} = 0b1101;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FLOAT_QS : SMInst<(outs SMFPR:$frf), (ins SMDPR:$drg), "float.qs\t$drg,$frf"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b001110;
  let Inst{19-16} = 0b1111;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FMAC_S : SMInst<(outs SMFPR:$frf), (ins SMFPR:$frg, SMFPR:$frh, SMFPR:$frf_in), "fmac.s\t$frg,$frh,$frf"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frh;
  let Inst{15-10} = frh;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b001101;
  let Inst{19-16} = 0b1110;
  let Inst{3-0} = 0b0000;
  let Constraints = "$frf = $frf_in";
}
def SM_FMOV_D : SMInst<(outs SMDPR:$drf), (ins SMDPR:$drg), "fmov.d\t$drg,$drf"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b001110;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FMOV_DQ : SMInst<(outs SMGPR:$rd), (ins SMDPR:$drg), "fmov.dq\t$drg,$rd"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001100;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FMOV_LS : SMInst<(outs SMFPR:$frf), (ins SMGPR:$rm), "fmov.ls\t$rm,$frf"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b000111;
  let Inst{19-10} = 0b0000111111;
  let Inst{3-0} = 0b0000;
}
def SM_FMOV_QD : SMInst<(outs SMDPR:$drf), (ins SMGPR:$rm), "fmov.qd\t$rm,$drf"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b000111;
  let Inst{19-10} = 0b0001111111;
  let Inst{3-0} = 0b0000;
}
def SM_FMOV_S : SMInst<(outs SMFPR:$frf), (ins SMFPR:$frg), "fmov.s\t$frg,$frf"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b001110;
  let Inst{19-16} = 0b0000;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FMOV_SL : SMInst<(outs SMGPR:$rd), (ins SMFPR:$frg), "fmov.sl\t$frg,$rd"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001100;
  let Inst{19-16} = 0b0000;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FMUL_D : SMInst<(outs SMDPR:$drf), (ins SMDPR:$drg, SMDPR:$drh), "fmul.d\t$drg,$drh,$drf"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> drh;
  let Inst{15-10} = drh;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b001101;
  let Inst{19-16} = 0b0111;
  let Inst{3-0} = 0b0000;
}
def SM_FMUL_S : SMInst<(outs SMFPR:$frf), (ins SMFPR:$frg, SMFPR:$frh), "fmul.s\t$frg,$frh,$frf"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frh;
  let Inst{15-10} = frh;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b001101;
  let Inst{19-16} = 0b0110;
  let Inst{3-0} = 0b0000;
}
def SM_FNEG_D : SMInst<(outs SMDPR:$drf), (ins SMDPR:$drg), "fneg.d\t$drg,$drf"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b000110;
  let Inst{19-16} = 0b0011;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FNEG_S : SMInst<(outs SMFPR:$frf), (ins SMFPR:$frg), "fneg.s\t$frg,$frf"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b000110;
  let Inst{19-16} = 0b0010;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FPUTSCR : SMInst<(outs ), (ins SMFPR:$frg), "fputscr\t$frg"> {
  let hasSideEffects = 1;
  bits<6> frg;
  let Inst{25-20} = frg;
  let Inst{31-26} = 0b001100;
  let Inst{19-16} = 0b0010;
  let Inst{9-0} = 0b1111110000;
  let ReusePrev = 1;
}
def SM_FSQRT_D : SMInst<(outs SMDPR:$drf), (ins SMDPR:$drg), "fsqrt.d\t$drg,$drf"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b001110;
  let Inst{19-16} = 0b0101;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FSQRT_S : SMInst<(outs SMFPR:$frf), (ins SMFPR:$frg), "fsqrt.s\t$frg,$frf"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b001110;
  let Inst{19-16} = 0b0100;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FST_D : SMInst<(outs ), (ins SMGPR:$rm, smsimm10x8:$imm, SMDPR:$drf), "fst.d\t$rm,$imm,$drf"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b101111;
  let Inst{3-0} = 0b0000;
}
def SM_FST_P : SMInst<(outs ), (ins SMGPR:$rm, smsimm10x8:$imm, smfp:$fpf), "fst.p\t$rm,$imm,$fpf"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> fpf;
  let Inst{9-4} = fpf;
  let Inst{31-26} = 0b101110;
  let Inst{3-0} = 0b0000;
}
def SM_FST_S : SMInst<(outs ), (ins SMGPR:$rm, smsimm10x4:$imm, SMFPR:$frf), "fst.s\t$rm,$imm,$frf"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b101101;
  let Inst{3-0} = 0b0000;
}
def SM_FSTX_D : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, SMDPR:$drf), "fstx.d\t$rm,$rn,$drf"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b001111;
  let Inst{19-16} = 0b1001;
  let Inst{3-0} = 0b0000;
}
def SM_FSTX_P : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, smfp:$fpf), "fstx.p\t$rm,$rn,$fpf"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> fpf;
  let Inst{9-4} = fpf;
  let Inst{31-26} = 0b001111;
  let Inst{19-16} = 0b1101;
  let Inst{3-0} = 0b0000;
}
def SM_FSTX_S : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, SMFPR:$frf), "fstx.s\t$rm,$rn,$frf"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b001111;
  let Inst{19-16} = 0b1000;
  let Inst{3-0} = 0b0000;
}
def SM_FSUB_D : SMInst<(outs SMDPR:$drf), (ins SMDPR:$drg, SMDPR:$drh), "fsub.d\t$drg,$drh,$drf"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> drh;
  let Inst{15-10} = drh;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b001101;
  let Inst{19-16} = 0b0011;
  let Inst{3-0} = 0b0000;
}
def SM_FSUB_S : SMInst<(outs SMFPR:$frf), (ins SMFPR:$frg, SMFPR:$frh), "fsub.s\t$frg,$frh,$frf"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frh;
  let Inst{15-10} = frh;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b001101;
  let Inst{19-16} = 0b0010;
  let Inst{3-0} = 0b0000;
}
def SM_FTRC_DL : SMInst<(outs SMFPR:$frf), (ins SMDPR:$drg), "ftrc.dl\t$drg,$frf"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b001110;
  let Inst{19-16} = 0b1011;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FTRC_DQ : SMInst<(outs SMDPR:$drf), (ins SMDPR:$drg), "ftrc.dq\t$drg,$drf"> {
  let hasSideEffects = 0;
  bits<6> drg;
  let Inst{25-20} = drg;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b001110;
  let Inst{19-16} = 0b1001;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FTRC_SL : SMInst<(outs SMFPR:$frf), (ins SMFPR:$frg), "ftrc.sl\t$frg,$frf"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> frf;
  let Inst{9-4} = frf;
  let Inst{31-26} = 0b001110;
  let Inst{19-16} = 0b1000;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FTRC_SQ : SMInst<(outs SMDPR:$drf), (ins SMFPR:$frg), "ftrc.sq\t$frg,$drf"> {
  let hasSideEffects = 0;
  bits<6> frg;
  let Inst{25-20} = frg;
  bits<6> drf;
  let Inst{9-4} = drf;
  let Inst{31-26} = 0b001110;
  let Inst{19-16} = 0b1010;
  let Inst{3-0} = 0b0000;
  let ReusePrev = 1;
}
def SM_FTRV_S : SMInst<(outs smfv:$fvf), (ins SMMTRX:$mtrxg, smfv:$fvh), "ftrv.s\t$mtrxg,$fvh,$fvf"> {
  let hasSideEffects = 0;
  bits<6> mtrxg;
  let Inst{25-20} = mtrxg;
  bits<6> fvh;
  let Inst{15-10} = fvh;
  bits<6> fvf;
  let Inst{9-4} = fvf;
  let Inst{31-26} = 0b000101;
  let Inst{19-16} = 0b1110;
  let Inst{3-0} = 0b0000;
}
def SM_GETCFG : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm6:$imm), "getcfg\t$rm,$imm,$rd"> {
  let hasSideEffects = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110000;
  let Inst{19-16} = 0b1111;
  let Inst{3-0} = 0b0000;
}
def SM_GETCON : SMInst<(outs SMGPR:$rd), (ins smcreg:$crk), "getcon\t$crk,$rd"> {
  let hasSideEffects = 1;
  bits<6> crk;
  let Inst{25-20} = crk;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001001;
  let Inst{19-10} = 0b1111111111;
  let Inst{3-0} = 0b0000;
}
def SM_GETTR : SMInst<(outs SMGPR:$rd), (ins TRC:$trb), "gettr\t$trb,$rd"> {
  let hasSideEffects = 0;
  bits<3> trb;
  let Inst{22-20} = trb;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-23} = 0b010001000;
  let Inst{19-10} = 0b0101111111;
  let Inst{3-0} = 0b0000;
}
def SM_ICBI : SMInst<(outs ), (ins SMGPR:$rm, smsimm6x32:$imm), "icbi\t$rm,$imm"> {
  let hasSideEffects = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  let Inst{31-26} = 0b111000;
  let Inst{19-16} = 0b0101;
  let Inst{9-0} = 0b1111110000;
}
def SM_LD_B : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm10:$imm), "ld.b\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b100000;
  let Inst{3-0} = 0b0000;
}
def SM_LD_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm10x4:$imm), "ld.l\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b100010;
  let Inst{3-0} = 0b0000;
}
def SM_LD_Q : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm10x8:$imm), "ld.q\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b100011;
  let Inst{3-0} = 0b0000;
}
def SM_LD_UB : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm10:$imm), "ld.ub\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b100100;
  let Inst{3-0} = 0b0000;
}
def SM_LD_UW : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm10x2:$imm), "ld.uw\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b101100;
  let Inst{3-0} = 0b0000;
}
def SM_LD_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm10x2:$imm), "ld.w\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b100001;
  let Inst{3-0} = 0b0000;
}
def SM_LDHI_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm6:$imm), "ldhi.l\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110000;
  let Inst{19-16} = 0b0110;
  let Inst{3-0} = 0b0000;
}
def SM_LDHI_Q : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm6:$imm), "ldhi.q\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110000;
  let Inst{19-16} = 0b0111;
  let Inst{3-0} = 0b0000;
}
def SM_LDLO_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm6:$imm), "ldlo.l\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110000;
  let Inst{19-16} = 0b0010;
  let Inst{3-0} = 0b0000;
}
def SM_LDLO_Q : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm6:$imm), "ldlo.q\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110000;
  let Inst{19-16} = 0b0011;
  let Inst{3-0} = 0b0000;
}
def SM_LDX_B : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "ldx.b\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010000;
  let Inst{19-16} = 0b0000;
  let Inst{3-0} = 0b0000;
}
def SM_LDX_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "ldx.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010000;
  let Inst{19-16} = 0b0010;
  let Inst{3-0} = 0b0000;
}
def SM_LDX_Q : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "ldx.q\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010000;
  let Inst{19-16} = 0b0011;
  let Inst{3-0} = 0b0000;
}
def SM_LDX_UB : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "ldx.ub\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010000;
  let Inst{19-16} = 0b0100;
  let Inst{3-0} = 0b0000;
}
def SM_LDX_UW : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "ldx.uw\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010000;
  let Inst{19-16} = 0b0101;
  let Inst{3-0} = 0b0000;
}
def SM_LDX_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "ldx.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  let mayLoad = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010000;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
}
def SM_MABS_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm), "mabs.l\t$rm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001010;
  let Inst{19-10} = 0b1010111111;
  let Inst{3-0} = 0b0000;
}
def SM_MABS_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm), "mabs.w\t$rm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001010;
  let Inst{19-10} = 0b1001111111;
  let Inst{3-0} = 0b0000;
}
def SM_MADD_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "madd.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000010;
  let Inst{19-16} = 0b0010;
  let Inst{3-0} = 0b0000;
}
def SM_MADD_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "madd.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000010;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
}
def SM_MADDS_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "madds.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000010;
  let Inst{19-16} = 0b0110;
  let Inst{3-0} = 0b0000;
}
def SM_MADDS_UB : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "madds.ub\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000010;
  let Inst{19-16} = 0b0100;
  let Inst{3-0} = 0b0000;
}
def SM_MADDS_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "madds.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000010;
  let Inst{19-16} = 0b0101;
  let Inst{3-0} = 0b0000;
}
def SM_MCMPEQ_B : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mcmpeq.b\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001010;
  let Inst{19-16} = 0b0000;
  let Inst{3-0} = 0b0000;
}
def SM_MCMPEQ_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mcmpeq.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001010;
  let Inst{19-16} = 0b0010;
  let Inst{3-0} = 0b0000;
}
def SM_MCMPEQ_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mcmpeq.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001010;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
}
def SM_MCMPGT_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mcmpgt.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001010;
  let Inst{19-16} = 0b0110;
  let Inst{3-0} = 0b0000;
}
def SM_MCMPGT_UB : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mcmpgt.ub\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001010;
  let Inst{19-16} = 0b0100;
  let Inst{3-0} = 0b0000;
}
def SM_MCMPGT_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mcmpgt.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001010;
  let Inst{19-16} = 0b0101;
  let Inst{3-0} = 0b0000;
}
def SM_MCMV : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn, SMGPR:$rd_in), "mcmv\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010010;
  let Inst{19-16} = 0b0011;
  let Inst{3-0} = 0b0000;
  let Constraints = "$rd = $rd_in";
}
def SM_MCNVS_LW : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mcnvs.lw\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010011;
  let Inst{19-16} = 0b1101;
  let Inst{3-0} = 0b0000;
}
def SM_MCNVS_WB : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mcnvs.wb\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010011;
  let Inst{19-16} = 0b1000;
  let Inst{3-0} = 0b0000;
}
def SM_MCNVS_WUB : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mcnvs.wub\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010011;
  let Inst{19-16} = 0b1100;
  let Inst{3-0} = 0b0000;
}
def SM_MEXTR1 : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mextr1\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001010;
  let Inst{19-16} = 0b0111;
  let Inst{3-0} = 0b0000;
}
def SM_MEXTR2 : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mextr2\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001010;
  let Inst{19-16} = 0b1011;
  let Inst{3-0} = 0b0000;
}
def SM_MEXTR3 : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mextr3\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001010;
  let Inst{19-16} = 0b1111;
  let Inst{3-0} = 0b0000;
}
def SM_MEXTR4 : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mextr4\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001011;
  let Inst{19-16} = 0b0011;
  let Inst{3-0} = 0b0000;
}
def SM_MEXTR5 : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mextr5\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001011;
  let Inst{19-16} = 0b0111;
  let Inst{3-0} = 0b0000;
}
def SM_MEXTR6 : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mextr6\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001011;
  let Inst{19-16} = 0b1011;
  let Inst{3-0} = 0b0000;
}
def SM_MEXTR7 : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mextr7\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001011;
  let Inst{19-16} = 0b1111;
  let Inst{3-0} = 0b0000;
}
def SM_MMACFX_WL : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn, SMGPR:$rd_in), "mmacfx.wl\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010010;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
  let Constraints = "$rd = $rd_in";
}
def SM_MMACNFX_WL : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn, SMGPR:$rd_in), "mmacnfx.wl\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010010;
  let Inst{19-16} = 0b0101;
  let Inst{3-0} = 0b0000;
  let Constraints = "$rd = $rd_in";
}
def SM_MMUL_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mmul.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010011;
  let Inst{19-16} = 0b0010;
  let Inst{3-0} = 0b0000;
}
def SM_MMUL_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mmul.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010011;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
}
def SM_MMULFX_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mmulfx.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010011;
  let Inst{19-16} = 0b0110;
  let Inst{3-0} = 0b0000;
}
def SM_MMULFX_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mmulfx.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010011;
  let Inst{19-16} = 0b0101;
  let Inst{3-0} = 0b0000;
}
def SM_MMULFXRP_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mmulfxrp.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010011;
  let Inst{19-16} = 0b1001;
  let Inst{3-0} = 0b0000;
}
def SM_MMULHI_WL : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mmulhi.wl\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010011;
  let Inst{19-16} = 0b1110;
  let Inst{3-0} = 0b0000;
}
def SM_MMULLO_WL : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mmullo.wl\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010011;
  let Inst{19-16} = 0b1010;
  let Inst{3-0} = 0b0000;
}
def SM_MMULSUM_WQ : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn, SMGPR:$rd_in), "mmulsum.wq\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010010;
  let Inst{19-16} = 0b1001;
  let Inst{3-0} = 0b0000;
  let Constraints = "$rd = $rd_in";
}
def SM_MOVI : SMInst<(outs SMGPR:$rd), (ins smmovi16:$imm), "movi\t$imm,$rd"> {
  let hasSideEffects = 0;
  bits<16> imm;
  let Inst{25-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110011;
  let Inst{3-0} = 0b0000;
}
def SM_MPERM_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mperm.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001010;
  let Inst{19-16} = 0b1101;
  let Inst{3-0} = 0b0000;
}
def SM_MSAD_UBQ : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "msad.ubq\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b010010;
  let Inst{19-16} = 0b0000;
  let Inst{3-0} = 0b0000;
}
def SM_MSHARD_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshard.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000011;
  let Inst{19-16} = 0b1010;
  let Inst{3-0} = 0b0000;
}
def SM_MSHARD_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshard.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000011;
  let Inst{19-16} = 0b1001;
  let Inst{3-0} = 0b0000;
}
def SM_MSHARDS_Q : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshards.q\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000011;
  let Inst{19-16} = 0b1011;
  let Inst{3-0} = 0b0000;
}
def SM_MSHFHI_B : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshfhi.b\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001011;
  let Inst{19-16} = 0b0100;
  let Inst{3-0} = 0b0000;
}
def SM_MSHFHI_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshfhi.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001011;
  let Inst{19-16} = 0b0110;
  let Inst{3-0} = 0b0000;
}
def SM_MSHFHI_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshfhi.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001011;
  let Inst{19-16} = 0b0101;
  let Inst{3-0} = 0b0000;
}
def SM_MSHFLO_B : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshflo.b\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001011;
  let Inst{19-16} = 0b0000;
  let Inst{3-0} = 0b0000;
}
def SM_MSHFLO_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshflo.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001011;
  let Inst{19-16} = 0b0010;
  let Inst{3-0} = 0b0000;
}
def SM_MSHFLO_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshflo.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001011;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
}
def SM_MSHLLD_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshlld.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000011;
  let Inst{19-16} = 0b0010;
  let Inst{3-0} = 0b0000;
}
def SM_MSHLLD_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshlld.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000011;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
}
def SM_MSHALDS_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshalds.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000011;
  let Inst{19-16} = 0b0110;
  let Inst{3-0} = 0b0000;
}
def SM_MSHALDS_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshalds.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000011;
  let Inst{19-16} = 0b0101;
  let Inst{3-0} = 0b0000;
}
def SM_MSHLRD_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshlrd.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000011;
  let Inst{19-16} = 0b1110;
  let Inst{3-0} = 0b0000;
}
def SM_MSHLRD_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mshlrd.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000011;
  let Inst{19-16} = 0b1101;
  let Inst{3-0} = 0b0000;
}
def SM_MSUB_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "msub.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000010;
  let Inst{19-16} = 0b1010;
  let Inst{3-0} = 0b0000;
}
def SM_MSUB_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "msub.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000010;
  let Inst{19-16} = 0b1001;
  let Inst{3-0} = 0b0000;
}
def SM_MSUBS_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "msubs.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000010;
  let Inst{19-16} = 0b1110;
  let Inst{3-0} = 0b0000;
}
def SM_MSUBS_UB : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "msubs.ub\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000010;
  let Inst{19-16} = 0b1100;
  let Inst{3-0} = 0b0000;
}
def SM_MSUBS_W : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "msubs.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000010;
  let Inst{19-16} = 0b1101;
  let Inst{3-0} = 0b0000;
}
def SM_MULS_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "muls.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000001;
  let Inst{19-16} = 0b1110;
  let Inst{3-0} = 0b0000;
}
def SM_MULU_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "mulu.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000000;
  let Inst{19-16} = 0b1110;
  let Inst{3-0} = 0b0000;
}
def SM_NOP : SMInst<(outs ), (ins ), "nop"> {
  let hasSideEffects = 1;
  let Inst = 0x6ff0fff0;
}
def SM_NSB : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm), "nsb\t$rm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000000;
  let Inst{19-10} = 0b1101111111;
  let Inst{3-0} = 0b0000;
}
def SM_OCBI : SMInst<(outs ), (ins SMGPR:$rm, smsimm6x32:$imm), "ocbi\t$rm,$imm"> {
  let hasSideEffects = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  let Inst{31-26} = 0b111000;
  let Inst{19-16} = 0b1001;
  let Inst{9-0} = 0b1111110000;
}
def SM_OCBP : SMInst<(outs ), (ins SMGPR:$rm, smsimm6x32:$imm), "ocbp\t$rm,$imm"> {
  let hasSideEffects = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  let Inst{31-26} = 0b111000;
  let Inst{19-16} = 0b1000;
  let Inst{9-0} = 0b1111110000;
}
def SM_OCBWB : SMInst<(outs ), (ins SMGPR:$rm, smsimm6x32:$imm), "ocbwb\t$rm,$imm"> {
  let hasSideEffects = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  let Inst{31-26} = 0b111000;
  let Inst{19-16} = 0b1100;
  let Inst{9-0} = 0b1111110000;
}
def SM_OR : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "or\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000001;
  let Inst{19-16} = 0b1001;
  let Inst{3-0} = 0b0000;
}
def SM_ORI : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm10:$imm), "ori\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110111;
  let Inst{3-0} = 0b0000;
}
def SM_PREFI : SMInst<(outs ), (ins SMGPR:$rm, smsimm6x32:$imm), "prefi\t$rm,$imm"> {
  let hasSideEffects = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  let Inst{31-26} = 0b111000;
  let Inst{19-16} = 0b0001;
  let Inst{9-0} = 0b1111110000;
}
def SM_PTA_L : SMInst<(outs TRC:$tra), (ins smpcrel16:$disp), "pta/l\t$disp,$tra"> {
  let hasSideEffects = 0;
  bits<16> disp;
  let Inst{25-10} = disp;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111010;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
}
def SM_PTA : SMInst<(outs TRC:$tra), (ins smpcrel16:$disp), "pta\t$disp,$tra"> {
  let hasSideEffects = 0;
  bits<16> disp;
  let Inst{25-10} = disp;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111010;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_PTA_U : SMInst<(outs TRC:$tra), (ins smpcrel16:$disp), "pta/u\t$disp,$tra"> {
  let hasSideEffects = 0;
  bits<16> disp;
  let Inst{25-10} = disp;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111010;
  let Inst{9-7} = 0b000;
  let Inst{3-0} = 0b0000;
}
def SM_PTABS_L : SMInst<(outs TRC:$tra), (ins SMGPR:$rn), "ptabs/l\t$rn,$tra"> {
  let hasSideEffects = 1;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-16} = 0b0110101111110001;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
}
def SM_PTABS : SMInst<(outs TRC:$tra), (ins SMGPR:$rn), "ptabs\t$rn,$tra"> {
  let hasSideEffects = 1;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-16} = 0b0110101111110001;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_PTABS_U : SMInst<(outs TRC:$tra), (ins SMGPR:$rn), "ptabs/u\t$rn,$tra"> {
  let hasSideEffects = 1;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-16} = 0b0110101111110001;
  let Inst{9-7} = 0b000;
  let Inst{3-0} = 0b0000;
}
def SM_PTB_L : SMInst<(outs TRC:$tra), (ins smpcrel16:$disp), "ptb/l\t$disp,$tra"> {
  let hasSideEffects = 0;
  bits<16> disp;
  let Inst{25-10} = disp;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111011;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
}
def SM_PTB : SMInst<(outs TRC:$tra), (ins smpcrel16:$disp), "ptb\t$disp,$tra"> {
  let hasSideEffects = 0;
  bits<16> disp;
  let Inst{25-10} = disp;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111011;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_PTB_U : SMInst<(outs TRC:$tra), (ins smpcrel16:$disp), "ptb/u\t$disp,$tra"> {
  let hasSideEffects = 0;
  bits<16> disp;
  let Inst{25-10} = disp;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111011;
  let Inst{9-7} = 0b000;
  let Inst{3-0} = 0b0000;
}
def SM_PT_L : SMInst<(outs TRC:$tra), (ins smpcrel16:$disp), "pt/l\t$disp,$tra"> {
  let hasSideEffects = 0;
  bits<16> disp;
  let Inst{25-10} = disp;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111010;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_PT : SMInst<(outs TRC:$tra), (ins smpcrel16:$disp), "pt\t$disp,$tra"> {
  let hasSideEffects = 0;
  bits<16> disp;
  let Inst{25-10} = disp;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111010;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_PT_U : SMInst<(outs TRC:$tra), (ins smpcrel16:$disp), "pt/u\t$disp,$tra"> {
  let hasSideEffects = 0;
  bits<16> disp;
  let Inst{25-10} = disp;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-26} = 0b111010;
  let Inst{9-7} = 0b000;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_PTREL_L : SMInst<(outs TRC:$tra), (ins SMGPR:$rn), "ptrel/l\t$rn,$tra"> {
  let hasSideEffects = 0;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-16} = 0b0110101111110101;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
}
def SM_PTREL : SMInst<(outs TRC:$tra), (ins SMGPR:$rn), "ptrel\t$rn,$tra"> {
  let hasSideEffects = 0;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-16} = 0b0110101111110101;
  let Inst{9-7} = 0b100;
  let Inst{3-0} = 0b0000;
  let isAsmParserOnly = 1;
}
def SM_PTREL_U : SMInst<(outs TRC:$tra), (ins SMGPR:$rn), "ptrel/u\t$rn,$tra"> {
  let hasSideEffects = 0;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<3> tra;
  let Inst{6-4} = tra;
  let Inst{31-16} = 0b0110101111110101;
  let Inst{9-7} = 0b000;
  let Inst{3-0} = 0b0000;
}
def SM_PUTCFG : SMInst<(outs ), (ins SMGPR:$rm, smsimm6:$imm, SMGPR:$rd), "putcfg\t$rm,$imm,$rd"> {
  let hasSideEffects = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b111000;
  let Inst{19-16} = 0b1111;
  let Inst{3-0} = 0b0000;
}
def SM_PUTCON : SMInst<(outs ), (ins SMGPR:$rm, smcreg:$crj), "putcon\t$rm,$crj"> {
  let hasSideEffects = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> crj;
  let Inst{9-4} = crj;
  let Inst{31-26} = 0b011011;
  let Inst{19-10} = 0b1111111111;
  let Inst{3-0} = 0b0000;
}
def SM_RTE : SMInst<(outs ), (ins ), "rte"> {
  let hasSideEffects = 1;
  let Inst = 0x6ff3fff0;
}
def SM_SHARD : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "shard\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000001;
  let Inst{19-16} = 0b0111;
  let Inst{3-0} = 0b0000;
}
def SM_SHARD_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "shard.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000001;
  let Inst{19-16} = 0b0110;
  let Inst{3-0} = 0b0000;
}
def SM_SHARI : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smuimm6:$imm), "shari\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110001;
  let Inst{19-16} = 0b0111;
  let Inst{3-0} = 0b0000;
}
def SM_SHARI_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smuimm6:$imm), "shari.l\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110001;
  let Inst{19-16} = 0b0110;
  let Inst{3-0} = 0b0000;
}
def SM_SHLLD : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "shlld\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000001;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
}
def SM_SHLLD_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "shlld.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000001;
  let Inst{19-16} = 0b0000;
  let Inst{3-0} = 0b0000;
}
def SM_SHLLI : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smuimm6:$imm), "shlli\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110001;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
}
def SM_SHLLI_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smuimm5:$imm), "shlli.l\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<5> imm;
  let Inst{14-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110001;
  let Inst{19-15} = 0b00000;
  let Inst{3-0} = 0b0000;
}
def SM_SHLRD : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "shlrd\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000001;
  let Inst{19-16} = 0b0011;
  let Inst{3-0} = 0b0000;
}
def SM_SHLRD_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "shlrd.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000001;
  let Inst{19-16} = 0b0010;
  let Inst{3-0} = 0b0000;
}
def SM_SHLRI : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smuimm6:$imm), "shlri\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110001;
  let Inst{19-16} = 0b0011;
  let Inst{3-0} = 0b0000;
}
def SM_SHLRI_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smuimm5:$imm), "shlri.l\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<5> imm;
  let Inst{14-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110001;
  let Inst{19-15} = 0b00100;
  let Inst{3-0} = 0b0000;
}
def SM_SHORI : SMInst<(outs SMGPR:$rd), (ins smshori16:$imm, SMGPR:$rd_in), "shori\t$imm,$rd"> {
  let hasSideEffects = 0;
  bits<16> imm;
  let Inst{25-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110010;
  let Inst{3-0} = 0b0000;
  let Constraints = "$rd = $rd_in";
}
def SM_SLEEP : SMInst<(outs ), (ins ), "sleep"> {
  let hasSideEffects = 1;
  let Inst = 0x6ff7fff0;
}
def SM_ST_B : SMInst<(outs ), (ins SMGPR:$rm, smsimm10:$imm, SMGPR:$rd), "st.b\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b101000;
  let Inst{3-0} = 0b0000;
}
def SM_ST_L : SMInst<(outs ), (ins SMGPR:$rm, smsimm10x4:$imm, SMGPR:$rd), "st.l\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b101010;
  let Inst{3-0} = 0b0000;
}
def SM_ST_Q : SMInst<(outs ), (ins SMGPR:$rm, smsimm10x8:$imm, SMGPR:$rd), "st.q\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b101011;
  let Inst{3-0} = 0b0000;
}
def SM_ST_W : SMInst<(outs ), (ins SMGPR:$rm, smsimm10x2:$imm, SMGPR:$rd), "st.w\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<10> imm;
  let Inst{19-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b101001;
  let Inst{3-0} = 0b0000;
}
def SM_STHI_L : SMInst<(outs ), (ins SMGPR:$rm, smsimm6:$imm, SMGPR:$rd), "sthi.l\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b111000;
  let Inst{19-16} = 0b0110;
  let Inst{3-0} = 0b0000;
}
def SM_STHI_Q : SMInst<(outs ), (ins SMGPR:$rm, smsimm6:$imm, SMGPR:$rd), "sthi.q\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b111000;
  let Inst{19-16} = 0b0111;
  let Inst{3-0} = 0b0000;
}
def SM_STLO_L : SMInst<(outs ), (ins SMGPR:$rm, smsimm6:$imm, SMGPR:$rd), "stlo.l\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b111000;
  let Inst{19-16} = 0b0010;
  let Inst{3-0} = 0b0000;
}
def SM_STLO_Q : SMInst<(outs ), (ins SMGPR:$rm, smsimm6:$imm, SMGPR:$rd), "stlo.q\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b111000;
  let Inst{19-16} = 0b0011;
  let Inst{3-0} = 0b0000;
}
def SM_STX_B : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, SMGPR:$rd), "stx.b\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b011000;
  let Inst{19-16} = 0b0000;
  let Inst{3-0} = 0b0000;
}
def SM_STX_L : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, SMGPR:$rd), "stx.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b011000;
  let Inst{19-16} = 0b0010;
  let Inst{3-0} = 0b0000;
}
def SM_STX_Q : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, SMGPR:$rd), "stx.q\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b011000;
  let Inst{19-16} = 0b0011;
  let Inst{3-0} = 0b0000;
}
def SM_STX_W : SMInst<(outs ), (ins SMGPR:$rm, SMGPR:$rn, SMGPR:$rd), "stx.w\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b011000;
  let Inst{19-16} = 0b0001;
  let Inst{3-0} = 0b0000;
}
def SM_SUB : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "sub\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000000;
  let Inst{19-16} = 0b1011;
  let Inst{3-0} = 0b0000;
}
def SM_SUB_L : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "sub.l\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000000;
  let Inst{19-16} = 0b1010;
  let Inst{3-0} = 0b0000;
}
def SM_SWAP_Q : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn, SMGPR:$rd_in), "swap.q\t$rm,$rn,$rd"> {
  let hasSideEffects = 1;
  let mayLoad = 1;
  let mayStore = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b001000;
  let Inst{19-16} = 0b0011;
  let Inst{3-0} = 0b0000;
  let Constraints = "$rd = $rd_in";
}
def SM_SYNCI : SMInst<(outs ), (ins ), "synci"> {
  let hasSideEffects = 1;
  let Inst = 0x6ff2fff0;
}
def SM_SYNCO : SMInst<(outs ), (ins ), "synco"> {
  let hasSideEffects = 1;
  let Inst = 0x6ff6fff0;
}
def SM_TRAPA : SMInst<(outs ), (ins SMGPR:$rm), "trapa\t$rm"> {
  let hasSideEffects = 1;
  bits<6> rm;
  let Inst{25-20} = rm;
  let Inst{31-26} = 0b011011;
  let Inst{19-0} = 0b00011111111111110000;
}
def SM_XOR : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, SMGPR:$rn), "xor\t$rm,$rn,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> rn;
  let Inst{15-10} = rn;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b000001;
  let Inst{19-16} = 0b1101;
  let Inst{3-0} = 0b0000;
}
def SM_XORI : SMInst<(outs SMGPR:$rd), (ins SMGPR:$rm, smsimm6:$imm), "xori\t$rm,$imm,$rd"> {
  let hasSideEffects = 0;
  bits<6> rm;
  let Inst{25-20} = rm;
  bits<6> imm;
  let Inst{15-10} = imm;
  bits<6> rd;
  let Inst{9-4} = rd;
  let Inst{31-26} = 0b110001;
  let Inst{19-16} = 0b1101;
  let Inst{3-0} = 0b0000;
}

//===----------------------------------------------------------------------===//
// Expansions
//===----------------------------------------------------------------------===//

// More than one SHmedia word. The code emitter writes the words.
class SMPseudo<dag outs, dag ins, string asmstr, int size>
    : SHInstBase<outs, ins, asmstr, []> {
  let Size = size;
  let isPseudo = 1;
  let SHmedia = 1;
  let DecoderNamespace = "SHmedia";
  let AsmVariantName = "shmedia";
  let Predicates = [InSHmedia];
  let hasSideEffects = 1;
}

// "movi imm,rd" with a 32-bit value: "movi imm >> 16,rd" and
// "shori imm & 65535,rd", as in GNU as.
def SM_MOVI32 : SMPseudo<(outs SMGPR:$rd), (ins smmovi32:$imm),
                         "movi\t$imm,$rd", 8>;

// pta, ptb or pt to a symbol in a different section, as in GNU as:
// "movi ((sym - 8 - .) >> 16) & 65535,r25", "shori (sym - 4 - .) & 65535,r25"
// and "ptrel r25,tr". The assembler makes these from pta, ptb and pt (see
// SuperHAsmBackend::relaxInstruction).
let isCodeGenOnly = 1 in {
def SM_PTA_FAR_L : SMPseudo<(outs TRC:$tra), (ins smpcrel16:$disp),
                            "pta/l\t$disp,$tra", 12>;
def SM_PTA_FAR_U : SMPseudo<(outs TRC:$tra), (ins smpcrel16:$disp),
                            "pta/u\t$disp,$tra", 12>;
}
