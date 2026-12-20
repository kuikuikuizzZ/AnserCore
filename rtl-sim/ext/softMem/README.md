<!-- SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn> -->

<!-- SPDX-License-Identifier: MulanPSL-2.0 -->

# SoftMem 理想访存模型

SoftMem 通过 `BackendMemIO` 服务实际 Backend，维护 LSQ、按字节转发、重试、Load 唤醒与取消、退休写入、原子/MMIO 授权和维护握手。数据侧访问功能 RAM，不需要 DCache 或 L2。

在正常核级组合中，`FrontendBackend` 并列实例化 Frontend、Backend 和 SoftMem。Backend 不依赖具体访存模型。`MemModel.SoftMemDpi()` 选择当前模型，`ExternalTest` 将访存协议引出供测试驱动；未来 RTL 访存单元通过相同后端接口接入。

```mermaid
flowchart LR
    subgraph Core["FrontendBackend"]
        F["Frontend"] --> B["Backend<br/>Dispatch、IQ、DataPath、WB、ROB"]
        B <-->|"BackendMemIO"| S["SoftMem"]
    end
    S <-->|"DPI"| M["C++ Model"]
    M <-->|"MemoryBackend / Device"| P["仿真平台 RAM 与设备"]
```

## 目录边界

- `include/`、`src/`：不依赖 Verilator 的访存模型。
- `dpi/`：生成布局的编解码、模型实例注册和 DPI 入口。
- `adapters/`：独立测试 RAM。
- `tests/`：ISA、LSQ、协议、随机和独立 DPI 测试；`support/` 保存共享测试辅助代码。
- Scala 模型适配保留在 `ansercore/src/mem/softMem/`。

AM、后端和前后端整机驱动位于 [rtl-sim/sim](../../sim/README.md)，其 Scala 顶层位于 `ansercore/src/sim/`。取指回填桥、平台设备和 AM 退出判断属于仿真平台，不属于访存模型。

## 构建与验证

在项目开发环境中执行：

```sh
just test-softmem-native
make -C rtl-sim/ext/softMem JOBS=4 test-dpi
make -C rtl-sim/ext/softMem -j4 sanitize
make -C rtl-sim/ext/softMem JOBS=4 lint
```

模型产物在 `out/softMem/`。`SoftMemMain` 仅生成独立 SoftMem 顶层及其 ABI 头文件；系统顶层由 `ansercore.sim.SimMain` 生成。两者共用布局定义。

完整回归使用 `just test-softmem`，AM 使用 `just build-am-sim` 和 `just test-am IMAGE`。原 Makefile 的 `backend`、`integration-simple`、`integration`、`regression`、`regression-dram`、`programs`、`build-am-sim` 和 AM 原生测试目标保留为转发入口；集成产物在 `out/sim/`。

当前模型用于单 hart、Bare 和标量后端接口联调。它没有页表遍历、真实 DCache、完整 PMP/PMA 或多核一致性；不能用其仿真周期预测真实存储系统性能。ISA 行为依据本地 RISC-V 手册，握手与 C3 时序依据 AnserCore 协议。

详细事务流程见本地 [simMem.md](../../../markdown/simMem.md)，核级组合与 AM 设计见 [frontend_backend_memory.md](../../../markdown/frontend_backend_memory.md)。
