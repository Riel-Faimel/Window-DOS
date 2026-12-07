# renew-DOS ECOM user-space library (config).
#
# Compiles include/ + lib/ into $(BUILD)/libredos.a.  Normally included by the
# exCOM/Makefile; can also be used standalone from the exCOM root:
#
#   mingw32-make -f config/lib.mk
#   mingw32-make -f config/lib.mk clean
#
# Override the toolchain if it is not on PATH:
#   mingw32-make -f config/lib.mk CXX=... AR=...

CXX := x86_64-elf-g++
AR := x86_64-elf-ar

BUILD ?= .build
LIB := $(BUILD)/libredos.a
LIB_SRC := $(wildcard lib/*.cpp)
LIB_OBJ := $(patsubst lib/%.cpp,$(BUILD)/lib/%.o,$(LIB_SRC))
HEADERS := $(wildcard include/*.hpp)

# Match the kernel's freestanding 32-bit flags.  -mno-sse is deliberate: the
# kernel does not save SSE state across a context switch.
CXXFLAGS := -m32 -std=c++20 -Os -ffreestanding -fno-builtin -Iinclude \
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

$(BUILD)/lib/%.o: lib/%.cpp $(HEADERS) | $(BUILD)/lib
	@echo [CXX] $@
	@$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	@echo [CLEAN] $(BUILD)
	-@rmdir /s /q "$(subst /,\,$(BUILD))" 2>NUL

rebuild: clean all
