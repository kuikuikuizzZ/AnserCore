// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "session/session.hpp"
#include <iostream>

Session::Session(const SimConfig &settings, int argc, char **argv)
    : CONFIG(settings), memory(CONFIG.memory),
      models(memory, CONFIG.dram, CONFIG.board), state(CONFIG, models, memory),
      services(state), dpi(models.lsu, &memory, &models) {
  if (CONFIG.lightsss.enabled)
    lightsss = std::make_unique<LightSSSService>(CONFIG.lightsss);
  bind_dpi(dpi, state, services);
  platform = create_platform(
      CONFIG.platform, state.io, [this] { services.sample(); }, argc, argv);
  if (!lightsss)
    platform->open_waveform();
}

bool Session::checkpoint() {
  platform->prepare_clone();
  const auto ROLE = lightsss->checkpoint();
  platform->at_clone();
  if (ROLE == CheckpointRole::REPLAY) {
    state.replay = true;
    platform->open_waveform();
  }
  return ROLE != CheckpointRole::ERROR;
}

void Session::step() {
  if (lightsss && lightsss->checkpoint_due() && !checkpoint()) {
    status = SessionState::INTERNAL_ERROR;
    return;
  }
  services.before_tick();
  platform->tick();
  ++state.cycle;
  if (dpi.failed() || platform->has_error())
    throw std::runtime_error("simulation tick failed");
  if (services.on_posedge()) {
    status = SessionState::NORMAL;
    return;
  }
  if (platform->has_finished())
    throw std::runtime_error("RTL finished before the expected exit");
  if (watchdog.expired(state.events, state.config.commit_timeout))
    throw std::runtime_error("commit timeout");
  if (state.cycle >= state.config.max_cycles)
    throw std::runtime_error("simulation timeout");
  if (lightsss && lightsss->replay_complete(state.cycle))
    status = SessionState::NORMAL;
}

int Session::run(const volatile std::sig_atomic_t &stop_requested) {
  try {
    platform->reset();
    if (dpi.failed() || platform->has_error() || platform->has_finished())
      throw std::runtime_error("reset failed");
    while (status == SessionState::RUNNING) {
      if (stop_requested)
        status = SessionState::INTERRUPTED;
      else
        step();
    }
  } catch (const std::exception &e) {
    std::cerr << (state.replay ? "Replay" : "Simulation")
              << " failed: " << e.what() << " at cycle " << state.cycle << "\n";
    status = SessionState::ERROR;
  }
  platform->finish();
  if (dpi.failed() || platform->has_error())
    status = SessionState::ERROR;
  if (lightsss)
    lightsss->finish(status == SessionState::ERROR, state.cycle);
  services.finish(status != SessionState::NORMAL);
  if (status == SessionState::INTERRUPTED)
    return 130;
  return status == SessionState::NORMAL ? 0 : 1;
}
