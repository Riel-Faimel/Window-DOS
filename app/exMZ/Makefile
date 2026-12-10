BUILD ?= .build
DIST := $(BUILD)/dist
include ../config/lib.mk

LD := x86_64-elf-ld
LDSCRIPT := config/app.ld

APP_CXXFLAGS := $(CXXFLAGS) -Iapp
APP_HDRS := $(wildcard app/*.hpp)

APP_SRC := $(wildcard app/*.cpp)
BINS := $(patsubst app/%.cpp,$(DIST)/%.exe,$(APP_SRC))

.PHONY: all
all: $(BINS)

$(DIST) $(BUILD)/app:
	@echo [DIR] $@
	-@mkdir "$(subst /,\,$@)" 2>NUL

$(BUILD)/app/%.o: app/%.cpp $(HEADERS) $(APP_HDRS) | $(BUILD)/app
	@echo [CXX] $@
	@$(CXX) $(APP_CXXFLAGS) -c $< -o $@

$(DIST)/%.exe: $(BUILD)/app/%.o $(LIB) $(LDSCRIPT) | $(DIST)
	@echo [LD] $@
	@$(LD) -m elf_i386 -T $(LDSCRIPT) -Map=$(BUILD)/app/$*.map -o $@ $< $(LIB)
