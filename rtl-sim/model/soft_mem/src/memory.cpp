// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "softmem/memory.hpp"
#include "softmem/isa.hpp"

#include <bit>
#include <stdexcept>

namespace softmem {
MemoryBackend::MemoryBackend(uint64_t base, uint64_t size)
    : BASE_STATE(base), SIZE_STATE(size) {
  if (size == 0 || ((base | size) & 7) || base > UINT64_MAX - (size - 1))
    throw std::invalid_argument("invalid physical RAM region");
}

bool MemoryBackend::contains(uint64_t address, uint64_t bytes) const {
  return address >= BASE_STATE && bytes > 0 && bytes <= SIZE_STATE &&
         address - BASE_STATE <= SIZE_STATE - bytes;
}

void MemoryBackend::check_word(uint64_t offset) const {
  if ((offset & 7) || offset > SIZE_STATE - 8)
    throw std::out_of_range("invalid functional RAM word offset");
}

void MemoryBackend::check(uint64_t address, unsigned bytes) const {
  if (!std::has_single_bit(bytes) || bytes > 8 || (address & (bytes - 1)) ||
      !contains(address, bytes))
    throw std::out_of_range("invalid LSU access");
}

uint64_t MemoryBackend::read(uint64_t address, unsigned bytes) {
  check(address, bytes);
  const uint64_t OFFSET = address - BASE_STATE;
  return (read_word(OFFSET & ~7ULL) >> (8 * (OFFSET & 7))) & mask(bytes);
}

void MemoryBackend::write(uint64_t address, uint64_t value, unsigned bytes) {
  check(address, bytes);
  const uint64_t OFFSET = address - BASE_STATE;
  const unsigned SHIFT = OFFSET & 7;
  const uint8_t STROBE = ((1U << bytes) - 1) << SHIFT;
  write_word(OFFSET & ~7ULL, (value & mask(bytes)) << (SHIFT * 8), STROBE);
}
} // namespace softmem
