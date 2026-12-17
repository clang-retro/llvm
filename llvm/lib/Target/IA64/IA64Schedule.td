//===-- IA64Schedule.td - IA-64 scheduling model -----------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The scheduling model of the Itanium 2 processor. The units and the
// latencies come from the public "Intel Itanium 2 Processor Reference Manual
// for Software Development and Optimization" (document 251110), section 2.2
// and tables 2-1 and 4-3. The latencies are the minimum values: an integer
// load hits the L1D, and a floating-point load hits the L2 (FP loads do not
// use the L1D).
//
// The processor issues up to two bundles (six instructions) in one cycle, in
// order. It has six ALUs (A-type instructions go to an M or an I port), four
// memory ports (M0 and M1 for loads, M2 and M3 for stores), two I ports, two
// F ports and three B ports.
//
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// Itanium 2 model
//===----------------------------------------------------------------------===//

def Itanium2Model : SchedMachineModel {
  let IssueWidth = 6;        // Two bundles in one cycle.
  let MicroOpBufferSize = 0; // In-order issue.
  let LoadLatency = 1;       // Integer load that hits the L1D.
  let MispredictPenalty = 6; // Table 2-8.
  let CompleteModel = 0;     // Pseudos have no scheduling data.
}

//===----------------------------------------------------------------------===//
// Functional units (issue ports)
//===----------------------------------------------------------------------===//

let SchedModel = Itanium2Model in {

def IA64PortM0 : ProcResource<1>;
def IA64PortM1 : ProcResource<1>;
def IA64PortM2 : ProcResource<1>;
def IA64PortM3 : ProcResource<1>;
def IA64PortI0 : ProcResource<1>;
def IA64PortI1 : ProcResource<1>;
def IA64PortF : ProcResource<2>;
def IA64PortB : ProcResource<3>;

def IA64PortLoad : ProcResGroup<[IA64PortM0, IA64PortM1]>;
def IA64PortStore : ProcResGroup<[IA64PortM2, IA64PortM3]>;
def IA64PortMem
    : ProcResGroup<[IA64PortM0, IA64PortM1, IA64PortM2, IA64PortM3]>;
def IA64PortInt : ProcResGroup<[IA64PortI0, IA64PortI1]>;
def IA64PortALU : ProcResGroup<[IA64PortM0, IA64PortM1, IA64PortM2, IA64PortM3,
                                IA64PortI0, IA64PortI1]>;

} // SchedModel = Itanium2Model

//===----------------------------------------------------------------------===//
// Operation classes
//===----------------------------------------------------------------------===//

def WriteIA64ALU : SchedWrite;     // A-type: add, logical ops, compares.
def WriteIA64Shift : SchedWrite;   // I-type with ALU latency: extr, dep, sxt.
def WriteIA64MM : SchedWrite;      // Multimedia: shr/shl by register, mix,
                                   // popcnt (I1-I9).
def WriteIA64MovL : SchedWrite;    // movl (L+X, I port).
def WriteIA64Load : SchedWrite;    // Integer load (M0, M1).
def WriteIA64FLoad : SchedWrite;   // FP load (M0, M1, from the L2).
def WriteIA64LdC : SchedWrite;     // Check load (ld.c) that hits the ALAT.
def WriteIA64Store : SchedWrite;   // Integer or FP store (M2, M3).
def WriteIA64Atomic : SchedWrite;  // cmpxchg.
def WriteIA64GetF : SchedWrite;    // getf (FR to GR).
def WriteIA64SetF : SchedWrite;    // setf (GR to FR).
def WriteIA64FMA : SchedWrite;     // Fmac: fma, fadd, fmpy, fcvt, xma, frcpa.
def WriteIA64FMisc : SchedWrite;   // Fmisc: fmerge (fmov, fneg), fcmp.
def WriteIA64AR : SchedWrite;      // Move to an AR or a BR, alloc, mf.
def WriteIA64PR : SchedWrite;      // Move to or from all of pr.
def WriteIA64Branch : SchedWrite;  // Branches, calls and returns.

let SchedModel = Itanium2Model in {

def : WriteRes<WriteIA64ALU, [IA64PortALU]> { let Latency = 1; }
def : WriteRes<WriteIA64Shift, [IA64PortInt]> { let Latency = 1; }
// A multimedia result is ready after 2 cycles for another multimedia
// operation and after 3 cycles for an ALU operation. Most consumers are ALU
// operations.
def : WriteRes<WriteIA64MM, [IA64PortInt]> { let Latency = 3; }
def : WriteRes<WriteIA64MovL, [IA64PortInt]> { let Latency = 1; }
def : WriteRes<WriteIA64Load, [IA64PortLoad]> { let Latency = 1; }
// M + 1 with M = 5 (L2 hit).
def : WriteRes<WriteIA64FLoad, [IA64PortLoad]> { let Latency = 6; }
// A check load that hits the ALAT gives its value with no latency (Itanium 2
// manual, table 4-1); the consumer is in the next instruction group.
def : WriteRes<WriteIA64LdC, [IA64PortLoad]> { let Latency = 1; }
def : WriteRes<WriteIA64Store, [IA64PortStore]> { let Latency = 1; }
// cmpxchg reads and writes the L1D. Use the L2 latency, because the manual
// gives no lower value.
def : WriteRes<WriteIA64Atomic, [IA64PortLoad]> { let Latency = 5; }
def : WriteRes<WriteIA64GetF, [IA64PortMem]> { let Latency = 5; }
def : WriteRes<WriteIA64SetF, [IA64PortMem]> { let Latency = 6; }
def : WriteRes<WriteIA64FMA, [IA64PortF]> { let Latency = 4; }
def : WriteRes<WriteIA64FMisc, [IA64PortF]> { let Latency = 4; }
// EC and LC accesses take 2 cycles; move_from_br and alloc take 2 cycles.
def : WriteRes<WriteIA64AR, [IA64PortMem]> { let Latency = 2; }
def : WriteRes<WriteIA64PR, [IA64PortInt]> { let Latency = 2; }
def : WriteRes<WriteIA64Branch, [IA64PortB]> { let Latency = 0; }

// A-type instructions: arithmetic, logical operations, compares, moves.
def : InstRW<[WriteIA64ALU], (instregex
  "^(ADD|ADD1|ADDIMM14|ADDIMM22|ADDL|ADDL_EA|ADDL_GA|ADDS|SUB|SUB1|SUBIMM8)(_P)?$",
  "^(AND|ANDCM|OR|XOR|pOR|SHLADD|MOV|MOVSIMM14|MOVSIMM22|CMOV|PMOV)(_P)?$",
  "^(CADDIMM22|TPCADDIMM22|TPCADDS)$", "^T?P?B?CMP(EQ|NE|GE|GT|LE|LT|IMM8)")>;
// The fixed shifts are extr and dep: one cycle, like the ALU.
def : InstRW<[WriteIA64Shift], (instregex
  "^(SHLI|SHRUI|SHRSI|DEPZ|EXTRU|SXT[124]|ZXT[124])(_P)?$")>;
def : InstRW<[WriteIA64MM], (instregex
  "^(SHL|SHRU|SHRS|POPCNT|MIX[124][LR])(_P)?$",
  "^(PADD|PSUB|PAVG|PCMP[124]|PMIN|PMAX|PMPY|PSAD|PSHL|PSHR|MUX)")>;
def : InstRW<[WriteIA64MovL], (instregex "^MOVL")>;
def : InstRW<[WriteIA64Load], (instregex "^LD[1248](_A|_SA|_S|_P)?$")>;
def : InstRW<[WriteIA64FLoad],
             (instregex "^LDF(4|8|E|_FILL)(_A|_SA|_S|_P)?$", "^LDF8I$")>;
def : InstRW<[WriteIA64LdC], (instregex "^LDF?[1248]_C$")>;
def : InstRW<[WriteIA64Store], (instregex "^ST[1248](_P)?$",
                                          "^STF(4|8|E|_SPILL)(_P)?$",
                                          "^STF8I$")>;
// Post-increment forms: the new address is ready after one cycle.
def : InstRW<[WriteIA64Load, WriteIA64ALU], (instregex "^LD[1248](_S)?_POST(_P)?$")>;
def : InstRW<[WriteIA64FLoad, WriteIA64ALU], (instregex "^LDF[48](_S)?_POST(_P)?$")>;
def : InstRW<[WriteIA64Store], (instregex "^STF?[1248]_POST(_P)?$")>;
def : InstRW<[WriteIA64Atomic], (instregex "^CMPXCHG")>;
def : InstRW<[WriteIA64Store], (instregex "^LFETCH")>;
// chk.s uses an M port. It does not wait: it only reads the NaT bit.
def : InstRW<[WriteIA64Store], (instregex "^CHK_S_[GF]R$")>;
def : InstRW<[WriteIA64GetF], (instregex "^GETF")>;
def : InstRW<[WriteIA64SetF], (instregex "^SETF")>;
def : InstRW<[WriteIA64FMA], (instregex
  "^T?C?F(N?MA|N?MS|ADD|SUB|MPY|NORM|CVT|RCPA)", "^XMA",
  "^FP(N?MA|MS|MPY)$", "^FPCVT")>;
def : InstRW<[WriteIA64FMisc], (instregex
  "^[PC]?FMOV(_P)?$", "^FABS(_P)?$", "^FNEG", "^FCMP",
  "^FP(ABS|NEG|MAX|MIN|MERGE|ACK|CMP)", "^FSWAP$")>;
def : InstRW<[WriteIA64AR], (instregex
  "^MOV_TO_(AR|BR)", "^MOV_FROM_AR", "^ALLOC$", "^MF$")>;
def : InstRW<[WriteIA64PR], (instregex
  "^(SPILL_ALL_PREDICATES_TO_GR|FILL_(ALL|ROTATING)_PREDICATES_FROM_GR)$",
  "^MOV_TO_PR_ROT_P16$")>;
def : InstRW<[WriteIA64Branch], (instregex "^BR", "^RET$", "^CLRRRB$")>;

} // SchedModel = Itanium2Model
