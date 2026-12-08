$(x86BR)sche/context.o: $(x86SR)sche/context.cpp
# context_asm.asm %include 了 tcb.asm；Make 不会跟踪 include，必须显式写依赖
$(x86BR)sche/context_asm.o: $(x86SR)sche/context_asm.asm $(x86SR)sche/tcb.asm

OBJ += \
	$(x86BR)sche/context.o\
	$(x86BR)sche/context_asm.o
