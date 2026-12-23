// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "softmem/model.hpp"

namespace softmem {
void Model::receive(const CycleInput &in) {
  for (const auto &f : deferred_state) {
    const Key &k = f.response.key;
    Entry *owner = f.port < cfg_state.loads ? lq_state[k.lq] : sq_state[k.sq];
    require(owner && owner->sequence == f.sequence, "stale late feedback",
            k.id);
    out_state.feedback[f.port].late = f.response;
  }
  deferred_state.clear();

  std::vector<bool> fired(out_state.ready.size());
  for (const auto &r : in.requests) {
    const auto &k = r.key;
    if (killed(k.id, in.flush))
      continue;
    const bool LOAD = r.port == Port::LOAD;
    const bool DATA = r.port == Port::DATA;
    const unsigned LANES = LOAD   ? cfg_state.loads
                           : DATA ? cfg_state.std_ports
                                  : cfg_state.sta;
    const unsigned INDEX =
        r.lane + (LOAD ? 0 : cfg_state.loads + (DATA ? cfg_state.sta : 0));
    require(r.lane < LANES && !fired[INDEX] && out_state.ready[INDEX],
            "invalid or blocked request lane", k.id);
    fired[INDEX] = true;
    Entry *p = LOAD ? lq_state.at(k.lq) : sq_state.at(k.sq);
    require(p && p->id() == k.id && is_load(p->op()) == LOAD,
            "missing allocation or wrong port kind", k.id);
    auto &e = *p;
    if (DATA) {
      // STD has no LQ key or op. The accepted data survives STA retries.
      require(!e.data, "duplicate STD", k.id);
      ++stats.std_data;
      e.data = r.operand;
      continue;
    }

    require(e.alloc.key == k && !e.addressed && cycle_state > e.feedback_due,
            "STA/LDU identity mismatch or duplicate attempt", k.id);
    if (r.metadata) {
      const auto &m = *r.metadata;
      require(m.op == e.op() && m.pdest == e.alloc.pdest &&
                  m.int_wen == e.alloc.int_wen && m.fp_wen == e.alloc.fp_wen &&
                  (!is_atomic(m.op) || m.aqrl == e.alloc.aqrl),
              "issue metadata disagrees with dispatch", k.id);
    }
    const auto ATTEMPT =
        cfg_state.attempt ? cfg_state.attempt(cycle_state, r) : Attempt{};
    if (LOAD)
      ++stats.ldu;
    else
      ++stats.sta;
    stats.retries += ATTEMPT.retry;
    stats.late_feedback += ATTEMPT.late;
    Feedback f{k, ATTEMPT.retry};
    e.feedback_due = cycle_state + unsigned(ATTEMPT.late);
    if (ATTEMPT.late)
      deferred_state.push_back({INDEX, e.sequence, f});
    else
      out_state.feedback[INDEX].early = f;
    if (ATTEMPT.retry)
      continue;

    address(e, r);
    if (cfg_state.trace)
      cfg_state.trace(
          {EventKind::ADDRESS, e.op(), e.virtual_address, e.address});
    switch (e.fault) {
    case Fault::STORE_PAGE:
    case Fault::LOAD_PAGE:
      ++stats.page_faults;
      break;
    case Fault::STORE_ACCESS:
    case Fault::LOAD_ACCESS:
      ++stats.access_faults;
      break;
    case Fault::STORE_MISALIGNED:
    case Fault::LOAD_MISALIGNED:
      ++stats.misaligned;
      break;
    case Fault::NONE:
      break;
    }
    if (LOAD && cfg_state.early_wakeup && e.alloc.int_wen && !e.mmio &&
        e.fault == Fault::NONE && !is_prefetch(e.op()) && !granted_state) {
      e.prediction = cycle_state + 3;
      out_state.loads[r.lane].wakeup = Wakeup{k.id, e.alloc.pdest};
    }
  }
}

void Model::address(Entry &e, const Request &r) {
  const Op OP = e.op();
  e.addressed = true;
  e.lane = r.lane;
  e.earliest = cycle_state + cfg_state.load_latency - 1;
  e.virtual_address = effective_address(OP, r.operand, r.displacement);
  e.address = e.virtual_address;
  if (is_prefetch(OP)) {
    e.validated = true;
    return;
  }

  const unsigned BYTES = width(OP);
  const AccessType ACCESS =
      is_atomic(OP) ? (is_lr(OP)   ? AccessType::LOAD
                       : is_sc(OP) ? AccessType::STORE
                                   : AccessType::ATOMIC)
                    : (is_load(OP) ? AccessType::LOAD : AccessType::STORE);
  if (cfg_state.translate) {
    const auto TRANSLATED =
        cfg_state.translate(e.virtual_address, BYTES, ACCESS);
    if (TRANSLATED.page_fault)
      e.fault = ACCESS == AccessType::STORE || ACCESS == AccessType::ATOMIC
                    ? Fault::STORE_PAGE
                    : Fault::LOAD_PAGE;
    else if (TRANSLATED.access_fault)
      e.fault = access_fault(OP);
    else
      e.address = TRANSLATED.physical_address;
  }
  const uint64_t BASE = is_cbo(OP) ? e.address & ~63ULL : e.address;
  if (e.fault != Fault::NONE) {
    e.validated = true;
  } else if (!is_cbo(OP) && (BASE & (BYTES - 1))) {
    e.fault = access_fault(OP, true);
  } else if (!ram_state.contains(BASE, BYTES)) {
    if (!is_atomic(OP) && !is_cbo(OP) && device_state &&
        device_state->contains(BASE, BYTES))
      e.mmio = true;
    else
      e.fault = access_fault(OP);
  }
  if (cfg_state.fault && e.fault == Fault::NONE && !e.mmio)
    e.fault = cfg_state.fault(OP, e.virtual_address);
}

void Model::store_completions() {
  unsigned port = out_state.completions[0] ? 2 : 0;
  for (auto &e : entries_state) {
    if (is_load(e.op()) || e.non_spec() || !e.addressed || e.terminal ||
        e.feedback_due > cycle_state)
      continue;
    // SchedulerMem duplicates CBO/LR into the STD queue. Drain that child
    // before letting the one-completion transaction retire.
    if (is_cbo(e.op()) && !e.data)
      continue;
    if (port == out_state.completions.size())
      return;
    if (!e.address_sent) {
      out_state.completions[port++] = Completion{
          e.id(), 0, e.fault,
          e.fault == Fault::NONE ? e.address : e.virtual_address, false};
      e.address_sent = true;
      if (e.fault != Fault::NONE || is_cbo(e.op())) {
        e.terminal = true;
        continue;
      }
    }
    if (e.data && !e.data_sent && port < out_state.completions.size()) {
      out_state.completions[port++] =
          Completion{e.id(), 1, Fault::NONE, 0, false};
      e.data_sent = true;
      e.terminal = true;
    }
  }
}
} // namespace softmem
