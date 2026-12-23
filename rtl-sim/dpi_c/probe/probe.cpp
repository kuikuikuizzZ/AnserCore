// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "dpi_c/probe/probe.hpp"
#include "dpi_c/context.hpp"
#include "probe_layout.hpp"
#include "service/monitor/events.hpp"

#include <stdexcept>
#include <string_view>

namespace {
template <class T> void put(std::optional<T> &entry, T data) {
  if (entry)
    throw std::logic_error("duplicate probe event in cycle");
  entry = data;
}

template <class T> T unpack(const uint64_t *words, int count) {
  if (!words || count != T::words)
    throw std::invalid_argument("monitor probe word count mismatch");
  return T::decode(words);
}
} // namespace

extern "C" void monitor_probe_push(const char *name, const uint64_t *words,
                                   int nwords) {
  using namespace probe_layout::monitor;
  DPIContext::invoke(__func__, [&](DPIContext &ctx) {
    if (!name || !ctx.events)
      throw std::logic_error("missing monitor name or cycle buffer");
    auto &events = *ctx.events;
    const std::string_view KIND(name);
    if (KIND == RobStatusEvent::name) {
      const auto E = unpack<RobStatusEvent>(words, nwords);
      put(events.status,
          RobStatus{E.head, E.occupancy, E.pendingWB, E.rabPending,
                    bool(E.headValid), bool(E.headWfi), bool(E.recovering),
                    E.minstret, E.mcause, E.mepc, E.mtval});
    } else if (KIND == IntWritebackEvent::name) {
      const auto E = unpack<IntWritebackEvent>(words, nwords);
      put(events.writes.at(E.lane), Writeback{E.pdest, E.data});
    } else if (KIND == RabCommitEvent::name) {
      const auto E = unpack<RabCommitEvent>(words, nwords);
      put(events.rab.at(E.lane),
          RabDestination{E.ldest, E.pdest, bool(E.rfWen), bool(E.fpWen)});
    } else if (KIND == RetireEvent::name) {
      const auto E = unpack<RetireEvent>(words, nwords);
      if (!E.commitMask || !E.retireCount)
        throw std::logic_error("empty retirement event");
      put(events.retirement, Retirement{E.commitMask, E.retireCount,
                                        E.destinations, bool(E.pcValid), E.pc});
    } else if (KIND == TrapEvent::name) {
      const auto E = unpack<TrapEvent>(words, nwords);
      put(events.trap, Trap{bool(E.isInterrupt), E.cause, E.pc, E.tval});
    } else if (KIND == RedirectEvent::name) {
      const auto E = unpack<RedirectEvent>(words, nwords);
      put(events.redirect, MonitorRedirect{E.target, E.fetchAction,
                                           bool(E.mispredict), bool(E.replay)});
    } else if (KIND == FenceEvent::name) {
      if (events.fence_i || !unpack<FenceEvent>(words, nwords).fenceI)
        throw std::logic_error("invalid fence event");
      events.fence_i = true;
    } else {
      throw std::invalid_argument("unknown monitor probe");
    }
  });
}
