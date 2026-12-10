$(BUILD_DIR)kernel/drv/fpl/exCOM.o: $(SRC_DIR)kernel/drv/fpl/exCOM.cpp
$(BUILD_DIR)kernel/drv/fpl/MZ.o: $(SRC_DIR)kernel/drv/fpl/MZ.cpp
$(BUILD_DIR)kernel/drv/fpl/exMZ.o: $(SRC_DIR)kernel/drv/fpl/exMZ.cpp

OBJ += \
	$(BUILD_DIR)kernel/drv/fpl/MZ.o\
	$(BUILD_DIR)kernel/drv/fpl/exCOM.o\
	$(BUILD_DIR)kernel/drv/fpl/exMZ.o