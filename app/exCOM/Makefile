# renew-DOS exCOM applications.
#
# Build from this directory:
#   mingw32-make          # apps  -> .build/dist/
#   mingw32-make test     # tests -> .build/dist/test/
#   mingw32-make clean    # remove .build/
#
# app/foo.cpp becomes .build/dist/foo.com; app/main.cpp is the shell and
# becomes command.com.  Objects stay under .build/; only the deliverables
# land in .build/dist/.

BUILD ?= .build
DIST := $(BUILD)/dist
include ../config/lib.mk

LD := x86_64-elf-ld
LDSCRIPT := config/app.ld

# app/ programs may keep their own header next to the source (read.hpp, ...).
APP_CXXFLAGS := $(CXXFLAGS) -Iapp
APP_HDRS := $(wildcard app/*.hpp)

APP_SRC := $(wildcard app/*.cpp)
APP_NAME := $(patsubst app/%.cpp,%,$(APP_SRC))
BINS := $(DIST)/command.com \
        $(patsubst %,$(DIST)/%.com,$(filter-out main,$(APP_NAME)))

TEST_SRC := $(wildcard test/*.cpp)
TEST_BIN := $(patsubst test/%.cpp,$(DIST)/test/%.com,$(TEST_SRC))

.PHONY: all test
.PRECIOUS: $(BUILD)/test/%.o
all: $(BINS)
test: $(TEST_BIN)

$(DIST) $(DIST)/test $(BUILD)/app $(BUILD)/test:
	@echo [DIR] $@
	-@mkdir "$(subst /,\,$@)" 2>NUL

$(BUILD)/app/%.o: app/%.cpp $(HEADERS) $(APP_HDRS) | $(BUILD)/app
	@echo [CXX] $@
	@$(CXX) $(APP_CXXFLAGS) -c $< -o $@

$(DIST)/%.com: $(BUILD)/app/%.o $(LIB) $(LDSCRIPT) | $(DIST)
	@echo [LD] $@
	@$(LD) -m elf_i386 -T $(LDSCRIPT) -Map=$(BUILD)/app/$*.map -o $@ $< $(LIB)

# main.cpp is the shell; it keeps the historical command.com name.
$(DIST)/command.com: $(BUILD)/app/main.o $(LIB) $(LDSCRIPT) | $(DIST)
	@echo [LD] $@
	@$(LD) -m elf_i386 -T $(LDSCRIPT) -Map=$(BUILD)/app/command.map -o $@ $< $(LIB)

$(BUILD)/test/%.o: test/%.cpp $(HEADERS) | $(BUILD)/test
	@echo [CXX] $@
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(DIST)/test/%.com: $(BUILD)/test/%.o $(LIB) $(LDSCRIPT) | $(DIST)/test
	@echo [LD] $@
	@$(LD) -m elf_i386 -T $(LDSCRIPT) -Map=$(BUILD)/test/$*.map -o $@ $< $(LIB)
