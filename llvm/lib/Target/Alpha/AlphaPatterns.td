//===-- AlphaPatterns.td - Alpha instruction selection -----*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The selection patterns of the Alpha code generator, its target nodes and
// its pseudo-instructions.
//
// The registers are 64 bits. An i32 value is always held sign-extended, so
// the 32-bit instructions (ADDL, SUBL, MULL, LDL) and the 64-bit compares
// give the correct result for i32 operands.
//
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// Target nodes
//===----------------------------------------------------------------------===//

// The call frame sizes are pointer-sized constants, as the generic code
// makes them.
def SDT_AlphaCallSeqStart : SDCallSeqStart<[SDTCisPtrTy<0>, SDTCisPtrTy<1>]>;
def SDT_AlphaCallSeqEnd : SDCallSeqEnd<[SDTCisPtrTy<0>, SDTCisPtrTy<1>]>;
def SDT_AlphaCall : SDTypeProfile<0, -1, []>;

/// A direct call: "bsr ra, sym".
def Alphacall : SDNode<"AlphaISD::CALL", SDT_AlphaCall,
                       [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue,
                        SDNPVariadic]>;
/// An indirect call through t12: "jsr ra, (t12)".
def Alphacallr : SDNode<"AlphaISD::CALLR", SDT_AlphaCall,
                        [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue,
                         SDNPVariadic]>;
/// A return: "ret zero, (ra), 1".
def Alpharet : SDNode<"AlphaISD::RET", SDTNone,
                      [SDNPHasChain, SDNPOptInGlue, SDNPVariadic]>;
def Alphacallseq_start : SDNode<"ISD::CALLSEQ_START", SDT_AlphaCallSeqStart,
                                [SDNPHasChain, SDNPOutGlue]>;
def Alphacallseq_end : SDNode<"ISD::CALLSEQ_END", SDT_AlphaCallSeqEnd,
                              [SDNPHasChain, SDNPOptInGlue, SDNPOutGlue]>;

/// The high part of an address, for LDAH: %hi(sym). The symbol is an i64
/// target node, because the displacement operands are i64.
def Alphahi : SDNode<"AlphaISD::HI",
                     SDTypeProfile<1, 1, [SDTCisInt<0>, SDTCisVT<1, i64>]>>;
/// The high part plus the low part of an address, for LDA: %lo(sym)(hi).
def Alphalo : SDNode<"AlphaISD::LO",
                     SDTypeProfile<1, 2, [SDTCisInt<0>, SDTCisSameAs<0, 1>,
                                          SDTCisVT<2, i64>]>>;

/// The byte manipulation instructions, for the byte and word accesses of
/// CPUs without BWX. Operand 1 is the address of the byte.
def Alphaextbl : SDNode<"AlphaISD::EXTBL", SDTIntBinOp>;
def Alphaextwl : SDNode<"AlphaISD::EXTWL", SDTIntBinOp>;
def Alphainsbl : SDNode<"AlphaISD::INSBL", SDTIntBinOp>;
def Alphainswl : SDNode<"AlphaISD::INSWL", SDTIntBinOp>;
def Alphamskbl : SDNode<"AlphaISD::MSKBL", SDTIntBinOp>;
def Alphamskwl : SDNode<"AlphaISD::MSKWL", SDTIntBinOp>;

/// The floating-point compares. The result is 2.0 for true and 0.0 for
/// false, in a floating-point register. The operands are f32 or f64 values,
/// because the registers hold f32 values in the T format.
def SDT_AlphaFCmp : SDTypeProfile<1, 2, [SDTCisVT<0, f64>, SDTCisFP<1>,
                                         SDTCisSameAs<1, 2>]>;
def Alphafcmpeq : SDNode<"AlphaISD::FCMPEQ", SDT_AlphaFCmp>;
def Alphafcmplt : SDNode<"AlphaISD::FCMPLT", SDT_AlphaFCmp>;
def Alphafcmple : SDNode<"AlphaISD::FCMPLE", SDT_AlphaFCmp>;
def Alphafcmpun : SDNode<"AlphaISD::FCMPUN", SDT_AlphaFCmp>;

/// A floating-point select on a compare result: operand 1 if operand 0 is
/// not zero (FSELNE) or zero (FSELEQ), else operand 2.
def SDT_AlphaFSel : SDTypeProfile<1, 3, [SDTCisFP<0>, SDTCisVT<1, f64>,
                                         SDTCisSameAs<0, 2>,
                                         SDTCisSameAs<0, 3>]>;
def Alphafselne : SDNode<"AlphaISD::FSELNE", SDT_AlphaFSel>;
def Alphafseleq : SDNode<"AlphaISD::FSELEQ", SDT_AlphaFSel>;

/// A branch on a compare result: if it is not zero (FBRNE) or zero (FBREQ).
def SDT_AlphaFBr : SDTypeProfile<0, 2, [SDTCisVT<0, f64>,
                                        SDTCisVT<1, OtherVT>]>;
def Alphafbrne : SDNode<"AlphaISD::FBRNE", SDT_AlphaFBr, [SDNPHasChain]>;
def Alphafbreq : SDNode<"AlphaISD::FBREQ", SDT_AlphaFBr, [SDNPHasChain]>;

/// The moves between the register files, for CPUs with FIX. Without FIX,
/// the lowering moves the bits through a stack slot.
def Alphaitof : SDNode<"AlphaISD::ITOF",
                       SDTypeProfile<1, 1, [SDTCisVT<0, f64>,
                                            SDTCisVT<1, i64>]>>;
def Alphaftoi : SDNode<"AlphaISD::FTOI",
                       SDTypeProfile<1, 1, [SDTCisVT<0, i64>,
                                            SDTCisVT<1, f64>]>>;

/// The conversions: a quadword integer in a floating-point register to f32
/// or f64 (CVTQ), and an f32 or f64 value to a quadword integer, rounded
/// toward zero (CVTTQ).
def Alphacvtq : SDNode<"AlphaISD::CVTQ",
                       SDTypeProfile<1, 1, [SDTCisFP<0>, SDTCisVT<1, f64>]>>;
def Alphacvttq : SDNode<"AlphaISD::CVTTQ",
                        SDTypeProfile<1, 1, [SDTCisVT<0, f64>, SDTCisFP<1>]>>;

//===----------------------------------------------------------------------===//
// Operands and immediates
//===----------------------------------------------------------------------===//

/// Convert an immediate to an i64 target constant.
def AsI64 : SDNodeXForm<imm, [{
  return CurDAG->getTargetConstant(N->getSExtValue(), SDLoc(N), MVT::i64);
}]>;

/// The negative of an immediate, as an i64 target constant.
def NegI64 : SDNodeXForm<imm, [{
  return CurDAG->getTargetConstant(-N->getSExtValue(), SDLoc(N), MVT::i64);
}]>;

/// An 8-bit literal of an operate instruction. AsI64 makes the i64 target
/// constant that the instruction operand expects, also from an i32 value.
def immU8 : ImmLeaf<i64, [{ return isUInt<8>(Imm); }], AsI64>;
def immU8_32 : ImmLeaf<i32, [{ return isUInt<8>(Imm); }], AsI64>;
/// A value whose complement is an 8-bit literal, for BIC.
def NotI64 : SDNodeXForm<imm, [{
  return CurDAG->getTargetConstant(~N->getSExtValue(), SDLoc(N), MVT::i64);
}]>;
def immNotU8 : ImmLeaf<i64, [{ return isUInt<8>(~Imm); }], NotI64>;
def immNotU8_32 : ImmLeaf<i32, [{ return isUInt<8>(~Imm); }], NotI64>;
/// A negative value whose negative is an 8-bit literal.
def immNegU8 : ImmLeaf<i64, [{ return Imm < 0 && isUInt<8>(-Imm); }], NegI64>;
def immNegU8_32 : ImmLeaf<i32, [{ return Imm < 0 && isUInt<8>(-Imm); }],
                          NegI64>;
/// A signed 16-bit displacement, for LDA.
def immS16 : ImmLeaf<i64, [{ return isInt<16>(Imm); }], AsI64>;

/// A memory operand: a base register and a signed 16-bit displacement.
def AddrRI : ComplexPattern<iPTR, 2, "selectAddrRI", [frameindex], []>;

/// A pointer-sized immediate operand of a pseudo-instruction.
def ptrimm : Operand<iPTR>;

/// The target of a direct call: a symbol for a BRADDR relocation.
def calltarget : Operand<i64> {
  let EncoderMethod = "getBranchTargetOpValue";
  let PrintMethod = "printBranchTarget";
  let OperandType = "OPERAND_PCREL";
}

//===----------------------------------------------------------------------===//
// Code generator instructions
//===----------------------------------------------------------------------===//

let isCodeGenOnly = 1 in {
  let Defs = [R30], Uses = [R30], hasSideEffects = 1 in {
    def ADJCALLSTACKDOWN : Pseudo<(outs), (ins ptrimm:$amt1, ptrimm:$amt2),
                                  "# ADJCALLSTACKDOWN $amt1, $amt2",
                                  [(Alphacallseq_start timm:$amt1,
                                                       timm:$amt2)]>;
    def ADJCALLSTACKUP : Pseudo<(outs), (ins ptrimm:$amt1, ptrimm:$amt2),
                                "# ADJCALLSTACKUP $amt1, $amt2",
                                [(Alphacallseq_end timm:$amt1, timm:$amt2)]>;
  }

  let isCall = 1, Defs = [R26], hasSideEffects = 0, ra = 26 in
  def BSRcall : BForm<0x34, (outs), (ins calltarget:$disp), "bsr\tra, $disp">;

  let isCall = 1, Defs = [R26], Uses = [R27], hasSideEffects = 0, ra = 26,
      rb = 27, hint = 0 in
  def JSRcall : JForm<1, (outs), (ins), "jsr\tra, (t12), 0">;

  // The return. It does not read ra before register allocation, because
  // ra is a callee-saved register: the prologue saves it if the function
  // changes it. After register allocation, it becomes "ret zero, (ra), 1".
  let isReturn = 1, isTerminator = 1, isBarrier = 1, hasSideEffects = 0 in
  def RETURN : Pseudo<(outs), (ins), "# RETURN", []>;

  let isBranch = 1, isTerminator = 1, isBarrier = 1, hasSideEffects = 0,
      ra = 31 in
  def BRuncond : BForm<0x30, (outs), (ins brtarget:$disp), "br\t$disp">;

  let isBranch = 1, isIndirectBranch = 1, isTerminator = 1, isBarrier = 1,
      hasSideEffects = 0, ra = 31, hint = 0 in
  def JMPind : JForm<0, (outs), (ins GPRC:$rb), "jmp\tzero, (${rb}), 0">;
}

def : Pat<(Alphacall (i64 tglobaladdr:$dst)), (BSRcall tglobaladdr:$dst)>;
def : Pat<(Alphacall (i64 texternalsym:$dst)), (BSRcall texternalsym:$dst)>;
def : Pat<(Alphacallr), (JSRcall)>;
def : Pat<(Alpharet), (RETURN)>;
def : Pat<(br bb:$dst), (BRuncond bb:$dst)>;
def : Pat<(brind GPRC:$r), (JMPind GPRC:$r)>;

//===----------------------------------------------------------------------===//
// Addresses
//===----------------------------------------------------------------------===//

foreach vt = [i64, i32] in
  foreach sym = [tglobaladdr, texternalsym, tconstpool, tjumptable,
                 tblockaddress] in {
    def : Pat<(vt (Alphahi (i64 sym:$s))), (vt (LDAH sym:$s, (vt R31)))>;
    def : Pat<(vt (Alphalo vt:$hi, (i64 sym:$s))),
              (vt (LDA sym:$s, GPRC:$hi))>;
  }

//===----------------------------------------------------------------------===//
// Integer arithmetic
//===----------------------------------------------------------------------===//

/// Select \p node on values of type \p vt to the register and the literal
/// forms of the instruction \p inst.
multiclass BinPat<SDPatternOperator node, ValueType vt, string inst,
                  ImmLeaf lit> {
  def : Pat<(vt (node vt:$a, vt:$b)),
            (!cast<Instruction>(inst # "r") GPRC:$a, GPRC:$b)>;
  def : Pat<(vt (node vt:$a, lit:$b)),
            (!cast<Instruction>(inst # "i") GPRC:$a, (i64 (AsI64 $b)))>;
}

// 64-bit operations.
defm : BinPat<add, i64, "ADDQ", immU8>;
defm : BinPat<sub, i64, "SUBQ", immU8>;
defm : BinPat<mul, i64, "MULQ", immU8>;
defm : BinPat<mulhu, i64, "UMULH", immU8>;
defm : BinPat<and, i64, "AND", immU8>;
defm : BinPat<or, i64, "BIS", immU8>;
defm : BinPat<xor, i64, "XOR", immU8>;
defm : BinPat<shl, i64, "SLL", immU8>;
defm : BinPat<srl, i64, "SRL", immU8>;
defm : BinPat<sra, i64, "SRA", immU8>;

// 32-bit operations. The L forms sign-extend the result.
defm : BinPat<add, i32, "ADDL", immU8_32>;
defm : BinPat<sub, i32, "SUBL", immU8_32>;
defm : BinPat<mul, i32, "MULL", immU8_32>;
defm : BinPat<and, i32, "AND", immU8_32>;
defm : BinPat<or, i32, "BIS", immU8_32>;
defm : BinPat<xor, i32, "XOR", immU8_32>;

// Add a small negative value with a subtract.
def : Pat<(add i64:$a, immNegU8:$b), (SUBQi GPRC:$a, (i64 (NegI64 $b)))>;
def : Pat<(add i32:$a, immNegU8_32:$b), (SUBLi GPRC:$a, (i64 (NegI64 $b)))>;
// Add a 16-bit value with LDA.
def : Pat<(add i64:$a, immS16:$b), (LDA (i64 (AsI64 $b)), GPRC:$a)>;

// The operations with a complemented operand.
def : Pat<(and i64:$a, (not i64:$b)), (BICr GPRC:$a, GPRC:$b)>;
def : Pat<(or i64:$a, (not i64:$b)), (ORNOTr GPRC:$a, GPRC:$b)>;
def : Pat<(xor i64:$a, (not i64:$b)), (EQVr GPRC:$a, GPRC:$b)>;
def : Pat<(and i32:$a, (not i32:$b)), (BICr GPRC:$a, GPRC:$b)>;
def : Pat<(and i64:$a, immNotU8:$b), (BICi GPRC:$a, (i64 (NotI64 $b)))>;
def : Pat<(and i32:$a, immNotU8_32:$b), (BICi GPRC:$a, (i64 (NotI64 $b)))>;
def : Pat<(or i32:$a, (not i32:$b)), (ORNOTr GPRC:$a, GPRC:$b)>;
def : Pat<(xor i32:$a, (not i32:$b)), (EQVr GPRC:$a, GPRC:$b)>;

// Scaled adds and subtracts.
def : Pat<(add (shl i64:$a, (i64 2)), i64:$b), (S4ADDQr GPRC:$a, GPRC:$b)>;
def : Pat<(add (shl i64:$a, (i64 3)), i64:$b), (S8ADDQr GPRC:$a, GPRC:$b)>;
def : Pat<(sub (shl i64:$a, (i64 2)), i64:$b), (S4SUBQr GPRC:$a, GPRC:$b)>;
def : Pat<(sub (shl i64:$a, (i64 3)), i64:$b), (S8SUBQr GPRC:$a, GPRC:$b)>;
def : Pat<(add (shl i32:$a, (i32 2)), i32:$b), (S4ADDLr GPRC:$a, GPRC:$b)>;
def : Pat<(add (shl i32:$a, (i32 3)), i32:$b), (S8ADDLr GPRC:$a, GPRC:$b)>;

// 32-bit shifts. The shift amount of an i32 shift is an i32 value. Shift
// the 64-bit value, then sign-extend the result. A logical right shift
// first clears the high 32 bits.
def : Pat<(shl i32:$a, i32:$b),
          (ADDLr (i64 R31), (i64 (SLLr GPRC:$a, GPRC:$b)))>;
def : Pat<(shl i32:$a, immU8_32:$b),
          (ADDLr (i64 R31), (i64 (SLLi GPRC:$a, (i64 (AsI64 $b)))))>;
def : Pat<(srl i32:$a, i32:$b),
          (ADDLr (i64 R31), (i64 (SRLr (i64 (ZAPNOTi GPRC:$a, 15)), GPRC:$b)))>;
// A logical right shift of 1 to 31 bits gives a value below 2^31. That
// value is already sign-extended.
def immShift32 : ImmLeaf<i32, [{ return Imm > 0 && Imm < 32; }], AsI64>;
def : Pat<(srl i32:$a, immShift32:$b),
          (SRLi (i64 (ZAPNOTi GPRC:$a, 15)), (i64 (AsI64 $b)))>;
def : Pat<(sra i32:$a, i32:$b), (SRAr GPRC:$a, GPRC:$b)>;
def : Pat<(sra i32:$a, immU8_32:$b), (SRAi GPRC:$a, (i64 (AsI64 $b)))>;

// Conversions between i32 and i64.
def : Pat<(i64 (sext i32:$a)), (COPY_TO_REGCLASS GPRC:$a, GPRC)>;
def : Pat<(i64 (anyext i32:$a)), (COPY_TO_REGCLASS GPRC:$a, GPRC)>;
def : Pat<(i64 (zext i32:$a)), (ZAPNOTi GPRC:$a, 15)>;
def : Pat<(i32 (trunc i64:$a)), (ADDLr (i64 R31), GPRC:$a)>;
// A value that is sign-extended from 32 bits or less needs no instruction.
def : Pat<(i32 (trunc (assertsext i64:$a))), (COPY_TO_REGCLASS GPRC:$a, GPRC)>;
def : Pat<(sext_inreg i64:$a, i32), (ADDLr (i64 R31), GPRC:$a)>;
def : Pat<(and i64:$a, 0xffffffff), (ZAPNOTi GPRC:$a, 15)>;
def : Pat<(and i64:$a, 0xffff), (ZAPNOTi GPRC:$a, 3)>;

let Predicates = [HasBWX] in {
  def : Pat<(sext_inreg i64:$a, i8), (SEXTBr GPRC:$a)>;
  def : Pat<(sext_inreg i64:$a, i16), (SEXTWr GPRC:$a)>;
  def : Pat<(sext_inreg i32:$a, i8), (SEXTBr GPRC:$a)>;
  def : Pat<(sext_inreg i32:$a, i16), (SEXTWr GPRC:$a)>;
}

let Predicates = [HasCIX] in {
  def : Pat<(i64 (ctpop i64:$a)), (CTPOPr GPRC:$a)>;
  def : Pat<(i64 (ctlz i64:$a)), (CTLZr GPRC:$a)>;
  def : Pat<(i64 (cttz i64:$a)), (CTTZr GPRC:$a)>;
}

// The byte manipulation nodes.
def : Pat<(Alphaextbl i64:$a, i64:$b), (EXTBLr GPRC:$a, GPRC:$b)>;
def : Pat<(Alphaextwl i64:$a, i64:$b), (EXTWLr GPRC:$a, GPRC:$b)>;
def : Pat<(Alphainsbl i64:$a, i64:$b), (INSBLr GPRC:$a, GPRC:$b)>;
def : Pat<(Alphainswl i64:$a, i64:$b), (INSWLr GPRC:$a, GPRC:$b)>;
def : Pat<(Alphamskbl i64:$a, i64:$b), (MSKBLr GPRC:$a, GPRC:$b)>;
def : Pat<(Alphamskwl i64:$a, i64:$b), (MSKWLr GPRC:$a, GPRC:$b)>;

//===----------------------------------------------------------------------===//
// Compares, selects and branches
//===----------------------------------------------------------------------===//

/// Select the compares of values of type \p vt. The result is 0 or 1 in an
/// i64 register.
multiclass CmpPats<ValueType vt, ImmLeaf lit> {
  def : Pat<(i64 (seteq vt:$a, vt:$b)), (CMPEQr GPRC:$a, GPRC:$b)>;
  def : Pat<(i64 (seteq vt:$a, lit:$b)), (CMPEQi GPRC:$a, (i64 (AsI64 $b)))>;
  def : Pat<(i64 (setne vt:$a, vt:$b)),
            (XORi (i64 (CMPEQr GPRC:$a, GPRC:$b)), 1)>;
  def : Pat<(i64 (setne vt:$a, lit:$b)),
            (CMPULTr (i64 R31), (i64 (XORi GPRC:$a, (i64 (AsI64 $b)))))>;
  def : Pat<(i64 (setlt vt:$a, vt:$b)), (CMPLTr GPRC:$a, GPRC:$b)>;
  def : Pat<(i64 (setlt vt:$a, lit:$b)), (CMPLTi GPRC:$a, (i64 (AsI64 $b)))>;
  def : Pat<(i64 (setle vt:$a, vt:$b)), (CMPLEr GPRC:$a, GPRC:$b)>;
  def : Pat<(i64 (setle vt:$a, lit:$b)), (CMPLEi GPRC:$a, (i64 (AsI64 $b)))>;
  def : Pat<(i64 (setgt vt:$a, vt:$b)), (CMPLTr GPRC:$b, GPRC:$a)>;
  def : Pat<(i64 (setge vt:$a, vt:$b)), (CMPLEr GPRC:$b, GPRC:$a)>;
  def : Pat<(i64 (setult vt:$a, vt:$b)), (CMPULTr GPRC:$a, GPRC:$b)>;
  def : Pat<(i64 (setult vt:$a, lit:$b)), (CMPULTi GPRC:$a, (i64 (AsI64 $b)))>;
  def : Pat<(i64 (setule vt:$a, vt:$b)), (CMPULEr GPRC:$a, GPRC:$b)>;
  def : Pat<(i64 (setule vt:$a, lit:$b)), (CMPULEi GPRC:$a, (i64 (AsI64 $b)))>;
  def : Pat<(i64 (setugt vt:$a, vt:$b)), (CMPULTr GPRC:$b, GPRC:$a)>;
  def : Pat<(i64 (setuge vt:$a, vt:$b)), (CMPULEr GPRC:$b, GPRC:$a)>;

  // A compare with zero becomes the condition of the branch.
  def : Pat<(brcond (i64 (seteq vt:$a, 0)), bb:$d), (BEQ GPRC:$a, bb:$d)>;
  def : Pat<(brcond (i64 (setne vt:$a, 0)), bb:$d), (BNE GPRC:$a, bb:$d)>;
  def : Pat<(brcond (i64 (setlt vt:$a, 0)), bb:$d), (BLT GPRC:$a, bb:$d)>;
  def : Pat<(brcond (i64 (setle vt:$a, 0)), bb:$d), (BLE GPRC:$a, bb:$d)>;
  def : Pat<(brcond (i64 (setgt vt:$a, 0)), bb:$d), (BGT GPRC:$a, bb:$d)>;
  def : Pat<(brcond (i64 (setge vt:$a, 0)), bb:$d), (BGE GPRC:$a, bb:$d)>;
  def : Pat<(brcond (i64 (seteq vt:$a, vt:$b)), bb:$d),
            (BNE (i64 (CMPEQr GPRC:$a, GPRC:$b)), bb:$d)>;
  def : Pat<(brcond (i64 (setne vt:$a, vt:$b)), bb:$d),
            (BEQ (i64 (CMPEQr GPRC:$a, GPRC:$b)), bb:$d)>;

  // A select with a condition in a register.
  def : Pat<(vt (select i64:$c, vt:$t, vt:$f)),
            (CMOVNEr GPRC:$c, GPRC:$t, GPRC:$f)>;
}

// A compare with zero: "cmpult zero, a" is 1 if a is not zero.
let AddedComplexity = 10 in {
  def : Pat<(i64 (setne i64:$a, 0)), (CMPULTr (i64 R31), GPRC:$a)>;
  def : Pat<(i64 (setne i32:$a, 0)), (CMPULTr (i64 R31), GPRC:$a)>;
}

defm : CmpPats<i64, immU8>;
defm : CmpPats<i32, immU8_32>;

def : Pat<(brcond i64:$c, bb:$d), (BNE GPRC:$c, bb:$d)>;

//===----------------------------------------------------------------------===//
// Floating point
//===----------------------------------------------------------------------===//

// The floating-point registers hold an f32 value in the T format, so the
// T and the S instructions use the same registers.
def : Pat<(f64 (fadd f64:$a, f64:$b)), (ADDT F8RC:$a, F8RC:$b)>;
def : Pat<(f64 (fsub f64:$a, f64:$b)), (SUBT F8RC:$a, F8RC:$b)>;
def : Pat<(f64 (fmul f64:$a, f64:$b)), (MULT F8RC:$a, F8RC:$b)>;
def : Pat<(f64 (fdiv f64:$a, f64:$b)), (DIVT F8RC:$a, F8RC:$b)>;
def : Pat<(f32 (fadd f32:$a, f32:$b)), (ADDS F8RC:$a, F8RC:$b)>;
def : Pat<(f32 (fsub f32:$a, f32:$b)), (SUBS F8RC:$a, F8RC:$b)>;
def : Pat<(f32 (fmul f32:$a, f32:$b)), (MULS F8RC:$a, F8RC:$b)>;
def : Pat<(f32 (fdiv f32:$a, f32:$b)), (DIVS F8RC:$a, F8RC:$b)>;

foreach vt = [f64, f32] in {
  def : Pat<(vt (fneg vt:$a)), (CPYSN F8RC:$a, F8RC:$a)>;
  def : Pat<(vt (fabs vt:$a)), (CPYS (vt F31), F8RC:$a)>;
  def : Pat<(vt (fcopysign vt:$a, vt:$b)), (CPYS F8RC:$b, F8RC:$a)>;
}

// An f32 value is already in the T format.
def : Pat<(f64 (fpextend f32:$a)), (COPY_TO_REGCLASS F8RC:$a, F8RC)>;
def : Pat<(f32 (fpround f64:$a)), (CVTTS F8RC:$a)>;

// Zero is f31.
def fpimm0 : PatLeaf<(fpimm), [{ return N->isPosZero(); }]>;
def : Pat<(f64 fpimm0), (COPY_TO_REGCLASS (f64 F31), F8RC)>;
def : Pat<(f32 fpimm0), (COPY_TO_REGCLASS (f32 F31), F8RC)>;

// The compares use the /SU forms, so that a compare with a NaN does not
// trap without a software completion handler.
foreach vt = [f64, f32] in {
  def : Pat<(Alphafcmpeq vt:$a, vt:$b), (CMPTEQSU F8RC:$a, F8RC:$b)>;
  def : Pat<(Alphafcmplt vt:$a, vt:$b), (CMPTLTSU F8RC:$a, F8RC:$b)>;
  def : Pat<(Alphafcmple vt:$a, vt:$b), (CMPTLESU F8RC:$a, F8RC:$b)>;
  def : Pat<(Alphafcmpun vt:$a, vt:$b), (CMPTUNSU F8RC:$a, F8RC:$b)>;
  def : Pat<(vt (Alphafselne f64:$c, vt:$t, vt:$f)),
            (FCMOVNE F8RC:$c, F8RC:$t, F8RC:$f)>;
  def : Pat<(vt (Alphafseleq f64:$c, vt:$t, vt:$f)),
            (FCMOVEQ F8RC:$c, F8RC:$t, F8RC:$f)>;
  def : Pat<(f64 (Alphacvttq vt:$a)), (CVTTQC F8RC:$a)>;
}
def : Pat<(Alphafbrne f64:$c, bb:$d), (FBNE F8RC:$c, bb:$d)>;
def : Pat<(Alphafbreq f64:$c, bb:$d), (FBEQ F8RC:$c, bb:$d)>;
def : Pat<(f64 (Alphacvtq f64:$a)), (CVTQT F8RC:$a)>;
def : Pat<(f32 (Alphacvtq f64:$a)), (CVTQS F8RC:$a)>;

let Predicates = [HasFIX] in {
  def : Pat<(Alphaitof i64:$a), (ITOFT GPRC:$a)>;
  def : Pat<(Alphaftoi f64:$a), (FTOIT F8RC:$a)>;
  def : Pat<(f64 (fsqrt f64:$a)), (SQRTTSU F8RC:$a)>;
  def : Pat<(f32 (fsqrt f32:$a)), (SQRTSSU F8RC:$a)>;
}

//===----------------------------------------------------------------------===//
// Loads and stores
//===----------------------------------------------------------------------===//

/// Select a load of type \p vt with the instruction \p inst.
class LoadPat<PatFrag op, ValueType vt, Instruction inst>
    : Pat<(vt (op (AddrRI (iPTR GPRC:$rb), (i64 s16imm:$disp)))),
          (inst s16imm:$disp, GPRC:$rb)>;

/// Select a store of type \p vt with the instruction \p inst.
class StorePat<PatFrag op, ValueType vt, Instruction inst>
    : Pat<(op vt:$v, (AddrRI (iPTR GPRC:$rb), (i64 s16imm:$disp))),
          (inst GPRC:$v, s16imm:$disp, GPRC:$rb)>;

def : LoadPat<load, i64, LDQ>;
def : LoadPat<load, i32, LDL>;
def : LoadPat<sextloadi32, i64, LDL>;
def : LoadPat<extloadi32, i64, LDL>;
def : Pat<(i64 (zextloadi32 (AddrRI (iPTR GPRC:$rb), (i64 s16imm:$disp)))),
          (ZAPNOTi (i64 (LDL s16imm:$disp, GPRC:$rb)), 15)>;
def : StorePat<store, i64, STQ>;
def : StorePat<store, i32, STL>;
def : StorePat<truncstorei32, i64, STL>;

// A load from an address with the low three bits cleared.
// LDQ_U and STQ_U ignore the low three bits of the address, so the AND
// needs no instruction.
let AddedComplexity = 10 in {
  def : Pat<(i64 (load (and i64:$a, -8))), (LDQ_U 0, GPRC:$a)>;
  def : Pat<(i64 (load (and i32:$a, -8))), (LDQ_U 0, GPRC:$a)>;
  def : Pat<(store i64:$v, (and i64:$a, -8)), (STQ_U GPRC:$v, 0, GPRC:$a)>;
  def : Pat<(store i64:$v, (and i32:$a, -8)), (STQ_U GPRC:$v, 0, GPRC:$a)>;
}

let Predicates = [HasBWX] in {
  foreach vt = [i64, i32] in {
    def : LoadPat<zextloadi8, vt, LDBU>;
    def : LoadPat<extloadi8, vt, LDBU>;
    def : LoadPat<zextloadi16, vt, LDWU>;
    def : LoadPat<extloadi16, vt, LDWU>;
    def : Pat<(vt (sextloadi8 (AddrRI (iPTR GPRC:$rb), (i64 s16imm:$disp)))),
              (SEXTBr (i64 (LDBU s16imm:$disp, GPRC:$rb)))>;
    def : Pat<(vt (sextloadi16 (AddrRI (iPTR GPRC:$rb), (i64 s16imm:$disp)))),
              (SEXTWr (i64 (LDWU s16imm:$disp, GPRC:$rb)))>;
    def : StorePat<truncstorei8, vt, STB>;
    def : StorePat<truncstorei16, vt, STW>;
  }
}

// Floating-point loads and stores. LDS converts the S format to the T
// format, and STS converts it back.
def : LoadPat<load, f64, LDT>;
def : LoadPat<load, f32, LDS>;
class FPStorePat<ValueType vt, Instruction inst>
    : Pat<(store vt:$v, (AddrRI (iPTR GPRC:$rb), (i64 s16imm:$disp))),
          (inst F8RC:$v, s16imm:$disp, GPRC:$rb)>;
def : FPStorePat<f64, STT>;
def : FPStorePat<f32, STS>;

//===----------------------------------------------------------------------===//
// Atomic operations
//===----------------------------------------------------------------------===//

// AtomicExpand puts a fence before and after each atomic operation that
// needs one, and turns each read-modify-write operation into a
// compare-and-swap loop. Thus the atomic loads and stores are ordinary
// loads and stores, and a fence is MB.
def : Pat<(atomic_fence timm, timm), (MB)>;

def : LoadPat<atomic_load_nonext_32, i32, LDL>;
def : LoadPat<atomic_load_nonext_64, i64, LDQ>;
def : StorePat<atomic_store_32, i32, STL>;
def : StorePat<atomic_store_64, i64, STQ>;

let Predicates = [HasBWX] in {
  def : LoadPat<atomic_load_zext_8, i32, LDBU>;
  def : LoadPat<atomic_load_aext_8, i32, LDBU>;
  def : LoadPat<atomic_load_zext_16, i32, LDWU>;
  def : LoadPat<atomic_load_aext_16, i32, LDWU>;
  def : Pat<(i32 (atomic_load_sext_8 (AddrRI (iPTR GPRC:$rb),
                                              (i64 s16imm:$disp)))),
            (SEXTBr (i64 (LDBU s16imm:$disp, GPRC:$rb)))>;
  def : Pat<(i32 (atomic_load_sext_16 (AddrRI (iPTR GPRC:$rb),
                                               (i64 s16imm:$disp)))),
            (SEXTWr (i64 (LDWU s16imm:$disp, GPRC:$rb)))>;
  def : StorePat<atomic_store_8, i32, STB>;
  def : StorePat<atomic_store_16, i32, STW>;
}

/// A compare-and-swap of a longword or a quadword. AlphaExpandAtomicPseudo
/// turns it into a LDx_L and STx_C loop after register allocation, so no
/// spill code goes between the two. The loop uses at as a scratch
/// register.
let hasSideEffects = 1, mayLoad = 1, mayStore = 1, Defs = [R28],
    Constraints = "@earlyclobber $dst" in
class CmpSwapPseudo<ValueType vt, PatFrag op>
    : Pseudo<(outs GPRC:$dst), (ins GPRC:$ptr, GPRC:$cmp, GPRC:$new), "",
             [(set vt:$dst, (op iPTR:$ptr, vt:$cmp, vt:$new))]>;

def CMPXCHG32 : CmpSwapPseudo<i32, atomic_cmp_swap_i32>;
def CMPXCHG64 : CmpSwapPseudo<i64, atomic_cmp_swap_i64>;
