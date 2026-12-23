# SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
# SPDX-License-Identifier: MulanPSL-2.0

$(OUT)/tests/linux/%.bin: tests/linux/%.S
	@mkdir -p $(@D)
	$(CROSS)gcc -nostdlib -nostartfiles -static -march=rv64imac_zicsr_zifencei -mabi=lp64 \
	    -Wl,--no-relax,--build-id=none,-Ttext=0x80000000 $< -o $(@:.bin=.elf)
	$(CROSS)objcopy -O binary -j .text $(@:.bin=.elf) $@
.PHONY: test-fetch-faults
test-fetch-faults: build-am-sim $(OUT)/programs/fetch_target_fault.bin $(OUT)/tests/linux/paged_fetch.bin
	$(OUT)/am-sim --profile=linux --image=$(OUT)/programs/fetch_target_fault.bin --linux-success=TFOK --max-cycles=10000
	$(OUT)/am-sim --profile=linux --image=$(OUT)/tests/linux/paged_fetch.bin --linux-success=VMOK --max-cycles=10000

.PHONY: test-linux-platform
test-linux-platform: test-fetch-faults $(OUT)/tests/linux/plic_uart.bin
	$(OUT)/am-sim --profile=linux --image=$(OUT)/tests/linux/plic_uart.bin --linux-success=IRQOK --max-cycles=10000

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
integration: frontend-backend $(IMAGES)
	@set -e; for p in $(PROGRAMS); do \
	    mkdir -p $(OUT)/stats/$$p; \
	    $(OUT)/$< $(OUT)/programs/$$p.bin $$p "$(DRAM_INI)" $(OUT)/stats/$$p; done
integration-simple: frontend-simple $(IMAGES)
	@set -e; for p in $(PROGRAMS); do \
	    $(OUT)/$< $(OUT)/programs/$$p.bin $$p - -; done
regression: test-native test-dpi backend integration-simple
regression-dram: regression integration
