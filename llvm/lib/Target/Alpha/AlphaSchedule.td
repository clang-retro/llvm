//===-- AlphaSchedule.td - Alpha scheduling models ---------*- tablegen -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The scheduling models of the Alpha processors that run Windows NT: the
// 21064 (EV4), the 21164 (EV5) and the 21264 (EV6). One multiclass gives
// the instruction classes of all the models. Each model gives its units and
// its latencies (the results of the hardware reference manuals, for a hit
// in the first-level cache).
//
// The models are not complete (CompleteModel = 0): an instruction without a
// class has a latency of one clock.
//
//===----------------------------------------------------------------------===//

/// The latencies (in clocks) of one Alpha processor.
class AlphaLatencies<int load, int fpload, int shift, int cmov, int mull,
                     int mulq, int umulh, int fpop, int fdivs, int fdivt,
                     int sqrts, int sqrtt, int itof, int ftoi> {
  int Load = load;
  int FPLoad = fpload;
  int Shift = shift;
  int CMov = cmov;
  int MulL = mull;
  int MulQ = mulq;
  int UMulH = umulh;
  int FPOp = fpop;
  int FDivS = fdivs;
  int FDivT = fdivt;
  int SqrtS = sqrts;
  int SqrtT = sqrtt;
  int IToF = itof;
  int FToI = ftoi;
}

/// The instruction classes of the model M. Int, Mem and FP are the integer,
/// memory and floating-point units. FDiv is the divider, which is not
/// pipelined: a division keeps it for the full latency. The multiplier is
/// part of Int on all the processors.
multiclass AlphaSchedRW<SchedMachineModel M, AlphaLatencies L,
                        ProcResourceKind Int, ProcResourceKind Mem,
                        ProcResourceKind FP, ProcResourceKind FDiv,
                        int MulRelease> {
  let SchedModel = M in {
    def _ALU : SchedWriteRes<[Int]>;
    def _Shift : SchedWriteRes<[Int]> { let Latency = L.Shift; }
    def _CMov : SchedWriteRes<[Int]> { let Latency = L.CMov; }
    def _MulL : SchedWriteRes<[Int]> {
      let Latency = L.MulL;
      let ReleaseAtCycles = [MulRelease];
    }
    def _MulQ : SchedWriteRes<[Int]> {
      let Latency = L.MulQ;
      let ReleaseAtCycles = [MulRelease];
    }
    def _UMulH : SchedWriteRes<[Int]> {
      let Latency = L.UMulH;
      let ReleaseAtCycles = [MulRelease];
    }
    def _Load : SchedWriteRes<[Mem]> { let Latency = L.Load; }
    def _FPLoad : SchedWriteRes<[Mem]> { let Latency = L.FPLoad; }
    def _Store : SchedWriteRes<[Mem]>;
    def _FPOp : SchedWriteRes<[FP]> { let Latency = L.FPOp; }
    def _FDivS : SchedWriteRes<[FP, FDiv]> {
      let Latency = L.FDivS;
      let ReleaseAtCycles = [1, L.FDivS];
    }
    def _FDivT : SchedWriteRes<[FP, FDiv]> {
      let Latency = L.FDivT;
      let ReleaseAtCycles = [1, L.FDivT];
    }
    def _SqrtS : SchedWriteRes<[FP, FDiv]> {
      let Latency = L.SqrtS;
      let ReleaseAtCycles = [1, L.SqrtS];
    }
    def _SqrtT : SchedWriteRes<[FP, FDiv]> {
      let Latency = L.SqrtT;
      let ReleaseAtCycles = [1, L.SqrtT];
    }
    def _IToF : SchedWriteRes<[FP]> { let Latency = L.IToF; }
    def _FToI : SchedWriteRes<[Int]> { let Latency = L.FToI; }

    def : InstRW<[!cast<SchedWriteRes>(NAME # "_ALU")],
                 (instregex "^(ADD|SUB|S4ADD|S4SUB|S8ADD|S8SUB)[LQ]V?[ri]$",
                            "^CMP(EQ|LT|LE|ULT|ULE|BGE)[ri]$",
                            "^(AND|BIC|BIS|ORNOT|XOR|EQV)[ri]$",
                            "^LDAH?$")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_Shift")],
                 (instregex "^(SLL|SRL|SRA|ZAP|ZAPNOT)[ri]$",
                            "^(EXT|INS|MSK)[BWLQ][LH][ri]$",
                            "^SEXT[BW][ri]$", "^CT(POP|LZ|TZ)[ri]$")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_CMov")],
                 (instregex "^CMOV(EQ|NE|LT|GE|LE|GT|LBS|LBC)[ri]$")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_MulL")],
                 (instregex "^MULLV?[ri]$")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_MulQ")],
                 (instregex "^MULQV?[ri]$")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_UMulH")],
                 (instregex "^UMULH[ri]$")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_Load")],
                 (instregex "^LD(L|Q|BU|WU|Q_U|L_L|Q_L)$")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_FPLoad")],
                 (instregex "^LD[ST]$")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_Store")],
                 (instregex "^ST(L|Q|B|W|Q_U|S|T|L_C|Q_C)$")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_FPOp")],
                 (instregex "^(ADD|SUB|MUL)[ST][CMD]?$", "^CMPT",
                            "^CVT", "^CPYS", "^FCMOV")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_FDivS")],
                 (instregex "^DIVS[CMD]?$")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_FDivT")],
                 (instregex "^DIVT[CMD]?$")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_SqrtS")],
                 (instregex "^SQRTS")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_SqrtT")],
                 (instregex "^SQRTT")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_IToF")],
                 (instregex "^ITOF[ST]$")>;
    def : InstRW<[!cast<SchedWriteRes>(NAME # "_FToI")],
                 (instregex "^FTOI[ST]$")>;
  }
}

//===----------------------------------------------------------------------===//
// 21064 (EV4): two instructions in a clock, in order: one integer or
// memory instruction, and one floating-point or branch instruction. The
// multiplier is not pipelined.
//===----------------------------------------------------------------------===//

def EV4Model : SchedMachineModel {
  let IssueWidth = 2;
  let MicroOpBufferSize = 0;
  let LoadLatency = 3;
  let MispredictPenalty = 4;
  let CompleteModel = 0;
  let PostRAScheduler = 1;
}

let SchedModel = EV4Model in {
  def EV4EBox : ProcResource<1>; // The integer unit.
  def EV4ABox : ProcResource<1>; // The load and store unit.
  def EV4FBox : ProcResource<1>; // The floating-point unit.
  def EV4FDiv : ProcResource<1>; // The floating-point divider.
}

defm EV4 : AlphaSchedRW<EV4Model,
                        AlphaLatencies<3, 3, 2, 2, 21, 23, 23, 6, 34, 63,
                                       34, 63, 4, 4>,
                        EV4EBox, EV4ABox, EV4FBox, EV4FDiv, 19>;

//===----------------------------------------------------------------------===//
// 21164 (EV5): four instructions in a clock, in order: two integer pipes
// (E0 and E1, which also do the loads and stores) and two floating-point
// pipes (add and multiply).
//===----------------------------------------------------------------------===//

def EV5Model : SchedMachineModel {
  let IssueWidth = 4;
  let MicroOpBufferSize = 0;
  let LoadLatency = 2;
  let MispredictPenalty = 5;
  let CompleteModel = 0;
  let PostRAScheduler = 1;
}

let SchedModel = EV5Model in {
  def EV5EBox : ProcResource<2>; // E0 and E1.
  def EV5FBox : ProcResource<2>; // FA and FM.
  def EV5FDiv : ProcResource<1>;
}

defm EV5 : AlphaSchedRW<EV5Model,
                        AlphaLatencies<2, 3, 1, 2, 8, 12, 14, 4, 15, 22,
                                       15, 22, 4, 4>,
                        EV5EBox, EV5EBox, EV5FBox, EV5FDiv, 4>;

//===----------------------------------------------------------------------===//
// 21264 (EV6): four instructions in a clock, out of order: four integer
// pipes (two of them also do the loads and stores) and two floating-point
// pipes. The multiplier is pipelined.
//===----------------------------------------------------------------------===//

def EV6Model : SchedMachineModel {
  let IssueWidth = 4;
  let MicroOpBufferSize = 35; // The integer and floating-point queues.
  let LoadLatency = 3;
  let MispredictPenalty = 7;
  let CompleteModel = 0;
  let PostRAScheduler = 0;
}

let SchedModel = EV6Model in {
  def EV6EBox : ProcResource<4>; // U0, U1, L0 and L1.
  def EV6Mem : ProcResource<2>;  // L0 and L1.
  def EV6FBox : ProcResource<2>;
  def EV6FDiv : ProcResource<1>;
}

defm EV6 : AlphaSchedRW<EV6Model,
                        AlphaLatencies<3, 4, 1, 2, 7, 7, 7, 4, 12, 15, 18,
                                       33, 4, 3>,
                        EV6EBox, EV6Mem, EV6FBox, EV6FDiv, 1>;
