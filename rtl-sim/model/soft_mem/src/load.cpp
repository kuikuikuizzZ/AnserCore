// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "softmem/model.hpp"
#include <algorithm>

namespace softmem {
// For each byte, select the youngest older matching writer. Source zero
// denotes RAM. Retired sources stay in the load's snapshot and hence cannot
// be mistaken for a newly discovered alias.
void Model::validate(Entry &load) {
  std::array<const Entry *, 8> writers{};
  bool unknown = false;
  const unsigned SIZE = width(load.op());
  for (const auto &s : entries_state) {
    if (&s == &load)
      break;
    if (is_load(s.op()))
      continue;
    if (is_atomic(s.op()))
      return;
    if (!s.addressed) {
      unknown = true;
      continue;
    }
    if (s.mmio || s.fault != Fault::NONE ||
        (is_cbo(s.op()) && s.op() != Op::CBO_ZERO))
      continue;
    const uint64_t BASE = is_cbo(s.op()) ? s.address & ~63ULL : s.address;
    for (unsigned i = 0; i < SIZE; ++i) {
      const uint64_t BYTE = load.address + i;
      if (BYTE >= BASE && BYTE - BASE < width(s.op()))
        writers[i] = &s;
    }
  }

  if (load.read) {
    for (unsigned i = 0; i < SIZE; ++i)
      if (!load.replay && writers[i] &&
          writers[i]->sequence > load.sources[i]) {
        ++stats.violations;
        load.replay = true;
      }
    load.validated = !unknown;
    return;
  }

  if (unknown && !cfg_state.speculate)
    return;
  bool need_ram = false;
  for (unsigned i = 0; i < SIZE; ++i) {
    auto *s = writers[i];
    if (!s)
      need_ram = true;
    else if (!s->data && !is_cbo(s->op()))
      return;
  }

  uint64_t value = need_ram ? ram_state.read(load.address, SIZE) : 0;
  for (unsigned i = 0; i < SIZE; ++i) {
    const Entry *s = writers[i];
    if (!s)
      continue;
    load.sources[i] = s->sequence;
    const uint64_t BYTE =
        is_cbo(s->op())
            ? 0
            : (*s->data >> (8 * (load.address + i - s->address))) & 0xff;
    value = (value & ~(0xffULL << (8 * i))) | (BYTE << (8 * i));
  }
  stats.speculative += unknown;
  stats.load_reads += need_ram;
  if (!need_ram)
    ++stats.forwarded;
  else if (std::any_of(writers.begin(), writers.end(),
                       [](auto *p) { return p != nullptr; }))
    ++stats.partial;
  load.value = extend(load.op(), value);
  load.read = true;
  load.validated = !unknown;
}

void Model::result(Entry &e, unsigned lane) {
  auto &out = out_state.loads.at(lane);
  require(!out.result && !out.cancel && !e.terminal,
          "duplicate result or conflicting C3 slot", e.id());
  const bool WRITE =
      e.fault == Fault::NONE && !e.replay && !is_prefetch(e.op());
  const auto VALUE = e.fault != Fault::NONE ? e.virtual_address
                     : e.replay             ? 0
                                            : e.value;
  stats.replays += e.replay;
  out.result = Result{e.id(),
                      e.alloc.pdest,
                      VALUE,
                      WRITE && e.alloc.int_wen,
                      WRITE && e.alloc.fp_wen,
                      e.fault,
                      e.replay,
                      e.mmio};
  e.terminal = true;
}

void Model::schedule_results() {
  // C3 is reserved per physical lane. A cancelled attempt cannot also
  // complete on another lane at the same boundary.
  for (auto &e : entries_state) {
    if (!e.prediction || *e.prediction != cycle_state)
      continue;
    e.prediction.reset();
    if (e.validated && !e.replay && cycle_state >= e.earliest) {
      result(e, e.lane);
    } else {
      auto &port = out_state.loads[e.lane];
      require(!port.result && !port.cancel, "overlapping prediction", e.id());
      ++stats.cancels;
      port.cancel = e.id();
      e.earliest = std::max(e.earliest, cycle_state + 1);
    }
  }
  // Older ready operations win. An irreversible transaction must not be
  // starved by a continuous stream of independent younger loads.
  if (granted_state && cycle_state >= device_due_state)
    return;
  for (auto &e : entries_state) {
    if (!e.addressed || e.terminal || e.prediction || e.non_spec() ||
        !is_load(e.op()) || cycle_state < e.earliest ||
        cycle_state < e.feedback_due ||
        (!e.validated && e.fault == Fault::NONE))
      continue;
    auto &port = out_state.loads[e.lane];
    if (!port.cancel && !port.result)
      result(e, e.lane);
  }
}
} // namespace softmem
