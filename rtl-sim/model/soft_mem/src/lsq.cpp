// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "softmem/model.hpp"

#include <algorithm>

namespace softmem {
static void add(Counts &counts, Op op) {
  counts.loads += (ownership(op) & 1) != 0;
  counts.stores += (ownership(op) & 2) != 0;
}

bool Model::killed(Id id, const std::optional<Redirect> &redirect) const {
  if (!redirect)
    return false;
  const unsigned DISTANCE =
      (id.rob - redirect->rob) & (2 * cfg_state.rob_entries - 1);
  return DISTANCE ? DISTANCE < cfg_state.rob_entries : redirect->itself;
}

void Model::allocate(const Allocation &a) {
  const auto &k = a.key;
  require(k.id.rob < cfg_state.rob_entries * 2 && k.lq < lq_state.size() &&
              k.sq < sq_state.size() && !(a.int_wen && a.fp_wen),
          "invalid allocation", k.id);
  const unsigned OWNS = ownership(a.op);
  if (OWNS & 1)
    require(!lq_state[k.lq] && live_state.loads < cfg_state.lq_entries,
            "LQ collision or overflow", k.id);
  if (OWNS & 2)
    require(!sq_state[k.sq] && live_state.stores < cfg_state.sq_entries,
            "SQ collision or overflow", k.id);
  for (const auto &e : entries_state)
    require(e.id() != k.id, "duplicate LSU identity", k.id);
  auto &e = entries_state.emplace_back(a, ++sequence_state);
  if (OWNS & 1)
    lq_state[k.lq] = &e;
  if (OWNS & 2)
    sq_state[k.sq] = &e;
  add(live_state, a.op);
  add(stats.allocated, a.op);
  stats.peak.loads = std::max(stats.peak.loads, live_state.loads);
  stats.peak.stores = std::max(stats.peak.stores, live_state.stores);
}

void Model::release(Entry &e, Counts &delta) {
  const auto &k = e.alloc.key;
  require(&e != granted_state, "cannot remove an irreversible transaction",
          k.id);
  if (ownership(e.op()) & 1) {
    require(lq_state[k.lq] == &e && live_state.loads, "stale LQ release", k.id);
    lq_state[k.lq] = nullptr;
    --live_state.loads;
  }
  if (ownership(e.op()) & 2) {
    require(sq_state[k.sq] == &e && live_state.stores, "stale SQ release",
            k.id);
    sq_state[k.sq] = nullptr;
    --live_state.stores;
  }
  add(delta, e.op());
}

void Model::commit(const Commit &c) {
  require(c.count <= cfg_state.commit_width &&
              c.head < cfg_state.rob_entries * 2,
          "invalid retirement window");
  Counts expected;
  unsigned prefix = 0;
  bool past_window = false;
  const auto MASK_ROB = cfg_state.rob_entries * 2 - 1;
  for (const auto &e : entries_state) {
    if (((e.id().rob - c.head) & MASK_ROB) >= c.count) {
      past_window = true;
      continue;
    }
    require(!past_window && e.terminal && !e.replay && e.fault == Fault::NONE,
            "out of order, incomplete, faulting or replaying retirement",
            e.id());
    require(!e.non_spec() || e.non_spec_complete, "retiring without grant",
            e.id());
    add(expected, e.op());
    ++prefix;
  }
  // Check the complete batch before the first irreversible RAM write.
  require(expected == c.release, "lcommit/scommit mismatch", {c.head, 0});
  for (unsigned i = 0; i < prefix; ++i) {
    auto &e = entries_state.front();
    if (!e.non_spec() && !is_load(e.op())) {
      if (e.op() == Op::CBO_ZERO) {
        const uint64_t LINE = e.address & ~63ULL;
        ++stats.store_writes;
        external_write(LINE, 64);
        for (unsigned b = 0; b < 64; b += 8)
          ram_state.write(LINE + b, 0, 8);
      } else if (!is_cbo(e.op())) {
        external_write(e.address, width(e.op()));
        ram_state.write(e.address, e.data.value(), width(e.op()));
        ++stats.store_writes;
        if (cfg_state.trace)
          cfg_state.trace({EventKind::STORE, e.op(), e.virtual_address,
                           e.address, 0, *e.data & mask(width(e.op()))});
      }
    }
    release(e, stats.retired);
    entries_state.pop_front();
  }
}

void Model::flush(const std::optional<Redirect> &redirect) {
  if (!redirect)
    return;
  require(!maintenance_state || !killed(maintenance_state->id, redirect),
          "cannot flush accepted maintenance");
  std::erase_if(deferred_state, [&](const auto &f) {
    return killed(f.response.key.id, redirect);
  });
  for (auto it = entries_state.begin(); it != entries_state.end();) {
    if (!killed(it->id(), redirect)) {
      ++it;
      continue;
    }
    require(!it->non_spec_complete || it->fault != Fault::NONE,
            "redirect after successful irreversible action", it->id());
    release(*it, cancel_delay_state);
    it = entries_state.erase(it);
  }
  stats.cancelled.loads += cancel_delay_state.loads;
  stats.cancelled.stores += cancel_delay_state.stores;
}

void Model::check_conservation() const {
  require(stats.allocated.loads == stats.retired.loads + stats.cancelled.loads +
                                       live_state.loads &&
              stats.allocated.stores == stats.retired.stores +
                                            stats.cancelled.stores +
                                            live_state.stores,
          "LSQ allocation conservation failed");
}
} // namespace softmem
