# SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
# SPDX-License-Identifier: MulanPSL-2.0

.DEFAULT_GOAL := model
HERE := $(abspath .)
ROOT := $(abspath $(HERE)/../../..)
OUT ?= $(ROOT)/out/softMem
CXX ?= c++
CXXFLAGS ?= -O2 -g
FLAGS := -std=c++20 -Wall -Wextra -Werror -Iinclude -I../../tests/soft_mem -I../../tests/support -I../../dpi_c/soft_mem -I../..
CORE := $(patsubst %.cpp,$(OUT)/%.o,$(wildcard src/*.cpp))
LIB := $(OUT)/libsoftmem.a
ADAPTERS := $(OUT)/tests/support/standalone_memory.o $(OUT)/tests/support/test_device.o
TESTS := isa/isa lsq/lsq protocol/protocol lsq/random mmu/mmu
TESTBIN := $(addprefix $(OUT)/tests/,$(TESTS))
.PHONY: model test test-isa test-lsq test-protocol test-random sanitize

model: $(LIB)
$(LIB): $(CORE) Makefile
	$(AR) rcs $@.tmp $(CORE)
	mv $@.tmp $@

$(OUT)/tests/support/%.o: ../../tests/support/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(FLAGS) -MMD -MP -c $< -o $@

$(OUT)/tests/%.o: ../../tests/soft_mem/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(FLAGS) -MMD -MP -c $< -o $@

$(OUT)/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(FLAGS) -MMD -MP -c $< -o $@

$(TESTBIN): %: %.o $(ADAPTERS) $(LIB)
	$(CXX) $(CXXFLAGS) $^ -o $@

-include $(CORE:.o=.d) $(ADAPTERS:.o=.d) $(addsuffix .d,$(TESTBIN))
test: test-isa test-lsq test-protocol test-random test-mmu
test-isa: $(OUT)/tests/isa/isa
	$<
test-lsq: $(OUT)/tests/lsq/lsq
	$<
test-protocol: $(OUT)/tests/protocol/protocol
	$<
test-random: $(OUT)/tests/lsq/random
	$< $(SEED)
MMU_INPUTS := $(wildcard ../mmu/*.cpp) ../../service/memory/memory.cpp ../../service/memory/translation.cpp ../../session/options.cpp
$(OUT)/tests/mmu/shared: ../../tests/mmu/mmu.cpp $(MMU_INPUTS) $(wildcard ../mmu/*.hpp ../../service/memory/*.hpp)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) $(FLAGS) $(filter %.cpp,$^) -o $@
.PHONY: test-mmu
test-mmu: $(OUT)/tests/mmu/mmu $(OUT)/tests/mmu/shared
	$<
	$(OUT)/tests/mmu/shared
sanitize:
	$(MAKE) test OUT=$(OUT)/san CXXFLAGS="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-pie -no-pie"

RTL_TOPS := SoftMem
RTL_MAIN := ansercore.mem.softMem.SoftMemMain
include $(ROOT)/rtl-sim/mk/verilator.mk
DPISRC := ../../dpi_c/soft_mem/dpi_codec.cpp ../../dpi_c/soft_mem/softmem_dpi.cpp
SIMHDR := $(wildcard ../../dpi_c/context.hpp ../../platform/verilator/clock.hpp ../../dpi_c/soft_mem/*.hpp ../../tests/soft_mem/*.hpp ../../tests/support/*.hpp include/softmem/*.hpp)
.PHONY: test-dpi
$(OUT)/dpi-test: TOP=SoftMem
$(OUT)/dpi-test: ../../tests/soft_mem/dpi/dpi.cpp $(DPISRC) $(ADAPTERS) $(LIB) $(OUT)/obj-SoftMem/built $(SIMHDR)
	$(CXX) $(CXXFLAGS) $(SIMFLAGS) $< $(DPISRC) $(ADAPTERS) $(SIMLIBS) $(LIB) -o $@
test-dpi: $(OUT)/dpi-test
	$<

# Compatibility aliases only. Integration recipes and artifacts belong to the simulator.
SIM_OUT ?= $(ROOT)/out/sim
.PHONY: backend programs integration integration-simple regression regression-dram build-am-sim test-am-monitor test-am-devices
backend programs integration integration-simple regression regression-dram build-am-sim test-am-monitor test-am-devices:
	$(MAKE) -C $(ROOT)/rtl-sim OUT=$(SIM_OUT) MODEL_OUT=$(OUT) $@

CLANG_TIDY ?= clang-tidy
TIDY_FLAGS ?=
.PHONY: lint
lint: $(OUT)/obj-SoftMem/built
	@set -e; for source in src/*.cpp ../../tests/support/*.cpp ../../dpi_c/soft_mem/*.cpp ../../tests/soft_mem/*/*.cpp; do \
	    $(CLANG_TIDY) --quiet $$source -- $(FLAGS) \
	        -I$(OUT)/rtl-SoftMem -I$(OUT)/obj-SoftMem \
	        -isystem $(VERILATOR_ROOT_PATH)/include -isystem $(VERILATOR_ROOT_PATH)/include/vltstd \
	        $(TIDY_FLAGS); \
	done
