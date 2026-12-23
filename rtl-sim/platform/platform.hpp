/*
 * SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
 *
 * SPDX-License-Identifier: MulanPSL-2.0
 */

#ifndef SIM_PLATFORM_PLATFORM_HPP
#define SIM_PLATFORM_PLATFORM_HPP

#include <memory>

#include "model/icache/refill.hpp"
#include "model/mmu/types.hpp"
#include <functional>

class OptionSet;
struct PlatformConfig {
  uint32_t reset_cycles = 4;
  bool dump_wave = false, dump_wave_full = false;
  std::string wave_path;
};

struct PlatformIO {
  RefillPort refill;
  MMUContext context{};
  uint64_t satp = 0, base = 0, size = 0, time = 0, vpn = 0, ppn = 0;
  bool mtip = false, msip = false, meip = false, seip = false;
  bool external_itlb = false, fetch = false, page_fault = false,
       access_fault = false;
};

class Platform {
public:
  virtual ~Platform() = default;
  virtual void reset() = 0;
  virtual void tick() = 0;
  virtual bool has_finished() = 0;
  virtual bool has_error() = 0;
  virtual void finish() = 0;
  virtual void open_waveform() = 0;
  // Quiesce worker threads before fork, then restore them in both processes.
  virtual void prepare_clone() = 0;
  virtual void at_clone() = 0;
};

void register_platform_options(OptionSet &options, PlatformConfig &config);
std::unique_ptr<Platform> create_platform(const PlatformConfig &, PlatformIO &,
                                          std::function<void()>, int argc,
                                          char **argv);

#endif
