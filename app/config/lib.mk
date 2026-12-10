# renew-DOS user-space SDK (app/include + app/lib).
#
# This file is shared by app/exCOM and app/exMZ.  It compiles the shared
# sources into $(BUILD)/libredos.a under the including application's build
# directory, so each app tree stays self-contained.
#
# Can also be used standalone from the repository root:
#
#   mingw32-make -f app/config/lib.mk
#   mingw32-make -f app/config/lib.mk clean
#
# Override the toolchain if it is not on PATH:
#   mingw32-make -f app/config/lib.mk CXX=... AR=...

CXX := x86_64-elf-g++
AR := x86_64-elf-ar

APP_ROOT ?= $(abspath $(dir $(lastword $(MAKEFILE_LIST)))..)

BUILD ?= .build
LIB := $(BUILD)/libredos.a
LIB_SRC := $(wildcard $(APP_ROOT)/lib/*.cpp)
LIB_OBJ := $(patsubst $(APP_ROOT)/lib/%.cpp,$(BUILD)/lib/%.o,$(LIB_SRC))
HEADERS := $(wildcard $(APP_ROOT)/include/*.hpp)

# Match the kernel's freestanding 32-bit flags.  -mno-sse is deliberate: the
# kernel does not save SSE state across a context switch.
CXXFLAGS := -m32 -std=c++20 -Os -ffreestanding -fno-builtin \
            -I$(APP_ROOT)/include \
            -fno-exceptions -fno-rtti -fno-threadsafe-statics \
            -fno-use-cxa-atexit -fno-stack-protector \
            -fno-pic -fno-pie -fno-asynchronous-unwind-tables \
            -fno-unwind-tables -mno-sse -Wall -Wextra

ARFLAGS := rcs

.PHONY: all clean rebuild

all: $(LIB)

$(LIB): $(LIB_OBJ)
	@echo [AR] $@
	-@del /q "$(subst /,\,$(LIB))" 2>NUL
	@$(AR) $(ARFLAGS) $@ $(LIB_OBJ)

$(BUILD)/lib:
	@echo [DIR] $@
	-@mkdir "$(subst /,\,$@)" 2>NUL

$(BUILD)/lib/%.o: $(APP_ROOT)/lib/%.cpp $(HEADERS) | $(BUILD)/lib
	@echo [CXX] $@
	@$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	@echo [CLEAN] $(BUILD)
	-@rmdir /s /q "$(subst /,\,$(BUILD))" 2>NUL

rebuild: clean all
