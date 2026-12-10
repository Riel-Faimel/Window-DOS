include $(SRC_DIR)kernel/drv/screen/screen.mk
include $(SRC_DIR)kernel/drv/com/com.mk
include $(SRC_DIR)kernel/drv/disk/disk.mk
include $(SRC_DIR)kernel/drv/fs/fs.mk
include $(SRC_DIR)kernel/drv/bus/PCI/pci.mk
include $(SRC_DIR)kernel/drv/net/net.mk
include $(SRC_DIR)kernel/drv/bus/USB/usb.mk
include $(SRC_DIR)kernel/drv/bus/ISA/isa.mk
include $(SRC_DIR)kernel/drv/ps2/ps2.mk
include $(SRC_DIR)kernel/drv/syscall/syscall.mk
include $(SRC_DIR)kernel/drv/fpl/fpl.mk

$(BUILD_DIR)kernel/drv/kmod.o: $(SRC_DIR)kernel/drv/kmod_exp.cpp

OBJ += \
	$(BUILD_DIR)kernel/drv/kmod.o