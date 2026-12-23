// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "service/monitor/statistics.hpp"
#include "service/state.hpp"
#include <iostream>

void report_statistics(const SimState &state) {
  if (state.config.stats) {
    const auto &model = state.models.lsu.get(0);
    const auto &s = model.statistics();
    const auto &r = state.models.refill.stats();
    auto queue = [](const char *name, softmem::Counts q) {
      std::cerr << " " << name << "_lq=" << q.loads << " " << name
                << "_sq=" << q.stores;
    };
    std::cerr << "lsq";
    queue("allocated", s.allocated);
    queue("retired", s.retired);
    queue("cancelled", s.cancelled);
    queue("peak", s.peak);
    queue("live", model.occupancy());
    std::cerr << "\nsoftmem"
              << " ldu=" << s.ldu << " sta=" << s.sta
              << " std_data=" << s.std_data << " retries=" << s.retries
              << " late_feedback=" << s.late_feedback
              << " load_reads=" << s.load_reads
              << " store_writes=" << s.store_writes
              << " forwarded=" << s.forwarded << " partial=" << s.partial
              << " speculative=" << s.speculative
              << " violations=" << s.violations << " replays=" << s.replays
              << " cancels=" << s.cancels << " grants=" << s.grants
              << " completions=" << s.completions << " lr=" << s.lr
              << " sc_success=" << s.sc_success
              << " sc_failure=" << s.sc_failure << " amo=" << s.amo
              << " mmio_reads=" << s.mmio_reads
              << " mmio_writes=" << s.mmio_writes
              << " page_faults=" << s.page_faults
              << " access_faults=" << s.access_faults
              << " misaligned=" << s.misaligned << "\n";
    std::cerr << "stats cycles=" << state.cycle << " retired=" << state.retired
              << " ipc="
              << (state.cycle ? double(state.retired) / state.cycle : 0)
              << " requests=" << r.requests << " submitted=" << r.submitted
              << " completed=" << r.completed << " dram_blocked=" << r.blocked
              << " waiting=" << r.waiting
              << " response_stalls=" << r.response_stalls << "\n";
  }
}
