// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "icache_memory_bridge.hpp"

#include <stdexcept>

namespace softmem {
void ICacheMemoryBridge::drive(VTop &t, bool accept) const {
  t.l2_req_ready = accept && live_state.size() < 8;
  t.l2_resp_valid = !ready_state.empty();
  if (ready_state.empty())
    return;
  const unsigned ID = ready_state.front();
  t.l2_resp_bits_id = ID;
  t.l2_resp_bits_last = beat_state == 1;
  const auto &line = live_state.at(ID);
  for (unsigned i = 0; i < 8; ++i)
    t.l2_resp_bits_data[i] = line.words[8 * beat_state + i];
}

void ICacheMemoryBridge::sample(const VTop &t) {
  if (t.l2_resp_valid && t.l2_resp_ready) {
    if (++beat_state == 2) {
      live_state.erase(ready_state.front());
      ready_state.pop_front();
      beat_state = 0;
      ++completed_state;
    }
  }
  if (t.l2_req_valid && t.l2_req_ready) {
    const uint64_t ADDRESS = t.l2_req_bits_addr << 5;
    if ((ADDRESS & 63) || !ram_state.contains(ADDRESS, 64))
      throw std::logic_error("ICache request outside executable RAM");
    const unsigned ID = t.l2_req_bits_id;
    if (!live_state.emplace(ID, Line{ADDRESS - ram_state.base()}).second)
      throw std::logic_error("ICache reused an outstanding ID");
    ++requests_state;
    pending_state.push_back(ID);
  }
}

void ICacheMemoryBridge::advance() {
  if (!pending_state.empty()) {
    const unsigned ID = pending_state.front();
    auto &line = live_state.at(ID);
    if (service_state.accept(line.offset, ID, false)) {
      line.submitted = true;
      pending_state.pop_front();
    }
  }
  if (!service_state.on_rising_edge())
    throw std::runtime_error("MemoryService failed to advance");
  const auto RESPONSE = service_state.take_response(false);
  if (!(RESPONSE & (1ULL << 32)))
    return;
  const unsigned ID = uint32_t(RESPONSE);
  auto &line = live_state.at(ID);
  if (!line.submitted || line.returned)
    throw std::logic_error("unexpected DRAM completion");
  line.returned = true;
  // One immutable snapshot across backpressure, after the LSU's commit edge.
  for (unsigned i = 0; i < 8; ++i) {
    const uint64_t WORD = ram_state.read_word(line.offset + i * 8);
    line.words[2 * i] = WORD;
    line.words[2 * i + 1] = WORD >> 32;
  }
  ready_state.push_back(ID);
}
} // namespace softmem
