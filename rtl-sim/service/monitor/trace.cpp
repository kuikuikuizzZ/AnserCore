// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "service/monitor/trace.hpp"
#include <iostream>
#include <sstream>

void TraceService::configure(softmem::Config &cfg) {
  if (state.config.trace_memory || state.config.trace_atomic)
    cfg.trace = [this](const softmem::MemoryEvent &e) {
      using Kind = softmem::EventKind;
      const bool ATOMIC = e.kind != Kind::ADDRESS && e.kind != Kind::STORE;
      if (state.replay ||
          !(ATOMIC ? state.config.trace_atomic : state.config.trace_memory))
        return;
      std::cerr << "SoftMem "
                << (ATOMIC                  ? "atomic"
                    : e.kind == Kind::STORE ? "store"
                                            : "issue")
                << " op=" << unsigned(e.op) << " va=0x" << std::hex << e.va
                << " pa=0x" << e.pa;
      if (e.kind == Kind::SC)
        std::cerr << " sc=" << (e.after ? "fail" : "success");
      if (e.kind == Kind::AMO || e.kind == Kind::LR)
        std::cerr << " before=0x" << e.before;
      if (e.kind == Kind::AMO || e.kind == Kind::STORE)
        std::cerr << " after=0x" << e.after;
      std::cerr << std::dec << " cycle=" << state.cycle + 1 << "\n";
    };
}

void TraceService::observe() {
  if (state.replay)
    return;
  const auto &events = state.events;
  const auto &options = state.config;
  const auto &io = state.io;
  const auto &linux_devices = state.models.devices;
  if (events.retirement && events.retirement->pc_valid)
    last_retired_pc = events.retirement->pc;
  if (options.trace_retire &&
      (events.retirement && events.retirement->pc_valid)) {
    const TraceEvent EVENT{state.cycle, events.retirement->pc};
    if (initial_trace.size() < 96)
      initial_trace.push_back(EVENT);
    retired_trace.push_back(EVENT);
    if (retired_trace.size() > 64)
      retired_trace.pop_front();
    if (state.cycle >= options.trace_from)
      std::cerr << "cycle " << state.cycle << " retired pc=0x" << std::hex
                << EVENT.pc << std::dec << "\n";
  }
  if (events.redirect) {
    ++redirect_count;
    last_redirect_target = events.redirect->target;
    if (state.cycle >= options.trace_from) {
      std::cerr << "cycle " << state.cycle << " redirect" << " target=0x"
                << std::hex << events.redirect->target << " satp=0x" << io.satp
                << " privilege=" << std::dec
                << static_cast<unsigned>(io.context.privilege) << "\n";
    }
    if (options.trace_retire) {
      redirect_trace.push_back({state.cycle, events.redirect->target});
      if (redirect_trace.size() > 32)
        redirect_trace.pop_front();
    }
  }
  if (events.trap) {
    ++trap_count;
    last_trap_cycle = state.cycle;
    last_trap = *events.trap;
  }
  if (options.trace_retire && events.trap) {
    std::ostringstream line;
    line << "cycle " << state.cycle << " trap pc=0x" << std::hex
         << events.trap->pc << " cause=0x"
         << static_cast<unsigned>(events.trap->cause) << " tval=0x"
         << events.trap->tval
         << " interrupt=" << static_cast<unsigned>(events.trap->interrupt);
    trap_trace.push_back(line.str());
    if (state.cycle >= options.trace_from)
      std::cerr << line.str() << "\n";
    if (trap_trace.size() > 16)
      trap_trace.pop_front();
  }
  if (options.trace_retire) {
    for (const auto &w : events.writes)
      if (w && w->pdest)
        physical_registers.at(w->pdest) = w->data;
    for (const auto &r : events.rab) {
      if (!r || !r->int_write || !r->ldest || r->ldest >= 32)
        continue;
      const auto ARCH_DEST = r->ldest;
      const auto VALUE = physical_registers.at(r->pdest);
      std::ostringstream line;
      line << "cycle " << state.cycle << " committed x" << ARCH_DEST << "=0x"
           << std::hex << VALUE;
      register_trace.push_back(line.str());
      if (state.cycle >= options.trace_from)
        std::cerr << line.str() << "\n";
      if (register_trace.size() > 128)
        register_trace.pop_front();
    }
  }
  if (options.trace_memory && options.board == softmem::Board::PROGRAM &&
      (state.cycle <= 500 || (state.cycle - 1) % 1000 == 0)) {
    const auto &rob = events.rob();
    const auto &refill = state.models.refill.stats();
    std::cerr << "cycle " << state.cycle - 1 << " pc 0x" << std::hex
              << (events.redirect ? events.redirect->target : 0) << " cause "
              << rob.cause << " tval " << rob.tval << std::dec << " redirect "
              << bool(events.redirect) << " head " << rob.head << " rob "
              << rob.occupancy << " pending " << rob.pending << " retired "
              << rob.minstret << " req " << refill.requests << " resp "
              << refill.completed << "\n";
  }
  if (options.progress_every && (state.cycle) % options.progress_every == 0) {
    std::cerr << "progress cycle=" << state.cycle
              << " retired=" << state.retired << " last_pc=0x" << std::hex
              << last_retired_pc << " satp=0x" << io.satp << std::dec
              << " privilege=" << static_cast<unsigned>(io.context.privilege)
              << " redirects=" << redirect_count
              << " uart_bytes=" << linux_devices.serial_output().size() << "\n";
    if (trap_count)
      std::cerr << "traps=" << trap_count << " last_cycle=" << last_trap_cycle
                << " pc=0x" << std::hex << last_trap.pc << " cause=0x"
                << last_trap.cause << " tval=0x" << last_trap.tval << std::dec
                << " interrupt=" << last_trap.interrupt << "\n";
  }
}
void TraceService::report() const {
  const auto &options = state.config;
  const auto &io = state.io;
  const auto &linux_devices = state.models.devices;
  if (!state.events.status)
    return;
  const auto &top = state.events.rob();
  std::cerr << options.profile << " stopped after " << state.cycle
            << " cycles, cause=0x" << std::hex << top.cause << " epc=0x"
            << top.epc << " tval=0x" << top.tval << std::dec
            << " retired=" << state.retired
            << " rob=" << static_cast<unsigned>(top.occupancy)
            << " head=" << static_cast<unsigned>(top.head)
            << " pending=" << static_cast<unsigned>(top.pending)
            << " head_valid=" << static_cast<unsigned>(top.head_valid)
            << " head_wfi=" << static_cast<unsigned>(top.head_wfi) << "\n";
  if (io.external_itlb) {
    std::cerr << "Linux MMU: satp=0x" << std::hex << io.satp << " privilege=0x"
              << static_cast<unsigned>(io.context.privilege)
              << " ITLB page faults=0x" << state.page_faults
              << " access faults=0x" << state.access_faults << std::dec
              << " last ICache line=0x" << std::hex
              << state.models.refill.stats().last_address << std::dec
              << " redirects=" << redirect_count << " last target=0x"
              << std::hex << last_redirect_target << std::dec
              << " mtime=" << linux_devices.time()
              << " mtimecmp=" << linux_devices.time_compare() << " mtip="
              << static_cast<unsigned>(linux_devices.timer_pending())
              << " msip="
              << static_cast<unsigned>(linux_devices.software_pending())
              << " UART accesses=" << linux_devices.uart_accesses()
              << " serial bytes=" << linux_devices.serial_output().size()
              << "\n";
  }
  if (options.trace_retire) {
    std::cerr << "Initial retired PCs (cycle, PC):\n";
    for (const auto &event : initial_trace)
      std::cerr << event.cycle << " 0x" << std::hex << event.pc << std::dec
                << "\n";
    std::cerr << "Recent retired PCs (cycle, PC):\n";
    for (const auto &event : retired_trace)
      std::cerr << event.cycle << " 0x" << std::hex << event.pc << std::dec
                << "\n";
    std::cerr << "Recent redirects (cycle, target):\n";
    for (const auto &event : redirect_trace)
      std::cerr << event.cycle << " 0x" << std::hex << event.pc << std::dec
                << "\n";
    std::cerr << "Recent committed integer register values:\n";
    for (const auto &line : register_trace)
      std::cerr << line << "\n";
    std::cerr << "Recent traps:\n";
    for (const auto &line : trap_trace)
      std::cerr << line << "\n";
  }
}
