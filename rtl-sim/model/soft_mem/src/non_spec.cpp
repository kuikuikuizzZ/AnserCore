// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "softmem/model.hpp"

namespace softmem {
void Model::external_write(uint64_t address, unsigned bytes) {
  if (!reservation_state || !bytes)
    return;
  const auto START = reservation_state->address;
  const bool OVERLAP = address >= START
                           ? address - START < reservation_state->size
                           : START - address < bytes;
  if (OVERLAP)
    reservation_state.reset();
}

void Model::execute_atomic(Entry &e) {
  const Op OP = e.op();
  const unsigned BYTES = width(OP);
  if (is_sc(OP)) {
    const bool MATCH = reservation_state &&
                       reservation_state->address == e.address &&
                       reservation_state->size == BYTES;
    reservation_state.reset();
    if (e.fault != Fault::NONE)
      return;
    if (MATCH)
      ram_state.write(e.address, *e.data, BYTES);
    e.value = MATCH ? 0 : 1;
    if (MATCH)
      ++stats.sc_success;
    else
      ++stats.sc_failure;
    if (cfg_state.trace)
      cfg_state.trace(
          {EventKind::SC, OP, e.virtual_address, e.address, 0, e.value});
    return;
  }
  if (e.fault != Fault::NONE)
    return;
  const uint64_t BEFORE = ram_state.read(e.address, BYTES);
  e.value = extend(OP, BEFORE);
  if (is_lr(OP)) {
    ++stats.lr;
    if (cfg_state.trace)
      cfg_state.trace(
          {EventKind::LR, OP, e.virtual_address, e.address, BEFORE});
    reservation_state = Reservation{e.address, BYTES};
  } else {
    const uint64_t AFTER = amo_value(OP, BEFORE, *e.data);
    ++stats.amo;
    if (cfg_state.trace)
      cfg_state.trace(
          {EventKind::AMO, OP, e.virtual_address, e.address, BEFORE, AFTER});
    external_write(e.address, BYTES);
    ram_state.write(e.address, AFTER, BYTES);
  }
}

void Model::non_spec(unsigned head) {
  if (!granted_state) {
    // Never hold the authorization channel with a younger MMIO request.
    for (auto &e : entries_state) {
      if (e.id().rob == head && e.non_spec() && e.addressed && !e.terminal &&
          (is_load(e.op()) || e.data) && e.feedback_due <= cycle_state) {
        out_state.non_spec_request = e.id();
        break;
      }
    }
    return;
  }
  auto &e = *granted_state;
  out_state.mmio_busy = e.mmio;
  if (cycle_state < device_due_state)
    return;
  const bool STORE = e.mmio && !is_load(e.op());
  const unsigned LANE = e.mmio ? e.lane : 0;
  if (!STORE && (out_state.loads[LANE].result || out_state.loads[LANE].cancel))
    return;

  require(!e.side_effect && !e.terminal, "repeated irreversible action",
          e.id());
  if (e.mmio) {
    const auto BYTES = width(e.op());
    const auto REPLY = device_state->access(e.address, BYTES, STORE,
                                            e.data.value_or(0) & mask(BYTES));
    if (STORE)
      ++stats.mmio_writes;
    else
      ++stats.mmio_reads;
    if (REPLY.error) {
      ++stats.access_faults;
      e.fault = access_fault(e.op());
    } else if (!STORE)
      e.value = extend(e.op(), REPLY.value);
  } else {
    execute_atomic(e);
  }
  e.side_effect = true;
  if (STORE) {
    out_state.completions[0] = Completion{
        e.id(), 0, e.fault,
        e.fault == Fault::NONE ? e.address : e.virtual_address, true};
    out_state.completions[1] = Completion{e.id(), 1, Fault::NONE, 0, true};
    e.terminal = true;
  } else {
    result(e, LANE);
  }
  ++stats.completions;
  out_state.non_spec_done = e.id();
  e.non_spec_complete = true;
  granted_state = nullptr;
}
} // namespace softmem
