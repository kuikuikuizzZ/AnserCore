// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "softmem/memory.hpp"
#include <array>
#include <string>

namespace softmem {
class Uart {
public:
  explicit Uart(bool minimal) : minimal(minimal) {}
  DeviceResponse access(unsigned reg, bool write, uint64_t value);
  bool interrupt() const { return (uart_state[1] & 2) && uart_thre_pending; }
  const std::string &output() const { return serial_state; }
  uint64_t accesses() const { return uart_accesses_state; }

private:
  bool minimal;
  std::array<uint8_t, 8> uart_state{};
  std::array<uint8_t, 2> uart_divisor{};
  bool uart_thre_pending = true;
  uint64_t uart_accesses_state = 0;
  std::string serial_state;
};
} // namespace softmem
