add_llvm_component_group(SuperH)

set(LLVM_TARGET_DEFINITIONS SuperH.td)

llvm_tablegen(SuperHGenAsmMatcher.inc         -gen-asm-matcher)
llvm_tablegen(SuperHGenAsmWriter.inc          -gen-asm-writer)
llvm_tablegen(SuperHGenDAGISel.inc            -gen-dag-isel)
llvm_tablegen(SuperHGenCallingConv.inc        -gen-callingconv)
llvm_tablegen(SuperHGenDisassemblerTables.inc -gen-disassembler)
llvm_tablegen(SuperHGenRegisterInfo.inc       -gen-register-info)
llvm_tablegen(SuperHGenInstrInfo.inc          -gen-instr-info)
llvm_tablegen(SuperHGenMCCodeEmitter.inc      -gen-emitter)
llvm_tablegen(SuperHGenSDNodeInfo.inc         -gen-sd-node-info -sdnode-namespace=SHISD)
llvm_tablegen(SuperHGenSubtargetInfo.inc      -gen-subtarget)

add_public_tablegen_target(SuperHCommonTableGen)

add_llvm_target(SuperHCodeGen
  SuperHAsmPrinter.cpp
  SuperHConstantIslandPass.cpp
  SuperHConstantPoolValue.cpp
  SuperHDelaySlotFiller.cpp
  SuperHFixedRegs.cpp
  SuperHFPSCRMode.cpp
  SuperHFrameLowering.cpp
  SuperHFrameLoweringSHmedia.cpp
  SuperHISelDAGToDAG.cpp
  SuperHISelLowering.cpp
  SuperHISelLoweringSHmedia.cpp
  SuperHInstrInfo.cpp
  SuperHInstrInfoSHmedia.cpp
  SuperHMachineFunctionInfo.cpp
  SuperHMCInstLower.cpp
  SuperHRegisterInfo.cpp
  SuperHSelectionDAGInfo.cpp
  SuperHSubtarget.cpp
  SuperHTargetLoads.cpp
  SuperHTargetMachine.cpp

  LINK_COMPONENTS
  Analysis
  AsmPrinter
  CodeGen
  CodeGenTypes
  Core
  MC
  SelectionDAG
  SuperHDesc
  SuperHInfo
  Support
  Target
  TargetParser
  TransformUtils

  ADD_TO_COMPONENT
  SuperH
  )

add_subdirectory(AsmParser)
add_subdirectory(Disassembler)
add_subdirectory(MCTargetDesc)
add_subdirectory(TargetInfo)