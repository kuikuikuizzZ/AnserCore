// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "service/monitor/monitor.hpp"
#include "service/monitor/trace.hpp"

class Services {
public:
  explicit Services(SimState &s)
      : state(s), monitor(create_monitor(s)), trace(s) {}
  void configure(softmem::Config &cfg);
  void before_tick();
  void sample();
  bool on_posedge();
  void finish(bool failed);

private:
  SimState &state;
  std::unique_ptr<RunMonitor> monitor;
  TraceService trace;
  size_t printed = 0;
};
