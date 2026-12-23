// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include <autoconf.h>
#include <memory>

#ifdef CONFIG_SOFT_BACKEND
#include "model/backend/backend.hpp"
#endif
#include "model/device/clint.hpp"
#include "model/device/plic.hpp"
#include "model/device/uart.hpp"
#include "model/dram/dram.hpp"
#include "model/device/address_map/device_bus.hpp"
#include "model/icache/refill.hpp"
#include "model/mmu/mmu.hpp"
#include "softmem/instances.hpp"

struct Models {
  explicit Models(MemoryService &memory)
      : mmu(memory),
#ifdef CONFIG_SOFT_BACKEND
        backend({memory, mmu, clint, plic, uart}, PMAParams::RAM_BASE),
#endif
        dram(create_dram()) {
  }

  // The backend's port refers to this instance's MMU and devices.
  Models(const Models &) = delete;
  Models &operator=(const Models &) = delete;

  Models(MemoryService &memory, const DRAMConfig &config, softmem::Board board)
      : mmu(memory), dram(create_dram(config)), devices(board) {}
  SoftMMU mmu;
  SoftCLINT clint;
  SoftPLIC plic;
  SoftUART uart;
#ifdef CONFIG_SOFT_BACKEND
  SoftBackend backend;
#endif
  std::unique_ptr<DRAMModel> dram;
  softmem::DeviceBus devices;
  ICacheRefill refill;
  softmem::Instances lsu;
};
