x86BR = $(BUILD_DIR)kernel/arch/x86/
x86SR = $(SRC_DIR)kernel/arch/x86/

include $(x86SR)cpu/cpu.mk
include $(x86SR)start/start.mk
include $(x86SR)sche/sche.mk
include $(x86SR)imm/imm.mk