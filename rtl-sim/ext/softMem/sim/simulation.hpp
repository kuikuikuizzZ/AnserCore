// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "VTop.h"
#include "VTop__Dpi.h"
#include "softmem_dpi.hpp"

namespace softmem {
class Simulation {
public:
  Simulation(MemoryBackend &ram, Config cfg, Device *device) {
    dpi::configure(0, ram, std::move(cfg), device);
    anser_softmem_init(0);
    top.clock = 0;
  }
  ~Simulation() {
    top.final();
    anser_softmem_destroy(0);
  }
  void tick() {
    top.clock = 0;
    top.eval();
    top.clock = 1;
    top.eval();
    top.clock = 0;
    top.eval();
    context.timeInc(1);
  }
  void reset() {
    top.reset = 1;
    for (unsigned i = 0; i < 4; ++i)
      tick();
    top.reset = 0;
    top.eval();
  }
  const Model &model() const { return dpi::model(0); }
  VerilatedContext context;
  VTop top{&context};
};
} // namespace softmem
