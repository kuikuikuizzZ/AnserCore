// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "service/state.hpp"
#include <deque>

class TraceService {
public:
  explicit TraceService(const SimState &s) : state(s) {}
  void configure(softmem::Config &cfg);
  void observe();
  void report() const;

private:
  const SimState &state;
  struct TraceEvent {
    uint64_t cycle, pc;
  };
  std::deque<TraceEvent> retired_trace, initial_trace, redirect_trace;
  std::deque<std::string> register_trace, trap_trace;
  std::array<uint64_t, 256> physical_registers{};
  uint64_t last_retired_pc = 0, redirect_count = 0, last_redirect_target = 0;
  uint64_t trap_count = 0, last_trap_cycle = 0;
  Trap last_trap{};
};
