//===-- AlphaInstrInfo.td - Alpha instructions -------------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The Alpha instruction set: the base architecture, the byte/word extension
// (BWX), the count extension (CIX), the floating-point extension (FIX) and
// the multimedia extension (MAX). Only the IEEE floating-point instructions
// are here, because Windows NT does not use the VAX formats.
//
//===----------------------------------------------------------------------===//

include "AlphaInstrFormats.td"

//===----------------------------------------------------------------------===//
// Operands
//===----------------------------------------------------------------------===//

/// A signed 16-bit displacement, or an expression with %hi or %lo.
def SImm16AsmOperand : AsmOperandClass {
  let Name = "SImm16";
  let RenderMethod = "addImmOperands";
  let DiagnosticType = "InvalidSImm16";
}

/// An unsigned 8-bit literal of an operate instruction.
def UImm8AsmOperand : AsmOperandClass {
  let Name = "UImm8";
  let RenderMethod = "addImmOperands";
  let DiagnosticType = "InvalidUImm8";
}

/// The target of a branch: a label, or a signed 21-bit word displacement.
def BrTargetAsmOperand : AsmOperandClass {
  let Name = "BrTarget";
  let RenderMethod = "addImmOperands";
  let DiagnosticType = "InvalidBrTarget";
}

/// The hint of a jump: a label, or an unsigned 14-bit value.
def HintAsmOperand : AsmOperandClass {
  let Name = "Hint";
  let RenderMethod = "addImmOperands";
  let DiagnosticType = "InvalidHint";
}

/// The function number of CALL_PAL.
def UImm26AsmOperand : AsmOperandClass {
  let Name = "UImm26";
  let RenderMethod = "addImmOperands";
  let DiagnosticType = "InvalidUImm26";
}

def s16imm : Operand<i64> {
  let ParserMatchClass = SImm16AsmOperand;
  let EncoderMethod = "getDispOpValue";
  let DecoderMethod = "decodeSImmOperand<16>";
  let OperandType = "OPERAND_IMMEDIATE";
}

def u8imm : Operand<i64> {
  let ParserMatchClass = UImm8AsmOperand;
  let DecoderMethod = "decodeUImmOperand<8>";
  let OperandType = "OPERAND_IMMEDIATE";
}

def brtarget : Operand<OtherVT> {
  let ParserMatchClass = BrTargetAsmOperand;
  let EncoderMethod = "getBranchTargetOpValue";
  let PrintMethod = "printBranchTarget";
  let DecoderMethod = "decodeSImmOperand<21>";
  let OperandType = "OPERAND_PCREL";
}

def jmphint : Operand<i64> {
  let ParserMatchClass = HintAsmOperand;
  let EncoderMethod = "getHintOpValue";
  let PrintMethod = "printHintOperand";
  let DecoderMethod = "decodeUImmOperand<14>";
  let OperandType = "OPERAND_PCREL";
}

def palfunc : Operand<i64> {
  let ParserMatchClass = UImm26AsmOperand;
  let DecoderMethod = "decodeUImmOperand<26>";
  let OperandType = "OPERAND_IMMEDIATE";
}

//===----------------------------------------------------------------------===//
// Memory instructions
//===----------------------------------------------------------------------===//

let mayLoad = 1, hasSideEffects = 0 in {
  /// An integer load.
  class LoadInt<bits<6> opc, string mnemonic>
      : MForm<opc, (outs GPRC:$ra), (ins s16imm:$disp, GPRC:$rb),
              mnemonic # "\t$ra, ${disp}(${rb})">;
  /// A floating-point load.
  class LoadFP<bits<6> opc, string mnemonic>
      : MForm<opc, (outs F8RC:$ra), (ins s16imm:$disp, GPRC:$rb),
              mnemonic # "\t$ra, ${disp}(${rb})">;
}

let mayStore = 1, hasSideEffects = 0 in {
  /// An integer store.
  class StoreInt<bits<6> opc, string mnemonic>
      : MForm<opc, (outs), (ins GPRC:$ra, s16imm:$disp, GPRC:$rb),
              mnemonic # "\t$ra, ${disp}(${rb})">;
  /// A floating-point store.
  class StoreFP<bits<6> opc, string mnemonic>
      : MForm<opc, (outs), (ins F8RC:$ra, s16imm:$disp, GPRC:$rb),
              mnemonic # "\t$ra, ${disp}(${rb})">;
}

let hasSideEffects = 0, isReMaterializable = 1 in {
  def LDA : MForm<0x08, (outs GPRC:$ra), (ins s16imm:$disp, GPRC:$rb),
                  "lda\t$ra, ${disp}(${rb})">;
  def LDAH : MForm<0x09, (outs GPRC:$ra), (ins s16imm:$disp, GPRC:$rb),
                   "ldah\t$ra, ${disp}(${rb})">;
}

def LDQ_U : LoadInt<0x0B, "ldq_u">;
def LDL   : LoadInt<0x28, "ldl">;
def LDQ   : LoadInt<0x29, "ldq">;
def STQ_U : StoreInt<0x0F, "stq_u">;
def STL   : StoreInt<0x2C, "stl">;
def STQ   : StoreInt<0x2D, "stq">;

let Predicates = [HasBWX] in {
  def LDBU : LoadInt<0x0A, "ldbu">;
  def LDWU : LoadInt<0x0C, "ldwu">;
  def STW  : StoreInt<0x0D, "stw">;
  def STB  : StoreInt<0x0E, "stb">;
}

def LDS : LoadFP<0x22, "lds">;
def LDT : LoadFP<0x23, "ldt">;
def STS : StoreFP<0x26, "sts">;
def STT : StoreFP<0x27, "stt">;

let hasSideEffects = 1 in {
  def LDL_L : LoadInt<0x2A, "ldl_l">;
  def LDQ_L : LoadInt<0x2B, "ldq_l">;
}

/// A store-conditional. Ra gets 1 if the store occurred, else 0.
let mayStore = 1, hasSideEffects = 1, Constraints = "$ra = $res" in
class StoreCond<bits<6> opc, string mnemonic>
    : MForm<opc, (outs GPRC:$res), (ins GPRC:$ra, s16imm:$disp, GPRC:$rb),
            mnemonic # "\t$ra, ${disp}(${rb})">;

def STL_C : StoreCond<0x2E, "stl_c">;
def STQ_C : StoreCond<0x2F, "stq_c">;

//===----------------------------------------------------------------------===//
// Miscellaneous instructions (opcode 0x18)
//===----------------------------------------------------------------------===//

/// A miscellaneous instruction with no operands.
let hasSideEffects = 1, ra = 31, rb = 31 in
class MiscNone<bits<16> func, string mnemonic>
    : MfcForm<func, (outs), (ins), mnemonic>;

def TRAPB : MiscNone<0x0000, "trapb">;
def EXCB  : MiscNone<0x0400, "excb">;
def MB    : MiscNone<0x4000, "mb">;
def WMB   : MiscNone<0x4400, "wmb">;

/// A miscellaneous instruction that writes Ra.
let hasSideEffects = 1, rb = 31 in
class MiscRa<bits<16> func, string mnemonic>
    : MfcForm<func, (outs GPRC:$ra), (ins), mnemonic # "\t$ra">;

def RPCC : MiscRa<0xC000, "rpcc">;
def RC   : MiscRa<0xE000, "rc">;
def RS   : MiscRa<0xF000, "rs">;

/// A miscellaneous instruction that reads the address in Rb.
let hasSideEffects = 1, ra = 31 in
class MiscRb<bits<16> func, string mnemonic>
    : MfcForm<func, (outs), (ins GPRC:$rb), mnemonic # "\t(${rb})">;

def FETCH   : MiscRb<0x8000, "fetch">;
def FETCH_M : MiscRb<0xA000, "fetch_m">;
def ECB     : MiscRb<0xE800, "ecb">;
def WH64    : MiscRb<0xF800, "wh64">;

//===----------------------------------------------------------------------===//
// Branches and jumps
//===----------------------------------------------------------------------===//

let isBranch = 1, isTerminator = 1, isBarrier = 1, hasSideEffects = 0 in
def BR : BForm<0x30, (outs GPRC:$ra), (ins brtarget:$disp), "br\t$ra, $disp">;

let isCall = 1, hasSideEffects = 0 in
def BSR : BForm<0x34, (outs GPRC:$ra), (ins brtarget:$disp),
                "bsr\t$ra, $disp">;

let isBranch = 1, isTerminator = 1, hasSideEffects = 0 in {
  /// A conditional branch on an integer register.
  class CondBr<bits<6> opc, string mnemonic>
      : BForm<opc, (outs), (ins GPRC:$ra, brtarget:$disp),
              mnemonic # "\t$ra, $disp">;
  /// A conditional branch on a floating-point register.
  class FCondBr<bits<6> opc, string mnemonic>
      : BForm<opc, (outs), (ins F8RC:$ra, brtarget:$disp),
              mnemonic # "\t$ra, $disp">;
}

def FBEQ : FCondBr<0x31, "fbeq">;
def FBLT : FCondBr<0x32, "fblt">;
def FBLE : FCondBr<0x33, "fble">;
def FBNE : FCondBr<0x35, "fbne">;
def FBGE : FCondBr<0x36, "fbge">;
def FBGT : FCondBr<0x37, "fbgt">;
def BLBC : CondBr<0x38, "blbc">;
def BEQ  : CondBr<0x39, "beq">;
def BLT  : CondBr<0x3A, "blt">;
def BLE  : CondBr<0x3B, "ble">;
def BLBS : CondBr<0x3C, "blbs">;
def BNE  : CondBr<0x3D, "bne">;
def BGE  : CondBr<0x3E, "bge">;
def BGT  : CondBr<0x3F, "bgt">;

/// A jump through Rb. Ra gets the return address.
let hasSideEffects = 0 in
class Jump<bits<2> func, string mnemonic>
    : JForm<func, (outs GPRC:$ra), (ins GPRC:$rb, jmphint:$hint),
            mnemonic # "\t$ra, (${rb}), $hint">;

let isBranch = 1, isIndirectBranch = 1, isTerminator = 1, isBarrier = 1 in
def JMP : Jump<0, "jmp">;
let isCall = 1 in
def JSR : Jump<1, "jsr">;
let isReturn = 1, isTerminator = 1, isBarrier = 1 in
def RET : Jump<2, "ret">;
let isCall = 1 in
def JSR_COROUTINE : Jump<3, "jsr_coroutine">;

//===----------------------------------------------------------------------===//
// Integer operate instructions
//===----------------------------------------------------------------------===//

/// An operate instruction in its register and its literal form. The literal
/// form has the suffix "i".
let hasSideEffects = 0 in
multiclass IntOp<bits<6> opc, bits<7> func, string mnemonic> {
  def r : OForm<opc, func, (outs GPRC:$rc), (ins GPRC:$ra, GPRC:$rb),
                mnemonic # "\t$ra, $rb, $rc">;
  def i : OFormL<opc, func, (outs GPRC:$rc), (ins GPRC:$ra, u8imm:$lit),
                 mnemonic # "\t$ra, $lit, $rc">;
}

/// A conditional move. Rc keeps its value if the condition is false.
let hasSideEffects = 0, Constraints = "$rcin = $rc" in
multiclass CMov<bits<7> func, string mnemonic> {
  def r : OForm<0x11, func, (outs GPRC:$rc),
                (ins GPRC:$ra, GPRC:$rb, GPRC:$rcin),
                mnemonic # "\t$ra, $rb, $rc">;
  def i : OFormL<0x11, func, (outs GPRC:$rc),
                 (ins GPRC:$ra, u8imm:$lit, GPRC:$rcin),
                 mnemonic # "\t$ra, $lit, $rc">;
}

/// An operate instruction that reads only Rb. Ra must be zero.
let hasSideEffects = 0, ra = 31 in
multiclass IntOpB<bits<6> opc, bits<7> func, string mnemonic> {
  def r : OForm<opc, func, (outs GPRC:$rc), (ins GPRC:$rb),
                mnemonic # "\t$rb, $rc">;
  def i : OFormL<opc, func, (outs GPRC:$rc), (ins u8imm:$lit),
                 mnemonic # "\t$lit, $rc">;
}

// Opcode 0x10: integer arithmetic.
defm ADDL   : IntOp<0x10, 0x00, "addl">;
defm S4ADDL : IntOp<0x10, 0x02, "s4addl">;
defm SUBL   : IntOp<0x10, 0x09, "subl">;
defm S4SUBL : IntOp<0x10, 0x0B, "s4subl">;
defm CMPBGE : IntOp<0x10, 0x0F, "cmpbge">;
defm S8ADDL : IntOp<0x10, 0x12, "s8addl">;
defm S8SUBL : IntOp<0x10, 0x1B, "s8subl">;
defm CMPULT : IntOp<0x10, 0x1D, "cmpult">;
defm ADDQ   : IntOp<0x10, 0x20, "addq">;
defm S4ADDQ : IntOp<0x10, 0x22, "s4addq">;
defm SUBQ   : IntOp<0x10, 0x29, "subq">;
defm S4SUBQ : IntOp<0x10, 0x2B, "s4subq">;
defm CMPEQ  : IntOp<0x10, 0x2D, "cmpeq">;
defm S8ADDQ : IntOp<0x10, 0x32, "s8addq">;
defm S8SUBQ : IntOp<0x10, 0x3B, "s8subq">;
defm CMPULE : IntOp<0x10, 0x3D, "cmpule">;
defm ADDLV  : IntOp<0x10, 0x40, "addl/v">;
defm SUBLV  : IntOp<0x10, 0x49, "subl/v">;
defm CMPLT  : IntOp<0x10, 0x4D, "cmplt">;
defm ADDQV  : IntOp<0x10, 0x60, "addq/v">;
defm SUBQV  : IntOp<0x10, 0x69, "subq/v">;
defm CMPLE  : IntOp<0x10, 0x6D, "cmple">;

// Opcode 0x11: logical operations and conditional moves.
defm AND     : IntOp<0x11, 0x00, "and">;
defm BIC     : IntOp<0x11, 0x08, "bic">;
defm CMOVLBS : CMov<0x14, "cmovlbs">;
defm CMOVLBC : CMov<0x16, "cmovlbc">;
defm BIS     : IntOp<0x11, 0x20, "bis">;
defm CMOVEQ  : CMov<0x24, "cmoveq">;
defm CMOVNE  : CMov<0x26, "cmovne">;
defm ORNOT   : IntOp<0x11, 0x28, "ornot">;
defm XOR     : IntOp<0x11, 0x40, "xor">;
defm CMOVLT  : CMov<0x44, "cmovlt">;
defm CMOVGE  : CMov<0x46, "cmovge">;
defm EQV     : IntOp<0x11, 0x48, "eqv">;
defm AMASK   : IntOpB<0x11, 0x61, "amask">;
defm CMOVLE  : CMov<0x64, "cmovle">;
defm CMOVGT  : CMov<0x66, "cmovgt">;

let hasSideEffects = 0, ra = 31, lit = 1 in
def IMPLVER : OFormL<0x11, 0x6C, (outs GPRC:$rc), (ins), "implver\t$rc">;

// Opcode 0x12: shifts and byte manipulation.
defm MSKBL  : IntOp<0x12, 0x02, "mskbl">;
defm EXTBL  : IntOp<0x12, 0x06, "extbl">;
defm INSBL  : IntOp<0x12, 0x0B, "insbl">;
defm MSKWL  : IntOp<0x12, 0x12, "mskwl">;
defm EXTWL  : IntOp<0x12, 0x16, "extwl">;
defm INSWL  : IntOp<0x12, 0x1B, "inswl">;
defm MSKLL  : IntOp<0x12, 0x22, "mskll">;
defm EXTLL  : IntOp<0x12, 0x26, "extll">;
defm INSLL  : IntOp<0x12, 0x2B, "insll">;
defm ZAP    : IntOp<0x12, 0x30, "zap">;
defm ZAPNOT : IntOp<0x12, 0x31, "zapnot">;
defm MSKQL  : IntOp<0x12, 0x32, "mskql">;
defm SRL    : IntOp<0x12, 0x34, "srl">;
defm EXTQL  : IntOp<0x12, 0x36, "extql">;
defm SLL    : IntOp<0x12, 0x39, "sll">;
defm INSQL  : IntOp<0x12, 0x3B, "insql">;
defm SRA    : IntOp<0x12, 0x3C, "sra">;
defm MSKWH  : IntOp<0x12, 0x52, "mskwh">;
defm INSWH  : IntOp<0x12, 0x57, "inswh">;
defm EXTWH  : IntOp<0x12, 0x5A, "extwh">;
defm MSKLH  : IntOp<0x12, 0x62, "msklh">;
defm INSLH  : IntOp<0x12, 0x67, "inslh">;
defm EXTLH  : IntOp<0x12, 0x6A, "extlh">;
defm MSKQH  : IntOp<0x12, 0x72, "mskqh">;
defm INSQH  : IntOp<0x12, 0x77, "insqh">;
defm EXTQH  : IntOp<0x12, 0x7A, "extqh">;

// Opcode 0x13: integer multiply.
defm MULL  : IntOp<0x13, 0x00, "mull">;
defm MULQ  : IntOp<0x13, 0x20, "mulq">;
defm UMULH : IntOp<0x13, 0x30, "umulh">;
defm MULLV : IntOp<0x13, 0x40, "mull/v">;
defm MULQV : IntOp<0x13, 0x60, "mulq/v">;

// Opcode 0x1C: the BWX, CIX and MAX extensions.
let Predicates = [HasBWX] in {
  defm SEXTB : IntOpB<0x1C, 0x00, "sextb">;
  defm SEXTW : IntOpB<0x1C, 0x01, "sextw">;
}

let Predicates = [HasCIX] in {
  defm CTPOP : IntOpB<0x1C, 0x30, "ctpop">;
  defm CTLZ  : IntOpB<0x1C, 0x32, "ctlz">;
  defm CTTZ  : IntOpB<0x1C, 0x33, "cttz">;
}

let Predicates = [HasMAX] in {
  defm PERR   : IntOp<0x1C, 0x31, "perr">;
  defm UNPKBW : IntOpB<0x1C, 0x34, "unpkbw">;
  defm UNPKBL : IntOpB<0x1C, 0x35, "unpkbl">;
  defm PKWB   : IntOpB<0x1C, 0x36, "pkwb">;
  defm PKLB   : IntOpB<0x1C, 0x37, "pklb">;
  defm MINSB8 : IntOp<0x1C, 0x38, "minsb8">;
  defm MINSW4 : IntOp<0x1C, 0x39, "minsw4">;
  defm MINUB8 : IntOp<0x1C, 0x3A, "minub8">;
  defm MINUW4 : IntOp<0x1C, 0x3B, "minuw4">;
  defm MAXUB8 : IntOp<0x1C, 0x3C, "maxub8">;
  defm MAXUW4 : IntOp<0x1C, 0x3D, "maxuw4">;
  defm MAXSB8 : IntOp<0x1C, 0x3E, "maxsb8">;
  defm MAXSW4 : IntOp<0x1C, 0x3F, "maxsw4">;
}

//===----------------------------------------------------------------------===//
// Floating-point instructions
//===----------------------------------------------------------------------===//

/// A floating-point operate instruction: Fa, Fb, Fc.
let hasSideEffects = 0 in
class FPOp<bits<6> opc, bits<11> func, string mnemonic>
    : FPForm<opc, func, (outs F8RC:$fc), (ins F8RC:$fa, F8RC:$fb),
             mnemonic # "\t$fa, $fb, $fc">;

/// A floating-point operate instruction that reads only Fb. Fa must be f31.
let hasSideEffects = 0, fa = 31 in
class FPOpB<bits<6> opc, bits<11> func, string mnemonic>
    : FPForm<opc, func, (outs F8RC:$fc), (ins F8RC:$fb),
             mnemonic # "\t$fb, $fc">;

/// The four rounding modes of an IEEE instruction with trap mode \p trap.
/// Bits 10-8 of the function code are the trap mode and bits 7-6 are the
/// rounding mode.
multiclass IEEERnd<bits<6> op, bits<3> trap, string mnemonic, string tq> {
  def "" : FPOp<0x16, {trap, 0b10, op},
                mnemonic # !if(!empty(tq), "", "/" # tq)>;
  def C : FPOp<0x16, {trap, 0b00, op}, mnemonic # "/" # tq # "c">;
  def M : FPOp<0x16, {trap, 0b01, op}, mnemonic # "/" # tq # "m">;
  def D : FPOp<0x16, {trap, 0b11, op}, mnemonic # "/" # tq # "d">;
}

/// An IEEE arithmetic instruction with all its qualifiers.
multiclass IEEEArith<bits<6> op, string mnemonic> {
  defm "" : IEEERnd<op, 0b000, mnemonic, "">;
  defm U : IEEERnd<op, 0b001, mnemonic, "u">;
  defm SU : IEEERnd<op, 0b101, mnemonic, "su">;
  defm SUI : IEEERnd<op, 0b111, mnemonic, "sui">;
}

defm ADDS : IEEEArith<0x00, "adds">;
defm SUBS : IEEEArith<0x01, "subs">;
defm MULS : IEEEArith<0x02, "muls">;
defm DIVS : IEEEArith<0x03, "divs">;
defm ADDT : IEEEArith<0x20, "addt">;
defm SUBT : IEEEArith<0x21, "subt">;
defm MULT : IEEEArith<0x22, "mult">;
defm DIVT : IEEEArith<0x23, "divt">;

// The compare instructions. They write 2.0 for true and 0.0 for false.
def CMPTUN   : FPOp<0x16, 0x0A4, "cmptun">;
def CMPTEQ   : FPOp<0x16, 0x0A5, "cmpteq">;
def CMPTLT   : FPOp<0x16, 0x0A6, "cmptlt">;
def CMPTLE   : FPOp<0x16, 0x0A7, "cmptle">;
def CMPTUNSU : FPOp<0x16, 0x5A4, "cmptun/su">;
def CMPTEQSU : FPOp<0x16, 0x5A5, "cmpteq/su">;
def CMPTLTSU : FPOp<0x16, 0x5A6, "cmptlt/su">;
def CMPTLESU : FPOp<0x16, 0x5A7, "cmptle/su">;

// Conversions.
def CVTTS     : FPOpB<0x16, 0x0AC, "cvtts">;
def CVTTSC    : FPOpB<0x16, 0x02C, "cvtts/c">;
def CVTTSSU   : FPOpB<0x16, 0x5AC, "cvtts/su">;
def CVTTSSUI  : FPOpB<0x16, 0x7AC, "cvtts/sui">;
def CVTST     : FPOpB<0x16, 0x2AC, "cvtst">;
def CVTSTS    : FPOpB<0x16, 0x6AC, "cvtst/s">;
def CVTTQ     : FPOpB<0x16, 0x0AF, "cvttq">;
def CVTTQC    : FPOpB<0x16, 0x02F, "cvttq/c">;
def CVTTQV    : FPOpB<0x16, 0x1AF, "cvttq/v">;
def CVTTQVC   : FPOpB<0x16, 0x12F, "cvttq/vc">;
def CVTTQSV   : FPOpB<0x16, 0x5AF, "cvttq/sv">;
def CVTTQSVC  : FPOpB<0x16, 0x52F, "cvttq/svc">;
def CVTTQSVI  : FPOpB<0x16, 0x7AF, "cvttq/svi">;
def CVTTQSVIC : FPOpB<0x16, 0x72F, "cvttq/svic">;
def CVTQS     : FPOpB<0x16, 0x0BC, "cvtqs">;
def CVTQSC    : FPOpB<0x16, 0x03C, "cvtqs/c">;
def CVTQSSUI  : FPOpB<0x16, 0x7BC, "cvtqs/sui">;
def CVTQT     : FPOpB<0x16, 0x0BE, "cvtqt">;
def CVTQTC    : FPOpB<0x16, 0x03E, "cvtqt/c">;
def CVTQTSUI  : FPOpB<0x16, 0x7BE, "cvtqt/sui">;

// Opcode 0x17: data type independent operations.
def CVTLQ    : FPOpB<0x17, 0x010, "cvtlq">;
def CPYS     : FPOp<0x17, 0x020, "cpys">;
def CPYSN    : FPOp<0x17, 0x021, "cpysn">;
def CPYSE    : FPOp<0x17, 0x022, "cpyse">;
def CVTQL    : FPOpB<0x17, 0x030, "cvtql">;
def CVTQLV   : FPOpB<0x17, 0x130, "cvtql/v">;
def CVTQLSV  : FPOpB<0x17, 0x530, "cvtql/sv">;

let hasSideEffects = 1 in {
  def MT_FPCR : FPOp<0x17, 0x024, "mt_fpcr">;
  def MF_FPCR : FPOp<0x17, 0x025, "mf_fpcr">;
}

/// A floating-point conditional move. Fc keeps its value if the condition
/// is false.
let hasSideEffects = 0, Constraints = "$fcin = $fc" in
class FCMov<bits<11> func, string mnemonic>
    : FPForm<0x17, func, (outs F8RC:$fc), (ins F8RC:$fa, F8RC:$fb, F8RC:$fcin),
             mnemonic # "\t$fa, $fb, $fc">;

def FCMOVEQ : FCMov<0x02A, "fcmoveq">;
def FCMOVNE : FCMov<0x02B, "fcmovne">;
def FCMOVLT : FCMov<0x02C, "fcmovlt">;
def FCMOVGE : FCMov<0x02D, "fcmovge">;
def FCMOVLE : FCMov<0x02E, "fcmovle">;
def FCMOVGT : FCMov<0x02F, "fcmovgt">;

// The FIX extension: square roots and moves between the register files.
let Predicates = [HasFIX] in {
  def SQRTS    : FPOpB<0x14, 0x08B, "sqrts">;
  def SQRTSSU  : FPOpB<0x14, 0x58B, "sqrts/su">;
  def SQRTT    : FPOpB<0x14, 0x0AB, "sqrtt">;
  def SQRTTSU  : FPOpB<0x14, 0x5AB, "sqrtt/su">;

  def ITOFS : RegMove<0x14, 0x004, (outs F8RC:$rc), (ins GPRC:$ra),
                       "itofs\t$ra, $rc">;
  def ITOFT : RegMove<0x14, 0x024, (outs F8RC:$rc), (ins GPRC:$ra),
                       "itoft\t$ra, $rc">;
  def FTOIT : RegMove<0x1C, 0x070, (outs GPRC:$rc), (ins F8RC:$ra),
                       "ftoit\t$ra, $rc">;
  def FTOIS : RegMove<0x1C, 0x078, (outs GPRC:$rc), (ins F8RC:$ra),
                       "ftois\t$ra, $rc">;
}

//===----------------------------------------------------------------------===//
// PALcode
//===----------------------------------------------------------------------===//

let hasSideEffects = 1 in {
  def CALL_PAL : PALForm<(outs), (ins palfunc:$func), "call_pal\t$func">;

  /// A named PALcode call of Windows NT.
  class NamedPAL<bits<26> num, string mnemonic>
      : PALForm<(outs), (ins), mnemonic> {
    let func = num;
    let DecoderNamespace = "AlphaNamedPAL";
  }
}

def HALT    : NamedPAL<0x00, "halt">;
def BPT     : NamedPAL<0x80, "bpt">;
def CALLSYS : NamedPAL<0x83, "callsys">;
def IMB     : NamedPAL<0x86, "imb">;
def GENTRAP : NamedPAL<0xAA, "gentrap">;
def RDTEB   : NamedPAL<0xAB, "rdteb">;

//===----------------------------------------------------------------------===//
// Assembler aliases
//===----------------------------------------------------------------------===//

def : InstAlias<"nop", (BISr R31, R31, R31)>;
def : InstAlias<"unop", (LDQ_U R31, 0, R30)>;
def : InstAlias<"fnop", (CPYS F31, F31, F31)>;
def : InstAlias<"clr $rc", (BISr GPRC:$rc, R31, R31), 0>;
def : InstAlias<"mov $rb, $rc", (BISr GPRC:$rc, R31, GPRC:$rb)>;
def : InstAlias<"mov $lit, $rc", (BISi GPRC:$rc, R31, u8imm:$lit)>;
def : InstAlias<"not $rb, $rc", (ORNOTr GPRC:$rc, R31, GPRC:$rb)>;
def : InstAlias<"negl $rb, $rc", (SUBLr GPRC:$rc, R31, GPRC:$rb)>;
def : InstAlias<"negq $rb, $rc", (SUBQr GPRC:$rc, R31, GPRC:$rb)>;
def : InstAlias<"sextl $rb, $rc", (ADDLr GPRC:$rc, R31, GPRC:$rb)>;
def : InstAlias<"fmov $fa, $fc", (CPYS F8RC:$fc, F8RC:$fa, F8RC:$fa)>;
def : InstAlias<"fneg $fa, $fc", (CPYSN F8RC:$fc, F8RC:$fa, F8RC:$fa)>;
def : InstAlias<"fabs $fb, $fc", (CPYS F8RC:$fc, F31, F8RC:$fb)>;
def : InstAlias<"fclr $fc", (CPYS F8RC:$fc, F31, F31), 0>;
def : InstAlias<"br $disp", (BR R31, brtarget:$disp)>;
def : InstAlias<"ret", (RET R31, R26, 1)>;
def : InstAlias<"ret (${rb})", (RET R31, GPRC:$rb, 1), 0>;
def : InstAlias<"jsr $ra, (${rb})", (JSR GPRC:$ra, GPRC:$rb, 0), 0>;
def : InstAlias<"jmp (${rb})", (JMP R31, GPRC:$rb, 0), 0>;
def : InstAlias<"mf_fpcr $fa", (MF_FPCR F8RC:$fa, F8RC:$fa, F8RC:$fa), 0>;
def : InstAlias<"mt_fpcr $fa", (MT_FPCR F8RC:$fa, F8RC:$fa, F8RC:$fa), 0>;
