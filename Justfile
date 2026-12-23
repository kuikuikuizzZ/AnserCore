# SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
#
# SPDX-License-Identifier: MulanPSL-2.0

set dotenv-load
set dotenv-filename := ".config"

# Export all variables to the environment for use in sub mods and recipes
set export

PRJ_ROOT := env("PRJ_ROOT", justfile_directory())

BUILD_DIR := PRJ_ROOT / "out"
INSTALL_DIR := PRJ_ROOT / "install"

BUILD_JOBS := if env("CONFIG_BUILD_JOBS", "0") == "0" { num_cpus() } else { env("CONFIG_BUILD_JOBS") }
TEST_JOBS := env("ANSER_TEST_JOBS", "2")

# Refresh pinned sources and build dependencies
mod deps 'deps/deps-build.just'

# Configure first, then reload .config for the dependency build
setup: menuconfig
    #!/usr/bin/env zsh

    set -euo pipefail
    cd "{{ PRJ_ROOT }}"
    mkdir -p "{{ INSTALL_DIR }}/bin" "{{ INSTALL_DIR }}/repo" "{{ INSTALL_DIR }}/include" "{{ INSTALL_DIR }}/lib"
    just deps build

# Configure build and simulator options interactively (saved to .config)
menuconfig:
    menuconfig Kconfig

# Generate SystemVerilog files under out/verilog
sv:
    #!/usr/bin/env zsh
    set -e
    mill -i ansercore.run
    echo "SystemVerilog files are generated."

# Compile the selected system simulator and the matching generated ABI.
sim-build:
    #!/usr/bin/env zsh
    set -euo pipefail
    build="{{ BUILD_DIR }}/sim/${CONFIG_SIM_COMPILER:-default}"
    cmake -S "{{ PRJ_ROOT }}/rtl-sim" -B "$build" -G Ninja -DJOBS="{{ BUILD_JOBS }}" -DCMAKE_CXX_COMPILER="${CONFIG_SIM_CXX:-c++}"
    cmake --build "$build" --target ansercore --parallel "{{ BUILD_JOBS }}"
    cmake --install "$build" --prefix "{{ INSTALL_DIR }}"

compile: sim-build

# Build (if needed) and run the AnserCore RTL simulator
core-sim: compile
    {{ INSTALL_DIR }}/bin/ansercore ${CONFIG_SIM_ARGS:-}

# Clean build outputs under out
clean:
    rm -rf out

# Compile production RTL and all Scala tests with the pinned Chisel toolchain.
check:
    mill -i ansercore.compile + ansercore.test.compile

# Run all native ChiselSim regressions.
test:
    mill -i -j {{ TEST_JOBS }} ansercore.test

# Run selected fully-qualified ScalaTest suites.
test-only +suites:
    mill -i -j {{ TEST_JOBS }} ansercore.test.testOnly {{ suites }}

# Generate the standalone backend without changing the reference simulator top.
sv-backend:
    mill -i ansercore.runMain ansercore.backend.BackendMain out/backend

# Run the standalone ISA vectors, without elaborating RTL.
test-softfu:
    bash rtl-sim/model/soft_fu/build.sh out/softfu --test

_exu-dpi-libs mode:
    mill -i ansercore.runMain ansercore.backend.exu.ExuDpiCatalog out/exu-dpi
    bash rtl-sim/dpi_c/exu/build.sh out/exu-dpi {{ mode }}

# Emit the optional simulation backend and linkable static libraries.
sv-backend-dpi div_cycles="1" fdiv_cycles="1": (_exu-dpi-libs "build")
    mill -i ansercore.runMain ansercore.backend.BackendMain out/exu-dpi/backend 4 false true dpi {{ div_cycles }} {{ fdiv_cycles }}

# Connect the same model to the real frontend with external memory services.
sv-frontend-backend-dpi div_cycles="1" fdiv_cycles="1": (_exu-dpi-libs "build")
    mill -i ansercore.runMain ansercore.FrontendBackendMain out/exu-dpi/frontend-backend --mem=external-test dpi {{ div_cycles }} {{ fdiv_cycles }}

# Check the C ABI and independent integer and floating-point vectors without RTL elaboration.
test-exu-dpi-native: (_exu-dpi-libs "--test")

# Run native checks and simulate the EXU, Backend and real frontend/backend composition.
test-exu-dpi: test-exu-dpi-native
    mill -i -j {{ TEST_JOBS }} ansercore.test.testOnly ansercore.backend.exu.ExuDpiSpec ansercore.backend.BackendDpiSpec ansercore.integration.FrontendBackendDpiSpec

# Generate the real frontend/backend composition with system ports exposed.
sv-frontend-backend:
    mill -i ansercore.runMain ansercore.FrontendBackendMain out/frontend-backend --mem=external-test

# Ideal LSU model and the real frontend/backend with EXU DPI; no DRAMsim3 required.
sv-softmem:
    make -C rtl-sim/model/soft_mem rtl

test-softmem-native:
    make -C rtl-sim JOBS={{ TEST_JOBS }} test-native

test-softmem:
    make -C rtl-sim JOBS={{ TEST_JOBS }} regression

build-am-sim:
    make -C rtl-sim JOBS={{ TEST_JOBS }} build-am-sim

test-am image:
    out/sim/am-sim --profile=am --image="{{ image }}" --am-ebreak

build-linux-sim:
    make -C rtl-sim JOBS={{ TEST_JOBS }} build-linux-sim

test-linux image max_cycles="100000000":
    out/sim/am-sim --profile=linux --image="{{ image }}" --max-cycles={{ max_cycles }}

# Optional instruction refill timing through the existing DRAMsim3 service.
test-softmem-dram dram_src=(INSTALL_DIR / "repo/DRAMsim3"):
    make -C rtl-sim JOBS={{ TEST_JOBS }} DRAM_SRC="{{ dram_src }}" integration
