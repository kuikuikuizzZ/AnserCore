// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "softmem/model.hpp"

#include <algorithm>
#include <bit>
#include <stdexcept>
#include <string>

namespace softmem {
Model::Model(MemoryBackend &ram, Config config, Device *device)
    : ram_state(ram), cfg_state(std::move(config)), device_state(device) {
  require(cfg_state.loads && cfg_state.sta && cfg_state.std_ports &&
              cfg_state.completions >= 2,
          "insufficient port widths");
  require(cfg_state.lq_entries && cfg_state.lq_entries <= lq_state.size() &&
              cfg_state.sq_entries && cfg_state.sq_entries <= sq_state.size() &&
              std::has_single_bit(cfg_state.rob_entries) &&
              cfg_state.commit_width &&
              cfg_state.commit_width <= cfg_state.rob_entries &&
              cfg_state.dispatch_width,
          "invalid LSQ or ROB configuration");
  require(cfg_state.load_latency && cfg_state.device_latency,
          "latencies must be positive");
  reset();
}

void Model::require(bool ok, const char *reason, Id id) const {
  if (!ok)
    throw std::logic_error("SoftMem cycle " + std::to_string(cycle_state) +
                           " ROB " + std::to_string(id.rob) + "." +
                           std::to_string(id.uop) + " " + reason);
}

void Model::reset() {
  cycle_state = sequence_state = 0;
  entries_state.clear();
  lq_state.fill(nullptr);
  sq_state.fill(nullptr);
  live_state = allocated_state = retired_state = cancelled_state =
      cancel_delay_state = {};
  granted_state = nullptr;
  device_due_state = 0;
  reservation_state.reset();
  maintenance_state.reset();
  deferred_state.clear();
  out_state = {};
  out_state.ready.resize(cfg_state.loads + cfg_state.sta + cfg_state.std_ports);
  out_state.feedback.resize(cfg_state.loads + cfg_state.sta);
  out_state.loads.resize(cfg_state.loads);
  out_state.completions.resize(cfg_state.completions);
  set_ready();
}

void Model::set_ready() {
  unsigned index = 0;
  auto group = [&](Port port, unsigned lanes) {
    for (unsigned lane = 0; lane < lanes; ++lane)
      out_state.ready[index++] =
          !cfg_state.stall || !cfg_state.stall(cycle_state, port, lane);
  };
  // Every entry already owns storage at dispatch, including both store halves.
  group(Port::LOAD, cfg_state.loads);
  group(Port::ADDRESS, cfg_state.sta);
  group(Port::DATA, cfg_state.std_ports);
  out_state.maintenance_ready = !maintenance_state;
}

const CycleOutput &Model::step(const CycleInput &in) {
  if (in.reset) {
    reset();
    return out_state;
  }

  // Consume the previous registered handshake before publishing new outputs.
  ++cycle_state;
  if (in.grant) {
    require(!granted_state && out_state.non_spec_request == in.grant &&
                in.grant->rob == in.commit.head && !killed(*in.grant, in.flush),
            "invalid non-speculative grant", *in.grant);
    auto it = std::find_if(entries_state.begin(), entries_state.end(),
                           [&](const Entry &e) { return e.id() == *in.grant; });
    require(it != entries_state.end() && !it->terminal, "stale grant",
            *in.grant);
    granted_state = &*it;
    device_due_state = cycle_state + cfg_state.device_latency - 1;
  }
  if (in.maintenance_taken) {
    require(out_state.maintenance_response.has_value(),
            "unexpected maintenance ack");
    maintenance_state.reset();
  }
  if (in.maintenance) {
    require(out_state.maintenance_ready &&
                in.maintenance->id.rob == in.commit.head &&
                !killed(in.maintenance->id, in.flush),
            "maintenance request without head permission", in.maintenance->id);
    maintenance_state = in.maintenance;
  }

  std::fill(out_state.feedback.begin(), out_state.feedback.end(),
            FeedbackPort{});
  std::fill(out_state.loads.begin(), out_state.loads.end(), LoadPort{});
  std::fill(out_state.completions.begin(), out_state.completions.end(),
            std::nullopt);
  out_state.non_spec_request.reset();
  out_state.non_spec_done.reset();
  out_state.mmio_busy = false;
  out_state.maintenance_response.reset();
  out_state.cancel = cancel_delay_state;
  cancel_delay_state = {};

  commit(in.commit);
  require(in.allocations.size() <= cfg_state.dispatch_width,
          "dispatch overflow");
  for (const auto &a : in.allocations)
    allocate(a);
  flush(in.flush);
  receive(in);

  for (auto &e : entries_state)
    if (e.addressed && !e.terminal && is_load(e.op()) && !e.mmio &&
        !is_prefetch(e.op()) && e.fault == Fault::NONE && !e.validated)
      validate(e);

  schedule_results();
  non_spec(in.commit.head);
  store_completions();
  maintain();
  set_ready();
  check_conservation();
  return out_state;
}

void Model::maintain() {
  if (!maintenance_state)
    return;
  const auto HEAD = maintenance_state->id;
  // The adapter only grants the ROB head. A pending older operation is a
  // protocol error, never a reason to wait for younger speculative entries.
  for (const auto &e : entries_state) {
    const auto AGE = (HEAD.rob - e.id().rob) & (2 * cfg_state.rob_entries - 1);
    require(!AGE || AGE >= cfg_state.rob_entries,
            "maintenance passed older LSU work", HEAD);
  }
  if (!granted_state && !out_state.non_spec_done)
    out_state.maintenance_response = HEAD;
}
} // namespace softmem
