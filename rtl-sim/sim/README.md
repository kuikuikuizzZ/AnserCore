<!-- SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn> -->

<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# 旧仿真构建入口

本目录的 Makefile 保留命令兼容，转发到 [rtl-sim](../README.md)。例如 `make -C rtl-sim/sim JOBS=4 regression` 与 `make -C rtl-sim JOBS=4 regression` 共用同一套目标和产物。

AM、Linux 和裸机联测已共用 `rtl-sim/main.cpp` 和 `session/`。示例、时序、设备表、命令行和测试清单见 [rtl-sim 开发指南](../../docs/develop/rtl-sim.md)。
