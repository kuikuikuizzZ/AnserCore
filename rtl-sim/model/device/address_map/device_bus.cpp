// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "device_bus.hpp"
#include <stdexcept>

namespace softmem {
DeviceBus::Target DeviceBus::decode(uint64_t address, unsigned bytes) const {
  if (address >= UART && address < UART + 8) {
    if (board == Board::LINUX) {
      if ((bytes == 1 || bytes == 2 || bytes == 4) &&
          bytes <= UART + 8 - address)
        return Target::UART_PORT;
    } else if (bytes == 1 && (address == UART || address == UART + 5)) {
      return Target::UART_PORT;
    }
  }
  if (board != Board::PROGRAM && clint.contains(address, bytes))
    return Target::CLINT;
  if (board == Board::LINUX && plic.contains(address, bytes))
    return Target::PLIC;
  if (peripheral && peripheral->contains(address, bytes))
    return Target::PERIPHERAL;
  return Target::NONE;
}

bool DeviceBus::contains(uint64_t address, unsigned bytes) const {
  return decode(address, bytes) != Target::NONE;
}

DeviceResponse DeviceBus::access(uint64_t address, unsigned bytes, bool write,
                                 uint64_t value) {
  switch (decode(address, bytes)) {
  case Target::UART_PORT: {
    auto reply = uart.access(address - UART, write, value);
    if (board == Board::LINUX)
      plic.set_level(10, uart.interrupt());
    return reply;
  }
  case Target::CLINT:
    return {clint.access(address, bytes, write, value), false};
  case Target::PLIC:
    return {plic.access(address, write, static_cast<uint32_t>(value)), false};
  case Target::PERIPHERAL:
    return peripheral->access(address, bytes, write, value);
  case Target::NONE:
    throw std::out_of_range("invalid device access");
  }
  throw std::logic_error("unknown device");
}
} // namespace softmem
