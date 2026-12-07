# renew-DOS ECOM applications.
#
# Build from this directory:
#   mingw32-make          # apps -> .build/dist/
#   mingw32-make test     # test programs -> .build/dist/test/
#   mingw32-make clean    # remove .build/
#
# Objects stay under .build/; only the deliverables land in .build/dist/.

BUILD ?= .build
DIST := $(BUILD)/dist
include config/lib.mk

LD := x86_64-elf-ld
LDSCRIPT := config/app.ld

APP_CXXFLAGS := $(CXXFLAGS) -Iapp
APP_HDRS := $(wildcard app/*.hpp)

TEST_SRC := $(wildcard test/*.cpp)
TEST_BIN := $(patsubst test/%.cpp,$(DIST)/test/%.com,$(TEST_SRC))

BINS := $(DIST)/command.com $(DIST)/init.com $(DIST)/read.com $(DIST)/edit.com

.PHONY: test
.PRECIOUS: $(BUILD)/test/%.o
all: $(BINS)
test: $(TEST_BIN)

$(DIST):
	@echo [DIR] $@
	-@mkdir "$(subst /,\,$@)" 2>NUL

$(DIST)/test:
	@echo [DIR] $@
	-@mkdir "$(subst /,\,$@)" 2>NUL

$(BUILD)/app:
	@echo [DIR] $@
	-@mkdir "$(subst /,\,$@)" 2>NUL

$(BUILD)/test:
	@echo [DIR] $@
	-@mkdir "$(subst /,\,$@)" 2>NUL

$(BUILD)/app/%.o: app/%.cpp $(HEADERS) $(APP_HDRS) | $(BUILD)/app
	@echo [CXX] $@
	@$(CXX) $(APP_CXXFLAGS) -c $< -o $@

$(DIST)/command.com: $(BUILD)/app/main.o $(LIB) $(LDSCRIPT) | $(DIST)
	@echo [LD] $@
	@$(LD) -m elf_i386 -T $(LDSCRIPT) -Map=$(BUILD)/app/command.map -o $@ $(BUILD)/app/main.o $(LIB)

$(DIST)/init.com: $(BUILD)/app/init.o $(LIB) $(LDSCRIPT) | $(DIST)
	@echo [LD] $@
	@$(LD) -m elf_i386 -T $(LDSCRIPT) -Map=$(BUILD)/app/init.map -o $@ $(BUILD)/app/init.o $(LIB)

$(DIST)/read.com: $(BUILD)/app/read.o $(LIB) $(LDSCRIPT) | $(DIST)
	@echo [LD] $@
	@$(LD) -m elf_i386 -T $(LDSCRIPT) -Map=$(BUILD)/app/read.map -o $@ $(BUILD)/app/read.o $(LIB)

$(DIST)/edit.com: $(BUILD)/app/edit.o $(LIB) $(LDSCRIPT) | $(DIST)
	@echo [LD] $@
	@$(LD) -m elf_i386 -T $(LDSCRIPT) -Map=$(BUILD)/app/edit.map -o $@ $(BUILD)/app/edit.o $(LIB)

$(BUILD)/test/%.o: test/%.cpp $(HEADERS) | $(BUILD)/test
	@echo [CXX] $@
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(DIST)/test/%.com: $(BUILD)/test/%.o $(LIB) $(LDSCRIPT) | $(DIST)/test
	@echo [LD] $@
	@$(LD) -m elf_i386 -T $(LDSCRIPT) -Map=$(BUILD)/test/$*.map -o $@ $< $(LIB)
