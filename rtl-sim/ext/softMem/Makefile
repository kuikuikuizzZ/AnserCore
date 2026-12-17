# SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
# SPDX-License-Identifier: MulanPSL-2.0

.DEFAULT_GOAL := model
HERE := $(abspath .)
ROOT := $(abspath $(HERE)/../../..)
OUT ?= $(ROOT)/out/softMem
CXX ?= c++
CXXFLAGS ?= -O2 -g
FLAGS := -std=c++20 -Wall -Wextra -Werror -Iinclude -Iadapters -Itests -Isim
CORE := $(patsubst %.cpp,$(OUT)/%.o,$(wildcard src/*.cpp))
LIB := $(OUT)/libsoftmem.a
ADAPTERS := $(OUT)/adapters/standalone_memory.o $(OUT)/sim/test_device.o
TESTS := isa/isa lsq/lsq protocol/protocol lsq/random
TESTBIN := $(addprefix $(OUT)/tests/,$(TESTS))
.PHONY: model test test-isa test-lsq test-protocol test-random sanitize

model: $(LIB)
$(LIB): $(CORE)
	$(AR) rcs $@ $^

$(OUT)/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(FLAGS) -MMD -MP -c $< -o $@

$(TESTBIN): %: %.o $(ADAPTERS) $(LIB)
	$(CXX) $(CXXFLAGS) $^ -o $@

-include $(CORE:.o=.d) $(ADAPTERS:.o=.d) $(addsuffix .d,$(TESTBIN))
test: test-isa test-lsq test-protocol test-random
test-isa: $(OUT)/tests/isa/isa
	$<
test-lsq: $(OUT)/tests/lsq/lsq
	$<
test-protocol: $(OUT)/tests/protocol/protocol
	$<
test-random: $(OUT)/tests/lsq/random
	$< $(SEED)
sanitize:
	$(MAKE) test OUT=$(OUT)/san CXXFLAGS="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-pie -no-pie"

MILL ?= mill -i
VERILATOR ?= verilator
JOBS ?= 4
RTL_TOPS := SoftMem SoftMemBackendTop SoftMemSimTop
SCALA := $(shell find $(ROOT)/ansercore/src -name '*.scala')
EXU_OUT := $(OUT)/exu-dpi
EXU_LIBS := $(addprefix $(EXU_OUT)/,libexu_dpi.a libsoftfu.a libsoftfloat.a)
EXU_INPUTS := $(wildcard $(ROOT)/verification/exu_dpi/*.cpp $(ROOT)/verification/exu_dpi/*.hpp) \
              $(ROOT)/verification/exu_dpi/build.sh $(ROOT)/rtl-sim/ext/softfu/build.sh \
              $(wildcard $(ROOT)/rtl-sim/ext/softfu/src/*.cpp $(ROOT)/rtl-sim/ext/softfu/include/softfu/*.hpp) \
              $(wildcard $(ROOT)/rtl-sim/ext/softfloat/*.c $(ROOT)/rtl-sim/ext/softfloat/*.h)
VFLAGS := --cc --assert --no-timing --timescale 1ns/1ns -Wno-fatal \
          --output-split 16000 --output-split-cfuncs 300 --prefix VTop
VERILATOR_ROOT_PATH = $(shell $(VERILATOR) --getenv VERILATOR_ROOT)
.PHONY: rtl
rtl: $(foreach top,$(RTL_TOPS),$(OUT)/rtl-$(top)/filelist.f)

$(OUT)/rtl-%/filelist.f: $(SCALA) $(ROOT)/build.mill
	cd $(ROOT) && $(MILL) ansercore.runMain ansercore.mem.softMem.SoftMemMain $(@D) $*

$(EXU_OUT)/exu_opcodes.hpp: $(SCALA) $(ROOT)/build.mill
	cd $(ROOT) && $(MILL) ansercore.runMain ansercore.backend.exu.ExuDpiCatalog $(EXU_OUT)

# Both simulation tops use the current EXU evaluator and its own generated ABI.
$(EXU_LIBS) &: $(EXU_OUT)/exu_opcodes.hpp $(EXU_INPUTS)
	CXX="$(CXX)" bash $(ROOT)/verification/exu_dpi/build.sh $(EXU_OUT) build

.PRECIOUS: $(OUT)/rtl-%/filelist.f $(OUT)/obj-%/VTop.mk $(OUT)/obj-%/built
$(OUT)/obj-%/VTop.mk: $(OUT)/rtl-%/filelist.f Makefile
	$(VERILATOR) $(VFLAGS) --top-module $* --Mdir $(@D) -F $< \
	    -I$(<D)/verification -I$(<D)/verification/assert \
	    $(<D)/verification/assert/layers-$*-Verification-Assert.sv

$(OUT)/obj-%/built: $(OUT)/obj-%/VTop.mk
	$(MAKE) -C $(@D) -f VTop.mk -j$(JOBS) CXX="$(CXX)" OPT_FAST=-O1 \
	    VTop__ALL.a verilated.o verilated_dpi.o verilated_threads.o
	touch $@

SIMFLAGS = $(FLAGS) -Idpi -I$(OUT)/rtl-$(TOP) -I$(OUT)/obj-$(TOP) \
           -isystem $(VERILATOR_ROOT_PATH)/include -isystem $(VERILATOR_ROOT_PATH)/include/vltstd
SIMLIBS = $(addprefix $(OUT)/obj-$(TOP)/,VTop__ALL.a verilated.o verilated_dpi.o verilated_threads.o) -pthread
DPISRC := dpi/dpi_codec.cpp dpi/softmem_dpi.cpp
SIMHDR := $(wildcard sim/*.hpp dpi/*.hpp adapters/*.hpp tests/*.hpp)
.PHONY: test-dpi backend
$(OUT)/dpi-test: TOP=SoftMem
$(OUT)/dpi-test: tests/dpi/dpi.cpp $(DPISRC) $(ADAPTERS) $(LIB) $(OUT)/obj-SoftMem/built $(SIMHDR)
	$(CXX) $(CXXFLAGS) $(SIMFLAGS) $< $(DPISRC) $(ADAPTERS) $(SIMLIBS) $(LIB) -o $@
test-dpi: $(OUT)/dpi-test
	$<
$(OUT)/backend-test: TOP=SoftMemBackendTop
$(OUT)/backend-test: sim/backend_main.cpp $(DPISRC) $(ADAPTERS) $(LIB) $(OUT)/obj-SoftMemBackendTop/built $(SIMHDR) $(EXU_LIBS)
	$(CXX) $(CXXFLAGS) $(SIMFLAGS) $< $(DPISRC) $(ADAPTERS) $(SIMLIBS) $(LIB) $(EXU_LIBS) -o $@
backend: $(OUT)/backend-test
	$<

# Link the unmodified memory service from rtl-sim. No recursive source glob.
RTL_SIM := $(ROOT)/rtl-sim
DRAM_SRC ?= $(ROOT)/install/repo/DRAMsim3
DRAM_INI ?= $(DRAM_SRC)/configs/xiangshan_DDR4_8Gb_x8_3200_1ch_xmp.ini
DRAM_LIB := $(OUT)/dram/libdramsim3.a
DRAM_BUILD_INPUTS = $(wildcard $(DRAM_SRC)/src/*.cc $(DRAM_SRC)/src/*.h $(DRAM_SRC)/CMakeLists.txt)
$(OUT)/service/options.o: $(RTL_SIM)/session/options.cpp $(RTL_SIM)/session/options.hpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -std=c++20 -I$(RTL_SIM) -c $< -o $@
SERVICE := $(RTL_SIM)/service/memory/memory.cpp $(OUT)/service/options.o
INTEGRATION := sim/frontend_backend_main.cpp sim/icache_memory_bridge.cpp adapters/rtl_sim_memory.cpp \
    $(DPISRC) sim/test_device.cpp $(SERVICE)
$(DRAM_LIB): $(DRAM_BUILD_INPUTS)
	cmake -S "$(DRAM_SRC)" -B $(@D) -DCOSIM=ON
	cmake --build $(@D) --target dramsim3 -j$(JOBS)

$(OUT)/frontend-backend: TOP=SoftMemSimTop
$(OUT)/frontend-backend: $(INTEGRATION) $(LIB) $(SIMHDR) $(OUT)/obj-SoftMemSimTop/built $(DRAM_LIB) $(EXU_LIBS)
	$(CXX) $(CXXFLAGS) $(SIMFLAGS) -I$(RTL_SIM) -isystem $(DRAM_SRC)/src -DEMU_DRAMSIM3 \
	    $(INTEGRATION) $(RTL_SIM)/service/memory/dram/dramsim3/dramsim3.cpp \
	    $(SIMLIBS) $(LIB) $(EXU_LIBS) $(DRAM_LIB) -o $@

$(OUT)/frontend-simple: TOP=SoftMemSimTop
$(OUT)/frontend-simple: $(INTEGRATION) $(LIB) $(SIMHDR) $(OUT)/obj-SoftMemSimTop/built $(EXU_LIBS)
	$(CXX) $(CXXFLAGS) $(SIMFLAGS) -I$(RTL_SIM) $(INTEGRATION) \
	    $(RTL_SIM)/service/memory/dram/simple/simple.cpp $(SIMLIBS) $(LIB) $(EXU_LIBS) -o $@

CROSS ?= riscv64-linux-gnu-
PROGRAMS ?= $(basename $(notdir $(wildcard tests/programs/*.S)))
IMAGES := $(addprefix $(OUT)/programs/,$(addsuffix .bin,$(PROGRAMS)))
$(OUT)/programs/%.bin: tests/programs/%.S tests/programs/common.inc
	@mkdir -p $(@D)
	$(CROSS)gcc -nostdlib -nostartfiles -static -march=rv64imafd_zicsr_zifencei -mabi=lp64d \
	    -Wl,--no-relax,--build-id=none,-Ttext=0x80000000 $< -o $(@:.bin=.elf)
	$(CROSS)objcopy -O binary -j .text $(@:.bin=.elf) $@

.PHONY: programs integration integration-simple regression regression-dram
programs: $(IMAGES)
integration: $(OUT)/frontend-backend $(IMAGES)
	@set -e; for p in $(PROGRAMS); do \
	    mkdir -p $(OUT)/stats/$$p; \
	    $< $(OUT)/programs/$$p.bin $$p "$(DRAM_INI)" $(OUT)/stats/$$p; done
integration-simple: $(OUT)/frontend-simple $(IMAGES)
	@set -e; for p in $(PROGRAMS); do \
	    $< $(OUT)/programs/$$p.bin $$p - -; done
regression: test test-dpi backend integration-simple
regression-dram: regression integration

# Generated VTop and DPI layout headers require each runner's own include path.
CLANG_TIDY ?= clang-tidy
TIDY_FLAGS ?=
.PHONY: lint
lint: $(foreach top,$(RTL_TOPS),$(OUT)/obj-$(top)/built)
	@set -e; for source in src/*.cpp adapters/*.cpp dpi/*.cpp sim/*.cpp tests/*/*.cpp; do \
	    case $$source in \
	        sim/backend_main.cpp) top=SoftMemBackendTop ;; \
	        sim/*.cpp) top=SoftMemSimTop ;; \
	        *) top=SoftMem ;; \
	    esac; \
	    $(CLANG_TIDY) --quiet $$source -- $(FLAGS) -I$(RTL_SIM) -Idpi \
	        -I$(OUT)/rtl-$$top -I$(OUT)/obj-$$top \
	        -isystem $(VERILATOR_ROOT_PATH)/include -isystem $(VERILATOR_ROOT_PATH)/include/vltstd \
	        $(TIDY_FLAGS); \
	done
