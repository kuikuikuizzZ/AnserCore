// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "softmem_dpi.hpp"
#include "dpi_codec.hpp"

#include "dpi_c/context.hpp"
#include "softmem/instances.hpp"

#include <algorithm>
#include <stdexcept>

namespace softmem::dpi {
void configure(unsigned id, MemoryBackend &ram, Config cfg, Device *device) {
  if (cfg.loads != abi::loads || cfg.sta != abi::sta ||
      cfg.std_ports != abi::stdPorts ||
      cfg.completions != abi::completion.size ||
      cfg.rob_entries != abi::robEntries ||
      cfg.dispatch_width != abi::alloc.size ||
      cfg.commit_width != abi::commitWidth ||
      cfg.lq_entries != abi::lqEntries || cfg.sq_entries != abi::sqEntries)
    throw std::invalid_argument("SoftMem model dimensions do not match RTL");
  DPIContext::current().lsu.configure(id, ram, std::move(cfg), device);
}

const Model &model(unsigned id) { return DPIContext::current().lsu.get(id); }
} // namespace softmem::dpi

extern "C" void anser_softmem_init(unsigned id) {
  DPIContext::invoke(__func__,
                     [&](DPIContext &ctx) { ctx.lsu.initialize(id); });
}

extern "C" void anser_softmem_step(unsigned id, unsigned crc, svBit reset,
                                   const svBitVecVal *payload,
                                   svBitVecVal *response) {
  using namespace softmem;
  const bool VALID = DPIContext::invoke(__func__, [&](DPIContext &ctx) {
    if (crc != abi::checksum)
      throw std::logic_error("stale DPI layout, regenerate both sides");
    auto &model = ctx.lsu.get(id);
    if (reset)
      model.reset();
    else
      model.step(dpi::decode(payload));
    dpi::encode(response, model.outputs());
    return true;
  });
  if (!VALID)
    std::fill_n(response, (abi::outputBits + 31) / 32, 0);
}

extern "C" void anser_softmem_destroy(unsigned id) {
  DPIContext::invoke(__func__, [&](DPIContext &ctx) { ctx.lsu.destroy(id); });
}
