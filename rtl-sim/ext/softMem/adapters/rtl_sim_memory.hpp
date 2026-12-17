// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "softmem/memory.hpp"
class MemoryService;

namespace softmem {
class RtlSimMemory final : public MemoryBackend {
public:
  RtlSimMemory(MemoryService &memory, uint64_t base, uint64_t size);
  uint64_t read_word(uint64_t offset) override;
  void write_word(uint64_t offset, uint64_t data, uint8_t strobe) override;

private:
  MemoryService &memory_state;
};
} // namespace softmem
