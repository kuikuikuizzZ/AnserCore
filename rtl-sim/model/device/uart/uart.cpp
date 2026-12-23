// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "uart.hpp"

namespace softmem {
DeviceResponse Uart::access(unsigned reg, bool write, uint64_t value) {
  ++uart_accesses_state;
  if (minimal && reg == 5)
    return {write ? uint64_t{0} : uint64_t{0x60}, write};

  // 16550 LCR.DLAB selects DLL/DLM instead of THR/RBR and IER.
  if ((uart_state[3] & 0x80) && reg < 2) {
    if (write)
      uart_divisor[reg] = static_cast<uint8_t>(value);
    return {uart_divisor[reg], false};
  }
  if (write) {
    const auto DATA = static_cast<uint8_t>(value);
    if (reg == 0) {
      serial_state.push_back(static_cast<char>(DATA));
      uart_thre_pending = true;
    } else {
      if (reg == 1 && (DATA & 2) && !(uart_state[1] & 2))
        uart_thre_pending = true;
      uart_state[reg] = DATA;
    }
    return {};
  }
  if (reg == 5)
    return {0x60, false};
  if (reg == 2) {
    const bool INTERRUPT = (uart_state[1] & 2) && uart_thre_pending;
    uart_thre_pending = false;
    return {static_cast<uint64_t>((INTERRUPT ? 0x02 : 0x01) |
                                  ((uart_state[2] & 1) ? 0xc0 : 0)),
            false};
  }
  if (reg == 6 && (uart_state[4] & 0x10)) {
    const uint8_t MCR = uart_state[4];
    return {static_cast<uint64_t>(((MCR & 1) << 5) | ((MCR & 2) << 3) |
                                  ((MCR & 4) << 4) | ((MCR & 8) << 4)),
            false};
  }
  if (reg == 0)
    return {};
  return {uart_state[reg], false};
}
} // namespace softmem
