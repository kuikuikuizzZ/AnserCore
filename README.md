# AnserCore

## Development

### Nix Setup and Dependencies

This project uses the [Nix ecosystem](https://wiki.nixos.org/wiki/Nix_ecosystem) to manage toolchains and dependencies. If you do not have Nix installed (or lack root privileges), you can set up a portable Nix installation with [nix-user-chroot](https://github.com/nix-community/nix-user-chroot). We strongly recommend reading the upstream [nix-user-chroot README](https://github.com/nix-community/nix-user-chroot#readme) for full setup and troubleshooting instructions.

Set up a portable Nix installation:

```sh
# Install nix-user-chroot (or download a static binary from its releases page:
# https://github.com/nix-community/nix-user-chroot#download-static-binaries).
cargo install nix-user-chroot

# In this example, Nix is installed under ./.nix in the AnserCore project root.
# Feel free to install it in any other directory you prefer.
cd /path/to/AnserCore
mkdir -m 0755 ./.nix
nix-user-chroot ./.nix bash -c "curl -L https://nixos.org/nix/install | bash"

# Enter the chroot shell.
nix-user-chroot ./.nix bash -l
```

Once Nix is installed (or if you already have Nix available), enter the development shell:

```sh
# Enable flakes via CLI flags, or add `experimental-features = nix-command flakes`
# to your nix.conf and run `nix develop` directly.
nix --extra-experimental-features "nix-command flakes" develop
```

Entering the devshell prints all available commands and `just` recipes; run `menu`, `recipes`, or `just --list` at any time to view them again.

### Quick Start

Inside the development shell, run:

```sh
# Check instruction fetch, paging and external interrupts with small test images.
make -C rtl-sim JOBS=4 test-linux-platform

# Build and run the real frontend and backend with a raw AM image.
just compile
install/bin/ansercore --profile=am --am-ebreak --image=/path/to/am.bin --stats
```

The default simple timing model needs no external DRAM library. Use `just setup`
to configure an optional DRAMSim3 build. The [simulator guide](docs/develop/rtl-sim.md)
covers firmware images, Linux UART markers, DPI interfaces, tracing and checkpoints.

## Acknowledgements

AnserCore is a processor core derived directly from the Kunminghu microarchitecture of [XiangShan](https://github.com/OpenXiangShan/XiangShan), through a combination of design simplification, module rewrites, and partial code reuse. We use the same technology stack as XiangShan. We are deeply grateful to the XiangShan Project and its contributors for making such a high-quality, high-performance processor design openly available for us to study and build upon.

AnserCore is under heavy development. We are still in the process of reviewing and documenting the provenance of our codebase, distinguishing between code inherited from upstream projects, code adapted from existing implementations, and code written independently by our contributors. As a result, some copyright notices and attributions may still be incomplete or inaccurate.

**For those studying, using, or redistributing AnserCore**, please be aware that our copyright notices apply only to our own contributions and do not supersede the original copyright notices of XiangShan or any other upstream projects. You must respect the original copyright holders' rights and comply with the applicable upstream licenses.

We also perform preliminary automated license, copyright, and code similarity checks in our CI pipeline. The results are provided for reference and may not capture all instances of upstream code reuse.

We especially welcome feedback from contributors to XiangShan and other upstream projects. If you identify any missing or incorrect attribution, licensing issues, or other concerns, please feel free to [open an issue](https://github.com/Yakkhini/AnserCore/issues).

## RTL development and tests

The frontend and backend share `ansercore/src` and the Mill 1.1.2 / Scala 2.13.18 /
Chisel 7.16.0 toolchain. Tests live in `ansercore/test/src` and use native ChiselSim
with the same production RTL; no separate Chisel 6 build is used.

Inside `nix develop`:

```sh
just check
just test-only ansercore.backend.rob.RobFtqCommitSpec
just test
just sv-backend
just sv-frontend-backend
```

RTL unit tests and generation do not require DRAMsim3 setup.
`just core-sim` uses the installed system simulator with `CONFIG_SIM_ARGS`.
`just sv-frontend-backend` generates the real composition with MMU, ICache-L2,
platform and LSU ports exposed; it does not supply a complete memory system.

Both RTL entry points default to the protocol stub. To run the optional
EXU DPI-C model, use `just test-exu-dpi`. Run
`just sv-backend-dpi` or `just sv-frontend-backend-dpi` for simulation RTL
and static libraries in `out/exu-dpi`. The two optional cycle counts set
the DIV and FDIV/SQRT delays. `just test-softfu` runs the standalone C++
ISA vectors. `just test-exu-dpi-native` also checks every generated opcode
through the C ABI using Python 3.10+ and the standard library, without
elaborating RTL.

Test artifacts are retained under `out/chiselsim`. Set `ANSER_KEEP_TEST_ARTIFACTS=0`
to remove artifacts after successful tests; failed tests are always retained.
CI uses this setting to bound disk usage. `ANSER_TEST_JOBS` controls the
number of concurrent test workers (default 2; CI uses 1). Each Verilator build
uses two compilation jobs. Full backend regressions take substantially longer
than individual protocol suites.

## LICENSE

Project source code is licensed under Mulan PSL v2 unless otherwise marked.
The bundled [SoftFloat sources](rtl-sim/ext/softfloat/LICENSE) retain their
upstream BSD license.

```
Copyright (c) 2026 ECOS Team <ecos-all@ict.ac.cn>
AnserCore is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details.
```
