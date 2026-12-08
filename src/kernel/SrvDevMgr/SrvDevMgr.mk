$(BUILD_DIR)kernel/SrvDevMgr/DLS.o: $(SRC_DIR)kernel/SrvDevMgr/DLS.cpp
$(BUILD_DIR)kernel/SrvDevMgr/SDM.o: $(SRC_DIR)kernel/SrvDevMgr/SDM.cpp
$(BUILD_DIR)kernel/SrvDevMgr/SM.o: $(SRC_DIR)kernel/SrvDevMgr/SM.cpp

OBJ += \
	$(BUILD_DIR)kernel/SrvDevMgr/DLS.o \
	$(BUILD_DIR)kernel/SrvDevMgr/SDM.o\
	$(BUILD_DIR)kernel/SrvDevMgr/SM.o
