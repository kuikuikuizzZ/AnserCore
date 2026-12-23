// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "service/monitor/am_halt_monitor.hpp"
#include "service/monitor/monitor.hpp"
#include <iostream>

namespace {
class SystemMonitor final : public RunMonitor {
public:
  explicit SystemMonitor(SimState &s) : state(s) {}
  bool passed() override {
    if (state.config.board == softmem::Board::LINUX)
      return check_serial();
    const auto &events = state.events;
    softmem::AmBackendCycle cycle;
    for (const auto &w : events.writes)
      if (w)
        cycle.writes.push_back({unsigned(w->pdest), w->data});
    for (const auto &r : events.rab)
      if (r)
        cycle.rab.push_back(
            {r->int_write && r->ldest == 10, unsigned(r->pdest)});
    cycle.rab_pending = events.rob().rab_pending;
    if (events.retirement)
      cycle.retired_destinations = events.retirement->destinations;
    if (const auto &t = events.trap) {
      if (!t->interrupt && t->cause != 3) {
        std::cerr << "Unexpected exception pc=0x" << std::hex << t->pc
                  << " cause=0x" << t->cause << " tval=0x" << t->tval
                  << std::dec << "\n";
        throw std::runtime_error("unexpected AM exception");
      }
      cycle.trap_fire = true;
      cycle.interrupt = t->interrupt;
      cycle.cause = t->cause;
      cycle.pc = t->pc;
      cycle.tval = t->tval;
    }
    halt.observe(cycle);
    if (!halt.done())
      return false;
    const auto &exit = *halt.result();
    if (!state.replay)
      std::cout << "\nAM halt: pc=0x" << std::hex << exit.pc << " code=0x"
                << exit.code << std::dec << " ("
                << (exit.code == 0 ? "PASS" : "FAIL") << ")\n"
                << "simulation cycles: " << state.cycle << "\n";
    if (exit.code)
      throw std::runtime_error("nonzero AM exit code");
    return true;
  }

private:
  bool check_serial() {
    const auto &text = state.models.devices.serial_output();
    if (text.size() == checked)
      return false;
    checked = text.size();
    const auto &goal = state.config.linux_success;
    if (text.ends_with("sbi_trap_error:") ||
        text.ends_with("Kernel panic - not syncing:"))
      throw std::runtime_error("fatal UART output");
    if (!text.ends_with(goal))
      return false;
    if (!state.replay)
      std::cout << "\nLinux reached '" << goal << "' after " << state.cycle
                << " cycles\n";
    return true;
  }
  SimState &state;
  size_t checked = 0;
  softmem::AmHaltMonitor halt;
};
} // namespace
std::unique_ptr<RunMonitor> create_monitor(SimState &state) {
  return std::make_unique<SystemMonitor>(state);
}
