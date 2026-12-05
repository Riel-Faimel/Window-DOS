include $(SRC_DIR)kernel/mm/mm.mk
include $(SRC_DIR)kernel/id/id.mk
include $(SRC_DIR)kernel/GEH/geh.mk
include $(SRC_DIR)kernel/multiCE/multiCE.mk
include $(SRC_DIR)kernel/PDS/pds.mk
include $(SRC_DIR)kernel/TaskMgr/TM.mk
include $(SRC_DIR)kernel/KrnlObjMgr/kom.mk
include $(SRC_DIR)kernel/SrvDevMgr/SrvDevMgr.mk
include $(SRC_DIR)kernel/WM/wm.mk
include $(SRC_DIR)kernel/svm/svm.mk
include $(SRC_DIR)kernel/basicshell/bs.mk
include $(SRC_DIR)kernel/arch/arch.mk
include $(SRC_DIR)kernel/drv/drv.mk
include $(SRC_DIR)kernel/perf/perf.mk

SOURCES = $(wildcard $(SRC_DIR)kernel/*.cpp)
DEP_LEVELS = * */* */*/* */*/*/* */*/*/*/*
DEPENDS = $(foreach level,$(DEP_LEVELS),$(wildcard $(BUILD_DIR)kernel/$(level).d))
-include $(DEPENDS)

$(BUILD_DIR)kernel/kernel.o: $(SRC_DIR)kernel/kernel_exp.cpp

OBJ += \
	$(BUILD_DIR)kernel/kernel.o
