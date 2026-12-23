// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "clint.hpp"

namespace softmem {
bool Clint::contains(uint64_t address, unsigned bytes) const {
  if (minimal)
    return address == MTIME && bytes == 8;
  if (bytes == 4)
    return address == MSIP || address == MTIMECMP || address == MTIMECMP + 4 ||
           address == MTIME || address == MTIME + 4;
  return bytes == 8 && (address == MTIMECMP || address == MTIME);
}

uint64_t Clint::access(uint64_t address, unsigned bytes, bool write,
                       uint64_t value) {
  if (address == MSIP) {
    if (write)
      software_state = static_cast<uint32_t>(value);
    return software_state;
  }
  const bool COMPARE = address == MTIMECMP || address == MTIMECMP + 4;
  auto &reg = COMPARE ? compare_state : time_state;
  const unsigned SHIFT = address == MTIME || address == MTIMECMP ? 0 : 32;
  const uint64_t MASK =
      bytes == 8 ? UINT64_MAX : (uint64_t{0xffffffff} << SHIFT);
  if (write)
    reg = (reg & ~MASK) | ((value << SHIFT) & MASK);
  return (reg & MASK) >> SHIFT;
}

void Clint::tick() {
  if (++divider_state == (minimal ? 128u : 10u)) {
    divider_state = 0;
    ++time_state;
  }
}
} // namespace softmem
