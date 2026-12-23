// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "plic.hpp"

#include <bit>
#include <stdexcept>

namespace softmem {
bool Plic::contains(uint64_t address, unsigned bytes) const {
  if (address < BASE || bytes != 4 || (address & 3))
    return false;
  const auto OFFSET = address - BASE;
  return OFFSET < 0x1080 || (OFFSET >= 0x2000 && OFFSET < 0x2100) ||
         OFFSET == 0x200000 || OFFSET == 0x200004 || OFFSET == 0x201000 ||
         OFFSET == 0x201004;
}

unsigned Plic::select(unsigned context) const {
  unsigned best = 0;
  for (unsigned word = 0; word < pending.size(); ++word) {
    auto candidates = pending[word] & enable[context][word];
    while (candidates) {
      const unsigned SOURCE = word * 32 + std::countr_zero(candidates);
      if (priority[SOURCE] > priority[best])
        best = SOURCE;
      candidates &= candidates - 1;
    }
  }
  return best;
}

void Plic::refresh() {
  for (unsigned context = 0; context < enable.size(); ++context)
    notifications[context] = priority[select(context)] > threshold[context];
}

void Plic::set_level(unsigned source, bool level) {
  if (source == 0 || source >= priority.size())
    throw std::out_of_range("invalid PLIC interrupt source");
  const unsigned WORD = source / 32;
  const uint32_t BIT = uint32_t{1} << (source % 32);
  levels[WORD] = level ? levels[WORD] | BIT : levels[WORD] & ~BIT;
  if (level && !(busy[WORD] & BIT)) {
    pending[WORD] |= BIT;
    busy[WORD] |= BIT;
    refresh();
  }
}

uint32_t Plic::access(uint64_t address, bool write, uint32_t value) {
  if (!contains(address, 4))
    throw std::out_of_range("invalid PLIC register access");
  const auto OFFSET = address - BASE;
  uint32_t result = 0;
  if (OFFSET < 0x1000) {
    const unsigned SOURCE = OFFSET / 4;
    if (write && SOURCE)
      priority[SOURCE] = value & 7;
    result = priority[SOURCE];
  } else if (OFFSET < 0x1080) {
    result = pending[(OFFSET - 0x1000) / 4];
  } else if (OFFSET < 0x2100) {
    const unsigned CONTEXT = (OFFSET - 0x2000) / 0x80;
    const unsigned WORD = ((OFFSET - 0x2000) % 0x80) / 4;
    if (write)
      enable[CONTEXT][WORD] = value & (WORD == 0 ? ~uint32_t{1} : UINT32_MAX);
    result = enable[CONTEXT][WORD];
  } else {
    const unsigned CONTEXT = (OFFSET - 0x200000) / 0x1000;
    if ((OFFSET & 0xfff) == 0) {
      if (write)
        threshold[CONTEXT] = value & 7;
      result = threshold[CONTEXT];
    } else if (write) {
      if (value && value < priority.size()) {
        const unsigned WORD = value / 32;
        const uint32_t BIT = uint32_t{1} << (value % 32);
        if (enable[CONTEXT][WORD] & BIT) {
          busy[WORD] &= ~BIT;
          set_level(value, (levels[WORD] & BIT) != 0);
        }
      }
    } else {
      // PLIC 1.0.0: claim ignores threshold, but respects source enables.
      result = select(CONTEXT);
      if (result)
        pending[result / 32] &= ~(uint32_t{1} << (result % 32));
    }
  }
  refresh();
  return result;
}
} // namespace softmem
