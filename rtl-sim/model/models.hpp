// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "model/device/address_map/device_bus.hpp"
#include "model/icache/refill.hpp"
#include "model/mmu/mmu.hpp"
#include "softmem/instances.hpp"

struct Models {
  Models(MemoryService &memory, const DRAMConfig &config, softmem::Board board)
      : mmu(memory), dram(create_dram(config)), devices(board) {}
  SoftMMU mmu;
  std::unique_ptr<DRAMModel> dram;
  softmem::DeviceBus devices;
  ICacheRefill refill;
  softmem::Instances lsu;
};
