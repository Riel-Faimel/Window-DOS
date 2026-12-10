$(BUILD_DIR)kernel/drv/net/net.o: $(SRC_DIR)kernel/drv/net/net.cpp

OBJ += \
	$(BUILD_DIR)kernel/drv/net/net.o

include $(SRC_DIR)kernel/drv/net/r8169/r8169.mk
