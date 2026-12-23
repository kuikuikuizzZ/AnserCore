<!-- SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn> -->

<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# AnserCore 整核仿真

从仓库根目录运行。首次接触建议从三个短程序开始，依次验证取指异常、虚拟地址翻译和 UART 中断。

```sh
make -C rtl-sim JOBS=4 test-linux-platform
out/sim/am-sim --help
out/sim/am-sim --profile=am --am-ebreak --image=/path/to/am.bin --stats
out/sim/am-sim --profile=linux --image=/path/to/fw_payload.bin \
  --linux-success=RVISS_PID1_OK --progress-every=1000000 --max-cycles=100000000
```

| 工作 | 从哪里开始 |
| --- | --- |
| 看一拍发生了什么 | [Session](session/session.cpp)、[平台](platform/verilator/verilator.cpp)、[服务](service/services.cpp) |
| 接入真实后端和理想 LSU | [Scala 顶层](../ansercore/src/sim/SimTops.scala)、[SoftMem](model/soft_mem/README.md) |
| 新增观察事件 | [Probe](scala/probe/Probe.scala)、[事件定义](scala/monitor/BackendEvents.scala)、[接收](dpi_c/probe/probe.cpp) |
| 诊断启动或程序失败 | [开发指南](../docs/develop/rtl-sim.md)、[程序场景](tests/programs/scenarios.cpp) |

`just compile` 安装 `install/bin/ansercore`，默认 simple 无需外部 DRAM。`just test-softmem` 和 `just test-exu-dpi` 分别验证访存与执行模型。完整用法、参数表、目录迁移、统计口径、组合 EXU 例外和 Difftest 后续工作见开发指南。
