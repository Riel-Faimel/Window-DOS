$(BUILD_DIR)kernel/drv/net/r8169/r8169.o: $(SRC_DIR)kernel/drv/net/r8169/r8169.cpp
$(BUILD_DIR)kernel/drv/net/r8169/r8169_irq.o: $(SRC_DIR)kernel/drv/net/r8169/r8169_irq.asm

OBJ += \
	$(BUILD_DIR)kernel/drv/net/r8169/r8169.o \
	$(BUILD_DIR)kernel/drv/net/r8169/r8169_irq.o
