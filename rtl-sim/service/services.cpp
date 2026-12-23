// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "service/services.hpp"
#include "service/memory/translation.hpp"
#include "service/monitor/statistics.hpp"
#include <iostream>

void Services::configure(softmem::Config &cfg) {
  if (state.config.board != softmem::Board::PROGRAM)
    cfg.translate = [this](uint64_t address, unsigned bytes,
                           softmem::AccessType access) {
      return translate(state.models.mmu, state.io.context, address, bytes,
                       access);
    };
  trace.configure(cfg);
  monitor->configure(cfg);
}

void Services::before_tick() {
  state.events = {};
  auto &io = state.io;
  const auto &bus = state.models.devices;
  io.time = bus.time();
  if (io.external_itlb) {
    io.mtip = bus.timer_pending();
    io.msip = bus.software_pending();
    io.meip = bus.machine_external_pending();
    io.seip = bus.supervisor_external_pending();
  }
  state.models.refill.drive(io.refill, monitor->before_tick());
}

// Capture fetch translation before LSU effects. Drive it on the following tick.
void Services::sample() {
  auto &io = state.io;
  if (!io.external_itlb || !io.fetch)
    return;
  const auto VA = fetch_virtual_address(io.vpn, io.context);
  const auto RESULT = translate(state.models.mmu, io.context, VA, 1,
                                softmem::AccessType::FETCH);
  io.ppn = RESULT.physical_address >> 12;
  io.page_fault = RESULT.page_fault;
  io.access_fault = RESULT.access_fault;
  state.page_faults += io.page_fault;
  state.access_faults += io.access_fault;
}

bool Services::on_posedge() {
  auto &models = state.models;
  models.devices.tick();
  const auto &text = models.devices.serial_output();
  if (!state.replay && state.config.board != softmem::Board::PROGRAM &&
      printed < text.size()) {
    std::cout.write(text.data() + printed, text.size() - printed).flush();
    printed = text.size();
  }
  models.refill.advance(state.io.refill, state.ram, *models.dram);
  state.events.rob();
  if (state.events.retirement)
    state.retired += state.events.retirement->count;
  trace.observe();
  return monitor->passed();
}

void Services::finish(bool failed) {
  if (state.replay)
    return;
  if (failed)
    trace.report();
  report_statistics(state);
}
