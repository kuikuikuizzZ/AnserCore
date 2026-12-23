// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "model/device/clint/clint.hpp"
#include "model/device/plic/plic.hpp"
#include "model/device/uart/uart.hpp"

namespace softmem {
enum class Board { AM, LINUX, PROGRAM };

// Single-hart device map. An optional test peripheral is owned by its scenario.
class DeviceBus final : public Device {
public:
  explicit DeviceBus(Board board)
      : board(board), uart(board != Board::LINUX),
        clint(board != Board::LINUX) {}
  void attach(Device &device) { peripheral = &device; }
  bool contains(uint64_t address, unsigned bytes) const override;
  DeviceResponse access(uint64_t address, unsigned bytes, bool write,
                        uint64_t value) override;
  void tick() { clint.tick(); }
  uint64_t time() const { return clint.time(); }
  uint64_t time_compare() const { return clint.time_compare(); }
  bool timer_pending() const { return clint.timer_pending(); }
  bool software_pending() const { return clint.software_pending(); }
  bool machine_external_pending() const { return plic.interrupt(0); }
  bool supervisor_external_pending() const { return plic.interrupt(1); }
  const std::string &serial_output() const { return uart.output(); }
  uint64_t uart_accesses() const { return uart.accesses(); }

private:
  static constexpr uint64_t UART = 0x10000000;
  enum class Target { NONE, UART_PORT, CLINT, PLIC, PERIPHERAL };
  Target decode(uint64_t address, unsigned bytes) const;
  Board board;
  Uart uart;
  Clint clint;
  Plic plic;
  Device *peripheral = nullptr;
};
} // namespace softmem
