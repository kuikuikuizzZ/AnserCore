// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "softmem/model.hpp"

#include <map>
#include <memory>
#include <stdexcept>
#include <utility>

namespace softmem {
// The owner supplies the RAM and devices and outlives all registered instances.
class Instances {
public:
  void configure(unsigned id, MemoryBackend &ram, Config cfg, Device *device) {
    if (!entries.emplace(id, Entry{ram, std::move(cfg), device, nullptr})
             .second)
      throw std::logic_error("duplicate SoftMem instance");
  }
  void initialize(unsigned id) {
    auto &entry = entries.at(id);
    if (entry.model)
      throw std::logic_error("duplicate SoftMem initialization");
    entry.model = std::make_unique<Model>(entry.ram, std::move(entry.config),
                                          entry.device);
  }
  Model &get(unsigned id) const {
    const auto &entry = entries.at(id);
    if (!entry.model)
      throw std::logic_error("SoftMem not initialized");
    return *entry.model;
  }
  void destroy(unsigned id) { entries.erase(id); }

private:
  struct Entry {
    MemoryBackend &ram;
    Config config;
    Device *device;
    std::unique_ptr<Model> model;
  };
  std::map<unsigned, Entry> entries;
};
} // namespace softmem
