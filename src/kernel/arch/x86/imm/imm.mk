$(x86BR)imm/imm.o: $(x86SR)imm/imm.cpp
$(x86BR)imm/paging.o: $(x86SR)imm/paging.cpp
$(x86BR)imm/raw.o: $(x86SR)imm/raw.cpp
$(x86BR)imm/segment.o: $(x86SR)imm/segment.cpp

OBJ += \
	$(x86BR)imm/imm.o\
	$(x86BR)imm/raw.o\
	$(x86BR)imm/segment.o\
	$(x86BR)imm/paging.o