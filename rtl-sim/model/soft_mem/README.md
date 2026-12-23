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

## 目录边界和生成接口

- `include/softmem/` 和 `src/` 定义可独立运行的理想访存模型。
- `ansercore/src/mem/softMem/` 提供后端适配和 `SoftMemDpiLayout`。`rtl-sim/dpi_c/soft_mem/` 只做布局编解码与 ABI 绑定。
- `rtl-sim/tests/soft_mem/` 放独立模型和 DPI 测试，`tests/support/` 提供 RAM 与测试设备。共用 MMU 测试在 `tests/mmu/`。
- 系统顶层由 `ansercore.sim.SimMain` 生成。功能 RAM、取指时序、设备和整机终止条件见 [开发指南](../../../docs/develop/rtl-sim.md)。

`anser_softmem_step(instance, layout_crc, reset, payload, response)` 对应一个上升沿。Scala 从后端参数生成 `softmem_layout.hpp`；C++ 校验版本、校验码、端口、队列和提交宽度。每次 step 读取上一拍握手，再生成下拍可见的结果。复位清除在途项、LR 保留和统计，保留 RAM 内容。

## 看一条 Load 为什么重放

假定 ROB 14 是尚未给出地址的 SD，ROB 16 是地址已知的 LD，两者都访问 A。模型先为 Load 逐字节记录来源，0 表示 RAM，其他值是 Store 的内部顺序号。老 Store 的地址稍后到达。如果某一字节出现了比快照来源更年轻、仍老于 Load 的写者，标记这条 Load 需要重放。即使新旧数据相等也要报告。若 ROB 15 已经把这几个字节全部覆盖，14 的到达不会改变来源。

已知地址但数据未到的相关 Store 会阻塞读取。多个相关写者按逐字节最近者合并，剩余字节从 RAM 补齐。C0 提前唤醒预订 C3 结果位。到期时数据未准备好或发生违例就发送 cancel，随后可返回 replay。普通 Store 的地址与数据分别接受，允许 STD 早到并跨 STA 重试保留。提交批次先整批验证，再按年龄写 RAM。被冲刷的普通 Store 不产生写入。

原子和 MMIO 请求只有在 ROB 头满足授权协议后才执行，设备等待期间不重复操作。LR 建立地址和宽度保留，重叠写使之失效。SC 消耗保留，成功返回 0，失败返回 1；故障单独上报。AMO 从旧值生成新值，向目的返回旧值。当前是单 hart 功能模型。aq/rl 元数据参与接口一致性检查，不能由此推断已模拟完整多核 RVWMO。

## 如何读统计

`--stats` 的 `lsq` 行分别给出 LQ 和 SQ 的累计分配、退休、取消、峰值及当前占用。每个队列独立满足 `allocated = retired + cancelled + live`。原子占用 LQ、SQ 各一项，所以两列求和不等于访存指令数。峰值在分配后、同拍冲刷前采样。

| 字段 | 计数时刻 |
| --- | --- |
| `ldu`、`sta`、`std_data` | 通过身份、lane 和 ready 校验的请求。冲刷掉的请求不计，重新握手另计一次。 |
| `retries`、`late_feedback` | 本次地址尝试选择重试、选择延后反馈的次数，可同时发生。 |
| `load_reads`、`store_writes` | 普通 Load 从 RAM 取数，普通 Store 提交写入。CBO.ZERO 按一条清零事务计，原子与设备单列。 |
| `forwarded`、`partial` | 全部字节来自前递、部分来自前递的 Load 数。 |
| `speculative`、`violations`、`replays`、`cancels` | 越过未知地址读取、首次发现错误来源、送出 replay 结果、取消提前唤醒。遇到冲刷时这些数可不同。 |
| `grants`、`completions` | 不可推测请求的授权和完成，故障也占一次完成。 |
| `lr`、`sc_success`、`sc_failure`、`amo` | 无访问故障的实际操作。SC 保留不匹配计入失败，地址故障只记异常。 |
| `mmio_reads`、`mmio_writes` | 已经调用设备的读写，含设备返回错误的请求。 |
| `page_faults`、`access_faults`、`misaligned` | 数据侧发现的页错误、访问错误及未对齐，含尚未退休的操作。 |

例如 4 Load 和 2 Store 的定向转发用例中，SH 覆盖 A+2 和 A+3，更新的 SB 又覆盖 A+3。LD 和 LWU 需要拼接 RAM，LBU 和 LHU 可完全前递。预期 `ldu=4 sta=2 std_data=2 forwarded=2 partial=2 load_reads=2 store_writes=2`。对应 `tests/soft_mem/lsq/lsq.cpp`。

## 验证

```sh
just test-softmem-native
make -C rtl-sim/model/soft_mem JOBS=4 test-dpi
make -C rtl-sim/model/soft_mem -j4 sanitize
just test-softmem
make -C rtl-sim PROGRAMS=load_raw_replay integration-simple
out/sim/frontend-simple --scenario=load_raw_replay \
  --image=out/sim/programs/load_raw_replay.bin --stats
```

ISA 预期使用独立常数和本地 RISC-V 20260917 的 `#ldst`、`#nanboxing`、`#ext:zalrsc`、`#ext:zaamo` 及 `#sec:lrscseq`。分配、重试、C3、授权与冲刷遵循项目协议。随机用例分别运行 1L/1S、2L/1S、2L/2S 和 4L/2S；后两项是模型级覆盖。系统实测端口取决于生成布局。模型不包含真实 DCache、缓存一致性或多核时序。
