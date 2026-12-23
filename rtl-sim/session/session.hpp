// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "dpi_c/context.hpp"
#include "service/services.hpp"
#include "session/progress.hpp"
#include <csignal>

enum class SessionState { RUNNING, NORMAL, ERROR, INTERNAL_ERROR, INTERRUPTED };

class Session {
public:
  Session(const SimConfig &config, int argc, char **argv);
  int run(const volatile std::sig_atomic_t &stop_requested);

private:
  bool checkpoint();
  void step();
  SessionState status = SessionState::RUNNING;
  CommitWatchdog watchdog;
  const SimConfig CONFIG;
  MemoryService memory;
  Models models;
  SimState state;
  Services services;
  std::unique_ptr<LightSSSService> lightsss;
  // Reset and final callbacks must see live services, models and memory.
  DPIContext dpi;
  std::unique_ptr<Platform> platform;
};
