// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "test_device.hpp"
#include "softmem/isa.hpp"
#include <stdexcept>

namespace softmem {
bool TestDevice::contains(uint64_t address, unsigned bytes) const {
  return address >= 0x600 && bytes && bytes <= 8 && address <= 0x608 - bytes;
}
DeviceResponse TestDevice::access(uint64_t address, unsigned bytes, bool write,
                                  uint64_t value) {
  if (!contains(address, bytes))
    throw std::out_of_range("invalid test device address");
  if (write)
    ++writes;
  else
    ++reads;
  if (fail_next) {
    fail_next = false;
    return {0, true};
  }
  const unsigned SHIFT = (address - 0x600) * 8;
  const uint64_t FIELD = mask(bytes) << SHIFT;
  if (write)
    reg = (reg & ~FIELD) | ((value << SHIFT) & FIELD);
  return {(reg & FIELD) >> SHIFT, false};
}
} // namespace softmem
