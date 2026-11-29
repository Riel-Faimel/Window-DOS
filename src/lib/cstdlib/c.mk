$(BUILD_DIR)lib/cstdlib/port.o: $(SRC_DIR)lib/cstdlib/port.cpp
$(BUILD_DIR)lib/cstdlib/memop.o: $(SRC_DIR)lib/cstdlib/memop.cpp
$(BUILD_DIR)lib/cstdlib/start.o: $(SRC_DIR)lib/cstdlib/start.cpp

LIBOBJ += \
	$(BUILD_DIR)lib/cstdlib/port.o\
	$(BUILD_DIR)lib/cstdlib/memop.o\
	$(BUILD_DIR)lib/cstdlib/start.o