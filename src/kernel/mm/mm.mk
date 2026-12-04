$(BUILD_DIR)kernel/mm/phy.o: $(SRC_DIR)kernel/mm/phy_exp.cpp
$(BUILD_DIR)kernel/mm/phy_r.o: $(SRC_DIR)kernel/mm/phy_r.rs
$(BUILD_DIR)kernel/mm/mm.o: $(SRC_DIR)kernel/mm/mm_exp.cpp
$(BUILD_DIR)kernel/mm/imm.o: $(SRC_DIR)kernel/mm/imm.cpp
$(BUILD_DIR)kernel/mm/krnlheap.o: $(SRC_DIR)kernel/mm/krnlheap.cpp

OBJ += \
	$(BUILD_DIR)kernel/mm/phy.o\
	$(BUILD_DIR)kernel/mm/phy_r.o\
	$(BUILD_DIR)kernel/mm/imm.o\
	$(BUILD_DIR)kernel/mm/mm.o\
	$(BUILD_DIR)kernel/mm/krnlheap.o