# B:\APP or wherever build: exMZ cc.exe.
BUILD ?= .build
DIST := $(BUILD)/dist
include ../../config/lib.mk

LD := x86_64-elf-ld
LDSCRIPT := ../config/app.ld

CXXFLAGS += -Isrc
LOCAL_HDRS := $(wildcard src/*.hpp)
SRC := $(wildcard src/*.cpp)
OBJ := $(patsubst src/%.cpp,$(BUILD)/%.o,$(SRC))
BIN := $(DIST)/cc.exe

.PHONY: all clean
all: $(BIN)

$(BUILD) $(DIST):
	@echo [DIR] $@
	-@mkdir "$(subst /,\,$@)" 2>NUL

$(BUILD)/%.o: src/%.cpp $(HEADERS) $(LOCAL_HDRS) | $(BUILD)
	@echo [CXX] $@
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(BIN): $(OBJ) $(LIB) $(LDSCRIPT) | $(DIST)
	@echo [LD] $@
	@$(LD) -m elf_i386 -T $(LDSCRIPT) -Map=$(BUILD)/cc.map -o $@ $(OBJ) $(LIB)
