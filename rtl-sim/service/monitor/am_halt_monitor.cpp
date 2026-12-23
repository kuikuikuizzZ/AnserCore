// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "am_halt_monitor.hpp"

#include <stdexcept>

namespace softmem {
void AmHaltMonitor::reset() {
  for (auto &value : physical_state)
    value = 0;
  a0_state = 0;
  drain_state = 0;
  trap_pc = 0;
  trap_tval = 0;
  waiting_state = false;
  exit_state.reset();
}

void AmHaltMonitor::observe(const AmBackendCycle &cycle) {
  if (exit_state)
    return;

  for (const auto &write : cycle.writes) {
    if (write.address >= 256)
      throw std::out_of_range("AM integer physical register index");
    if (write.address != 0)
      physical_state[write.address] = write.data;
  }

  for (const auto &entry : cycle.rab) {
    if (entry.physical >= 256)
      throw std::out_of_range("AM RAB physical register index");
    if (entry.writes_a0)
      a0_state = entry.physical == 0 ? 0 : physical_state[entry.physical];
  }

  if (waiting_state) {
    if (cycle.rab.size() > drain_state)
      throw std::logic_error(
          "AM RAB retired beyond the pending EBREAK boundary");
    drain_state -= cycle.rab.size();
    if (drain_state == 0)
      exit_state = AmExit{trap_pc, trap_tval, a0_state};
    return;
  }

  if (!cycle.trap_fire || cycle.interrupt || cycle.cause != 3)
    return;

  const auto COMMITS = cycle.rab.size();
  if (cycle.rab_pending + cycle.retired_destinations < COMMITS)
    throw std::logic_error("AM RAB retirement accounting underflow");
  drain_state = cycle.rab_pending + cycle.retired_destinations - COMMITS;
  trap_pc = cycle.pc;
  trap_tval = cycle.tval;
  waiting_state = true;
  if (drain_state == 0)
    exit_state = AmExit{trap_pc, trap_tval, a0_state};
}
} // namespace softmem
