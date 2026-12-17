// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "softmem_dpi.hpp"
#include "dpi_codec.hpp"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <stdexcept>

namespace softmem::dpi {
struct Session {
  MemoryBackend &memory;
  Config config;
  Device *device;
  std::unique_ptr<Model> instance;
};
static std::map<unsigned, Session> sessions;

void configure(unsigned id, MemoryBackend &ram, Config cfg, Device *device) {
  if (cfg.loads != abi::loads || cfg.sta != abi::sta ||
      cfg.std_ports != abi::stdPorts ||
      cfg.completions != abi::completion.size ||
      cfg.rob_entries != abi::robEntries ||
      cfg.dispatch_width != abi::alloc.size ||
      cfg.commit_width != abi::commitWidth ||
      cfg.lq_entries != abi::lqEntries || cfg.sq_entries != abi::sqEntries)
    throw std::invalid_argument("SoftMem model dimensions do not match RTL");
  if (!sessions.emplace(id, Session{ram, std::move(cfg), device, nullptr})
           .second)
    throw std::logic_error("duplicate SoftMem instance");
}

const Model &model(unsigned id) {
  const auto &s = sessions.at(id);
  if (!s.instance)
    throw std::logic_error("SoftMem not initialized");
  return *s.instance;
}

template <class F> static void boundary(unsigned id, F f) noexcept {
  try {
    f();
  } catch (const std::exception &e) {
    std::fprintf(stderr, "SoftMem instance %u failed: %s\n", id, e.what());
    std::abort();
  }
}
} // namespace softmem::dpi

extern "C" void anser_softmem_init(unsigned id) {
  softmem::dpi::boundary(id, [&] {
    auto &s = softmem::dpi::sessions.at(id);
    if (s.instance)
      throw std::logic_error("duplicate initialization");
    s.instance = std::make_unique<softmem::Model>(s.memory, s.config, s.device);
  });
}

extern "C" void anser_softmem_step(unsigned id, unsigned crc, svBit reset,
                                   const svBitVecVal *payload,
                                   svBitVecVal *response) {
  using namespace softmem;
  dpi::boundary(id, [&] {
    if (crc != abi::checksum)
      throw std::logic_error("stale DPI layout, regenerate both sides");
    auto &m = dpi::sessions.at(id).instance;
    if (!m)
      throw std::logic_error("model not initialized");
    if (reset)
      m->reset();
    else
      m->step(dpi::decode(payload));
    dpi::encode(response, m->outputs());
  });
}

extern "C" void anser_softmem_destroy(unsigned id) {
  softmem::dpi::sessions.erase(id);
}
