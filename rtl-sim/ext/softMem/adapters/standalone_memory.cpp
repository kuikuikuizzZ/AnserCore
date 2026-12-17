// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "standalone_memory.hpp"

namespace softmem {
uint64_t StandaloneMemory::read_word(uint64_t offset) {
  check_word(offset);
  uint64_t value = 0;
  for (unsigned i = 0; i < 8; ++i)
    value |= uint64_t{bytes_state[offset + i]} << (8 * i);
  return value;
}

void StandaloneMemory::write_word(uint64_t offset, uint64_t data,
                                  uint8_t strobe) {
  check_word(offset);
  for (unsigned i = 0; i < 8; ++i)
    if (strobe & (1u << i))
      bytes_state[offset + i] = data >> (8 * i);
}
} // namespace softmem
