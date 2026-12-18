add_llvm_component_group(Alpha)

# The Alpha target for Windows NT 3.1 to 4.0 on DEC Alpha: the MC layer
# (assembler, disassembler and COFF writer) and the code generator.

set(LLVM_TARGET_DEFINITIONS Alpha.td)

llvm_tablegen(AlphaGenAsmMatcher.inc -gen-asm-matcher)
llvm_tablegen(AlphaGenAsmWriter.inc -gen-asm-writer)
llvm_tablegen(AlphaGenCallingConv.inc -gen-callingconv)
llvm_tablegen(AlphaGenDAGISel.inc -gen-dag-isel)
llvm_tablegen(AlphaGenDisassemblerTables.inc -gen-disassembler)
llvm_tablegen(AlphaGenInstrInfo.inc -gen-instr-info)
llvm_tablegen(AlphaGenMCCodeEmitter.inc -gen-emitter)
llvm_tablegen(AlphaGenRegisterInfo.inc -gen-register-info)
llvm_tablegen(AlphaGenSDNodeInfo.inc -gen-sd-node-info -sdnode-namespace=AlphaISD)
llvm_tablegen(AlphaGenSubtargetInfo.inc -gen-subtarget)

add_public_tablegen_target(AlphaCommonTableGen)

add_llvm_target(AlphaCodeGen
  AlphaAsmPrinter.cpp
  AlphaExpandAtomicPseudo.cpp
  AlphaFrameLowering.cpp
  AlphaISelDAGToDAG.cpp
  AlphaISelLowering.cpp
  AlphaInstrInfo.cpp
  AlphaMachineFunctionInfo.cpp
  AlphaRegisterInfo.cpp
  AlphaSelectionDAGInfo.cpp
  AlphaSubtarget.cpp
  AlphaTargetMachine.cpp

  LINK_COMPONENTS
  Analysis
  AsmPrinter
  AlphaDesc
  AlphaInfo
  CodeGen
  CodeGenTypes
  Core
  MC
  SelectionDAG
  Support
  Target
  TargetParser

  ADD_TO_COMPONENT
  Alpha
  )

add_subdirectory(AsmParser)
add_subdirectory(Disassembler)
add_subdirectory(MCTargetDesc)
add_subdirectory(TargetInfo)
