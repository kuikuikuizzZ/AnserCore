// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "refill.hpp"
#include <algorithm>
#include <stdexcept>

void ICacheRefill::drive(RefillPort &port, bool accept) const {
  port.request_ready = accept && live.size() < 8;
  port.response_valid = !ready.empty();
  if (ready.empty())
    return;
  port.response_id = ready.front();
  port.last = beat == 1;
  const auto &line = live.at(port.response_id);
  std::copy_n(line.words.begin() + beat * 8, 8, port.data.begin());
}

void ICacheRefill::advance(const RefillPort &port, softmem::MemoryBackend &ram,
                           DRAMModel &dram) {
  if (port.response_valid) {
    if (!port.response_ready) {
      ++counts.response_stalls;
    } else if (++beat == 2) {
      live.erase(ready.front());
      ready.pop_front();
      beat = 0;
      ++counts.completed;
    }
  }
  if (port.request_valid && port.request_ready) {
    const uint64_t ADDRESS = port.request_address;
    if ((ADDRESS & 63) || !ram.contains(ADDRESS, 64))
      throw std::logic_error("ICache request outside executable RAM");
    if (!live.emplace(port.request_id, Line{ADDRESS - ram.base()}).second)
      throw std::logic_error("ICache reused an outstanding ID");
    counts.last_address = ADDRESS;
    ++counts.requests;
    queued.push_back(port.request_id);
  }

  if (!queued.empty()) {
    auto &line = live.at(queued.front());
    if (dram.request(line.offset, false, queued.front())) {
      queued.pop_front();
      line.phase = Phase::IN_FLIGHT;
      ++counts.submitted;
    } else {
      ++counts.blocked;
    }
  }

  // This port owns the timing model. SimpleDRAM can return a line in this tick.
  dram.tick();
  uint32_t id = 0;
  if (dram.complete(false, &id)) {
    auto &line = live.at(id);
    if (line.phase != Phase::IN_FLIGHT)
      throw std::logic_error("unexpected DRAM completion");
    // Snapshot once, after this cycle's store effects, before exposing beat 0.
    for (unsigned i = 0; i < 8; ++i) {
      const uint64_t WORD = ram.read_word(line.offset + i * 8);
      line.words[2 * i] = WORD;
      line.words[2 * i + 1] = WORD >> 32;
    }
    line.phase = Phase::READY;
    ready.push_back(id);
  }
  counts.waiting += !live.empty() && ready.empty();
}
