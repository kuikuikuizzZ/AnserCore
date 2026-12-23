# SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
# SPDX-License-Identifier: MulanPSL-2.0

.DEFAULT_GOAL := build-am-sim
ROOT := $(abspath ..)
OUT ?= $(ROOT)/out/sim
BUILD := $(OUT)/build
MODEL_OUT ?= $(ROOT)/out/softMem
DRAM_SRC ?= $(ROOT)/install/repo/DRAMsim3
DRAM_INI ?= $(DRAM_SRC)/configs/xiangshan_DDR4_8Gb_x8_3200_1ch_xmp.ini
MILL ?= mill -i
JOBS ?= 4
RTL_THREADS ?= 1
RTL_OPT ?= -O1
# Serialize Ninja invocations even if a caller uses make -j.
.NOTPARALLEL:
.PHONY: configure backend build-am-sim build-linux-sim test-native test-model test-dpi
configure:
	cmake -S . -B "$(BUILD)" -G Ninja -DSIM_OUT="$(abspath $(OUT))" \
	    -DCMAKE_CXX_COMPILER="$(CXX)" -DCMAKE_RUNTIME_OUTPUT_DIRECTORY="$(abspath $(OUT))" \
	    -DJOBS=$(JOBS) -DRTL_THREADS=$(RTL_THREADS) -DRTL_OPT=$(RTL_OPT) \
	    -DMILL="$(MILL)" -DDRAM_SRC="$(abspath $(DRAM_SRC))"

BINS := am-sim frontend-simple frontend-backend backend-test am-monitor am-devices linux-devices refill-test service-test probe-test ansercore
.PHONY: $(BINS)
$(BINS): configure
	cmake --build "$(BUILD)" --parallel $(JOBS) --target $@

backend: backend-test
	$(OUT)/$<
build-am-sim build-linux-sim: am-sim
test-native: test-services test-model test-am-monitor test-am-devices test-linux-devices test-refill
test-model:
	$(MAKE) -C model/soft_mem -j$(JOBS) OUT=$(MODEL_OUT) test
test-dpi:
	$(MAKE) -C model/soft_mem -j$(JOBS) OUT=$(MODEL_OUT) test-dpi
.PHONY: test-am-monitor test-am-devices test-linux-devices test-refill
test-am-monitor: am-monitor
test-am-devices: am-devices
test-linux-devices: linux-devices
test-refill: refill-test
test-am-monitor test-am-devices test-linux-devices test-refill:
	$(OUT)/$<

include mk/programs.mk

.PHONY: test-probe test-session test-lightsss test-services
test-services: service-test
	$(OUT)/$<
test-probe: probe-test
	$(OUT)/$<
test-session test-lightsss: am-sim $(OUT)/programs/fetch_target_fault.bin
	python3 tests/session/runner.py $(OUT)/am-sim $(OUT)/programs/fetch_target_fault.bin $(if $(filter test-lightsss,$@),--replay)
regression: test-probe test-session

.PHONY: lint
lint: am-sim frontend-simple backend-test test-probe
	python3 mk/lint.py "$(BUILD)" $(JOBS)
