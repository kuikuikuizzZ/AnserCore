// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include "VTop.h"
#include "service/memory/memory.hpp"
#include "softmem/memory.hpp"

#include <array>
#include <deque>
#include <map>

namespace softmem {
// The instruction side owns the MemoryService timing queue exclusively.
// An accepted ID survives redirects until the second beat is consumed.
class ICacheMemoryBridge {
public:
  ICacheMemoryBridge(MemoryService &service, MemoryBackend &ram)
      : service_state(service), ram_state(ram) {}
  void drive(VTop &top, bool accept = true) const;
  void sample(const VTop &top);
  void advance();
  bool empty() const { return live_state.empty(); }
  uint64_t requests() const { return requests_state; }
  uint64_t completed() const { return completed_state; }

private:
  struct Line {
    uint64_t offset;
    bool submitted = false;
    bool returned = false;
    std::array<uint32_t, 16> words{};
  };
  MemoryService &service_state;
  MemoryBackend &ram_state;
  std::map<unsigned, Line> live_state;
  std::deque<unsigned> pending_state, ready_state;
  unsigned beat_state = 0;
  uint64_t requests_state = 0;
  uint64_t completed_state = 0;
};
} // namespace softmem
