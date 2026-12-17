<!-- SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn> -->

<!-- SPDX-License-Identifier: MulanPSL-2.0 -->

# SoftMem 联测入口

SoftMem 是通过 `BackendMemIO` 接入真实后端的 C++ 理想访存模型。它维护 LSQ、按字节转发、RAW 重取、退休写入、原子与 MMIO 授权，以及异常和维护握手。数据侧直接访问 RAM，不需要 DCache 或 L2。

两个联测顶层均使用当前 `ExuModel.Dpi()`：

- `SoftMemBackendTop`：C++ 驱动直接提供指令和 PC，检查后端到退休的流程。
- `SoftMemSimTop`：真实 Frontend + Backend + SoftMem，Bare 取指，共享 RAM，检查完整程序。

`SoftMem` 顶层用于单独检查 DPI 位布局和逐拍协议。以上顶层由 `ansercore.mem.softMem.SoftMemMain` 生成；项目原有的 `AnserCore` 顶层仍是独立入口。

## 为什么目录比 SoftFU 多

两者的核心都采用 `include/`、`src/`、`tests/`。差别来自职责范围，以及目前没有完全统一的集成目录边界。

| 内容 | SoftFU | SoftMem |
| --- | --- | --- |
| 核心职责 | 给定操作数，计算整数、分支或浮点结果 | 维护跨拍访存事务，决定等待、转发、重试、完成与副作用 |
| 周期状态放在哪里 | Scala `ExuBlock` 保存流水、忙状态和反压结果 | C++ `Model::step` 保存 LSQ、依赖、授权、保留状态，Scala 负责接口适配与断言 |
| DPI 连接 | 仓库的 `verification/exu_dpi/` | 本目录 `dpi/` |
| 存储适配 | 不管理 RAM 或设备 | `adapters/` 对接独立 RAM 和已有 MemoryService |
| 联测环境 | `ansercore/test/` 的 EXU、Backend、FrontendBackend 测试 | `sim/` 驱动与 `tests/programs/` 裸机程序 |
| 构建范围 | `build.sh` 构建计算库和语义测试，DPI 另行构建 | `Makefile` 同时管理模型、DPI、RTL 联测和程序镜像 |

例如 `ADD(6, 7)` 可以直接返回 13；其结果在哪拍出现由 EXU 流水决定。而一条 `LD` 需要先判断是否有老 Store 覆盖、数据是否到齐、是否被 Flush，再决定返回数据或要求重取。这说明 SoftMem 的状态模块更多，但不要求把 DPI 和整机驱动都放在模型目录里。

当前 SoftMem 仍保留恢复副本的内部组织，所以只比较 `softfu/` 和 `softMem/` 会高估两者的结构差别。应把 SoftFU 的外部 DPI 与联测目录一起比较。本次将 C++ 子树移入 `rtl-sim/ext/softMem/`，Scala 适配层仍位于 `ansercore/src/mem/softMem/`。

```mermaid
flowchart LR
    E["Scala EXU<br/>流水、反压、冲刷"] --> ED["verification/exu_dpi"]
    ED --> F["ext/softfu<br/>计算结果"]
    B["BackendMemIO"] --> MD["Scala SoftMem + C++ dpi/"]
    MD --> M["ext/softMem/src<br/>LSQ 与跨拍事务"]
    M --> A["adapters/<br/>RAM 与设备"]
```

从模块边界看，后续可以把 SoftMem 的 DPI、驱动和程序联测归入独立验证目录，让两个 `ext` 库的边界更一致。需要保留的差异是访存模型的跨拍状态，而不是目录层数或构建脚本形式。

移入 `rtl-sim` 后，C++ 命名和格式按该目录现有规则整理，DPI 头文件改为 `.hpp`，汇编公共片段改为 `common.inc`。生成器同步使用新的 C++ 枚举名，位布局和协议含义保持不变。预提交检查覆盖不依赖生成头的源码；依赖 `VTop.h` 或 `softmem_layout.hpp` 的部分使用下列入口检查全部 20 个 C++ 编译单元：

```sh
make -C rtl-sim/ext/softMem JOBS=4 lint
```

该目标需要项目开发环境的 `clang-tidy`，并自动准备相应生成头。

| 比较维度 | 当前组织的影响 |
| --- | --- |
| 正确性 | 目录迁移不改变 ISA 或握手；SoftMem 必须继续验证状态事件和提交副作用，SoftFU 则以独立计算向量为基础 |
| PPA | 两者都是宿主机上的软件模型；目录组织不产生硬件面积、功耗或频率收益，也没有宿主性能改善的实测结论 |
| 时序与关键路径 | 保留 EXU 的 RTL 流水和 SoftMem 的周期协议；C++ 扫描成本不能当作硬件关键路径 |
| 可读性 | 同目录便于顺着一次访存看完模型与联测，但模型和验证的边界不如 SoftFU 清楚 |
| 维护与扩展 | 核心可单独编译；当前 Makefile 还承担 RTL、DPI 和程序构建，维护面较广 |
| 模块化与耦合 | 核心通过 MemoryBackend/Device 抽象访问存储；`dpi/`、`sim/` 依赖后端布局和生成头，不属于通用模型接口 |
| 验证与迁移成本 | 搬目录需要核对仓库根路径、生成头、链接依赖和检查规则；进一步拆分验证目录时仍需覆盖相同的分层回归 |

## 构建与运行

在仓库根目录、项目开发环境中执行：

```sh
just test-softmem-native
just test-softmem
```

也可以直接分层运行。需要 Mill、JDK、C++20 编译器、GNU Make 4.3+、Verilator，以及 `riscv64-linux-gnu-gcc/objcopy`。Mill 使用仓库 `build.mill` 锁定的版本和依赖。

```sh
make -C rtl-sim/ext/softMem -j4 test
make -C rtl-sim/ext/softMem -j4 sanitize
make -C rtl-sim/ext/softMem JOBS=4 test-dpi backend
make -C rtl-sim/ext/softMem JOBS=4 integration-simple
```

`make -C rtl-sim/ext/softMem JOBS=4 regression` 汇总模型、DPI、Backend 和 simple 程序联测。输出位于 `out/softMem/`，构建会生成 RTL、SoftMem 布局和 EXU 操作码，并链接本仓库的 EXU DPI、SoftFU、SoftFloat。Verilator 启用 Chisel 协议断言。

默认执行 `tests/programs/` 下全部 19 个程序。只运行某个程序可使用：

```sh
make -C rtl-sim/ext/softMem JOBS=4 PROGRAMS=exu_memory_chain integration-simple
```

`exu_memory_chain` 从 RAM 加载 6、7，经过乘除得到 7，再经过浮点转换、加法、融合乘加和除法得到 15.0，最后写回 RAM 并比较独立常量。其他程序覆盖读写宽度、浮点访存、转发、重取、Flush、LR/SC、AMO、故障、MMIO 中断、维护和队列回绕。

程序入口为 `0x80000000`，默认 RAM 为 256 MiB。程序通过向 `RAM base + 0x700` 写入 `0x5a` 报告成功，写入其他非零值表示失败。驱动还检查各场景事件并排空取指请求。`SOFTMEM_TRACE=1` 可打印诊断信息。

## 可选 DRAMsim3

```sh
just test-softmem-dram /path/to/DRAMsim3
# Equivalent Make target:
make -C rtl-sim/ext/softMem JOBS=4 DRAM_SRC=/path/to/DRAMsim3 integration
```

它仅改变取指回填的延迟模型，数据侧仍是理想 RAM。默认配置为 DRAMsim3 的 `configs/xiangshan_DDR4_8Gb_x8_3200_1ch_xmp.ini`，可通过 `DRAM_INI` 覆盖；构建需要 CMake。`regression-dram` 汇总两种取指模式。

## 范围

这是单 hart、Bare 下的接口联测环境；没有增加页表遍历、完整 PMP/PMA、多核一致性或 UART/CLINT 等平台设备。MMIO 使用测试设备，`mtip` 由驱动注入。默认 CSR 配置也未在此次迁移中扩展为完整的平台 ISA 声明。

ISA 向量按项目的 RISC-V 手册检查，测试源码标明相应章节；握手、C3 和取消延迟按 AnserCore 协议检查。真实 Cache 的性能、完整内存序以及系统软件兼容性需要各自的后续验证。

本地详细设计与读写流程示例见 [simMem.md](../../../markdown/simMem.md)。
