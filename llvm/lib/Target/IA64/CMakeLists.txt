add_llvm_component_group(IA64)

# AsmParser, Disassembler and object emission (-gen-asm-matcher /
# -gen-disassembler / MCCodeEmitter / AsmBackend) are not implement yet
# (asm-output path only).

set(LLVM_TARGET_DEFINITIONS IA64.td)

llvm_tablegen(IA64GenRegisterInfo.inc -gen-register-info)
llvm_tablegen(IA64GenInstrInfo.inc -gen-instr-info)
llvm_tablegen(IA64GenCallingConv.inc -gen-callingconv)
llvm_tablegen(IA64GenDAGISel.inc -gen-dag-isel)
llvm_tablegen(IA64GenAsmWriter.inc -gen-asm-writer)
llvm_tablegen(IA64GenSubtargetInfo.inc -gen-subtarget)
llvm_tablegen(IA64GenSDNodeInfo.inc -gen-sd-node-info -sdnode-namespace=IA64ISD)

add_public_tablegen_target(IA64CommonTableGen)

add_llvm_target(IA64CodeGen
  IA64AsmPrinter.cpp
  IA64Bundling.cpp
  IA64FrameLowering.cpp
  IA64ISelDAGToDAG.cpp
  IA64ISelLowering.cpp
  IA64InstrInfo.cpp
  IA64MCInstLower.cpp
  IA64MachineFunctionInfo.cpp
  IA64RegisterInfo.cpp
  IA64SelectionDAGInfo.cpp
  IA64Subtarget.cpp
  IA64TargetMachine.cpp

  LINK_COMPONENTS
  AsmPrinter
  CodeGen
  CodeGenTypes
  Core
  MC
  SelectionDAG
  Support
  Target
  TargetParser
  IA64Desc
  IA64Info

  ADD_TO_COMPONENT
  IA64
  )

add_subdirectory(MCTargetDesc)
add_subdirectory(TargetInfo)
