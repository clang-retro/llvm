add_llvm_component_group(IA64)

# The assembly parser (AsmParser) is written by hand: it reads the table in
# MCTargetDesc/IA64AsmTable.def, not a -gen-asm-matcher table. There is no
# disassembler yet.

set(LLVM_TARGET_DEFINITIONS IA64.td)

llvm_tablegen(IA64GenRegisterInfo.inc -gen-register-info)
llvm_tablegen(IA64GenInstrInfo.inc -gen-instr-info)
llvm_tablegen(IA64GenCallingConv.inc -gen-callingconv)
llvm_tablegen(IA64GenDAGISel.inc -gen-dag-isel)
llvm_tablegen(IA64GenAsmWriter.inc -gen-asm-writer)
llvm_tablegen(IA64GenSubtargetInfo.inc -gen-subtarget)
llvm_tablegen(IA64GenSearchableTables.inc -gen-searchable-tables)
llvm_tablegen(IA64GenSDNodeInfo.inc -gen-sd-node-info -sdnode-namespace=IA64ISD)

add_public_tablegen_target(IA64CommonTableGen)

add_llvm_target(IA64CodeGen
  IA64AsmPrinter.cpp
  IA64BranchHints.cpp
  IA64BundleOrder.cpp
  IA64Bundling.cpp
  IA64FrameLowering.cpp
  IA64ISelDAGToDAG.cpp
  IA64ISelLowering.cpp
  IA64InstrInfo.cpp
  IA64LoopExitMerge.cpp
  IA64LoopVersioning.cpp
  IA64MCInstLower.cpp
  IA64MachineFunctionInfo.cpp
  IA64RegisterInfo.cpp
  IA64RegionSchedule.cpp
  IA64RotatingExpander.cpp
  IA64SaveLoopCount.cpp
  IA64SplitStoreAddress.cpp
  IA64Speculate.cpp
  IA64SelectionDAGInfo.cpp
  IA64Subtarget.cpp
  IA64TargetMachine.cpp
  IA64TargetTransformInfo.cpp

  LINK_COMPONENTS
  Analysis
  AsmPrinter
  CodeGen
  CodeGenTypes
  Core
  MC
  Passes
  Scalar
  SelectionDAG
  Support
  Target
  TargetParser
  TransformUtils
  IA64Desc
  IA64Info

  ADD_TO_COMPONENT
  IA64
  )

add_subdirectory(AsmParser)
add_subdirectory(MCTargetDesc)
add_subdirectory(TargetInfo)
