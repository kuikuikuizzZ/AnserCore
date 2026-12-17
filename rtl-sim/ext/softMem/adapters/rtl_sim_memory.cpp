// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "rtl_sim_memory.hpp"
#include "service/memory/memory.hpp"
#include <stdexcept>

namespace softmem {
RtlSimMemory::RtlSimMemory(MemoryService &memory, uint64_t base, uint64_t size)
    : MemoryBackend(base, size), memory_state(memory) {
  if (current_memory() != &memory_state)
    throw std::invalid_argument("SoftMem requires the active instruction RAM");
}

uint64_t RtlSimMemory::read_word(uint64_t offset) {
  check_word(offset);
  return memory_state.read_word(offset);
}

void RtlSimMemory::write_word(uint64_t offset, uint64_t data, uint8_t strobe) {
  check_word(offset);
  memory_state.write_word(offset, data, strobe);
}
} // namespace softmem
