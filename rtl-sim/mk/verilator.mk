# SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
# SPDX-License-Identifier: MulanPSL-2.0

# Also callable directly by CMake. Keep each top's RTL, ABI and objects together.
RTL_RULES := $(abspath $(lastword $(MAKEFILE_LIST)))
ROOT ?= $(abspath $(dir $(RTL_RULES))/../..)
OUT ?= $(ROOT)/out/sim
RTL_MAIN ?= ansercore.sim.SimMain
RTL_TOPS ?= BackendSimTop FrontendBackendSimTop AmSimTop
FST ?= 0
MILL ?= mill -i
VERILATOR ?= verilator
JOBS ?= 4
RTL_OPT ?= -O1
RTL_THREADS ?= 1
SCALA := $(shell find $(ROOT)/ansercore/src $(ROOT)/rtl-sim/scala -name '*.scala')
VFLAGS := --cc --assert --no-timing --timescale 1ns/1ns -Wno-fatal \
          --output-split 16000 --output-split-cfuncs 300 --prefix VTop \
          --threads $(RTL_THREADS) --threads-dpi none
VERILATOR_ROOT_PATH := $(shell $(VERILATOR) --getenv VERILATOR_ROOT)
ifeq ($(FST),1)
VFLAGS += --trace-fst
TRACE_OBJ := verilated_fst_c.o
endif
.PHONY: rtl
rtl: $(foreach top,$(RTL_TOPS),$(OUT)/rtl-$(top)/filelist.f)

# All generated files belong to one elaboration. Repair a partially cleaned
# output directory before letting Verilator or C++ see an old layout.
$(OUT)/rtl-%/filelist.f: $(SCALA) $(ROOT)/build.mill force
	@if test -n "$(filter-out force,$?)" || ! test -s "$@" || ! test -s "$(@D)/softmem_layout.hpp" || \
	    { test "$(FST)" = 1 && { ! test -s "$(@D)/probe_layout.hpp" || ! test -s "$(@D)/probes.cpp"; }; }; then \
	    cd $(ROOT) && $(MILL) ansercore.runMain $(RTL_MAIN) $(@D) $* && touch "$@"; \
	fi

.PRECIOUS: $(OUT)/rtl-%/filelist.f $(OUT)/obj-%/VTop.mk $(OUT)/obj-%/built
# A new build configuration must invalidate generated objects, including the ABI.
.PHONY: force
.PRECIOUS: $(OUT)/obj-%/config
$(OUT)/obj-%/config: force
	@mkdir -p $(@D)
	@printf '%s\n' '$(VFLAGS) $(CXX) $(RTL_OPT) $(VERILATOR_ROOT_PATH)' > $@.tmp
	@$(VERILATOR) --version >> $@.tmp
	@$(CXX) --version >> $@.tmp
	@cmp -s $@.tmp $@ || mv $@.tmp $@

$(OUT)/obj-%/VTop.mk: $(OUT)/rtl-%/filelist.f $(RTL_RULES) $(OUT)/obj-%/config
	$(VERILATOR) $(VFLAGS) --top-module $* --Mdir $(@D) -F $< \
	    -I$(<D)/verification -I$(<D)/verification/assert \
	    $(<D)/verification/assert/layers-$*-Verification-Assert.sv

# Verilator's sub-make does not track changes to optimization or compiler
# flags. Force one complete rebuild on configuration changes.
PCH_FLAGS := $(if $(findstring clang,$(shell $(CXX) --version)),CFG_CXXFLAGS_PCH_I=-include-pch CFG_GCH_IF_CLANG=.gch,)
OBJECTS := VTop__ALL.a verilated.o verilated_dpi.o verilated_threads.o $(TRACE_OBJ)
$(OUT)/obj-%/built: $(OUT)/obj-%/VTop.mk $(OUT)/obj-%/config force
	@set -e; rebuild=; missing=; \
	    if test "$(@D)/config" -nt "$@"; then rebuild=-B; fi; \
	    for obj in $(OBJECTS); do test -s "$(@D)/$$obj" || missing=yes; done; \
	    if test -n "$$rebuild$$missing$(filter-out force,$?)"; then \
	        $(MAKE) -C $(@D) -f VTop.mk -j$(JOBS) $$rebuild $(PCH_FLAGS) CXX="$(CXX)" OPT_FAST="$(RTL_OPT)" $(OBJECTS); \
	        touch "$@"; \
	    fi

SIMFLAGS = $(FLAGS) -I$(OUT)/rtl-$(TOP) -I$(OUT)/obj-$(TOP) \
           -isystem $(VERILATOR_ROOT_PATH)/include -isystem $(VERILATOR_ROOT_PATH)/include/vltstd
SIMLIBS = $(addprefix $(OUT)/obj-$(TOP)/,VTop__ALL.a verilated.o verilated_dpi.o verilated_threads.o) -pthread
