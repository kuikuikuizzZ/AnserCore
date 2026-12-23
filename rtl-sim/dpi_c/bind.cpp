// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "dpi_c/context.hpp"
#include "dpi_c/soft_mem/softmem_dpi.hpp"
#include "service/services.hpp"

void bind_dpi(DPIContext &dpi, SimState &state, Services &services) {
  dpi.events = &state.events;
  auto cfg = softmem::dpi::configuration();
  services.configure(cfg);
  softmem::dpi::configure(0, state.ram, std::move(cfg), &state.models.devices);
  anser_softmem_init(0);
  if (dpi.failed())
    throw std::runtime_error("DPI initialization failed");
}
