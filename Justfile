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
    test -f .config

# Generate SystemVerilog files under out/verilog
sv:
    #!/usr/bin/env zsh
    set -e
    mill -i ansercore.run
    echo "SystemVerilog files are generated."

# Build the simulator using existing RTL (after just sv)
sim-build:
    #!/usr/bin/env zsh
    set -euo pipefail
    cd "{{ PRJ_ROOT }}"
    test -f .config
    mkdir -p "{{ BUILD_DIR }}/include"
    genconfig --header-path "{{ BUILD_DIR }}/include/autoconf.h"
    build="{{ BUILD_DIR }}/sim/$CONFIG_SIM_COMPILER"
    cmake -S "{{ PRJ_ROOT }}/rtl-sim" -B "$build" -G Ninja -DCMAKE_CXX_COMPILER="$CONFIG_SIM_CXX"
    cmake --build "$build" --parallel "{{ BUILD_JOBS }}"
    mkdir -p "{{ INSTALL_DIR }}/bin"
    cmake -E copy_if_different "$build/ansercore" "{{ INSTALL_DIR }}/bin/ansercore"

# Generate RTL and build the AnserCore simulator
compile: sv sim-build
    obj_dir={{ BUILD_DIR }}/verilator/{{ target }}/$CONFIG_DRAM_BACKEND
    mkdir -p "$obj_dir"

    # Zsh recursive glob (**/*) with (N) nullglob qualifier: collect matches into an array.
    vsrc=({{ BUILD_DIR }}/verilog/**/*.sv(N))
    # Exclude separately built libraries and their test entry points, keeping other simulator sources recursive.
    setopt extendedglob
    sim_src_dir="{{ PRJ_ROOT }}/rtl-sim"
    csrc=("$sim_src_dir"/**/*.cpp~"$sim_src_dir"/ext/*(N))

    verilator_flags=(
        --cc -Mdir "$obj_dir" --top-module {{ target }} --prefix VTop
        --timescale 1ns/1ns --no-timing
        --compiler "$CONFIG_SIM_COMPILER"
        -O3 --x-assign fast --x-initial fast --noassert --autoflush
        -Wno-UNUSEDSIGNAL -Wno-DECLFILENAME -Wno-UNOPTFLAT
        --trace-fst --exe -o ansercore
    )

    cxx_flags=(-g -O3 -flto -DEMU_TRACE_FST -I"{{ PRJ_ROOT }}/rtl-sim")
    ld_flags=(-flto -pthread)

    # Verilator from Nixpkgs is built with GNU tools, which causes minor
    # flag-compatibility mismatches under Clang (e.g. -Wno-subobject-linkage).
    # Because this is harmless here and Verilator notes Clang is typically ~10%
    # faster, we still keep Clang as the default toolchain and silence the
    # unknown-option warnings.
    #
    # See also:
    # - https://github.com/verilator/verilator/issues/4510
    # - https://veripool.org/guide/latest/simulating.html#benchmarking-optimization
    if [[ "$CONFIG_SIM_COMPILER" == "clang" ]]; then
        cxx_flags+=(-Wno-unknown-warning-option)
    fi
    if [[ "$CONFIG_DRAM_BACKEND" == "dramsim3" ]]; then
        cxx_flags+=(-DEMU_DRAMSIM3 -I"{{ INSTALL_DIR }}/include")
        ld_flags+=("{{ INSTALL_DIR }}/lib/libdramsim3.a")
    fi

    # Zsh arrays: $arr expands per element; "${arr[*]}" joins elements into one string for -CFLAGS/-LDFLAGS.
    verilator $verilator_flags -CFLAGS "${cxx_flags[*]}" -LDFLAGS "${ld_flags[*]}" $csrc $vsrc
    make -C "$obj_dir" -f VTop.mk -j "{{ BUILD_JOBS }}" \
        CXX="$CONFIG_SIM_CXX" LINK="$CONFIG_SIM_LINK" AR="$CONFIG_SIM_AR"
    rm -f "{{ INSTALL_DIR }}/bin/ansercore"
    cp "$obj_dir/ansercore" "{{ INSTALL_DIR }}/bin/ansercore"

# Build the AnserCore RTL simulator
compile: (_compile "AnserCore")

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
    bash rtl-sim/ext/softfu/build.sh out/softfu --test

_exu-dpi-libs mode:
    mill -i ansercore.runMain ansercore.backend.exu.ExuDpiCatalog out/exu-dpi
    bash verification/exu_dpi/build.sh out/exu-dpi {{ mode }}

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
    make -C rtl-sim/ext/softMem rtl

test-softmem-native:
	make -C rtl-sim/sim JOBS={{ TEST_JOBS }} test-native

test-softmem:
    make -C rtl-sim/sim JOBS={{ TEST_JOBS }} regression

build-am-sim:
    make -C rtl-sim/sim JOBS={{ TEST_JOBS }} build-am-sim

test-am image:
    out/sim/am-sim --profile=am --image="{{ image }}" --am-ebreak

build-linux-sim:
    make -C rtl-sim/sim JOBS={{ TEST_JOBS }} build-linux-sim

test-linux image max_cycles="100000000":
    out/sim/am-sim --profile=linux --image="{{ image }}" --max-cycles={{ max_cycles }}

# Optional instruction refill timing through the existing DRAMsim3 service.
test-softmem-dram dram_src=(INSTALL_DIR / "repo/DRAMsim3"):
    make -C rtl-sim/sim JOBS={{ TEST_JOBS }} DRAM_SRC="{{ dram_src }}" integration
