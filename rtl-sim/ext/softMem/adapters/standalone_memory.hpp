// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "softmem/memory.hpp"
#include <vector>

namespace softmem {
class StandaloneMemory final : public MemoryBackend {
public:
  explicit StandaloneMemory(uint64_t base = DEFAULT_BASE, uint64_t size = 65536)
      : MemoryBackend(base, size), bytes_state(size) {}
  uint64_t read_word(uint64_t offset) override;
  void write_word(uint64_t offset, uint64_t data, uint8_t strobe) override;
  const std::vector<uint8_t> &bytes() const { return bytes_state; }

private:
  std::vector<uint8_t> bytes_state;
};
} // namespace softmem
