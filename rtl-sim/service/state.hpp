// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "model/models.hpp"
#include "service/memory/rtl_sim_memory.hpp"
#include "service/monitor/events.hpp"
#include "session/profile.hpp"

struct SimState {
  const SimConfig &config;
  Models &models;
  softmem::RtlSimMemory ram;
  PlatformIO io{};
  CycleEvents events{};
  uint64_t cycle = 0, retired = 0, page_faults = 0, access_faults = 0;
  bool replay = false;
  SimState(const SimConfig &config, Models &models, MemoryService &memory)
      : config(config), models(models),
        ram(memory, softmem::DEFAULT_BASE, memory.ram_bytes()) {
    io.base = ram.base();
    io.size = ram.size();
    io.external_itlb = config.board == softmem::Board::LINUX;
  }
};
