// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "model/device/address_map/device_bus.hpp"
#include "platform/platform.hpp"
#include "service/lightsss/lightsss.hpp"
#include "service/memory/memory.hpp"
#include "session/options.hpp"

struct SimConfig {
  MemoryConfig memory;
  DRAMConfig dram;
  LightSSSConfig lightsss;
  PlatformConfig platform;
  softmem::Board board = softmem::Board::AM;
  std::string profile = "am", scenario;
  std::string linux_success = "Run /init as init process";
  uint64_t max_cycles = 100000000, commit_timeout = 0;
  uint64_t trace_from = UINT64_MAX, progress_every = 0;
  bool am_ebreak = false, trace_retire = false, stats = false;
  bool trace_memory = false, trace_atomic = false;

  ParseStatus parse(int argc, char **argv);
};
