// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "service/state.hpp"

// Each executable links one policy. Test-only hooks stay in tests/programs.
class RunMonitor {
public:
  virtual ~RunMonitor() = default;
  virtual void configure(softmem::Config &) {}
  virtual bool before_tick() { return true; }
  virtual bool passed() = 0;
};
std::unique_ptr<RunMonitor> create_monitor(SimState &state);
