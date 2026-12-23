// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include "model/dram/dram.hpp"
#include "softmem/memory.hpp"
#include <array>
#include <deque>
#include <map>

// One 64-byte line consists of two ordered 256-bit beats. Accepted IDs remain
// live across redirects until their final beat is consumed.
struct RefillPort {
  bool request_ready = false;
  bool request_valid = false;
  uint32_t request_id = 0;
  uint64_t request_address = 0;
  bool response_ready = false;
  bool response_valid = false;
  uint32_t response_id = 0;
  bool last = false;
  std::array<uint32_t, 8> data{};
};

struct RefillStats {
  uint64_t requests = 0, submitted = 0, completed = 0;
  uint64_t blocked = 0, waiting = 0, response_stalls = 0;
  uint64_t last_address = 0;
};

class ICacheRefill {
public:
  void drive(RefillPort &port, bool accept) const;
  void advance(const RefillPort &port, softmem::MemoryBackend &ram,
               DRAMModel &dram);
  bool empty() const { return live.empty(); }
  const RefillStats &stats() const { return counts; }

private:
  enum class Phase { QUEUED, IN_FLIGHT, READY };
  struct Line {
    uint64_t offset;
    Phase phase = Phase::QUEUED;
    std::array<uint32_t, 16> words{};
  };
  std::map<uint32_t, Line> live;
  std::deque<uint32_t> queued, ready;
  unsigned beat = 0;
  RefillStats counts;
};
